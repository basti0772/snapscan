#pragma once

// Zentrale, gerätespezifische Fähigkeitstabelle des Epson Perfection
// 2480 Photo (Etappe 6; Scan-Quellen/Filmtypen Etappe 8a). Diese Tabelle
// ist die einzige Quelle, aus der Engine-Validierung, WIA-Properties
// (Etappe 6c) und TWAIN (Etappe 7/8c) abgeleitet werden. Jede Zeile
// traegt ihren Belegstatus getrennt:
//   - SANE-gelistet (snapscan-Backend, PERFECTION2480-Zweig),
//   - vom Hersteller dokumentiert (Epson-Referenzhandbuch),
//   - von dieser Engine implementiert,
//   - an der Hardware bereits getestet.
// Nichts wird aus der Marketing-Angabe "2400 x 4800 dpi" abgeleitet:
// Das Mapping ist 2400 dpi Hauptscan (Sensor-X, INQUIRY) bei 4800 dpi
// Subscan nur mit Micro-Step (Epson-Spezifikation); als gleicher
// X/Y-Wert ist 4800 im SnapScan-Protokoll nicht belegt und wird
// deshalb nicht angeboten (siehe docs/resolutions.md).

#include "snapscan/scan.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace snapscan {

enum class ResolutionKind {
    NotListedFor2480, // untersucht, aber nicht in der 2480-SANE-Liste
    SaneStep,         // in resolutions_2400 (snapscan-options.c) gelistet
};

struct ResolutionCapability {
    std::uint32_t dpi = 0;
    ResolutionKind kind = ResolutionKind::NotListedFor2480;
    bool engineImplemented = false;
    bool hardwareTested = false; // mindestens ein Scan auf dem 2480
    const char* note = "";
};

struct ModeCapability {
    ScanMode mode = ScanMode::Colour;
    const char* name = "";
    std::uint32_t channels = 0;              // 3 = RGB, 1 = Grau/BW
    std::vector<std::uint32_t> bitDepths = {}; // Bit je Kanal (BW: 1)
    std::uint8_t setWindowComposition = 0;   // SET-WINDOW-Byte (SANE)
    bool saneListed = false;
    bool engineImplemented = false;
    std::vector<std::uint32_t> hardwareTestedDepths = {};
    const char* note = "";
};

// Scan-Quellen (Etappe 8a). Die Hardware-Quelle (Flatbed-Adpter bzw.
// Transparency Adapter) ist getrennt von den Filmtypen (Software-
// Interpretation derselben Durchlicht-Rohdaten, Etappe 8b).
// Belege (SANE snapscan 1.4.53, Build 53, master-HEAD 32c762f9):
//   - Erkennung: INQUIRY-Byte 37 (INQUIRY_HCFG, snapscan-scsi.c
//     inquiry()), Bit HCFG_TPO 0x20 / HCFG_ADF 0x40 (snapscan.c).
//   - Aufnahme in die SANE-Optionsliste nur bei gesetztem Bit
//     (snapscan-options.c, OPT_SOURCE-Initialisierung).
//   - Umschaltung: SET-WINDOW-Operationsmodus-Bit 0x08 bei SRC_TPO
//     (snapscan-scsi.c set_window()).
//   - Bereich 2480: 55 x 125 mm (x/y_range_tpo_2480); weicht das
//     Epson-HCFG-Byte 138 Bit 0x20 ab, gilt der 2580-Bereich 55 x 80 mm
//     (init_tpo_range() in snapscan-options.c).
inline constexpr std::uint8_t kHcfgTransparency = 0x20; // INQUIRY-Byte 37
inline constexpr std::uint8_t kHcfgAdf = 0x40;          // INQUIRY-Byte 37
inline constexpr std::uint8_t kEpsonHcfg2580Range = 0x20; // Byte 138 (2480-Zweig)
inline constexpr double kTransparency2480WidthMm = 55.0;
inline constexpr double kTransparency2480HeightMm = 125.0;
inline constexpr double kTransparency2580WidthMm = 55.0;
inline constexpr double kTransparency2580HeightMm = 80.0;
inline constexpr std::uint8_t kSetWindowTransparencyBit = 0x08;

struct SourceCapability {
    ScanSource source = ScanSource::Flatbed;
    const char* name = "";
    const char* saneName = "";               // OPT_SOURCE-Eintrag (SANE)
    double maxWidthMm = 0.0;                 // gueltige Flaeche dieser Quelle
    double maxHeightMm = 0.0;
    std::uint8_t setWindowOperationModeBit = 0; // 0x08 = TPO, 0x10 = ADF (SANE)
    bool saneListed = false;                 // in SANE-Optionsliste (ggf. bedingt)
    bool conditionalOnInquiryBit = false;    // nur mit HCFG-Bit anbieten
    bool engineImplemented = false;
    bool hardwareTested = false;             // Scan auf dem 2480 durchgefuehrt
    const char* note = "";
};

// Filmtypen sind Software-Interpretationen der Transparency-Rohdaten
// (Etappe 8b), keine eigenen Hardware-Modi. Der Enum-Wert selbst steht
// in scan.h (ScanParameters).
struct FilmTypeCapability {
    FilmType type = FilmType::PositiveFilm;
    const char* name = "";
    ScanSource hardwareSource = ScanSource::Transparency;
    bool processingImplemented = false; // Etappe 8b
    bool hardwareTested = false;
    const char* note = "";
};

struct ParameterRanges {
    int brightnessMinPercent = -400;
    int brightnessMaxPercent = 400;
    int contrastMinPercent = -100;
    int contrastMaxPercent = 400;
    double gammaMax = 4.0;       // Gamma > 0
    int thresholdMinPercent = 0; // nur fuer Lineart wirksam (SANE sendet
    int thresholdMaxPercent = 100; // den Byte in jedem Modus)
};

struct ScannerCapabilityTable {
    const char* modelName = "Epson Perfection 2480 Photo";
    std::uint32_t opticalResolutionX = 2400; // Sensor-Hauptscan (INQUIRY)
    std::uint32_t opticalResolutionYMicroStep = 4800; // nur Micro-Step-Beleg
    double maxWidthMm = 216.0;   // x_range_fb (SANE)
    double maxHeightMm = 297.0;  // y_range_fb (SANE)
    std::vector<ResolutionCapability> resolutions;
    std::vector<ModeCapability> modes;
    std::vector<SourceCapability> sources;       // Etappe 8a
    std::vector<FilmTypeCapability> filmTypes;   // Etappe 8a (Verarbeitung 8b)
    ParameterRanges ranges;
};

[[nodiscard]] const ScannerCapabilityTable& capabilityTable2480();
[[nodiscard]] const ResolutionCapability* findResolutionCapability(std::uint32_t dpi);
[[nodiscard]] const ModeCapability* findModeCapability(ScanMode mode);
[[nodiscard]] const SourceCapability* findSourceCapability(ScanSource source);
[[nodiscard]] const FilmTypeCapability* findFilmTypeCapability(FilmType type);
// TPU/ADF aus dem INQUIRY-HCFG-Byte 37 ableiten (SANE HCFG_TPO/HCFG_ADF).
[[nodiscard]] bool transparencyPresentFromConfig(std::uint8_t hardwareConfig);
[[nodiscard]] bool adfPresentFromConfig(std::uint8_t hardwareConfig);
// Gueltige Max-Flaeche der Transparency-Quelle: 2580-Bereich, wenn das
// Epson-HCFG-Byte 138 Bit 0x20 gesetzt ist, sonst 2480-Bereich (SANE
// init_tpo_range). Rueckgabe false, wenn die TPU nicht erkannt wurde.
[[nodiscard]] bool transparencyRangeFromConfig(std::uint8_t hardwareConfig,
                                               std::uint8_t epsonHardwareConfig,
                                               double& widthMm, double& heightMm);
[[nodiscard]] std::vector<ScanSource> engineSources();
[[nodiscard]] bool modeSupportsBitDepth(ScanMode mode, std::uint32_t bitDepthPerChannel);
[[nodiscard]] bool isSaneListedResolution(std::uint32_t dpi);
[[nodiscard]] std::vector<std::uint32_t> saneListedResolutions();
[[nodiscard]] std::vector<std::uint32_t> engineResolutions();

// Bits je Pixel (gesamt): Farbe 3xTiefe, Grau/BW Tiefe (BW: 1).
[[nodiscard]] std::uint32_t bitsPerPixel(ScanMode mode, std::uint32_t bitDepthPerChannel);

// Kanäle je Pixel aus der Tabelle (0 bei unbekanntem Modus).
[[nodiscard]] std::uint32_t channelsForMode(ScanMode mode);

// Geprüfte 64-Bit-Arithmetik (nullopt bei Ueberlauf).
[[nodiscard]] std::optional<std::uint64_t> checkedMultiply(std::uint64_t a, std::uint64_t b);
[[nodiscard]] std::optional<std::uint64_t> checkedAdd(std::uint64_t a, std::uint64_t b);
[[nodiscard]] std::optional<std::uint64_t> checkedBytesForPixels(
    std::uint64_t widthPx, std::uint64_t heightPx, std::uint32_t bitsPerPixelValue);

// Erwartete Pixelzahl fuer eine physische Laenge (kaufmännisch
// gerundet). Die Geraete-INQUIRY nach SET WINDOW bleibt massgeblich;
// diese Planungswerte duerfen um wenige Pixel abweichen (SANE
// pos_factor-Truncation + Geraeterundung).
[[nodiscard]] std::uint64_t expectedPixelsFromMm(double mm, std::uint32_t dpi);

// Groessenplanung vor jeder Allokation: Pixelmasse, Rohdatenmenge
// (planar vom Geraet, inkl. 1-Bit-Packing) und Bildmenge (interleaved
// bzw. gepackt) mit Overflow-Pruefung. Gibt ok=false mit Meldung
// zurueck, wenn Rechnung ueberlaeuft oder maxRawBytes ueberschritten
// wird (Grenze gegen unbeabsichtigte Riesenallokationen, siehe
// docs/memory_management.md).
struct ScanSizePlan {
    bool ok = false;
    std::uint64_t widthPx = 0;
    std::uint64_t heightPx = 0;
    std::uint64_t rawBytesEstimate = 0; // planar, ohne Chroma-Zusatzzeilen
    std::uint64_t imageBytes = 0;       // interleaved / gepacktes 1-Bit
    std::string message;
};
[[nodiscard]] ScanSizePlan planScanSize(const ScanParameters& parameters,
                                        std::uint64_t maxRawBytes);

} // namespace snapscan
