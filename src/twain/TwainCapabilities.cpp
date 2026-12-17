#include "TwainDataSource.h"

#include "snapscan/log.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace snapscan::twain {
namespace {

std::size_t itemSize(TW_UINT16 type) {
    switch (type) {
        case TWTY_INT8:
        case TWTY_UINT8: return 1;
        case TWTY_INT16:
        case TWTY_UINT16:
        case TWTY_BOOL: return 2;
        default: return 4; // INT32/UINT32/FIX32
    }
}

void appendLE(std::vector<std::uint8_t>& out, std::uint64_t value, std::size_t bytes) {
    for (std::size_t i = 0; i < bytes; ++i) {
        out.push_back(static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF));
    }
}

std::vector<std::uint8_t> encodeValue(TW_UINT16 type, double number) {
    std::vector<std::uint8_t> out;
    const std::size_t size = itemSize(type);
    if (type == TWTY_FIX32) {
        const TW_FIX32 fix = makeFix32(number);
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(&fix);
        out.assign(bytes, bytes + sizeof(fix));
        return out;
    }
    std::uint64_t raw = 0;
    if (type == TWTY_INT8 || type == TWTY_INT16 || type == TWTY_INT32) {
        raw = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::llround(number)));
    } else {
        raw = static_cast<std::uint64_t>(std::llround(number));
    }
    appendLE(out, raw, size);
    return out;
}

HGLOBAL allocContainer(const std::vector<std::uint8_t>& bytes) {
    HGLOBAL handle = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT,
                                   bytes.empty() ? 1 : bytes.size());
    if (handle == nullptr) {
        return nullptr;
    }
    void* p = ::GlobalLock(handle);
    if (p == nullptr) {
        ::GlobalFree(handle);
        return nullptr;
    }
    if (!bytes.empty()) {
        std::memcpy(p, bytes.data(), bytes.size());
    }
    ::GlobalUnlock(handle);
    return handle;
}

std::vector<std::uint8_t> oneValue(TW_UINT16 type, const std::vector<std::uint8_t>& value) {
    std::vector<std::uint8_t> out;
    appendLE(out, type, 2);
    out.insert(out.end(), value.begin(), value.end());
    return out;
}

std::vector<std::uint8_t> enumeration(TW_UINT16 type,
                                      const std::vector<std::vector<std::uint8_t>>& items,
                                      std::uint32_t currentIndex, std::uint32_t defaultIndex) {
    std::vector<std::uint8_t> out;
    appendLE(out, type, 2);
    appendLE(out, items.size(), 4);
    appendLE(out, currentIndex, 4);
    appendLE(out, defaultIndex, 4);
    for (const auto& item : items) {
        out.insert(out.end(), item.begin(), item.end());
    }
    return out;
}

std::vector<std::uint8_t> arrayOf(TW_UINT16 type,
                                  const std::vector<std::vector<std::uint8_t>>& items) {
    std::vector<std::uint8_t> out;
    appendLE(out, type, 2);
    appendLE(out, items.size(), 4);
    for (const auto& item : items) {
        out.insert(out.end(), item.begin(), item.end());
    }
    return out;
}

std::vector<std::uint8_t> rangeOf(TW_UINT16 type, double minV, double maxV, double step,
                                   double defV, double curV) {
    std::vector<std::uint8_t> out;
    appendLE(out, type, 2);
    for (double v : {minV, maxV, step, defV, curV}) {
        const auto enc = encodeValue(type, v);
        out.insert(out.end(), enc.begin(), enc.end());
    }
    return out;
}

std::vector<std::vector<std::uint8_t>> encodeDoubles(TW_UINT16 type,
                                                     const std::vector<double>& values) {
    std::vector<std::vector<std::uint8_t>> items;
    for (double v : values) {
        items.push_back(encodeValue(type, v));
    }
    return items;
}

std::uint32_t indexOfDouble(const std::vector<double>& values, double wanted) {
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (std::llround(values[i] * 1000.0) == std::llround(wanted * 1000.0)) {
            return static_cast<std::uint32_t>(i);
        }
    }
    return 0;
}

const TW_UINT16 kSupportedCaps[] = {
    CAP_SUPPORTEDCAPS, CAP_XFERCOUNT, CAP_UICONTROLLABLE, CAP_DEVICEONLINE, CAP_FEEDERENABLED,
    ICAP_XRESOLUTION, ICAP_YRESOLUTION, ICAP_XNATIVERESOLUTION, ICAP_YNATIVERESOLUTION,
    ICAP_UNITS, ICAP_PHYSICALWIDTH, ICAP_PHYSICALHEIGHT, ICAP_SUPPORTEDSIZES,
    ICAP_PIXELTYPE, ICAP_BITDEPTH, ICAP_BITORDER, ICAP_PIXELFLAVOR, ICAP_PLANARCHUNKY,
    ICAP_BRIGHTNESS, ICAP_CONTRAST, ICAP_GAMMA, ICAP_THRESHOLD, ICAP_XFERMECH,
    ICAP_COMPRESSION, ICAP_IMAGEFILEFORMAT,
    // Etappe 8c: Lichtpfad/Quelle und Filmtyp (TWAIN 2.4, offizielle
    // Konstanten ICAP_LIGHTPATH 0x111E / ICAP_FILMTYPE 0x115F).
    ICAP_LIGHTPATH, ICAP_FILMTYPE,
};

} // namespace

bool TwainDataSource::capSupported(TW_UINT16 cap) const {
    return std::find(std::begin(kSupportedCaps), std::end(kSupportedCaps), cap) !=
           std::end(kSupportedCaps);
}

TW_UINT16 TwainDataSource::handleCapability(TW_UINT16 msg, TW_MEMREF data) {
    auto* capability = reinterpret_cast<pTW_CAPABILITY>(data);
    if (capability == nullptr) {
        return fail(TWCC_BADPROTOCOL);
    }
    const TW_UINT16 cap = capability->Cap;
    if (msg == MSG_RESETALL) {
        if (scanRunning_.load()) {
            return fail(TWCC_SEQERROR);
        }
        settings_ = defaultTwainSettings();
        return succeed();
    }
    if (msg == MSG_RESET) {
        if (!capSupported(cap)) {
            return fail(TWCC_BADCAP);
        }
        resetCapability(cap);
        return succeed();
    }
    if (msg == MSG_QUERYSUPPORT) {
        const TW_UINT16 bits = capQuerySupportBits(cap);
        if (bits == 0) {
            return fail(TWCC_BADCAP);
        }
        std::vector<std::uint8_t> bytes;
        appendLE(bytes, TWTY_UINT32, 2);
        appendLE(bytes, bits, 4);
        capability->hContainer = allocContainer(bytes);
        capability->ConType = TWON_ONEVALUE;
        return capability->hContainer != nullptr ? succeed() : fail(TWCC_LOWMEMORY);
    }
    if (msg == MSG_GET || msg == MSG_GETCURRENT || msg == MSG_GETDEFAULT) {
        HGLOBAL container = nullptr;
        TW_UINT16 actualConType = capability->ConType;
        TwainSettings saved;
        bool ok = false;
        if (msg == MSG_GETDEFAULT) {
            saved = settings_;
            settings_ = defaultTwainSettings();
            ok = queryCapability(cap, capability->ConType, msg, container, actualConType);
            settings_ = saved;
        } else {
            ok = queryCapability(cap, capability->ConType, msg, container, actualConType);
        }
        if (!ok) {
            return lastCondition_.load() == TWCC_SUCCESS ? fail(TWCC_BADCAP) : TWRC_FAILURE;
        }
        capability->hContainer = container;
        capability->ConType = actualConType;
        return succeed();
    }
    if (msg == MSG_SET) {
        if (capability->hContainer == nullptr) {
            return fail(TWCC_BADPROTOCOL);
        }
        return setCapability(cap, capability->ConType, capability->hContainer) ? succeed()
                                                                                 : TWRC_FAILURE;
    }
    return fail(TWCC_BADPROTOCOL);
}

bool TwainDataSource::queryCapability(TW_UINT16 cap, TW_UINT16 conType, TW_UINT16 msg,
                                      HGLOBAL& out, TW_UINT16& actualConType) {
    out = nullptr;
    actualConType = conType;
    const bool wantDefault = msg == MSG_GETDEFAULT;
    // TWON_DONTCARE16 (0xFFFF) ist die spezifikationsgemaesse Wildcard
    // fuer MSG_GET (z. B. offizielle Sample-App); 0 wird aus
    // Kompatibilitaet mit bestehenden Aufrufern ebenfalls akzeptiert.
    const bool dontCare = conType == TWON_DONTCARE16 || conType == 0;
    const TwainSettings& defaults = defaultTwainSettings();
    (void)defaults;
    auto finish = [&](std::vector<std::uint8_t> bytes) {
        out = allocContainer(bytes);
        if (out == nullptr) {
            lastCondition_.store(TWCC_LOWMEMORY);
            return false;
        }
        return true;
    };
    auto badProtocol = [&]() {
        lastCondition_.store(TWCC_BADPROTOCOL);
        return false;
    };
    // Hilfen fuer Enum-Caps: gewuenschter Container oder bevorzugt.
    auto enumFinish = [&](TW_UINT16 type, const std::vector<double>& values, double current,
                          double def) {
        const std::uint32_t curIdx = wantDefault ? indexOfDouble(values, def)
                                                 : indexOfDouble(values, current);
        const std::uint32_t defIdx = indexOfDouble(values, def);
        if (conType == TWON_ENUMERATION || dontCare) {
            actualConType = TWON_ENUMERATION;
            return finish(enumeration(type, encodeDoubles(type, values), curIdx, defIdx));
        }
        if (conType == TWON_ONEVALUE) {
            actualConType = TWON_ONEVALUE;
            return finish(oneValue(type, encodeValue(type, wantDefault ? def : current)));
        }
        if (conType == TWON_ARRAY) {
            actualConType = TWON_ARRAY;
            return finish(arrayOf(type, encodeDoubles(type, values)));
        }
        return badProtocol();
    };
    auto rangeFinish = [&](TW_UINT16 type, double minV, double maxV, double step, double def,
                           double current) {
        if (conType == TWON_RANGE || dontCare) {
            actualConType = TWON_RANGE;
            return finish(rangeOf(type, minV, maxV, step, def, wantDefault ? def : current));
        }
        if (conType == TWON_ONEVALUE) {
            actualConType = TWON_ONEVALUE;
            return finish(oneValue(type, encodeValue(type, wantDefault ? def : current)));
        }
        return badProtocol();
    };
    auto oneFinish = [&](TW_UINT16 type, double current, double def) {
        const double v = wantDefault ? def : current;
        if (conType == TWON_ONEVALUE || dontCare) {
            actualConType = TWON_ONEVALUE;
            return finish(oneValue(type, encodeValue(type, v)));
        }
        if (conType == TWON_ENUMERATION) {
            actualConType = TWON_ENUMERATION;
            return finish(enumeration(type, {encodeValue(type, v)}, 0, 0));
        }
        return badProtocol();
    };

    const TwainSettings& s = settings_;
    switch (cap) {
        case CAP_SUPPORTEDCAPS: {
            if (conType != TWON_ARRAY && !dontCare) {
                return badProtocol();
            }
            std::vector<std::vector<std::uint8_t>> items;
            for (TW_UINT16 supported : kSupportedCaps) {
                items.push_back(encodeValue(TWTY_UINT16, supported));
            }
            actualConType = TWON_ARRAY;
            return finish(arrayOf(TWTY_UINT16, items));
        }
        case CAP_XFERCOUNT:
            return oneFinish(TWTY_INT16, s.xferCount, 1);
        case CAP_UICONTROLLABLE:
            return oneFinish(TWTY_BOOL, 1, 1);
        case CAP_DEVICEONLINE: {
            bool online = false;
            if (backend_ != nullptr) {
                std::string detail;
                online = backend_->devicePresent(detail);
            }
            return oneFinish(TWTY_BOOL, online ? 1 : 0, online ? 1 : 0);
        }
        case CAP_FEEDERENABLED:
            return oneFinish(TWTY_BOOL, 0, 0);
        case ICAP_XRESOLUTION:
        case ICAP_YRESOLUTION: {
            std::vector<double> values;
            for (std::uint32_t dpi : supportedResolutions()) {
                values.push_back(static_cast<double>(dpi));
            }
            const double current = cap == ICAP_XRESOLUTION ? s.xDpi : s.yDpi;
            return enumFinish(TWTY_FIX32, values, current, 300.0);
        }
        case ICAP_XNATIVERESOLUTION:
        case ICAP_YNATIVERESOLUTION:
            return oneFinish(TWTY_FIX32, 2400.0, 2400.0);
        case ICAP_UNITS:
            return enumFinish(TWTY_UINT16,
                              {TWUN_INCHES, TWUN_CENTIMETERS, TWUN_PIXELS, TWUN_MILLIMETERS},
                              s.units, TWUN_INCHES);
        case ICAP_PHYSICALWIDTH:
        case ICAP_PHYSICALHEIGHT: {
            // Etappe 8c: Maximalflaeche der gerade gewaehlten Quelle
            // (Flatbed 216x297, Transparency 55x125 mm beim 2480).
            // Bei MSG_GETDEFAULT ist settings_ auf die Defaults
            // (Reflective) getauscht, s.lightPath also der Default.
            double maxW = kMaxWidthMm;
            double maxH = kMaxHeightMm;
            sourceMaxAreaMm(s.lightPath, maxW, maxH);
            const bool width = cap == ICAP_PHYSICALWIDTH;
            const double maxMm = width ? maxW : maxH;
            return oneFinish(TWTY_FIX32,
                             mmToUnitValue(maxMm, wantDefault ? TWUN_INCHES : s.units,
                                           wantDefault ? 300 : (width ? s.xDpi : s.yDpi)),
                             mmToUnitValue(maxMm, TWUN_INCHES, 300));
        }
        case ICAP_SUPPORTEDSIZES:
            return enumFinish(TWTY_UINT16, {TWSS_NONE}, TWSS_NONE, TWSS_NONE);
        case ICAP_PIXELTYPE:
            return enumFinish(TWTY_UINT16, {TWPT_BW, TWPT_GRAY, TWPT_RGB}, s.pixelType, TWPT_RGB);
        case ICAP_BITDEPTH: {
            std::vector<double> values;
            for (TW_UINT16 depth : supportedBitDepths(s.pixelType, s.xferMech)) {
                values.push_back(depth);
            }
            const double def = s.pixelType == TWPT_BW ? 1.0 : 8.0;
            return enumFinish(TWTY_UINT16, values, currentDepthForPixelType(), def);
        }
        case ICAP_BITORDER:
            return enumFinish(TWTY_UINT16, {TWBO_MSBFIRST}, TWBO_MSBFIRST, TWBO_MSBFIRST);
        case ICAP_PIXELFLAVOR:
            return enumFinish(TWTY_UINT16, {TWPF_CHOCOLATE}, TWPF_CHOCOLATE, TWPF_CHOCOLATE);
        case ICAP_PLANARCHUNKY:
            return enumFinish(TWTY_UINT16, {TWPC_CHUNKY}, TWPC_CHUNKY, TWPC_CHUNKY);
        case ICAP_BRIGHTNESS:
            return rangeFinish(TWTY_FIX32, kBrightnessMin, kBrightnessMax, 1.0, 0.0, s.brightness);
        case ICAP_CONTRAST:
            return rangeFinish(TWTY_FIX32, kContrastMin, kContrastMax, 1.0, 0.0, s.contrast);
        case ICAP_GAMMA:
            return rangeFinish(TWTY_FIX32, 0.01, kGammaMax, 0.01, 1.8, s.gamma);
        case ICAP_THRESHOLD:
            return rangeFinish(TWTY_FIX32, 0.0, kThresholdMax, 1.0, 50.0, s.threshold);
        case ICAP_XFERMECH:
            return enumFinish(TWTY_UINT16, {TWSX_NATIVE, TWSX_FILE, TWSX_MEMORY}, s.xferMech,
                              TWSX_MEMORY);
        case ICAP_COMPRESSION:
            return enumFinish(TWTY_UINT16, {TWCP_NONE}, TWCP_NONE, TWCP_NONE);
        case ICAP_IMAGEFILEFORMAT:
            return enumFinish(TWTY_UINT16, {TWFF_BMP}, TWFF_BMP, TWFF_BMP);
        case ICAP_LIGHTPATH:
            // Reflective (Flachbett) immer; Transmissive (TPU) wird
            // angeboten, die Engine prueft das HCFG-Bit beim Scan
            // und lehnt ohne TPU ehrlich ab (Etappe 8a).
            return enumFinish(TWTY_UINT16, {TWLP_REFLECTIVE, TWLP_TRANSMISSIVE}, s.lightPath,
                              TWLP_REFLECTIVE);
        case ICAP_FILMTYPE:
            // Nur Positive/Negative (TWAIN 2.4); Projektion des
            // feineren Engine-Filmtyps, siehe TwainTranslation.
            return enumFinish(TWTY_UINT16, {TWFM_POSITIVE, TWFM_NEGATIVE},
                              twainFilmTypeValue(s.filmType), TWFM_POSITIVE);
        default:
            lastCondition_.store(TWCC_BADCAP);
            if (logger_ != nullptr) {
                logger_->warn("TwainDS.queryCapability",
                              "Unbekannte Capability 0x" +
                                  [&] {
                                      char buf[16] = {};
                                      std::snprintf(buf, sizeof(buf), "%04x", cap);
                                      return std::string(buf);
                                  }());
            }
            return false;
    }
}

} // namespace snapscan::twain
