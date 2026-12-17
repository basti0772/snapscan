// Automatisierte Tests der TWAIN-Datenquelle (Etappe 7a): reine
// Uebersetzung, Zustandsmaschine, Capability-Verwaltung und Transfer
// (MEMORY/NATIVE/FILE) mit dem SIMULIERTEN Backend. Keine Hardware,
// kein DSM, kein installierter Treiber noetig. Das echte Backend wird
// hier niemals erzeugt (SimulatedTwainBackend wird explizit gesetzt).

#include "../src/twain/TwainBackend.h"
#include "../src/twain/TwainDataSource.h"
#include "../src/twain/TwainTranslation.h"

#include "snapscan/scan.h"

#include <windows.h>
#include "twain.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

namespace {

using namespace snapscan;
using namespace snapscan::twain;

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const char* name) {
    ++g_checks;
    if (condition) {
        std::cout << "  PASS " << name << "\n";
    } else {
        ++g_failures;
        std::cout << "  FAIL " << name << "\n";
    }
}

// ---------------------------------------------------------------
// HGLOBAL-Helfer (Container der App-Seite)
// ---------------------------------------------------------------

HGLOBAL makeContainer(const std::vector<std::uint8_t>& bytes) {
    HGLOBAL handle = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes.empty() ? 1 : bytes.size());
    if (handle == nullptr) {
        return nullptr;
    }
    void* p = ::GlobalLock(handle);
    if (p != nullptr && !bytes.empty()) {
        std::memcpy(p, bytes.data(), bytes.size());
    }
    ::GlobalUnlock(handle);
    return handle;
}

std::vector<std::uint8_t> readContainer(HGLOBAL handle) {
    std::vector<std::uint8_t> out;
    if (handle == nullptr) {
        return out;
    }
    void* p = ::GlobalLock(handle);
    if (p != nullptr) {
        const std::size_t size = ::GlobalSize(handle);
        const auto* bytes = static_cast<const std::uint8_t*>(p);
        out.assign(bytes, bytes + size);
    }
    ::GlobalUnlock(handle);
    return out;
}

void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
}
void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF));
    }
}

std::uint16_t readU16(const std::vector<std::uint8_t>& data, std::size_t offset) {
    return static_cast<std::uint16_t>(data[offset] |
                                      (static_cast<std::uint16_t>(data[offset + 1]) << 8));
}
std::uint32_t readU32(const std::vector<std::uint8_t>& data, std::size_t offset) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(data[offset + i]) << (i * 8);
    }
    return v;
}

HGLOBAL oneValueU16(TW_UINT16 value) {
    std::vector<std::uint8_t> bytes;
    appendU16(bytes, TWTY_UINT16);
    appendU16(bytes, value);
    return makeContainer(bytes);
}
HGLOBAL oneValueFix32(double value) {
    std::vector<std::uint8_t> bytes;
    appendU16(bytes, TWTY_FIX32);
    const TW_FIX32 fix = makeFix32(value);
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&fix);
    bytes.insert(bytes.end(), raw, raw + sizeof(fix));
    return makeContainer(bytes);
}

// ---------------------------------------------------------------
// DS-Aufrufhelfer
// ---------------------------------------------------------------

struct Fixture {
    TwainDataSource ds;
    TW_IDENTITY origin{};

    Fixture() {
        TwainDataSource::fillIdentity(&origin);
        origin.Id = 4242;
    }

    TW_UINT16 call(TW_UINT32 dg, TW_UINT16 dat, TW_UINT16 msg, TW_MEMREF data) {
        return ds.entry(&origin, dg, dat, msg, data);
    }
    TW_UINT16 openDs() { return call(DG_CONTROL, DAT_IDENTITY, MSG_OPENDS, &origin); }
    TW_UINT16 closeDs() { return call(DG_CONTROL, DAT_IDENTITY, MSG_CLOSEDS, &origin); }

    TW_UINT16 getCap(TW_UINT16 cap, TW_UINT16 conType, TW_UINT16& actualConType,
                     std::vector<std::uint8_t>& bytes, TW_UINT16 msg = MSG_GETCURRENT) {
        TW_CAPABILITY capability{};
        capability.Cap = cap;
        capability.ConType = conType;
        capability.hContainer = nullptr;
        const TW_UINT16 rc = call(DG_CONTROL, DAT_CAPABILITY, msg, &capability);
        actualConType = capability.ConType;
        if (capability.hContainer != nullptr) {
            bytes = readContainer(static_cast<HGLOBAL>(capability.hContainer));
            ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
        }
        return rc;
    }

    TW_UINT16 setCapU16(TW_UINT16 cap, TW_UINT16 value) {
        TW_CAPABILITY capability{};
        capability.Cap = cap;
        capability.ConType = TWON_ONEVALUE;
        capability.hContainer = oneValueU16(value);
        const TW_UINT16 rc = call(DG_CONTROL, DAT_CAPABILITY, MSG_SET, &capability);
        if (capability.hContainer != nullptr) {
            ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
        }
        return rc;
    }

    TW_UINT16 setCapFix32(TW_UINT16 cap, double value) {
        TW_CAPABILITY capability{};
        capability.Cap = cap;
        capability.ConType = TWON_ONEVALUE;
        capability.hContainer = oneValueFix32(value);
        const TW_UINT16 rc = call(DG_CONTROL, DAT_CAPABILITY, MSG_SET, &capability);
        if (capability.hContainer != nullptr) {
            ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
        }
        return rc;
    }

    TW_UINT16 conditionCode() {
        TW_STATUS status{};
        const TW_UINT16 rc = call(DG_CONTROL, DAT_STATUS, MSG_GET, &status);
        return rc == TWRC_SUCCESS ? status.ConditionCode : 0xFFFF;
    }
};

// ---------------------------------------------------------------
// Tests
// ---------------------------------------------------------------

void testTranslation() {
    std::cout << "[Translation] Festkomma/Einheiten/Ablehnung\n";
    check(std::fabs(fix32ToDouble(makeFix32(300.0)) - 300.0) < 1e-9, "FIX32 300");
    check(std::fabs(fix32ToDouble(makeFix32(-1.5)) + 1.5) < 1e-9, "FIX32 -1.5");
    check(std::fabs(fix32ToDouble(makeFix32(-400.0)) + 400.0) < 1e-9, "FIX32 -400");
    check(std::fabs(mmToUnitValue(25.4, TWUN_INCHES, 300) - 1.0) < 1e-9, "25.4 mm = 1 Zoll");
    check(std::fabs(unitValueToMm(10.0, TWUN_MILLIMETERS, 300) - 10.0) < 1e-9, "10 mm in mm");
    check(std::fabs(unitValueToMm(300.0, TWUN_PIXELS, 300) - 25.4) < 1e-6, "300 px @300 dpi = 25.4 mm");

    check(isSupportedResolution(300) && isSupportedResolution(2400), "300/2400 dpi unterstuetzt");
    check(!isSupportedResolution(800) && !isSupportedResolution(4800), "800/4800 dpi ehrlich abgelehnt");

    const auto nativeDepths = supportedBitDepths(TWPT_RGB, TWSX_NATIVE);
    check(nativeDepths.size() == 1 && nativeDepths[0] == 8, "NATIVE nur 8 Bit/Kanal (keine stille Reduktion)");
    const auto memoryDepths = supportedBitDepths(TWPT_RGB, TWSX_MEMORY);
    check(memoryDepths.size() == 2 && memoryDepths[1] == 16, "MEMORY bietet 8+16 Bit/Kanal");
    const auto bwDepths = supportedBitDepths(TWPT_BW, TWSX_MEMORY);
    check(bwDepths.size() == 1 && bwDepths[0] == 1, "BW fest 1 Bit");

    ScanParameters params;
    std::string error;
    TwainSettings settings = defaultTwainSettings();
    settings.xDpi = 300;
    settings.yDpi = 600;
    check(!buildScanParameters(settings, params, error), "X!=Y wird beim Scan ehrlich abgelehnt");
    settings.yDpi = 300;
    settings.bitDepth = 16;
    settings.xferMech = TWSX_NATIVE;
    check(!buildScanParameters(settings, params, error), "16 Bit ueber NATIVE wird abgelehnt");
    settings.xferMech = TWSX_MEMORY;
    check(buildScanParameters(settings, params, error), "16 Bit ueber MEMORY ist gueltig");
    check(params.mode == ScanMode::Colour && params.bitDepth == 16, "RGB48-Parameter korrekt");

    // Etappe 8c: Lichtpfad/Filmtyp (TWAIN 2.4 ICAP_LIGHTPATH/FILMTYPE).
    FilmType filmType = FilmType::PositiveFilm;
    check(filmTypeFromTwainValue(TWFM_NEGATIVE, TWPT_RGB, filmType) &&
              filmType == FilmType::ColourNegative,
          "FILMTYPE NEGATIVE + RGB -> ColourNegative");
    check(filmTypeFromTwainValue(TWFM_NEGATIVE, TWPT_GRAY, filmType) &&
              filmType == FilmType::BWNegative,
          "FILMTYPE NEGATIVE + Grau -> BWNegative");
    check(filmTypeFromTwainValue(TWFM_POSITIVE, TWPT_RGB, filmType) &&
              filmType == FilmType::PositiveFilm,
          "FILMTYPE POSITIVE -> PositiveFilm");
    check(!filmTypeFromTwainValue(99, TWPT_RGB, filmType), "Unbekannter FILMTYPE abgelehnt");
    check(twainFilmTypeValue(FilmType::ColourNegative) == TWFM_NEGATIVE &&
              twainFilmTypeValue(FilmType::BWNegative) == TWFM_NEGATIVE &&
              twainFilmTypeValue(FilmType::PositiveFilm) == TWFM_POSITIVE,
          "Filmtyp-Projektion verlustbehaftet (beide Negativtypen -> NEGATIVE)");

    double areaW = 0.0;
    double areaH = 0.0;
    check(sourceMaxAreaMm(TWLP_REFLECTIVE, areaW, areaH) && areaW == 216.0 && areaH == 297.0,
          "Reflective-Flaeche 216x297 mm");
    check(sourceMaxAreaMm(TWLP_TRANSMISSIVE, areaW, areaH) && areaW == 55.0 && areaH == 125.0,
          "Transmissive-Flaeche 55x125 mm (2480-TPU)");
    check(!sourceMaxAreaMm(99, areaW, areaH), "Unbekannter Lichtpfad abgelehnt");

    settings.lightPath = TWLP_TRANSMISSIVE;
    settings.filmType = FilmType::ColourNegative;
    settings.frameLeftMm = 0.0;
    settings.frameTopMm = 0.0;
    settings.frameWidthMm = 55.0;
    settings.frameHeightMm = 125.0;
    check(buildScanParameters(settings, params, error),
          "Transparency + Farbnegativ uebersetzbar");
    check(params.source == ScanSource::Transparency &&
              params.filmType == FilmType::ColourNegative && params.filmProcessing,
          "Engine-Parameter: Transparency + ColourNegative + Verarbeitung an");

    settings.lightPath = TWLP_REFLECTIVE;
    settings.frameWidthMm = 216.0;
    settings.frameHeightMm = 297.0;
    check(!buildScanParameters(settings, params, error),
          "Negativfilm auf dem Flachbett wird ehrlich abgelehnt");
}

void testIdentityAndState() {
    std::cout << "[Identitaet/Zustand] DS-Lebenszyklus\n";
    Fixture f;
    f.ds.setBackendForTest(createSimulatedTwainBackend());

    TW_IDENTITY identity{};
    check(f.call(DG_CONTROL, DAT_IDENTITY, MSG_GET, &identity) == TWRC_SUCCESS, "MSG_GET Identitaet");
    check(std::string(identity.ProductFamily) == "Epson Perfection 2480 Photo", "Produktfamilie");
    check(identity.ProtocolMajor == 2 && identity.ProtocolMinor == 4, "TWAIN-Protokoll 2.4");
    check((identity.SupportedGroups & DG_IMAGE) != 0, "DG_IMAGE unterstuetzt");

    check(f.ds.stateValue() == 3, "Startzustand 3 (geladen)");
    check(f.openDs() == TWRC_SUCCESS, "MSG_OPENDS -> Zustand 4");
    check(f.ds.stateValue() == 4, "Zustand 4 (offen)");
    check(f.openDs() == TWRC_FAILURE && f.conditionCode() == TWCC_SEQERROR,
          "Doppeltes OPENDS -> SEQERROR");
    check(f.closeDs() == TWRC_SUCCESS && f.ds.stateValue() == 3, "MSG_CLOSEDS -> Zustand 3");
    check(f.closeDs() == TWRC_FAILURE && f.conditionCode() == TWCC_SEQERROR,
          "Doppeltes CLOSEDS -> SEQERROR");
}

void testCapabilities() {
    std::cout << "[Capabilities] GET/SET/RESET/QUERYSUPPORT\n";
    Fixture f;
    f.ds.setBackendForTest(createSimulatedTwainBackend());
    check(f.openDs() == TWRC_SUCCESS, "Oeffnen fuer Capability-Tests");

    // SUPPORTEDCAPS (ARRAY aller unterstuetzten Caps)
    {
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        const TW_UINT16 rc = f.getCap(CAP_SUPPORTEDCAPS, TWON_ARRAY, actual, bytes, MSG_GET);
        check(rc == TWRC_SUCCESS && actual == TWON_ARRAY, "CAP_SUPPORTEDCAPS als ARRAY");
        bool hasPixelType = false;
        bool hasXferMech = false;
        bool hasFeederCap = false; // CAP_FEEDERENABLED ist gelistet (FALSE), kein ADF-Feeder
        if (bytes.size() >= 6) {
            const std::uint32_t count = readU32(bytes, 2);
            for (std::uint32_t i = 0; i < count && 6 + i * 2 + 1 < bytes.size(); ++i) {
                const TW_UINT16 cap = readU16(bytes, 6 + i * 2);
                hasPixelType = hasPixelType || cap == ICAP_PIXELTYPE;
                hasXferMech = hasXferMech || cap == ICAP_XFERMECH;
                hasFeederCap = hasFeederCap || cap == CAP_FEEDERENABLED;
            }
        }
        check(hasPixelType && hasXferMech && hasFeederCap, "SUPPORTEDCAPS enthaelt Kern-Caps");
    }

    // QUERYSUPPORT: Brightness mit SET/GET/RESET; Feeder nur FALSE
    {
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        TW_CAPABILITY capability{};
        capability.Cap = ICAP_BRIGHTNESS;
        capability.ConType = TWON_ONEVALUE;
        const TW_UINT16 rc = f.call(DG_CONTROL, DAT_CAPABILITY, MSG_QUERYSUPPORT, &capability);
        check(rc == TWRC_SUCCESS, "QUERYSUPPORT Brightness erfolgreich");
        if (capability.hContainer != nullptr) {
            bytes = readContainer(static_cast<HGLOBAL>(capability.hContainer));
            ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
        }
        const std::uint32_t bits = bytes.size() >= 6 ? readU32(bytes, 2) : 0;
        check((bits & TWQC_SET) != 0 && (bits & TWQC_GET) != 0 && (bits & TWQC_RESET) != 0,
              "Brightness meldet SET/GET/RESET");
    }

    // Default PixelType = RGB, GETDEFAULT bleibt RGB nach SET GRAY
    {
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        check(f.getCap(ICAP_PIXELTYPE, TWON_ONEVALUE, actual, bytes) == TWRC_SUCCESS &&
                  bytes.size() >= 4 && readU16(bytes, 2) == TWPT_RGB,
              "Default-Pixeltyp RGB");
        check(f.setCapU16(ICAP_PIXELTYPE, TWPT_GRAY) == TWRC_SUCCESS, "SET Pixeltyp GRAY");
        check(f.getCap(ICAP_PIXELTYPE, TWON_ONEVALUE, actual, bytes, MSG_GETDEFAULT) == TWRC_SUCCESS &&
                  bytes.size() >= 4 && readU16(bytes, 2) == TWPT_RGB,
              "GETDEFAULT bleibt RGB");
        check(f.setCapU16(ICAP_PIXELTYPE, 99) == TWRC_FAILURE &&
                  f.conditionCode() == TWCC_BADVALUE,
              "Ungueltiger Pixeltyp -> BADVALUE");
        // Wildcard TWON_DONTCARE16 (0xFFFF) bei MSG_GET (offizielle
        // Sample-App, Live-Befund 2026-12-15): DS muss bevorzugten
        // Container (hier Enumeration) liefern, kein BADPROTOCOL.
        check(f.getCap(ICAP_PIXELTYPE, TWON_DONTCARE16, actual, bytes) == TWRC_SUCCESS &&
                  actual == TWON_ENUMERATION,
              "GET mit TWON_DONTCARE16 -> Enumeration");
    }

    // Aufloesung: 800 dpi ablehnen, 100 dpi setzen (X und Y sequenziell)
    check(f.setCapFix32(ICAP_XRESOLUTION, 800.0) == TWRC_FAILURE &&
              f.conditionCode() == TWCC_BADVALUE,
          "800 dpi -> BADVALUE (nicht gelistet)");
    check(f.setCapFix32(ICAP_XRESOLUTION, 100.0) == TWRC_SUCCESS, "SET XRES 100");
    check(f.setCapFix32(ICAP_YRESOLUTION, 100.0) == TWRC_SUCCESS, "SET YRES 100");

    // Brightness Bereich
    check(f.setCapFix32(ICAP_BRIGHTNESS, -50.0) == TWRC_SUCCESS, "SET Brightness -50");
    check(f.setCapFix32(ICAP_BRIGHTNESS, 9999.0) == TWRC_FAILURE &&
              f.conditionCode() == TWCC_BADVALUE,
          "Brightness ausserhalb Bereich -> BADVALUE");
    {
        TW_CAPABILITY capability{};
        capability.Cap = ICAP_BRIGHTNESS;
        capability.ConType = TWON_ONEVALUE;
        check(f.call(DG_CONTROL, DAT_CAPABILITY, MSG_RESET, &capability) == TWRC_SUCCESS,
              "RESET Brightness");
    }

    // Unbekannte Capability
    {
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        check(f.getCap(0x7FFF, TWON_ONEVALUE, actual, bytes) == TWRC_FAILURE &&
                  f.conditionCode() == TWCC_BADCAP,
              "Unbekannte Capability -> BADCAP");
    }

    // Feeder: FALSE bestaetigen, TRUE ablehnen (kein ADF)
    check(f.setCapU16(CAP_FEEDERENABLED, 0) == TWRC_SUCCESS ||
              f.ds.lastConditionCode() == TWCC_CAPBADOPERATION,
          "CAP_FEEDERENABLED FALSE akzeptiert oder ehrlich als nicht-setzbar gemeldet");
    check(f.setCapU16(CAP_FEEDERENABLED, 1) == TWRC_FAILURE, "CAP_FEEDERENABLED TRUE abgelehnt");

    // Etappe 8c: ICAP_LIGHTPATH / ICAP_FILMTYPE / quellenabhaengige
    // physische Maximalflaeche. Pixeltyp zunaechst RGB (Negativ ->
    // ColourNegative), danach Grau (Negativ -> BWNegative).
    check(f.setCapU16(ICAP_PIXELTYPE, TWPT_RGB) == TWRC_SUCCESS, "Pixeltyp wieder RGB (8c)");
    {
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        check(f.getCap(ICAP_LIGHTPATH, TWON_ONEVALUE, actual, bytes) == TWRC_SUCCESS &&
                  bytes.size() >= 4 && readU16(bytes, 2) == TWLP_REFLECTIVE,
              "Default-Lichtpfad REFLECTIVE");
        check(f.getCap(ICAP_FILMTYPE, TWON_ONEVALUE, actual, bytes) == TWRC_SUCCESS &&
                  bytes.size() >= 4 && readU16(bytes, 2) == TWFM_POSITIVE,
              "Default-Filmtyp POSITIVE");
        // QUERYSUPPORT meldet SET/GET/RESET fuer beide neuen Caps.
        for (TW_UINT16 cap : {static_cast<TW_UINT16>(ICAP_LIGHTPATH),
                              static_cast<TW_UINT16>(ICAP_FILMTYPE)}) {
            TW_CAPABILITY capability{};
            capability.Cap = cap;
            capability.ConType = TWON_ONEVALUE;
            const TW_UINT16 rc = f.call(DG_CONTROL, DAT_CAPABILITY, MSG_QUERYSUPPORT, &capability);
            std::vector<std::uint8_t> qbytes;
            if (capability.hContainer != nullptr) {
                qbytes = readContainer(static_cast<HGLOBAL>(capability.hContainer));
                ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
            }
            const std::uint32_t bits = qbytes.size() >= 6 ? readU32(qbytes, 2) : 0;
            check(rc == TWRC_SUCCESS && (bits & TWQC_SET) != 0 && (bits & TWQC_GET) != 0 &&
                      (bits & TWQC_RESET) != 0,
                  cap == ICAP_LIGHTPATH ? "QUERYSUPPORT LIGHTPATH SET/GET/RESET"
                                        : "QUERYSUPPORT FILMTYPE SET/GET/RESET");
        }
    }
    check(f.setCapU16(ICAP_LIGHTPATH, TWLP_TRANSMISSIVE) == TWRC_SUCCESS,
          "SET LIGHTPATH TRANSMISSIVE (TPU)");
    check(f.setCapU16(ICAP_LIGHTPATH, 99) == TWRC_FAILURE &&
              f.conditionCode() == TWCC_BADVALUE,
          "Unbekannter Lichtpfad -> BADVALUE");
    {
        // Physische Breite folgt der Quelle: TPU 55 mm = 2.165... Zoll
        // (Units-Default INCHES ausserhalb dieses Fixture-Abschnitts).
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        const TW_UINT16 rc = f.getCap(ICAP_PHYSICALWIDTH, TWON_ONEVALUE, actual, bytes);
        bool widthOk = false;
        if (rc == TWRC_SUCCESS && bytes.size() >= 6) {
            TW_FIX32 fix{};
            std::memcpy(&fix, bytes.data() + 2, sizeof(fix));
            widthOk = std::fabs(fix32ToDouble(fix) - 55.0 / 25.4) < 0.01;
        }
        check(widthOk, "PHYSICALWIDTH auf TPU = 55 mm (in Zoll gemeldet)");
    }
    check(f.setCapU16(ICAP_FILMTYPE, TWFM_NEGATIVE) == TWRC_SUCCESS,
          "SET FILMTYPE NEGATIVE (RGB)");
    {
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        check(f.getCap(ICAP_FILMTYPE, TWON_ONEVALUE, actual, bytes) == TWRC_SUCCESS &&
                  bytes.size() >= 4 && readU16(bytes, 2) == TWFM_NEGATIVE,
              "GET FILMTYPE meldet NEGATIVE");
    }
    check(f.setCapU16(ICAP_FILMTYPE, 99) == TWRC_FAILURE &&
              f.conditionCode() == TWCC_BADVALUE,
          "Unbekannter Filmtyp -> BADVALUE");
    {
        TW_CAPABILITY capability{};
        capability.Cap = ICAP_FILMTYPE;
        capability.ConType = TWON_ONEVALUE;
        check(f.call(DG_CONTROL, DAT_CAPABILITY, MSG_RESET, &capability) == TWRC_SUCCESS,
              "RESET FILMTYPE");
        TW_UINT16 actual = 0;
        std::vector<std::uint8_t> bytes;
        check(f.getCap(ICAP_FILMTYPE, TWON_ONEVALUE, actual, bytes) == TWRC_SUCCESS &&
                  bytes.size() >= 4 && readU16(bytes, 2) == TWFM_POSITIVE,
              "Nach RESET wieder POSITIVE");
    }

    check(f.closeDs() == TWRC_SUCCESS, "Schliessen nach Capability-Tests");
}

bool enableWithoutUi(Fixture& f) {
    TW_USERINTERFACE ui{};
    ui.ShowUI = FALSE;
    ui.ModalUI = FALSE;
    ui.hParent = nullptr;
    return f.call(DG_CONTROL, DAT_USERINTERFACE, MSG_ENABLEDS, &ui) == TWRC_SUCCESS;
}

bool disableDs(Fixture& f) {
    TW_USERINTERFACE ui{};
    return f.call(DG_CONTROL, DAT_USERINTERFACE, MSG_DISABLEDS, &ui) == TWRC_SUCCESS;
}

void setSmallFrame100dpi(Fixture& f) {
    // 1x1 Zoll Rahmen in Zoll-Einheiten (Default TWUN_INCHES).
    TW_IMAGELAYOUT layout{};
    layout.Frame.Left = makeFix32(0.0);
    layout.Frame.Top = makeFix32(0.0);
    layout.Frame.Right = makeFix32(1.0);
    layout.Frame.Bottom = makeFix32(1.0);
    check(f.call(DG_IMAGE, DAT_IMAGELAYOUT, MSG_SET, &layout) == TWRC_SUCCESS,
          "Kleiner Scanrahmen (1x1 Zoll) gesetzt");
}

void testMemoryTransfer() {
    std::cout << "[Transfer MEMORY] simulierter Scan 100 dpi RGB8\n";
    Fixture f;
    f.ds.setBackendForTest(createSimulatedTwainBackend());
    check(f.openDs() == TWRC_SUCCESS, "Oeffnen");
    check(f.setCapFix32(ICAP_XRESOLUTION, 100.0) == TWRC_SUCCESS, "XRES 100");
    check(f.setCapFix32(ICAP_YRESOLUTION, 100.0) == TWRC_SUCCESS, "YRES 100");
    setSmallFrame100dpi(f);
    check(enableWithoutUi(f), "ENABLEDS ohne UI startet Scan");
    check(f.ds.waitScanIdle(10000), "Scan wird fertig");
    check(f.ds.scanProgress() > 0.99, "Fortschritt 100 %");

    TW_PENDINGXFERS pending{};
    check(f.call(DG_CONTROL, DAT_PENDINGXFERS, MSG_GET, &pending) == TWRC_SUCCESS && pending.Count == 1 &&
              pending.EOJ != 0,
          "PENDINGXFERS meldet 1 Bild, EOJ=1 (Flachbett-Einzelbild)");

    TW_IMAGEINFO info{};
    check(f.call(DG_IMAGE, DAT_IMAGEINFO, MSG_GET, &info) == TWRC_SUCCESS, "IMAGEINFO");
    check(info.ImageWidth == 100 && info.ImageLength == 100, "Bild 100x100 px");
    check(info.SamplesPerPixel == 3 && info.BitsPerSample[0] == 8, "RGB8 in IMAGEINFO");
    check(info.PixelType == TWPT_RGB, "Pixeltyp RGB in IMAGEINFO");

    TW_SETUPMEMXFER setup{};
    check(f.call(DG_CONTROL, DAT_SETUPMEMXFER, MSG_GET, &setup) == TWRC_SUCCESS &&
              setup.MinBufSize > 0 && setup.Preferred >= setup.MinBufSize,
          "SETUPMEMXFER plausibel");

    // MEMORY-Transfer in Haeppchen: Gesamtbytes = 100*100*3
    const std::uint64_t expected = 100ULL * 100 * 3;
    std::uint64_t total = 0;
    TW_UINT16 rc = TWRC_SUCCESS;
    for (int guard = 0; guard < 100; ++guard) {
        HGLOBAL buffer = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, 8192);
        TW_IMAGEMEMXFER xfer{};
        xfer.Compression = TWCP_NONE;
        xfer.Memory.Flags = 0;
        xfer.Memory.Length = 8192;
        xfer.Memory.TheMem = buffer;
        rc = f.call(DG_IMAGE, DAT_IMAGEMEMXFER, MSG_GET, &xfer);
        total += xfer.BytesWritten;
        ::GlobalFree(buffer);
        if (rc == TWRC_XFERDONE || rc == TWRC_CANCEL || rc == TWRC_FAILURE) {
            break;
        }
    }
    check(rc == TWRC_XFERDONE, "MEMORY-Transfer endet mit XFERDONE");
    check(total == expected, "MEMORY-Gesamtbytes exakt 30000");

    TW_PENDINGXFERS end{};
    end.Count = 77; // muss der DS mit verbleibendem Stand fuellen
    check(f.call(DG_CONTROL, DAT_PENDINGXFERS, MSG_ENDXFER, &end) == TWRC_SUCCESS && end.Count == 0 &&
              end.EOJ != 0,
          "ENDXFER fuellt Count=0/EOJ=1 zurueck");
    check(disableDs(f), "DISABLEDS -> Zustand 4");
    check(f.closeDs() == TWRC_SUCCESS, "CLOSEDS");
}

void testNativeTransfer() {
    std::cout << "[Transfer NATIVE] simulierter Scan Grau8 als DIB\n";
    Fixture f;
    f.ds.setBackendForTest(createSimulatedTwainBackend());
    check(f.openDs() == TWRC_SUCCESS, "Oeffnen");
    check(f.setCapFix32(ICAP_XRESOLUTION, 100.0) == TWRC_SUCCESS, "XRES 100");
    check(f.setCapFix32(ICAP_YRESOLUTION, 100.0) == TWRC_SUCCESS, "YRES 100");
    check(f.setCapU16(ICAP_PIXELTYPE, TWPT_GRAY) == TWRC_SUCCESS, "Pixeltyp GRAY");
    check(f.setCapU16(ICAP_XFERMECH, TWSX_NATIVE) == TWRC_SUCCESS, "XFERMECH NATIVE");
    setSmallFrame100dpi(f);
    check(enableWithoutUi(f), "ENABLEDS startet Scan");
    check(f.ds.waitScanIdle(10000), "Scan fertig");

    TW_MEMREF dib = nullptr;
    const TW_UINT16 rc = f.call(DG_IMAGE, DAT_IMAGENATIVEXFER, MSG_GET, &dib);
    check(rc == TWRC_XFERDONE && dib != nullptr, "NATIVE liefert DIB mit XFERDONE");
    if (dib != nullptr) {
        void* p = ::GlobalLock(static_cast<HGLOBAL>(dib));
        check(p != nullptr, "DIB sperrbar");
        if (p != nullptr) {
            const auto* header = static_cast<const BITMAPINFOHEADER*>(p);
            check(header->biWidth == 100 && header->biHeight == 100, "DIB-Masse 100x100");
            check(header->biBitCount == 8, "DIB 8 Bit Grau mit Palette");
        }
        ::GlobalUnlock(static_cast<HGLOBAL>(dib));
        ::GlobalFree(static_cast<HGLOBAL>(dib));
    }
    TW_PENDINGXFERS end{};
    check(f.call(DG_CONTROL, DAT_PENDINGXFERS, MSG_ENDXFER, &end) == TWRC_SUCCESS, "ENDXFER");
    check(disableDs(f), "DISABLEDS");
    check(f.closeDs() == TWRC_SUCCESS, "CLOSEDS");
}

void testFileTransfer() {
    std::cout << "[Transfer FILE] simulierter Scan als BMP-Datei\n";
    Fixture f;
    f.ds.setBackendForTest(createSimulatedTwainBackend());
    check(f.openDs() == TWRC_SUCCESS, "Oeffnen");
    check(f.setCapFix32(ICAP_XRESOLUTION, 100.0) == TWRC_SUCCESS, "XRES 100");
    check(f.setCapFix32(ICAP_YRESOLUTION, 100.0) == TWRC_SUCCESS, "YRES 100");
    check(f.setCapU16(ICAP_XFERMECH, TWSX_FILE) == TWRC_SUCCESS, "XFERMECH FILE");

    const std::filesystem::path bmpPath =
        std::filesystem::temp_directory_path() / "snapscan-twain-test.bmp";
    std::error_code ec;
    std::filesystem::remove(bmpPath, ec);

    TW_SETUPFILEXFER setup{};
    std::strncpy(setup.FileName, bmpPath.string().c_str(), sizeof(setup.FileName) - 1);
    setup.Format = TWFF_BMP;
    check(f.call(DG_CONTROL, DAT_SETUPFILEXFER, MSG_SET, &setup) == TWRC_SUCCESS,
          "SETUPFILEXFER BMP gesetzt");

    setSmallFrame100dpi(f);
    check(enableWithoutUi(f), "ENABLEDS startet Scan");
    check(f.ds.waitScanIdle(10000), "Scan fertig");
    check(f.call(DG_IMAGE, DAT_IMAGEFILEXFER, MSG_GET, nullptr) == TWRC_XFERDONE,
          "FILE-Transfer XFERDONE");
    check(std::filesystem::exists(bmpPath) && std::filesystem::file_size(bmpPath) > 54,
          "BMP-Datei wurde geschrieben");

    TW_PENDINGXFERS end{};
    f.call(DG_CONTROL, DAT_PENDINGXFERS, MSG_ENDXFER, &end);
    check(disableDs(f), "DISABLEDS");
    check(f.closeDs() == TWRC_SUCCESS, "CLOSEDS");
    std::filesystem::remove(bmpPath, ec);
}

void testPreviewAndCancel() {
    std::cout << "[Vorschau/Abbruch] Vorschau ist kein Endscan; Cancel ehrlich\n";
    Fixture f;
    auto simulated = std::make_unique<SimulatedTwainBackend>();
    SimulatedTwainBackend* simPtr = simulated.get();
    f.ds.setBackendForTest(std::move(simulated));
    check(f.openDs() == TWRC_SUCCESS, "Oeffnen");

    ImageBuffer preview;
    std::string error;
    check(f.ds.runPreview(preview, error), "Vorschau (100 dpi Grau) laeuft");
    check(preview.width > 0 && preview.channels == 1 && preview.bitDepth == 8, "Vorschau-Geometrie");
    check(!f.ds.hasImage(), "Vorschau wird nicht als Endbild gefuehrt");

    // Abbrechbarer Scan: kleine Flaeche, aber Zeilenverzoegerung.
    simPtr->setDelayPerRow(std::chrono::milliseconds(20));
    check(f.setCapFix32(ICAP_XRESOLUTION, 100.0) == TWRC_SUCCESS, "XRES 100");
    check(f.setCapFix32(ICAP_YRESOLUTION, 100.0) == TWRC_SUCCESS, "YRES 100");
    setSmallFrame100dpi(f);
    check(enableWithoutUi(f), "Scan startet");
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    f.ds.cancelScan();
    check(f.ds.waitScanIdle(10000), "Abbruch beendet Scan-Thread");
    check(!f.ds.hasImage(), "Nach Abbruch kein Bild (nie als Erfolg gemeldet)");

    TW_PENDINGXFERS pending{};
    check(f.call(DG_CONTROL, DAT_PENDINGXFERS, MSG_GET, &pending) == TWRC_SUCCESS && pending.Count == 0,
          "PENDINGXFERS nach Abbruch = 0");

    check(disableDs(f), "DISABLEDS nach Abbruch");
    check(f.closeDs() == TWRC_SUCCESS, "CLOSEDS nach Abbruch");
}

void testUiCollectPath() {
    std::cout << "[UI-Pfad] Async-Ergebnis ohne DS-Entry einsammeln\n";
    Fixture f;
    f.ds.setBackendForTest(createSimulatedTwainBackend());
    check(f.openDs() == TWRC_SUCCESS, "Oeffnen");
    check(f.setCapFix32(ICAP_XRESOLUTION, 100.0) == TWRC_SUCCESS, "XRES 100");
    check(f.setCapFix32(ICAP_YRESOLUTION, 100.0) == TWRC_SUCCESS, "YRES 100");
    setSmallFrame100dpi(f);
    check(enableWithoutUi(f), "Scan startet (ENABLEDS ohne UI)");
    check(f.ds.waitScanIdle(10000), "Scan wird fertig");
    // Oberflaeche pollt per Timer ohne DS-Entry (ENABLEDS ist modal
    // blockiert): Ergebnis muss hier gesammelt werden, sonst meldet
    // die UI einen Erfolg als "fehlgeschlagen (TWCC=0)" (Live-Befund
    // 2026-12-14 am simulierten UI-Scan).
    check(!f.ds.hasImage(), "Vor Sammeln kein Bild gemeldet");
    f.ds.collectFinishedScanIfDone();
    check(f.ds.hasImage(), "Nach Sammeln Bild vorhanden (UI-Pfad)");
    check(f.ds.lastConditionCode() == TWCC_SUCCESS, "ConditionCode nach Sammeln = Erfolg");
    check(disableDs(f), "DISABLEDS danach");
    check(f.closeDs() == TWRC_SUCCESS, "CLOSEDS");
}

void testStatusUtf8() {
    std::cout << "[Status] DAT_STATUSUTF8 liefert Text-Handle\n";
    Fixture f;
    f.ds.setBackendForTest(createSimulatedTwainBackend());
    TW_STATUSUTF8 status{};
    check(f.call(DG_CONTROL, DAT_STATUSUTF8, MSG_GET, &status) == TWRC_SUCCESS, "STATUSUTF8");
    check(status.UTF8string != nullptr && status.Size > 0, "UTF8-Text vorhanden");
    if (status.UTF8string != nullptr) {
        ::GlobalFree(static_cast<HGLOBAL>(status.UTF8string));
    }
}

void testSimulatedFilmBackend() {
    std::cout << "[Simuliertes Backend Film] Etappe 8c: Inversion echt angewendet\n";
    auto backend = createSimulatedTwainBackend();
    std::atomic<bool> cancel{false};
    std::vector<std::uint8_t> firstLine;
    ScanCallbacks collect;
    collect.onImageLine = [&](std::span<const std::uint8_t> line, std::uint64_t lineNo,
                              std::uint32_t) {
        if (lineNo == 0) firstLine.assign(line.begin(), line.end());
    };
    ScanParameters film;
    film.horizontalDpi = 300;
    film.verticalDpi = 300;
    film.mode = ScanMode::Colour;
    film.bitDepth = 8;
    film.widthMm = 25.4;
    film.heightMm = 25.4;
    film.source = ScanSource::Transparency;
    film.filmType = FilmType::ColourNegative;
    const BackendOutcome outcome = backend->scan(film, collect, &cancel);
    check(outcome.ok && outcome.simulated, "Simulierter Farbnegativ-Scan erfolgreich");
    check(firstLine.size() >= 3 && firstLine[0] < 32 && firstLine[1] < 32 && firstLine[2] < 32,
          "Negativ-Maske am Rahmen wird simuliert invertiert (fast schwarz)");
    check(outcome.message.find("Filmverarbeitung simuliert") != std::string::npos,
          "Simulierte Filmverarbeitung wird in der Meldung ausgewiesen");
}

} // namespace

int main() {
    std::cout << "SnapScan TWAIN-Tests (simuliertes Backend, keine Hardware)\n";
    testTranslation();
    testIdentityAndState();
    testCapabilities();
    testMemoryTransfer();
    testNativeTransfer();
    testFileTransfer();
    testPreviewAndCancel();
    testUiCollectPath();
    testStatusUtf8();
    testSimulatedFilmBackend();
    std::cout << "\n" << g_checks << " Pruefungen, " << g_failures << " Fehler\n";
    return g_failures == 0 ? 0 : 1;
}
