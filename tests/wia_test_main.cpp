// Automatisierte Tests der reinen WIA-Uebersetzungsschicht sowie des
// simulierten Backends (Etappe 5). Keine Hardware, kein installierter
// Treiber, kein WIA-Dienst noetig. Die Simulation ist strikt vom
// echten Backend getrennt und wird nur explizit erzeugt.

#include "../src/wia/BmpTransfer.h"
#include "../src/wia/WiaBackend.h"
#include "../src/wia/WiaServiceLog.h"
#include "../src/wia/WiaTranslation.h"

#include "snapscan/firmware.h"
#include "snapscan/image.h"
#include "snapscan/scan.h"
#include "snapscan/transport.h"

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace snapscan;
using namespace snapscan::wia;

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

WiaScanSettings validColourSettings() {
    WiaScanSettings s;
    s.xRes = 300;
    s.yRes = 300;
    s.xPos = 0;
    s.yPos = 0;
    // XEXTENT/YEXTENT sind Pixel @300 dpi: 216 mm -> 2550, 297 mm -> 3507.
    s.xExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanWidthMm, 300));
    s.yExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanHeightMm, 300));
    s.curIntent = kIntentColour;
    s.depth = 24;
    return s;
}

std::uint16_t le16(const std::vector<std::uint8_t>& data, std::size_t offset) {
    return static_cast<std::uint16_t>(data[offset] |
                                      (static_cast<std::uint16_t>(data[offset + 1]) << 8));
}
std::uint32_t le32(const std::vector<std::uint8_t>& data, std::size_t offset) {
    return static_cast<std::uint32_t>(data[offset]) |
           (static_cast<std::uint32_t>(data[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(data[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(data[offset + 3]) << 24);
}

void testTranslationValid() {
    std::cout << "[Translation] gueltige Einstellungen\n";
    const TranslationResult colour = translateSettings(validColourSettings());
    check(colour.ok, "Farbe 300 dpi Vollflache ist gueltig");
    check(colour.parameters.horizontalDpi == 300 && colour.parameters.verticalDpi == 300,
          "Aufloesung wird uebernommen");
    check(colour.parameters.mode == ScanMode::Colour && colour.parameters.bitDepth == 8,
          "Farbmodus mit 8 Bit je Kanal");
    check(colour.parameters.widthMm <= kMaxScanWidthMm + 0.001 &&
              colour.parameters.heightMm <= kMaxScanHeightMm + 0.001,
          "Flaeche liegt innerhalb der Glasflaeche");

    // Pixel-Rundung an der Maximalflaeche (Live-Befund 2026-12-13):
    // Ein Client darf 2551x3508 px @300 dpi liefern (je 1 px ueber dem
    // abgerundeten Maximum). Innerhalb der Toleranz wird auf das
    // Maximum geklemmt statt abgelehnt (Engine-Grenze in mm strikt).
    {
        WiaScanSettings rounded = validColourSettings();
        rounded.xExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanWidthMm, 300)) + 1;
        rounded.yExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanHeightMm, 300)) + 1;
        const TranslationResult r = translateSettings(rounded);
        check(r.ok, "Gerundete Maximalflaeche (2551x3508 px) wird akzeptiert");
        check(r.parameters.widthMm <= kMaxScanWidthMm + 1e-9 &&
                  r.parameters.heightMm <= kMaxScanHeightMm + 1e-9,
              "Gerundete Maximalflaeche wird auf 216x297 mm geklemmt");
    }

    WiaScanSettings grey = validColourSettings();
    grey.curIntent = kIntentGreyscale;
    grey.depth = 8;
    grey.brightness = -100;
    grey.contrast = 150;
    const TranslationResult greyResult = translateSettings(grey);
    check(greyResult.ok, "Grau 8 Bit mit Helligkeit/Kontrast ist gueltig");
    check(greyResult.parameters.mode == ScanMode::Greyscale &&
              greyResult.parameters.brightness == -100 && greyResult.parameters.contrast == 150,
          "Grau/Helligkeit/Kontrast werden 1:1 uebernommen");

    WiaScanSettings oneInch = validColourSettings();
    oneInch.xExtent = 300; // 1 Zoll @300 dpi
    oneInch.yExtent = 300;
    const TranslationResult inch = translateSettings(oneInch);
    check(inch.ok && inch.parameters.widthMm > 25.3 && inch.parameters.widthMm < 25.5,
          "300 px @300 dpi entsprechen 25.4 mm");
}

void testTranslationInvalid() {
    std::cout << "[Translation] ungueltige Einstellungen werden abgelehnt\n";
    {
        // Etappe 6: 2400 dpi ist waehlbar (Deinterlacer + Hardwaretest);
        // 800 dpi bleibt nicht gelistet und wird abgelehnt.
        WiaScanSettings s = validColourSettings();
        s.xRes = 2400; s.yRes = 2400;
        s.xExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanWidthMm, 2400));
        s.yExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanHeightMm, 2400));
        const TranslationResult r2400 = translateSettings(s);
        check(r2400.ok && r2400.parameters.horizontalDpi == 2400,
              "2400 dpi wird als Scanaufloesung akzeptiert (Etappe 6)");
        WiaScanSettings s800 = validColourSettings();
        s800.xRes = 800; s800.yRes = 800;
        check(!translateSettings(s800).ok, "800 dpi (nicht 2480-gelistet) wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.xRes = 123; s.yRes = 123;
        check(!translateSettings(s).ok, "Unbekannte Aufloesung wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.xRes = 300; s.yRes = 150;
        check(!translateSettings(s).ok, "xRes != yRes wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.curIntent = kIntentGreyscale; s.depth = 24;
        check(!translateSettings(s).ok, "Grau-Intent mit 24 Bit wird abgelehnt");
    }
    {
        // Text-Intent wird als Graustufen (8 Bit) geliefert (Live-Befund
        // 2026-12-13, Test D: Windows-Apps sonst nicht nutzbar); mit
        // falscher Tiefe bleibt er abgelehnt.
        WiaScanSettings s = validColourSettings();
        s.curIntent = kIntentText; s.depth = 24;
        check(!translateSettings(s).ok, "Text-Intent mit 24 Bit wird abgelehnt");
        s.depth = 8;
        const TranslationResult textResult = translateSettings(s);
        check(textResult.ok, "Text-Intent mit 8 Bit wird als Graustufen akzeptiert");
        check(textResult.parameters.mode == ScanMode::Greyscale,
              "Text-Intent wird als Graustufen-Modus uebersetzt");
    }
    {
        // Intent NONE (0 = kein Bildtyp-Bit) zaehlt als Farb-Default
        // (Live-Befund 2026-12-13, Test D: Faxen und Scannen schreibt
        // CUR_INTENT=0 zur Papierquellen-Initialisierung); die Tiefe
        // muss trotzdem zum Farb-Default passen (24 Bit).
        WiaScanSettings s = validColourSettings();
        s.curIntent = 0; s.depth = 24;
        const TranslationResult noneResult = translateSettings(s);
        check(noneResult.ok, "Intent NONE mit 24 Bit wird als Farbe akzeptiert");
        check(noneResult.parameters.mode == ScanMode::Colour,
              "Intent NONE wird als Farbmodus uebersetzt");
        s.depth = 8;
        check(!translateSettings(s).ok, "Intent NONE mit 8 Bit wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.xExtent = 0;
        check(!translateSettings(s).ok, "Extent 0 wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.xExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanWidthMm, 300)) + 100;
        check(!translateSettings(s).ok, "Extent ausserhalb der Glasflaeche wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.xPos = -1;
        check(!translateSettings(s).ok, "Negative Position wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.brightness = 401;
        check(!translateSettings(s).ok, "Helligkeit ausserhalb -400..400 wird abgelehnt");
    }
    {
        WiaScanSettings s = validColourSettings();
        s.contrast = -101;
        check(!translateSettings(s).ok, "Kontrast ausserhalb -100..400 wird abgelehnt");
    }
}

WiaScanSettings validFilmSettings() {
    WiaScanSettings s = validColourSettings();
    s.transparency = true;
    s.xExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxTransparencyWidthMm, 300));
    s.yExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxTransparencyHeightMm, 300));
    return s;
}

void testTranslationFilm() {
    std::cout << "[Translation Film] Etappe 8c: Transparency-Quelle + FilmScanMode\n";
    {
        const TranslationResult slide = translateSettings(validFilmSettings());
        check(slide.ok, "Film-Item Slide (Farbe, 55x125 mm) ist gueltig");
        check(slide.parameters.source == ScanSource::Transparency &&
                  slide.parameters.filmType == FilmType::PositiveFilm,
              "Slide -> Transparency + PositiveFilm");
        check(slide.parameters.widthMm <= kMaxTransparencyWidthMm + 0.001 &&
                  slide.parameters.heightMm <= kMaxTransparencyHeightMm + 0.001,
              "Filmflaeche liegt innerhalb 55x125 mm");
    }
    {
        WiaScanSettings s = validFilmSettings();
        s.filmScanMode = kFilmColorNegative;
        const TranslationResult r = translateSettings(s);
        check(r.ok && r.parameters.filmType == FilmType::ColourNegative &&
                  r.parameters.filmProcessing,
              "Farbnegativ + Farb-Intent -> ColourNegative mit Verarbeitung");
    }
    {
        WiaScanSettings s = validFilmSettings();
        s.curIntent = kIntentGreyscale;
        s.depth = 8;
        s.filmScanMode = kFilmColorNegative;
        check(!translateSettings(s).ok,
              "Farbnegativ mit Grau-Intent wird abgelehnt (Engine-Regel)");
        s.filmScanMode = kFilmBwNegative;
        const TranslationResult r = translateSettings(s);
        check(r.ok && r.parameters.filmType == FilmType::BWNegative,
              "S/W-Negativ + Grau-Intent -> BWNegative");
    }
    {
        WiaScanSettings s = validFilmSettings();
        s.filmScanMode = 99;
        check(!translateSettings(s).ok, "Unbekannter FilmScanMode wird abgelehnt");
    }
    {
        // Am Flachbett ist FILM_SCAN_MODE nicht definiert: Nicht-Slide
        // wird ehrlich abgelehnt statt still ignoriert.
        WiaScanSettings s = validColourSettings();
        s.filmScanMode = kFilmColorNegative;
        check(!translateSettings(s).ok, "Negativ-Filmtyp am Flachbett wird abgelehnt");
    }
    {
        // Flachbett-Ausdehnung am Film-Item: ausserhalb 55x125 mm.
        WiaScanSettings s = validFilmSettings();
        s.xExtent = static_cast<std::int32_t>(maxExtentPixels(kMaxScanWidthMm, 300));
        check(!translateSettings(s).ok, "Extent ausserhalb der Filmflaeche wird abgelehnt");
    }
    check(filmModeForType(FilmType::ColourNegative) == kFilmColorNegative &&
              filmModeForType(FilmType::BWNegative) == kFilmBwNegative &&
              filmModeForType(FilmType::PositiveFilm) == kFilmColorSlide,
          "Engine-Filmtyp -> FilmScanMode-Projektion");
}

void testDerivedDimensions() {
    std::cout << "[DerivedDimensions] Bildmasse und BMP-Padding\n";
    WiaScanSettings s;
    s.xRes = 300; s.yRes = 300;
    s.xExtent = 300; // Pixel: 1 Zoll @300 dpi
    s.yExtent = 600; // Pixel: 2 Zoll @300 dpi
    s.curIntent = kIntentColour;
    s.depth = 24;
    const DerivedDimensions d = deriveDimensions(s);
    check(d.pixelsPerLine == 300, "XEXTENT 300 px = 300 Pixel/Zeile");
    check(d.numberOfLines == 600, "YEXTENT 600 px = 600 Zeilen");
    check(d.channelsPerPixel == 3, "Farbe: 3 Kanaele/Pixel");
    check(d.bytesPerLine == 900, "300 px * 3 = 900 Byte/Zeile (kein Padding noetig)");
    check(d.itemSize == 54 + 900 * 600, "ItemSize = Kopf + Zeilen*BytesJeZeile");

    s.xRes = 50; s.yRes = 50;
    s.xExtent = 50; // Pixel bei 50 dpi
    const DerivedDimensions padded = deriveDimensions(s);
    check(padded.pixelsPerLine == 50 && padded.bytesPerLine == 152,
          "50 px * 3 = 150 Byte -> auf 152 gepolstert (Vielfaches von 4)");

    s.curIntent = kIntentGreyscale;
    const DerivedDimensions grey = deriveDimensions(s);
    check(grey.channelsPerPixel == 1, "Grau: 1 Kanal/Pixel");
}

void testBmpTransfer() {
    std::cout << "[BmpTransfer] BMP/DIB-Bytes ohne Datei\n";
    ImageBuffer image;
    image.width = 2;
    image.height = 2;
    image.channels = 3;
    image.bitDepth = 8;
    // Zeile oben: (255,0,0) (0,255,0); Zeile unten: (0,0,255) (255,255,255)
    image.pixels = {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255};

    std::vector<std::uint8_t> out;
    std::string error;
    const bool ok = writeImageAsBmp(
        image, 300, 300,
        [&out](std::span<const std::uint8_t> data) {
            out.insert(out.end(), data.begin(), data.end());
            return true;
        },
        error, true);
    check(ok, "BMP (Datei) wird geschrieben");
    check(out.size() == 54 + 8 * 2, "BMP: 54 Kopf + 2 Zeilen a 8 Byte (2 px gepolstert)");
    check(out.size() > 1 && out[0] == 'B' && out[1] == 'M', "BMP-Signatur vorhanden");
    check(le32(out, 18) == 2 && le32(out, 22) == 2, "BMP-Breite/Hoehe im Kopf");
    check(le16(out, 28) == 24, "BMP: 24 Bit je Pixel");
    // Bottom-up: erste Pixelzeile ist die unterste Bildzeile (BGR).
    check(out.size() > 59 && out[54] == 255 && out[55] == 0 && out[56] == 0,
          "Bottom-up: blaue Pixel (B=255) zuerst");
    check(out.size() > 65 && out[62] == 0 && out[63] == 0 && out[64] == 255,
          "Bottom-up: rote Pixel (R=255) in letzter Zeile");

    out.clear();
    const bool dibOk = writeImageAsBmp(
        image, 300, 300,
        [&out](std::span<const std::uint8_t> data) {
            out.insert(out.end(), data.begin(), data.end());
            return true;
        },
        error, false);
    check(dibOk && out.size() == 40 + 16, "DIB (MEMORYBMP) ohne Datei-Kopf: 40 + Pixel");
    check(le32(out, 0) == 40, "DIB beginnt mit 40-Byte-Infoheader (Offset 0)");

    ImageBuffer incomplete = image;
    incomplete.pixels.pop_back();
    out.clear();
    check(!writeImageAsBmp(incomplete, 300, 300,
                           [&out](std::span<const std::uint8_t> data) {
                               out.insert(out.end(), data.begin(), data.end());
                               return true;
                           },
                           error, true),
          "Unvollstaendiges Bild wird abgelehnt statt geschrieben");
}

ScanParameters simParameters(ScanMode mode) {
    ScanParameters p;
    p.horizontalDpi = 300;
    p.verticalDpi = 300;
    p.mode = mode;
    p.widthMm = 25.4;
    p.heightMm = 25.4;
    return p;
}

void testSimulatedBackend() {
    std::cout << "[SimulatedBackend] Erfolg, Abbruch, Wiederholung, Parallelschutz\n";
    SimulatedBackend backend;
    std::string detail;
    check(backend.devicePresent(detail) && backend.simulated(),
          "Simuliertes Backend meldet Anwesenheit ehrlich als Simulation");

    std::uint64_t lines = 0;
    std::uint64_t bytes = 0;
    ScanCallbacks callbacks;
    callbacks.onImageLine = [&](std::span<const std::uint8_t> line, std::uint64_t,
                                std::uint32_t channels) {
        (void)channels;
        ++lines;
        bytes += line.size();
    };
    std::atomic<bool> cancel{false};
    const BackendScanOutcome colour = backend.scan(simParameters(ScanMode::Colour), callbacks, &cancel);
    check(colour.ok && colour.simulated, "Simulierter Farb-Scan erfolgreich");
    check(colour.width == 300 && colour.height == 300, "1x1 Zoll @300 dpi = 300x300 Muster");
    check(lines == 300 && bytes == 300ULL * 300ULL * 3ULL, "Alle Zeilen/Bytezahlen geliefert");

    lines = 0; bytes = 0;
    const BackendScanOutcome grey = backend.scan(simParameters(ScanMode::Greyscale), callbacks, &cancel);
    check(grey.ok && grey.channels == 1 && bytes == 300ULL * 300ULL, "Simulierter Grauscan erfolgreich");

    // Wiederholung auf demselben Backend-Objekt.
    const BackendScanOutcome repeat = backend.scan(simParameters(ScanMode::Colour), callbacks, &cancel);
    check(repeat.ok, "Simulierter Scan ist wiederholbar");

    // Abbruch vor Beginn.
    std::atomic<bool> preCancelled{true};
    const BackendScanOutcome cancelled = backend.scan(simParameters(ScanMode::Colour), callbacks,
                                                      &preCancelled);
    check(!cancelled.ok && cancelled.cancelled &&
              cancelled.errorKind == WiaErrorKind::Cancelled,
          "Vorab gesetztes Cancel-Flag ergibt ehrlichen Abbruch (kein Erfolg)");

    // Ungueltige Parameter: 800 dpi ist fuer den 2480 nicht gelistet.
    ScanParameters bad = simParameters(ScanMode::Colour);
    bad.horizontalDpi = 800;
    bad.verticalDpi = 800;
    const BackendScanOutcome invalid = backend.scan(bad, callbacks, &cancel);
    check(!invalid.ok && invalid.errorKind == WiaErrorKind::InvalidSettings,
          "800 dpi wird vom simulierten Backend abgelehnt");
    // 2400 dpi klein wird simuliert akzeptiert (Etappe 6).
    ScanParameters hi = simParameters(ScanMode::Colour);
    hi.horizontalDpi = 2400;
    hi.verticalDpi = 2400;
    hi.widthMm = 2.54;
    hi.heightMm = 2.54;
    const BackendScanOutcome hiRes = backend.scan(hi, ScanCallbacks{}, &cancel);
    check(hiRes.ok && hiRes.width == 240 && hiRes.height == 240,
          "2400 dpi klein wird simuliert akzeptiert");

    // Etappe 8c: Aktive Filmverarbeitung wird auch simuliert echt
    // angewendet (nie still ignoriert): Rahmenpixel des Musters sind
    // Negativ-Maske (hell); nach der Verarbeitung fast schwarz, im
    // Positiv-Vergleich dagegen rot (255,0,0).
    {
        std::vector<std::uint8_t> firstLine;
        ScanCallbacks collect;
        collect.onImageLine = [&](std::span<const std::uint8_t> line, std::uint64_t lineNo,
                                  std::uint32_t) {
            if (lineNo == 0) firstLine.assign(line.begin(), line.end());
        };
        ScanParameters film = simParameters(ScanMode::Colour);
        film.source = ScanSource::Transparency;
        film.filmType = FilmType::ColourNegative;
        const BackendScanOutcome filmOutcome = backend.scan(film, collect, &cancel);
        check(filmOutcome.ok, "Simulierter Farbnegativ-Scan erfolgreich");
        check(firstLine.size() >= 3 && firstLine[0] < 32 && firstLine[1] < 32 &&
                  firstLine[2] < 32,
              "Negativ-Maske am Rahmen wird simuliert invertiert (fast schwarz)");
        check(filmOutcome.message.find("Filmverarbeitung simuliert") != std::string::npos,
              "Simulierte Filmverarbeitung wird in der Meldung ausgewiesen");

        firstLine.clear();
        const BackendScanOutcome positive =
            backend.scan(simParameters(ScanMode::Colour), collect, &cancel);
        check(positive.ok && firstLine.size() >= 3 && firstLine[0] == 255 &&
                  firstLine[1] == 0 && firstLine[2] == 0,
              "Positiv-Vergleich: roter Rahmen unveraendert");
    }

    // Paralleler Scan aus dem Zeilen-Callback heraus -> Busy.
    BackendScanOutcome inner;
    bool innerRan = false;
    ScanCallbacks reentrant;
    reentrant.onImageLine = [&](std::span<const std::uint8_t>, std::uint64_t firstLine,
                                std::uint32_t) {
        if (firstLine == 0 && !innerRan) {
            innerRan = true;
            inner = backend.scan(simParameters(ScanMode::Colour), ScanCallbacks{}, &cancel);
        }
    };
    const BackendScanOutcome outer = backend.scan(simParameters(ScanMode::Colour), reentrant, &cancel);
    check(outer.ok, "Aeussere(r) Scan laeuft trotz Rekursionsversuch weiter");
    check(innerRan && !inner.ok && inner.errorKind == WiaErrorKind::Busy,
          "Paralleler Scan wird mit Busy abgelehnt");
}

void testBackendSelection() {
    std::cout << "[BackendSelection] Simulation nur explizit\n";
    _putenv_s("SNAPSCAN_WIA_BACKEND", "SIMULATED");
    auto simulated = createBackendFromEnvironment(nullptr);
    check(simulated != nullptr && simulated->simulated(), "SIMULATED waehlt Simulation");
    _putenv_s("SNAPSCAN_WIA_BACKEND", "");
    auto real = createBackendFromEnvironment(nullptr);
    check(real != nullptr && !real->simulated(), "Leere Einstellung waehlt Echt-Backend (kein stiller Fallback)");
    _putenv_s("SNAPSCAN_WIA_BACKEND", "UNGUELTIG");
    auto fallback = createBackendFromEnvironment(nullptr);
    check(fallback != nullptr && !fallback->simulated(), "Unbekannte Einstellung waehlt Echt-Backend");
    _putenv_s("SNAPSCAN_WIA_BACKEND", "");
}

void testErrorMapping() {
    std::cout << "[ErrorMapping] interne Fehler -> WIA-Fehlerarten\n";
    check(mapScanError(ScanErrorCode::Cancelled) == WiaErrorKind::Cancelled, "Scan-Cancel -> Cancelled");
    check(mapScanError(ScanErrorCode::TransportDisconnected) == WiaErrorKind::Offline, "Disconnect -> Offline");
    check(mapScanError(ScanErrorCode::WarmupTimeout) == WiaErrorKind::Busy, "Warmup-Timeout -> Busy");
    check(mapScanError(ScanErrorCode::InvalidParameters) == WiaErrorKind::InvalidSettings, "Falsche Parameter -> InvalidSettings");
    check(mapTransportStatus(TransportStatus::AccessDenied) == WiaErrorKind::DeviceLocked, "AccessDenied -> DeviceLocked");
    check(mapTransportStatus(TransportStatus::NotFound) == WiaErrorKind::Offline, "NotFound -> Offline");
    check(mapTransportStatus(TransportStatus::IoError) == WiaErrorKind::Communication, "IoError -> Communication");
    check(mapFirmwareStatus(FirmwareStatus::FileNotFound) == WiaErrorKind::FirmwareMissing, "Firmware fehlt -> FirmwareMissing");
    check(mapFirmwareStatus(FirmwareStatus::ReferenceMismatch) == WiaErrorKind::FirmwareMissing, "Firmware-Referenzabweichung -> FirmwareMissing");
}

void testServiceLogger() {
    std::cout << "[ServiceLogger] Tagesdatei im Testverzeichnis\n";
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "snapscan-wia-log-test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    {
        WiaServiceLogger logger;
        check(logger.configure(dir), "Logger konfiguriert sich im Testverzeichnis");
        logger.info("Test", "erste Zeile");
        logger.warn("Test", "zweite Zeile");
        check(logger.currentFileSizeBytes() > 0, "Logger schreibt Bytes");
        check(std::filesystem::exists(logger.currentFile()), "Tagesdatei existiert");
    }
    check(std::filesystem::exists(dir), "Logverzeichnis bleibt nach Schliessen bestehen");
    std::filesystem::remove_all(dir, ec);
}

} // namespace

int main() {
    std::cout << "SnapScan WIA-Tests (Etappe 5, keine Hardware)\n";
    testTranslationValid();
    testTranslationInvalid();
    testTranslationFilm();
    testDerivedDimensions();
    testBmpTransfer();
    testSimulatedBackend();
    testBackendSelection();
    testErrorMapping();
    testServiceLogger();
    std::cout << "\n" << (g_checks - g_failures) << "/" << g_checks << " Pruefungen bestanden";
    if (g_failures > 0) std::cout << " (" << g_failures << " FEHLER)";
    std::cout << "\n";
    return g_failures == 0 ? 0 : 1;
}
