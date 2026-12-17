#include "TwainDataSource.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace snapscan::twain {
namespace {

std::size_t itemSizeFor(TW_UINT16 type) {
    switch (type) {
        case TWTY_INT8:
        case TWTY_UINT8: return 1;
        case TWTY_INT16:
        case TWTY_UINT16:
        case TWTY_BOOL: return 2;
        default: return 4;
    }
}

struct ParsedValue {
    TW_UINT16 itemType = TWTY_UINT32;
    TW_UINT16 conType = TWON_ONEVALUE;
    std::vector<std::uint8_t> itemBytes;
    std::uint32_t enumIndex = 0;
    bool ok = false;
};

std::uint16_t readU16(const std::uint8_t* p) {
    std::uint16_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}
std::uint32_t readU32(const std::uint8_t* p) {
    std::uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

ParsedValue parseContainer(HGLOBAL container, TW_UINT16 conType) {
    ParsedValue result;
    result.conType = conType;
    void* locked = ::GlobalLock(container);
    if (locked == nullptr) {
        return result;
    }
    const auto* p = static_cast<const std::uint8_t*>(locked);
    const std::size_t size = ::GlobalSize(container);
    auto done = [&]() {
        ::GlobalUnlock(container);
        return result;
    };
    if (size < 2) {
        return done();
    }
    result.itemType = readU16(p);
    const std::size_t itemBytesLen = itemSizeFor(result.itemType);
    if (conType == TWON_ONEVALUE) {
        if (size < 2 + itemBytesLen) {
            return done();
        }
        result.itemBytes.assign(p + 2, p + 2 + itemBytesLen);
    } else if (conType == TWON_ENUMERATION) {
        if (size < 14 + itemBytesLen) {
            return done();
        }
        const std::uint32_t numItems = readU32(p + 2);
        const std::uint32_t currentIndex = readU32(p + 6);
        if (numItems == 0 || currentIndex >= numItems) {
            return done();
        }
        const std::size_t offset = 14 + static_cast<std::size_t>(currentIndex) * itemBytesLen;
        if (size < offset + itemBytesLen) {
            return done();
        }
        result.itemBytes.assign(p + offset, p + offset + itemBytesLen);
        result.enumIndex = currentIndex;
    } else if (conType == TWON_RANGE) {
        if (size < 2 + 5 * itemBytesLen) {
            return done();
        }
        const std::size_t offset = 2 + 4 * itemBytesLen; // CurrentValue
        result.itemBytes.assign(p + offset, p + offset + itemBytesLen);
    } else if (conType == TWON_ARRAY) {
        if (size < 6 + itemBytesLen) {
            return done();
        }
        result.itemBytes.assign(p + 6, p + 6 + itemBytesLen);
    } else {
        return done();
    }
    result.ok = true;
    return done();
}

double decodeValue(TW_UINT16 type, const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty()) {
        return 0.0;
    }
    if (type == TWTY_FIX32 && bytes.size() >= sizeof(TW_FIX32)) {
        TW_FIX32 fix{};
        std::memcpy(&fix, bytes.data(), sizeof(fix));
        return fix32ToDouble(fix);
    }
    std::uint64_t raw = 0;
    for (std::size_t i = 0; i < bytes.size() && i < 8; ++i) {
        raw |= static_cast<std::uint64_t>(bytes[i]) << (i * 8);
    }
    if (type == TWTY_INT8) {
        return static_cast<double>(static_cast<std::int8_t>(raw));
    }
    if (type == TWTY_INT16) {
        return static_cast<double>(static_cast<std::int16_t>(raw));
    }
    if (type == TWTY_INT32) {
        return static_cast<double>(static_cast<std::int32_t>(raw));
    }
    return static_cast<double>(raw);
}

} // namespace

TW_UINT16 TwainDataSource::currentDepthForPixelType() const {
    const std::vector<TW_UINT16> depths = supportedBitDepths(settings_.pixelType, settings_.xferMech);
    if (std::find(depths.begin(), depths.end(), settings_.bitDepth) != depths.end()) {
        return settings_.bitDepth;
    }
    return depths.empty() ? 8 : depths[0];
}

TW_UINT16 TwainDataSource::capQuerySupportBits(TW_UINT16 cap) const {
    if (!capSupported(cap)) {
        return 0;
    }
    TW_UINT16 bits = TWQC_GET | TWQC_GETCURRENT | TWQC_GETDEFAULT;
    switch (cap) {
        case CAP_SUPPORTEDCAPS:
        case CAP_UICONTROLLABLE:
        case CAP_DEVICEONLINE:
        case ICAP_XNATIVERESOLUTION:
        case ICAP_YNATIVERESOLUTION:
        case ICAP_PHYSICALWIDTH:
        case ICAP_PHYSICALHEIGHT:
            break; // read-only
        default:
            bits = static_cast<TW_UINT16>(bits | TWQC_SET | TWQC_RESET);
            break;
    }
    return bits;
}

void TwainDataSource::resetCapability(TW_UINT16 cap) {
    const TwainSettings defaults = defaultTwainSettings();
    switch (cap) {
        case CAP_XFERCOUNT: settings_.xferCount = defaults.xferCount; break;
        case ICAP_XRESOLUTION: settings_.xDpi = defaults.xDpi; break;
        case ICAP_YRESOLUTION: settings_.yDpi = defaults.yDpi; break;
        case ICAP_UNITS: settings_.units = defaults.units; break;
        case ICAP_PIXELTYPE:
            settings_.pixelType = defaults.pixelType;
            settings_.bitDepth = defaults.bitDepth;
            break;
        case ICAP_BITDEPTH: settings_.bitDepth = currentDepthForPixelType(); break;
        case ICAP_BRIGHTNESS: settings_.brightness = defaults.brightness; break;
        case ICAP_CONTRAST: settings_.contrast = defaults.contrast; break;
        case ICAP_GAMMA: settings_.gamma = defaults.gamma; break;
        case ICAP_THRESHOLD: settings_.threshold = defaults.threshold; break;
        case ICAP_XFERMECH: settings_.xferMech = defaults.xferMech; break;
        case ICAP_COMPRESSION: settings_.compression = defaults.compression; break;
        case ICAP_IMAGEFILEFORMAT: settings_.imageFileFormat = defaults.imageFileFormat; break;
        case ICAP_LIGHTPATH: settings_.lightPath = defaults.lightPath; break;
        case ICAP_FILMTYPE: settings_.filmType = defaults.filmType; break;
        default: break;
    }
}

bool TwainDataSource::setCapability(TW_UINT16 cap, TW_UINT16 conType, HGLOBAL container) {
    if (!capSupported(cap)) {
        lastCondition_.store(TWCC_BADCAP);
        return false;
    }
    if ((capQuerySupportBits(cap) & TWQC_SET) == 0) {
        lastCondition_.store(TWCC_CAPBADOPERATION);
        return false;
    }
    const ParsedValue parsed = parseContainer(container, conType);
    if (!parsed.ok) {
        lastCondition_.store(TWCC_BADPROTOCOL);
        return false;
    }
    const double value = decodeValue(parsed.itemType, parsed.itemBytes);
    auto badValue = [&]() {
        lastCondition_.store(TWCC_BADVALUE);
        return false;
    };

    switch (cap) {
        case CAP_XFERCOUNT:
            if (std::llround(value) != 1) {
                return badValue();
            }
            settings_.xferCount = 1;
            return true;
        case CAP_FEEDERENABLED:
            if (std::llround(value) != 0) {
                return badValue();
            }
            return true; // kein Einzug vorhanden; FALSE bestaetigen
        case ICAP_XRESOLUTION:
        case ICAP_YRESOLUTION: {
            const auto dpi = static_cast<std::uint32_t>(std::llround(value));
            if (!isSupportedResolution(dpi)) {
                return badValue();
            }
            // X und Y werden sequenziell gesetzt (Apps setzen erst
            // X, dann Y). Die Engine verlangt X == Y; der Abgleich
            // erfolgt beim Scanstart (buildScanParameters lehnt
            // X != Y ehrlich ab statt still zu ersetzen).
            if (cap == ICAP_XRESOLUTION) {
                settings_.xDpi = dpi;
            } else {
                settings_.yDpi = dpi;
            }
            return true;
        }
        case ICAP_UNITS:
            if (value != TWUN_INCHES && value != TWUN_CENTIMETERS && value != TWUN_MILLIMETERS &&
                value != TWUN_PIXELS) {
                return badValue();
            }
            settings_.units = static_cast<TW_UINT16>(value);
            return true;
        case ICAP_PIXELTYPE: {
            ScanMode mode{};
            if (!pixelTypeToMode(static_cast<TW_UINT16>(value), mode)) {
                return badValue();
            }
            settings_.pixelType = static_cast<TW_UINT16>(value);
            settings_.bitDepth = currentDepthForPixelType();
            return true;
        }
        case ICAP_BITDEPTH: {
            const auto depth = static_cast<TW_UINT16>(std::llround(value));
            const std::vector<TW_UINT16> depths =
                supportedBitDepths(settings_.pixelType, settings_.xferMech);
            if (std::find(depths.begin(), depths.end(), depth) == depths.end()) {
                return badValue();
            }
            settings_.bitDepth = depth;
            return true;
        }
        case ICAP_BITORDER:
            if (std::llround(value) != TWBO_MSBFIRST) {
                return badValue();
            }
            settings_.bitOrder = TWBO_MSBFIRST;
            return true;
        case ICAP_PIXELFLAVOR:
            if (std::llround(value) != TWPF_CHOCOLATE) {
                return badValue();
            }
            settings_.pixelFlavor = TWPF_CHOCOLATE;
            return true;
        case ICAP_PLANARCHUNKY:
            if (std::llround(value) != TWPC_CHUNKY) {
                return badValue();
            }
            settings_.planarChunky = TWPC_CHUNKY;
            return true;
        case ICAP_BRIGHTNESS:
            if (value < kBrightnessMin || value > kBrightnessMax) {
                return badValue();
            }
            settings_.brightness = value;
            return true;
        case ICAP_CONTRAST:
            if (value < kContrastMin || value > kContrastMax) {
                return badValue();
            }
            settings_.contrast = value;
            return true;
        case ICAP_GAMMA:
            if (!(value > 0.0) || value > kGammaMax) {
                return badValue();
            }
            settings_.gamma = value;
            return true;
        case ICAP_THRESHOLD:
            if (value < 0.0 || value > kThresholdMax) {
                return badValue();
            }
            settings_.threshold = value;
            return true;
        case ICAP_XFERMECH: {
            const auto mech = static_cast<TW_UINT16>(std::llround(value));
            if (mech != TWSX_NATIVE && mech != TWSX_MEMORY && mech != TWSX_FILE) {
                return badValue();
            }
            if (mech == TWSX_NATIVE && settings_.bitDepth == 16) {
                // Native-DIB kann 16 Bit/Kanal nicht ehrlich abbilden.
                return badValue();
            }
            settings_.xferMech = mech;
            return true;
        }
        case ICAP_COMPRESSION:
            if (std::llround(value) != TWCP_NONE) {
                return badValue();
            }
            settings_.compression = TWCP_NONE;
            return true;
        case ICAP_IMAGEFILEFORMAT:
            if (std::llround(value) != TWFF_BMP) {
                return badValue();
            }
            settings_.imageFileFormat = TWFF_BMP;
            return true;
        case ICAP_LIGHTPATH: {
            const auto path = static_cast<TW_UINT16>(std::llround(value));
            if (path != TWLP_REFLECTIVE && path != TWLP_TRANSMISSIVE) {
                return badValue();
            }
            settings_.lightPath = path;
            // Rahmen in die neue Quelle klemmen (z. B. voller
            // Flachbett-Rahmen -> 55x125 mm auf der TPU), statt den
            // Scan spaeter an der Flaechenvalidierung scheitern zu
            // lassen. Zurueck auf Reflective bleibt der Rahmen
            // unveraendert (groessere Flaeche).
            double maxW = 0.0;
            double maxH = 0.0;
            if (sourceMaxAreaMm(path, maxW, maxH)) {
                settings_.frameWidthMm = std::min(settings_.frameWidthMm, maxW);
                settings_.frameHeightMm = std::min(settings_.frameHeightMm, maxH);
                settings_.frameLeftMm =
                    std::min(settings_.frameLeftMm, std::max(0.0, maxW - settings_.frameWidthMm));
                settings_.frameTopMm =
                    std::min(settings_.frameTopMm, std::max(0.0, maxH - settings_.frameHeightMm));
            }
            return true;
        }
        case ICAP_FILMTYPE: {
            FilmType type = FilmType::PositiveFilm;
            if (!filmTypeFromTwainValue(static_cast<TW_UINT16>(std::llround(value)),
                                         settings_.pixelType, type)) {
                return badValue();
            }
            settings_.filmType = type;
            return true;
        }
        default:
            lastCondition_.store(TWCC_BADCAP);
            return false;
    }
}

} // namespace snapscan::twain
