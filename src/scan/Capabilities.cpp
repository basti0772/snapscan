#include "snapscan/capabilities.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace snapscan {
namespace {

const ScannerCapabilityTable& table() {
    static const ScannerCapabilityTable instance = [] {
        ScannerCapabilityTable t;
        t.resolutions = {
            {50, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, RGB24)"},
            {75, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, RGB24)"},
            {100, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, RGB24)"},
            {150, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, RGB24)"},
            {200, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, RGB24)"},
            // 300 dpi Farbe 8 Bit ist seit Etappe 4 hardware-getestet.
            {300, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-4-Hardwaretest"},
            {400, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, RGB24)"},
            {600, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, RGB24)"},
            {800, ResolutionKind::NotListedFor2480, false, false,
             "nicht in der 2480-Liste (nur 1670/3490 bei SANE); kein Protokollbeleg"},
            {1200, ResolutionKind::SaneStep, true, true, "SANE resolutions_2400; Etappe-6-Hardwaretest (klein, Grey16)"},
            {1600, ResolutionKind::NotListedFor2480, false, false,
             "nicht in der 2480-Liste (nur 1670/3490 bei SANE); kein Protokollbeleg"},
            {2400, ResolutionKind::SaneStep, true, true,
             "SANE resolutions_2400 + Sensor-Hauptscan (INQUIRY 2400); "
             "Deinterlacer (2480@2400, offset 4); Etappe-6-Hardwaretest (klein, RGB24/RGB48)"},
            {4800, ResolutionKind::NotListedFor2480, false, false,
             "nur Epson-Marketing fuer den Micro-Step-Subscan (Y); "
             "als gleicher X/Y-Wert im SnapScan-Protokoll nicht belegt"},
        };
        t.modes = {
            {ScanMode::Colour, "Colour (RGB)", 3, {8, 16}, 0x05, true, true, {8, 16},
             "SANE multi-level RGB; 16 Bit = 48 Bit/Pixel (RGB48)"},
            {ScanMode::Greyscale, "Greyscale", 1, {8, 16}, 0x02, true, true, {8, 16},
             "SANE grayscale; 16 Bit je Kanal"},
            {ScanMode::Lineart, "Lineart (Schwarzweiss)", 1, {1}, 0x00, true, true, {1},
             "SANE b&w lineart; 1 Bit/Pixel gepackt, Threshold im SET WINDOW"},
            {ScanMode::HalftoneColour, "Halftone Colour", 3, {1}, 0x03, true, false, {},
             "SANE bilevel colour; braucht Dither-Matrizen-Download (hier nicht implementiert)"},
            {ScanMode::HalftoneGreyscale, "Halftone Greyscale", 1, {1}, 0x01, true, false, {},
             "SANE b&w halftone; braucht Dither-Matrizen-Download (hier nicht implementiert)"},
        };
        // Etappe 8a: Hardware-Quellen. Flatbed 216x297 (x/y_range_fb),
        // Transparency 55x125 (x/y_range_tpo_2480); ADF nur bedingt gelistet.
        t.sources = {
            {ScanSource::Flatbed, "Flatbed", "Flatbed", 216.0, 297.0, 0x00,
             true, false, true, true,
             "SANE \"Flatbed\"; seit Etappe 4 hardware-getestet"},
            {ScanSource::Transparency, "Transparency (TPU)", "Transparency Adapter",
             kTransparency2480WidthMm, kTransparency2480HeightMm, kSetWindowTransparencyBit,
             true, true, true, false,
             "SANE HCFG_TPO (Byte 37, 0x20); SET-WINDOW-Bit 0x08; "
             "am 2480 noch nicht hardware-gescannt (Mock-geprueft, 8a)"},
            {ScanSource::ADF, "ADF", "Automatic Document Feeder", 216.0, 297.0, 0x10,
             true, true, false, false,
             "SANE HCFG_ADF (Byte 37, 0x40) bedingt gelistet; am 2480 nicht "
             "vorgesehen und von dieser Engine nicht implementiert"},
        };
        // Filmtypen sind Software-Interpretationen (Etappe 8b), keine
        // Hardware-Modi. PositiveFilm ist in 8a der unveraenderte Rohpfad.
        t.filmTypes = {
            {FilmType::PositiveFilm, "Positive Film (Dia)", ScanSource::Transparency,
             true, false,
             "Rohdaten unveraendert (8a); Hardwaretest mit Dia steht aus"},
            {FilmType::ColourNegative, "Colour Negative", ScanSource::Transparency,
             true, false,
             "Invertierung + Basis-/Maskenkorrektur hostseitig (Etappe 8b, "
             "Mock-geprueft; Hardware-Filmtest ausstehend)"},
            {FilmType::BWNegative, "B&W Negative", ScanSource::Transparency,
             true, false,
             "Invertierung hostseitig (Etappe 8b, Mock-geprueft; "
             "Hardware-Filmtest ausstehend)"},
        };
        return t;
    }();
    return instance;
}

std::uint32_t channelsOf(ScanMode mode) {
    return (mode == ScanMode::Colour || mode == ScanMode::HalftoneColour) ? 3U : 1U;
}

} // namespace

const ScannerCapabilityTable& capabilityTable2480() { return table(); }

const ResolutionCapability* findResolutionCapability(std::uint32_t dpi) {
    const auto& resolutions = table().resolutions;
    const auto it = std::find_if(resolutions.begin(), resolutions.end(),
                                 [dpi](const ResolutionCapability& r) { return r.dpi == dpi; });
    return it == resolutions.end() ? nullptr : &*it;
}

const ModeCapability* findModeCapability(ScanMode mode) {
    const auto& modes = table().modes;
    const auto it = std::find_if(modes.begin(), modes.end(),
                                 [mode](const ModeCapability& m) { return m.mode == mode; });
    return it == modes.end() ? nullptr : &*it;
}

const SourceCapability* findSourceCapability(ScanSource source) {
    const auto& sources = table().sources;
    const auto it = std::find_if(sources.begin(), sources.end(),
                                 [source](const SourceCapability& s) { return s.source == source; });
    return it == sources.end() ? nullptr : &*it;
}

const FilmTypeCapability* findFilmTypeCapability(FilmType type) {
    const auto& types = table().filmTypes;
    const auto it = std::find_if(types.begin(), types.end(),
                                 [type](const FilmTypeCapability& f) { return f.type == type; });
    return it == types.end() ? nullptr : &*it;
}

bool transparencyPresentFromConfig(std::uint8_t hardwareConfig) {
    return (hardwareConfig & kHcfgTransparency) != 0;
}

bool adfPresentFromConfig(std::uint8_t hardwareConfig) {
    return (hardwareConfig & kHcfgAdf) != 0;
}

bool transparencyRangeFromConfig(std::uint8_t hardwareConfig,
                                 std::uint8_t epsonHardwareConfig, double& widthMm,
                                 double& heightMm) {
    if (!transparencyPresentFromConfig(hardwareConfig)) {
        widthMm = 0.0;
        heightMm = 0.0;
        return false;
    }
    // SANE init_tpo_range() (PERFECTION2480-Zweig): Epson-HCFG-Bit 0x20
    // schaltet auf den 2580-Bereich um.
    if ((epsonHardwareConfig & kEpsonHcfg2580Range) != 0) {
        widthMm = kTransparency2580WidthMm;
        heightMm = kTransparency2580HeightMm;
    } else {
        widthMm = kTransparency2480WidthMm;
        heightMm = kTransparency2480HeightMm;
    }
    return true;
}

std::vector<ScanSource> engineSources() {
    std::vector<ScanSource> result;
    for (const auto& s : table().sources) {
        if (s.engineImplemented) {
            result.push_back(s.source);
        }
    }
    return result;
}

bool modeSupportsBitDepth(ScanMode mode, std::uint32_t bitDepthPerChannel) {
    const ModeCapability* capability = findModeCapability(mode);
    if (capability == nullptr) {
        return false;
    }
    return std::find(capability->bitDepths.begin(), capability->bitDepths.end(),
                     bitDepthPerChannel) != capability->bitDepths.end();
}

bool isSaneListedResolution(std::uint32_t dpi) {
    const ResolutionCapability* capability = findResolutionCapability(dpi);
    return capability != nullptr && capability->kind == ResolutionKind::SaneStep;
}

std::vector<std::uint32_t> saneListedResolutions() {
    std::vector<std::uint32_t> result;
    for (const auto& r : table().resolutions) {
        if (r.kind == ResolutionKind::SaneStep) {
            result.push_back(r.dpi);
        }
    }
    return result;
}

std::vector<std::uint32_t> engineResolutions() {
    std::vector<std::uint32_t> result;
    for (const auto& r : table().resolutions) {
        if (r.engineImplemented) {
            result.push_back(r.dpi);
        }
    }
    return result;
}

std::uint32_t bitsPerPixel(ScanMode mode, std::uint32_t bitDepthPerChannel) {
    if (mode == ScanMode::Lineart || mode == ScanMode::HalftoneGreyscale) {
        return 1;
    }
    return channelsOf(mode) * bitDepthPerChannel;
}

std::uint32_t channelsForMode(ScanMode mode) { return channelsOf(mode); }

std::optional<std::uint64_t> checkedMultiply(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) {
        return std::nullopt;
    }
    return a * b;
}

std::optional<std::uint64_t> checkedAdd(std::uint64_t a, std::uint64_t b) {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) {
        return std::nullopt;
    }
    return a + b;
}

std::optional<std::uint64_t> checkedBytesForPixels(std::uint64_t widthPx,
                                                   std::uint64_t heightPx,
                                                   std::uint32_t bits) {
    if (bits == 0) {
        return std::nullopt;
    }
    // Gepackt fuer <8 Bit/Pixel: Zeile auf Bytes runden, dann * Hoehe.
    auto checkedBits = checkedMultiply(widthPx, bits);
    if (!checkedBits.has_value()) {
        return std::nullopt;
    }
    const std::uint64_t bytesPerLine = (*checkedBits + 7) / 8;
    return checkedMultiply(bytesPerLine, heightPx);
}

std::uint64_t expectedPixelsFromMm(double mm, std::uint32_t dpi) {
    if (!(mm > 0.0) || dpi == 0) {
        return 0;
    }
    const double pixels =
        static_cast<double>(std::llround(mm * static_cast<double>(dpi) / 25.4));
    return pixels > 0.0 ? static_cast<std::uint64_t>(pixels) : 0;
}

ScanSizePlan planScanSize(const ScanParameters& parameters, std::uint64_t maxRawBytes) {
    ScanSizePlan plan;
    const std::uint32_t bits = bitsPerPixel(parameters.mode, parameters.bitDepth);
    const std::uint64_t widthPx = expectedPixelsFromMm(parameters.widthMm, parameters.horizontalDpi);
    const std::uint64_t heightPx = expectedPixelsFromMm(parameters.heightMm, parameters.verticalDpi);
    if (bits == 0 || widthPx == 0 || heightPx == 0) {
        plan.message = "Scanflaeche ergibt keine Pixel";
        return plan;
    }
    auto imageBytes = checkedBytesForPixels(widthPx, heightPx, bits);
    if (!imageBytes.has_value()) {
        plan.message = "Bildgroesse ueberlaeuft 64-Bit-Rechnung";
        return plan;
    }
    plan.widthPx = widthPx;
    plan.heightPx = heightPx;
    plan.imageBytes = *imageBytes;
    // Rohmenge planar: bei 1 Bit/Pixel ebenfalls gepackt; sonst
    // Kanalbytes je Sample. Chroma-Zusatzzeilen kennt erst die
    // INQUIRY nach SET WINDOW (Schaetzung ohne sie, +Sicherheitsrand
    // ueber die Aufrufgrenze).
    plan.rawBytesEstimate = *imageBytes;
    if (maxRawBytes > 0 && plan.rawBytesEstimate > maxRawBytes) {
        plan.message = "Geplante Rohdatenmenge (" + std::to_string(plan.rawBytesEstimate) +
                       " Byte) uebersteigt die Grenze (" + std::to_string(maxRawBytes) +
                       " Byte); kleinere Flaeche oder Hoehere Grenze in ScanOptions waehlen";
        return plan;
    }
    plan.ok = true;
    return plan;
}

} // namespace snapscan
