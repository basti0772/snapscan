#pragma once

// Reine Uebersetzung zwischen TWAIN-Einstellungen und den zentralen
// Scan-Parametern der Engine (Etappe 7). Keine Geraetezugriffe, keine
// DSM-Abhaengigkeit: vollstaendig unit-testbar. Alle angebotenen
// Werte stammen aus der zentralen Capability-Tabelle
// (capabilities.h) - dieselbe Quelle wie Engine und WIA.

#include "snapscan/scan.h"

#include <windows.h> // muss vor twain.h kommen (FAR-Makro aus windef.h)
#include "twain.h"

#include <cstdint>
#include <string>
#include <vector>

namespace snapscan::twain {

// TWAIN-seitige Scan-Einstellungen (ein Satz pro Datenquelle).
struct TwainSettings {
    std::uint32_t xDpi = 300;
    std::uint32_t yDpi = 300;
    TW_UINT16 units = TWUN_INCHES;
    TW_UINT16 pixelType = TWPT_RGB;   // TWPT_RGB/GRAY/BW
    TW_UINT16 bitDepth = 8;           // Bit je Kanal (BW: 1)
    TW_UINT16 bitOrder = TWBO_MSBFIRST;
    TW_UINT16 pixelFlavor = TWPF_CHOCOLATE;
    TW_UINT16 planarChunky = TWPC_CHUNKY;
    TW_INT16 xferCount = 1;
    double brightness = 0.0;          // Prozent, Engine-Bereich -400..400
    double contrast = 0.0;            // Prozent, Engine-Bereich -100..400
    double gamma = 1.8;               // 0..4 (Engine verlangt > 0)
    double threshold = 50.0;          // Prozent, nur Lineart wirksam
    TW_UINT16 xferMech = TWSX_MEMORY; // NATIVE/MEMORY/FILE (BMP)
    TW_UINT16 compression = TWCP_NONE;
    TW_UINT16 imageFileFormat = TWFF_BMP;
    // Etappe 8c: Scanquelle und Filmtyp (TWAIN 2.4 ICAP_LIGHTPATH /
    // ICAP_FILMTYPE, Konstanten aus third_party/twain/twain.h).
    // lightPath REFLECTIVE = Flatbed, TRANSMISSIVE = Transparency
    // (TPU). filmType bleibt der feinere Engine-Typ (Etappe 8b);
    // die TWAIN-Capability kennt nur Positive/Negative und wird
    // daraus projiziert (siehe twainFilmTypeValue).
    TW_UINT16 lightPath = TWLP_REFLECTIVE;
    FilmType filmType = FilmType::PositiveFilm;
    // Scanrahmen physisch in mm (auflösungs-/einheitenunabhaengig
    // gespeichert; Aenderung der Aufloesung behaelt den Bereich).
    double frameLeftMm = 0.0;
    double frameTopMm = 0.0;
    double frameWidthMm = 216.0;
    double frameHeightMm = 297.0;
};

// Parameterbereiche aus der Capability-Tabelle (Engine).
inline constexpr double kBrightnessMin = -400.0;
inline constexpr double kBrightnessMax = 400.0;
inline constexpr double kContrastMin = -100.0;
inline constexpr double kContrastMax = 400.0;
inline constexpr double kGammaMax = 4.0;
inline constexpr double kThresholdMax = 100.0;
inline constexpr double kMaxWidthMm = 216.0;
inline constexpr double kMaxHeightMm = 297.0;
// Native DIBs sind in 32-Bit-Anwendungen durch zusammenhaengende
// HGLOBAL-Speicher begrenzt; oberhalb dieser Grenze nur MEMORY/FILE.
inline constexpr std::uint64_t kNativeMaxBytes = 256ULL * 1024ULL * 1024ULL;

[[nodiscard]] TwainSettings defaultTwainSettings();
[[nodiscard]] bool isSupportedResolution(std::uint32_t dpi);
[[nodiscard]] std::vector<std::uint32_t> supportedResolutions();
[[nodiscard]] std::vector<TW_UINT16> supportedBitDepths(TW_UINT16 pixelType, TW_UINT16 xferMech);
[[nodiscard]] bool pixelTypeToMode(TW_UINT16 pixelType, ScanMode& mode);

// Etappe 8c: Quelle/Filmtyp <-> TWAIN-Caps (offizielle TWAIN-2.4-
// Konstanten TWLP_*/TWFM_* aus third_party/twain/twain.h).
// ICAP_FILMTYPE kennt nur Positive/Negative; die Unterscheidung
// Farb- vs. S/W-Negativ erfolgt beim SET aus dem dann aktuellen
// Pixeltyp (RGB -> ColourNegative, sonst BWNegative). Der interne
// FilmType bleibt davon unberuehrt erhalten (UI-Auswahl), die Cap
// ist eine verlustbehaftete Projektion (beide Negativtypen -> NEGATIVE).
[[nodiscard]] TW_UINT16 twainFilmTypeValue(FilmType type);
[[nodiscard]] bool filmTypeFromTwainValue(TW_UINT16 value, TW_UINT16 pixelType,
                                          FilmType& type);
// Maximale Scanflaeche je Lichtpfad aus der zentralen Capability-
// Tabelle (Flatbed 216x297 mm, Transparency 55x125 mm beim 2480).
[[nodiscard]] bool sourceMaxAreaMm(TW_UINT16 lightPath, double& widthMm, double& heightMm);

// Baut ScanParameters; false + Meldung bei ungueltiger Kombination
// (inkl. Engine-Validierung gegen die Capability-Tabelle).
[[nodiscard]] bool buildScanParameters(const TwainSettings& settings, ScanParameters& out,
                                       std::string& error);

// FIX32 <-> double (TWAIN-Festkomma: Whole/Frac, 65536 je Einheit).
[[nodiscard]] TW_FIX32 makeFix32(double value);
[[nodiscard]] double fix32ToDouble(const TW_FIX32& value);

// Einheiten: gibt mm je Einheit zurueck (Pixels: dpi-abhaengig, daher
// eigener Parameter). Unbekannte Einheit -> 25.4 (Zoll, Default).
[[nodiscard]] double mmPerUnit(TW_UINT16 units, std::uint32_t dpi);
[[nodiscard]] double mmToUnitValue(double mm, TW_UINT16 units, std::uint32_t dpi);
[[nodiscard]] double unitValueToMm(double value, TW_UINT16 units, std::uint32_t dpi);

// Zeilenbytes eines interleaved Bildes (Engine-Format, oben->unten).
[[nodiscard]] std::uint64_t twainRowBytes(std::uint32_t width, std::uint32_t channels,
                                          std::uint32_t bitDepthPerChannel);

} // namespace snapscan::twain
