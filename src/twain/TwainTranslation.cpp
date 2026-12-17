#include "TwainTranslation.h"

#include "snapscan/capabilities.h"

#include <algorithm>
#include <cmath>

namespace snapscan::twain {

TwainSettings defaultTwainSettings() {
    return TwainSettings{};
}

bool isSupportedResolution(std::uint32_t dpi) {
    const std::vector<std::uint32_t> resolutions = engineResolutions();
    return std::find(resolutions.begin(), resolutions.end(), dpi) != resolutions.end();
}

std::vector<std::uint32_t> supportedResolutions() {
    return engineResolutions();
}

std::vector<TW_UINT16> supportedBitDepths(TW_UINT16 pixelType, TW_UINT16 xferMech) {
    std::vector<TW_UINT16> depths;
    if (pixelType == TWPT_BW) {
        depths.push_back(1);
        return depths;
    }
    depths.push_back(8);
    // 16 Bit je Kanal nur ueber MEMORY/FILE (Native-DIB kennt kein
    // 48/16-Bit-Standardformat; keine stille Reduktion auf 8 Bit).
    if (xferMech == TWSX_MEMORY || xferMech == TWSX_FILE) {
        depths.push_back(16);
    }
    return depths;
}

TW_UINT16 twainFilmTypeValue(FilmType type) {
    return type == FilmType::PositiveFilm ? TWFM_POSITIVE : TWFM_NEGATIVE;
}

bool filmTypeFromTwainValue(TW_UINT16 value, TW_UINT16 pixelType, FilmType& type) {
    if (value == TWFM_POSITIVE) {
        type = FilmType::PositiveFilm;
        return true;
    }
    if (value == TWFM_NEGATIVE) {
        // TWAIN unterscheidet Farb-/S/W-Negativ nicht; der aktuelle
        // Pixeltyp zur SET-Zeit loest die Mehrdeutigkeit auf.
        type = pixelType == TWPT_RGB ? FilmType::ColourNegative : FilmType::BWNegative;
        return true;
    }
    return false;
}

bool sourceMaxAreaMm(TW_UINT16 lightPath, double& widthMm, double& heightMm) {
    // Unbekannte Lichtpfade ehrlich ablehnen (kein stiller Flatbed-
    // Rueckfall; buildScanParameters prueft das zusaetzlich).
    ScanSource wanted = ScanSource::Flatbed;
    if (lightPath == TWLP_TRANSMISSIVE) {
        wanted = ScanSource::Transparency;
    } else if (lightPath != TWLP_REFLECTIVE) {
        return false;
    }
    const SourceCapability* source = findSourceCapability(wanted);
    if (source == nullptr) {
        return false;
    }
    widthMm = source->maxWidthMm;
    heightMm = source->maxHeightMm;
    return true;
}

bool pixelTypeToMode(TW_UINT16 pixelType, ScanMode& mode) {
    switch (pixelType) {
        case TWPT_RGB: mode = ScanMode::Colour; return true;
        case TWPT_GRAY: mode = ScanMode::Greyscale; return true;
        case TWPT_BW: mode = ScanMode::Lineart; return true;
        default: return false;
    }
}

bool buildScanParameters(const TwainSettings& settings, ScanParameters& out, std::string& error) {
    ScanMode mode = ScanMode::Colour;
    if (!pixelTypeToMode(settings.pixelType, mode)) {
        error = "Unbekannter TWAIN-Pixeltyp";
        return false;
    }
    const std::vector<TW_UINT16> depths = supportedBitDepths(settings.pixelType, settings.xferMech);
    if (std::find(depths.begin(), depths.end(), settings.bitDepth) == depths.end()) {
        error = "Bitdepth wird fuer diesen Pixeltyp/Transfermechanismus nicht unterstuetzt";
        return false;
    }
    if (settings.lightPath != TWLP_REFLECTIVE && settings.lightPath != TWLP_TRANSMISSIVE) {
        error = "Unbekannter TWAIN-Lichtpfad (ICAP_LIGHTPATH)";
        return false;
    }
    out = ScanParameters{};
    out.horizontalDpi = settings.xDpi;
    out.verticalDpi = settings.yDpi;
    out.mode = mode;
    out.bitDepth = settings.bitDepth;
    // Etappe 8c: Lichtpfad -> Hardware-Quelle (zentrale Tabelle);
    // Filmtyp wirkt nur auf der Transparency-Quelle (Engine-
    // Validierung lehnt Negativtypen auf Flatbed ehrlich ab).
    out.source = settings.lightPath == TWLP_TRANSMISSIVE ? ScanSource::Transparency
                                                          : ScanSource::Flatbed;
    out.filmType = settings.filmType;
    // filmProcessing/filmBaseMode bleiben Engine-Defaults (true /
    // AutomaticEdge): TWAIN-Apps erwarten ein positives Bild; die
    // Roh-Negativausgabe bleibt der Engine-/Diag-API vorbehalten.
    out.xMm = settings.frameLeftMm;
    out.yMm = settings.frameTopMm;
    out.widthMm = settings.frameWidthMm;
    out.heightMm = settings.frameHeightMm;
    out.brightness = static_cast<int>(std::llround(settings.brightness));
    out.contrast = static_cast<int>(std::llround(settings.contrast));
    out.gamma = settings.gamma;
    out.threshold = static_cast<int>(std::llround(settings.threshold));
    const ParameterValidation validation = validateScanParameters(out);
    if (!validation.ok()) {
        error = validation.message;
        return false;
    }
    return true;
}

TW_FIX32 makeFix32(double value) {
    TW_FIX32 result{};
    const double scaled = std::round(value * 65536.0);
    if (scaled >= 0.0) {
        result.Whole = static_cast<TW_INT16>(std::floor(scaled / 65536.0));
        result.Frac = static_cast<TW_UINT16>(static_cast<std::uint32_t>(scaled) -
                                             static_cast<std::uint32_t>(result.Whole) * 65536U);
    } else {
        // Betrag zerlegen, Vorzeichen im Whole-Teil (TWAIN-Konvention).
        const double magnitude = -scaled;
        const auto whole = static_cast<std::uint32_t>(std::floor(magnitude / 65536.0));
        const auto frac = static_cast<std::uint32_t>(magnitude) - whole * 65536U;
        result.Whole = static_cast<TW_INT16>(-static_cast<std::int32_t>(whole));
        result.Frac = static_cast<TW_UINT16>(frac);
        if (frac != 0) {
            // -1.5 == Whole -2, Frac 32768 (65536er-Komplement).
            result.Whole = static_cast<TW_INT16>(result.Whole - 1);
            result.Frac = static_cast<TW_UINT16>(65536U - frac);
        }
    }
    return result;
}

double fix32ToDouble(const TW_FIX32& value) {
    return static_cast<double>(value.Whole) + static_cast<double>(value.Frac) / 65536.0;
}

double mmPerUnit(TW_UINT16 units, std::uint32_t dpi) {
    switch (units) {
        case TWUN_INCHES: return 25.4;
        case TWUN_CENTIMETERS: return 10.0;
        case TWUN_MILLIMETERS: return 1.0;
        case TWUN_PIXELS: return dpi > 0 ? 25.4 / static_cast<double>(dpi) : 25.4 / 300.0;
        default: return 25.4;
    }
}

double mmToUnitValue(double mm, TW_UINT16 units, std::uint32_t dpi) {
    return mm / mmPerUnit(units, dpi);
}

double unitValueToMm(double value, TW_UINT16 units, std::uint32_t dpi) {
    return value * mmPerUnit(units, dpi);
}

std::uint64_t twainRowBytes(std::uint32_t width, std::uint32_t channels,
                            std::uint32_t bitDepthPerChannel) {
    if (bitDepthPerChannel == 1) {
        return (static_cast<std::uint64_t>(width) + 7) / 8 * channels;
    }
    return static_cast<std::uint64_t>(width) * channels * (bitDepthPerChannel / 8);
}

} // namespace snapscan::twain
