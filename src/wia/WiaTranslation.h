#pragma once

// Reine Uebersetzung zwischen WIA-Einstellungen (Etappe 5) und den
// zentralen ScanParameters der Etappe-4-Engine. Diese Schicht kennt
// keine COM-/WIA-Dienst-APIs und ist damit ohne Hardware und ohne
// installierten Treiber vollstaendig testbar (snapscan-wia-tests).
// Der Minidriver (WiaMiniDrv.cpp) liest die WIA-Properties in diese
// Struktur, uebersetzt sie hier und bildet Fehler ueber
// mapScanError()/mapTransportStatus() auf WIA-Fehlerarten ab.

#include "snapscan/firmware.h"
#include "snapscan/scan.h"
#include "snapscan/transport.h"

#include <cstdint>
#include <string>
#include <vector>

namespace snapscan::wia {

// Optische Aufloesung des 2480: 2400 dpi Hauptscan (Sensor-X,
// INQUIRY). Seit Etappe 6 ist 2400 dpi mit Deinterlacer auch als
// waehlbare Scanaufloesung implementiert und hardware-getestet
// (kleine Flaeche); WIA_IPS_OPTICAL_XRES/YRES melden denselben Wert.
inline constexpr std::uint32_t kOpticalResolutionDpi = 2400;

// Maximal nutzbare Glasflaeche (Engine-Validierung, ScannerCapabilities).
inline constexpr double kMaxScanWidthMm = 216.0;
inline constexpr double kMaxScanHeightMm = 297.0;

// Etappe 8c: nutzbare Flaeche der Transparency-Einheit (TPU) des
// 2480 nach der zentralen Capability-Tabelle (SANE x/y_range_tpo_2480,
// docs/transparency_unit.md): 55 x 125 mm. Der 2580-Bereich (55x80)
// gilt nur, wenn das Epson-HCFG-Byte 138 Bit 0x20 gesetzt ist; die
// WIA-Schicht kennt kein HCFG und bewirbt daher ehrlich den
// 2480-Bereich, die Engine prueft die echte Flaeche beim Scan nach
// (validateScanParameters gegen die Quell-Capability; bei einem
// 2580-Geraet mit TPU wuerde ein >80 mm hoher Scan dort abgelehnt).
inline constexpr double kMaxTransparencyWidthMm = 55.0;
inline constexpr double kMaxTransparencyHeightMm = 125.0;

// WIA_IPS_FILM_SCAN_MODE-Werte (WiaDef.h/Windows SDK, offiziell):
// WIA_FILM_COLOR_SLIDE/WIA_FILM_COLOR_NEGATIVE/WIA_FILM_BW_NEGATIVE.
inline constexpr std::int32_t kFilmColorSlide = 0;
inline constexpr std::int32_t kFilmColorNegative = 1;
inline constexpr std::int32_t kFilmBwNegative = 2;

// FilmScanMode (WIA) -> Engine-Filmtyp. Der Farbnegativ-Modus
// verlangt den Farb-Intent (Engine-Regel); unbekannte Modi -> false.
[[nodiscard]] bool filmTypeForMode(std::int32_t filmScanMode, bool colourIntent,
                                   FilmType& type);
// Engine-Filmtyp -> FilmScanMode (Projektion fuer die Anzeige).
[[nodiscard]] std::int32_t filmModeForType(FilmType type);

// Helligkeit/Kontrast werden 1:1 auf die Engine-Grenzen abgebildet
// (wirken ueber die Gamma-Tabellen, siehe ScanParameters). Es wird
// nichts beworben, was die Engine nicht ausfuehrt.
inline constexpr std::int32_t kMinBrightness = -400;
inline constexpr std::int32_t kMaxBrightness = 400;
inline constexpr std::int32_t kMinContrast = -100;
inline constexpr std::int32_t kMaxContrast = 400;

// WIA_IPS_CUR_INTENT-Werte (WiaDef.h), hier dupliziert, damit die
// reine Schicht ohne WIA-Header testbar bleibt.
inline constexpr std::int32_t kIntentColour = 0x00000001;
inline constexpr std::int32_t kIntentGreyscale = 0x00000002;
inline constexpr std::int32_t kIntentText = 0x00000004;

// Einheitliche Intent-Auswertung (Uebersetzung + Minidriver):
// Kein Bildtyp-Bit gesetzt (WIA_INTENT_NONE, ggf. nur Groessen-/
// Qualitaets-Bits) zaehlt als Farb-Default. Live-Befund 2026-12-13
// (Test D): Windows Faxen und Scannen schreibt CUR_INTENT=0 in einem
// eigenen Batch zur Papierquellen-Initialisierung; eine Ablehnung
// liess die App dort ohne Scan abbrechen. Text zaehlt als Graustufen
// (s. Definition in WiaTranslation.cpp).
[[nodiscard]] bool intentIsColour(std::int32_t intent);
[[nodiscard]] bool intentIsGreyscale(std::int32_t intent);

// Waehbare Aufloesungen = engineResolutions() der zentralen
// Capability-Tabelle (Etappe 6, inkl. 2400 dpi; ohne 800/1600/4800).
[[nodiscard]] const std::vector<std::uint32_t>& supportedResolutionsDpi();
[[nodiscard]] bool isSupportedResolution(std::int32_t dpi);

// WIA-Laengeneinheit: 1/1000 Zoll. Umrechnung exakt ueber 25.4 mm/Zoll.
[[nodiscard]] std::int64_t mmTo1000thInch(double mm);       // gerundet
[[nodiscard]] std::int64_t maxExtent1000thInch(double maxMm); // abgerundet (nie ueber Maximum)

// Kleine physische Toleranz (0.002 Zoll = 2 Einheiten zu 1/1000 Zoll),
// damit Rundungen an der Maximalflaeche (216/297 mm) nicht faelschlich
// ablehnen; die Engine prueft in mm mit eigener Grenze nach.
// Beworbene Maxima bleiben abgerundet; nur Validierungsgrenzen
// (drvValidateItemProperties, translateSettings) nutzen die Toleranz.
inline constexpr std::int64_t kExtentTolerance1000th = 2;
[[nodiscard]] double inch1000thToMm(std::int64_t value);

// WIA-Einheiten (Microsoft-Doku "Scanner WIA Item Property Constants"):
// WIA_IPS_XPOS/YPOS/XEXTENT/YEXTENT sind Pixel bei der jeweils
// aktuellen Aufloesung, waehrend WIA_IPS_MAX_*_SIZE und
// WIA_IPS_PAGE_WIDTH/HEIGHT physische Masse in 1/1000 Zoll sind.
// Live-Befund 2026-12-13 (Test D): Paint schreibt korrekte Pixelmasse
// (2550x3507 @300 dpi, 425x584 @50 dpi); eine Deutung als 1/1000 Zoll
// lieferte nur Ausschnitte (764x1052 bzw. 24x29 px).
[[nodiscard]] std::int64_t maxExtentPixels(double maxMm, std::int32_t dpi); // abgerundet
[[nodiscard]] double pixelsToMm(std::int64_t pixels, std::int32_t dpi);

// Erwartete Pixelzahl fuer eine physische Erstreckung in 1/1000 Zoll
// bei gegebener Aufloesung: Pixel = Zoll * dpi, gerundet.
[[nodiscard]] std::int64_t expectedPixels(std::int64_t extent1000thInch, std::int32_t dpi);

// Alle einstellbaren WIA-Werte eines Scan-Items (Flatbed oder Film,
// Etappe 8c) in einer Struktur.
struct WiaScanSettings {
    std::int32_t xRes = 300;
    std::int32_t yRes = 300;
    std::int32_t xPos = 0;      // Pixel ab linker Kante (@xRes)
    std::int32_t yPos = 0;      // Pixel ab oberer Kante (@yRes)
    std::int32_t xExtent = 0;   // Pixel (@xRes; 0 = noch nicht gesetzt)
    std::int32_t yExtent = 0;   // Pixel (@yRes; 0 = noch nicht gesetzt)
    std::int32_t curIntent = kIntentColour;
    std::int32_t preview = 0;   // 0 = WIA_FINAL_SCAN, 1 = WIA_PREVIEW_SCAN
    std::int32_t brightness = 0;
    std::int32_t contrast = 0;
    std::int32_t depth = 24;    // WIA_IPA_DEPTH: Bits je Pixel (24 Farbe / 8 Grau)
    // Etappe 8c: true am Film-Item (WIA_CATEGORY_FILM) -> Quelle
    // Transparency mit 55x125 mm; false am Flatbed-Item (216x297 mm).
    bool transparency = false;
    // WIA_IPS_FILM_SCAN_MODE (nur am Film-Item definiert; Default:
    // Slide). Am Flatbed-Item wird ein Nicht-Slide-Wert ehrlich
    // abgelehnt statt still ignoriert (translateSettings).
    std::int32_t filmScanMode = kFilmColorSlide;
};

struct TranslationResult {
    bool ok = false;
    ScanParameters parameters;
    std::string error; // deutsch, fuer Log/Dia­gnose; leer bei ok()
};

// Vollstaendige Validierung + Uebertragung in ScanParameters.
// Lehnt ab (mit Meldung): unbekannte dpi (nicht in der 2480-Liste), xRes != yRes,
// Text-/Masken-Intent, Tiefe unpassend zum Intent, Flaeche ausserhalb
// 216x297 mm, Helligkeit/Kontrast ausserhalb der Engine-Grenzen.
[[nodiscard]] TranslationResult translateSettings(const WiaScanSettings& settings);

// Abgeleitete, nur lesbare Bildmasse aus den Einstellungen (fuer
// WIA_IPA_PIXELS_PER_LINE, WIA_IPA_NUMBER_OF_LINES,
// WIA_IPA_BYTES_PER_LINE, WIA_IPA_ITEM_SIZE). Bytes je Zeile ist die
// BMP-Zeilenlaenge inkl. Auffuellung auf 4 Byte (24-Bit-BMP).
struct DerivedDimensions {
    std::int64_t pixelsPerLine = 0;
    std::int64_t numberOfLines = 0;
    std::int64_t channelsPerPixel = 0;
    std::int64_t bytesPerLine = 0; // BMP-Zeile inkl. Padding auf 4 Byte
    std::int64_t itemSize = 0;     // BMP-Gesamtgroesse inkl. 54-Byte-Kopf
};

[[nodiscard]] DerivedDimensions deriveDimensions(const WiaScanSettings& settings);

// Fehlerarten der WIA-Schicht; der Minidriver bildet sie auf die
// WIA_ERROR_*-HRESULTs aus WiaDef.h ab (keine erfundenen Codes).
enum class WiaErrorKind {
    None,
    InvalidSettings,     // WIA_ERROR_INVALID_COMMAND / E_INVALIDARG
    UnsupportedFormat,   // angefordertes Format wird nicht geliefert
    Busy,                // WIA_ERROR_BUSY
    DeviceLocked,        // WIA_ERROR_DEVICE_LOCKED
    Offline,             // WIA_ERROR_OFFLINE (Geraet nicht gefunden/abwesend)
    Communication,       // WIA_ERROR_DEVICE_COMMUNICATION
    FirmwareMissing,     // Firmware nicht gefunden/nicht ladbar
    Cancelled,           // Benutzerabbruch (WIA_ERROR_USER_INTERVENTION)
    General,             // WIA_ERROR_GENERAL_ERROR
    Exception            // WIA_ERROR_EXCEPTION_IN_DRIVER
};

[[nodiscard]] std::string wiaErrorKindName(WiaErrorKind kind);
[[nodiscard]] WiaErrorKind mapScanError(ScanErrorCode code);
[[nodiscard]] WiaErrorKind mapTransportStatus(TransportStatus status);
[[nodiscard]] WiaErrorKind mapFirmwareStatus(FirmwareStatus status);

} // namespace snapscan::wia
