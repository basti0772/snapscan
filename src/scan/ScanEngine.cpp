#include "snapscan/scan.h"
#include "snapscan/capabilities.h"

#include "snapscan/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <limits>

namespace snapscan {
namespace {

using Clock = std::chrono::steady_clock;

double elapsedSince(Clock::time_point start) {
    return static_cast<double>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
}

ScanErrorInfo scanError(ScanErrorCode code, std::string message,
                        const ProtocolError& protocolError = {}) {
    ScanErrorInfo info;
    info.code = code;
    info.message = std::move(message);
    info.protocol = protocolError;
    return info;
}

ScanErrorInfo mapProtocolError(const std::string& what, const ProtocolError& error) {
    if (error.transportStatus == TransportStatus::DeviceGone ||
        error.transportStatus == TransportStatus::IoError ||
        error.transportStatus == TransportStatus::NotOpen) {
        return scanError(ScanErrorCode::TransportDisconnected,
                         what + " fehlgeschlagen (Verbindung getrennt): " + error.message, error);
    }
    return scanError(ScanErrorCode::ProtocolError,
                     what + " fehlgeschlagen: " + error.message, error);
}

bool transitionAllowed(ScanState from, ScanState to) {
    if (from == to) {
        return true;
    }
    if (to == ScanState::Error) {
        return true;
    }
    if (to == ScanState::Cancelling) {
        return true; // Abbruch ist aus jeder Phase kontrolliert moeglich
    }
    switch (from) {
        case ScanState::Idle:
            return to == ScanState::ConfiguringScan || to == ScanState::WarmingUp;
        case ScanState::WarmingUp:
            return to == ScanState::ConfiguringScan;
        case ScanState::ConfiguringScan:
            return to == ScanState::Calibrating || to == ScanState::ScanStarting;
        case ScanState::Calibrating:
            return to == ScanState::ScanStarting;
        case ScanState::ScanStarting:
            return to == ScanState::ReceivingImage;
        case ScanState::ReceivingImage:
            return to == ScanState::ProcessingImage || to == ScanState::Cancelling;
        case ScanState::ProcessingImage:
            return to == ScanState::ScanFinishing || to == ScanState::Cancelling;
        case ScanState::ScanFinishing:
            return to == ScanState::Completed || to == ScanState::Cancelling;
        case ScanState::Cancelling:
            return to == ScanState::Idle;
        case ScanState::Completed:
            return to == ScanState::Idle || to == ScanState::WarmingUp ||
                   to == ScanState::ConfiguringScan;
        case ScanState::Error:
            return to == ScanState::Idle || to == ScanState::WarmingUp ||
                   to == ScanState::ConfiguringScan;
    }
    return false;
}

ScanErrorInfo validateActualGeometry(const ScannerCapabilities& capabilities,
                                     const ScanParameters& parameters,
                                     std::uint32_t effectiveBitDepth) {
    if (!capabilities.firmwareLoaded) {
        return scanError(ScanErrorCode::ScannerNotReady,
                         "Firmware nicht geladen (HWST & 0x02); zuerst initialisieren");
    }
    if (capabilities.pixelsPerLine == 0 || capabilities.bytesPerLine == 0 ||
        capabilities.lines == 0 || capabilities.opticalResolution == 0) {
        return scanError(ScanErrorCode::CorruptImageData,
                         "INQUIRY meldet leere Scan-Geometrie (pixelsPerLine=" +
                             std::to_string(capabilities.pixelsPerLine) +
                             ", bytesPerLine=" + std::to_string(capabilities.bytesPerLine) +
                             ", lines=" + std::to_string(capabilities.lines) +
                             ", opticalResolution=" +
                             std::to_string(capabilities.opticalResolution) + ")");
    }
    if (effectiveBitDepth == 1) {
        const std::uint32_t packedBytes = (capabilities.pixelsPerLine + 7) / 8;
        if (capabilities.bytesPerLine < packedBytes) {
            return scanError(ScanErrorCode::WrongLineLength,
                             "bytesPerLine kleiner als gepackte 1-Bit-Zeile");
        }
        return scanError(ScanErrorCode::None, "");
    }
    const std::uint32_t bytesPerSample = effectiveBitDepth / 8;
    const std::uint32_t expectedPerPixel = parameters.channels() * bytesPerSample;
    if (capabilities.bytesPerLine % expectedPerPixel != 0) {
        return scanError(ScanErrorCode::WrongLineLength,
                         "bytesPerLine ist nicht durch " +
                             std::to_string(expectedPerPixel) + " teilbar: " +
                             std::to_string(capabilities.bytesPerLine));
    }
    if (capabilities.bytesPerLine / expectedPerPixel < capabilities.pixelsPerLine) {
        return scanError(ScanErrorCode::WrongLineLength,
                         "Kanalbreite kleiner als pixelsPerLine");
    }
    return scanError(ScanErrorCode::None, "");
}

// Effektive Tiefe am Gerät wie SANE set_window(): Lineart immer 1 Bit,
// Vorschau erzwingt beim 2480 (nicht ScanWit2720S) 8 Bit, sonst die
// angeforderte Tiefe (8/16). Gamma-Tabellen, SET-WINDOW-BPP,
// Kalibrier-Binbreite und Bildverarbeitung richten sich danach.
std::uint32_t effectiveBitDepth(const ScanParameters& parameters) {
    if (parameters.mode == ScanMode::Lineart ||
        parameters.mode == ScanMode::HalftoneColour ||
        parameters.mode == ScanMode::HalftoneGreyscale) {
        return 1;
    }
    if (parameters.preview) {
        return 8;
    }
    return parameters.bitDepth;
}

constexpr std::uint64_t kDefaultMaxRawBytes = 768ULL * 1024ULL * 1024ULL;

std::uint64_t rawByteLimit(const ScanOptions& options) {
    return options.maxRawBytes > 0 ? options.maxRawBytes : kDefaultMaxRawBytes;
}

} // namespace

std::string scanStateName(ScanState state) {
    switch (state) {
        case ScanState::Idle: return "Idle";
        case ScanState::ConfiguringScan: return "ConfiguringScan";
        case ScanState::WarmingUp: return "WarmingUp";
        case ScanState::Calibrating: return "Calibrating";
        case ScanState::ScanStarting: return "ScanStarting";
        case ScanState::Scanning: return "Scanning";
        case ScanState::ReceivingImage: return "ReceivingImage";
        case ScanState::ProcessingImage: return "ProcessingImage";
        case ScanState::ScanFinishing: return "ScanFinishing";
        case ScanState::Completed: return "Completed";
        case ScanState::Cancelling: return "Cancelling";
        case ScanState::Error: return "Error";
    }
    return "Unknown";
}

std::string scanErrorCodeName(ScanErrorCode code) {
    switch (code) {
        case ScanErrorCode::None: return "None";
        case ScanErrorCode::InvalidParameters: return "InvalidParameters";
        case ScanErrorCode::UnsupportedParameter: return "UnsupportedParameter";
        case ScanErrorCode::ScannerNotReady: return "ScannerNotReady";
        case ScanErrorCode::CalibrationFailed: return "CalibrationFailed";
        case ScanErrorCode::WarmupTimeout: return "WarmupTimeout";
        case ScanErrorCode::ProtocolError: return "ProtocolError";
        case ScanErrorCode::TransportDisconnected: return "TransportDisconnected";
        case ScanErrorCode::IncompleteImage: return "IncompleteImage";
        case ScanErrorCode::WrongLineLength: return "WrongLineLength";
        case ScanErrorCode::CorruptImageData: return "CorruptImageData";
        case ScanErrorCode::Cancelled: return "Cancelled";
    }
    return "Unknown";
}

ScannerCapabilities capabilitiesFromInquiry(const InquiryData& inquiry) {
    ScannerCapabilities capabilities;
    capabilities.firmwareLoaded = inquiry.firmwareLoaded;
    capabilities.opticalResolution = inquiry.opticalResolution;
    capabilities.pixelsPerLine = inquiry.pixelsPerLine;
    capabilities.bytesPerLine = inquiry.bytesPerLine;
    const std::uint32_t rawLines = inquiry.lines;
    capabilities.lines = rawLines > inquiry.chromaLines
                             ? rawLines - inquiry.chromaLines
                             : 0;
    for (int i = 0; i < 3; ++i) {
        capabilities.chromaOffset[i] = inquiry.chromaOffset[i];
    }
    capabilities.chromaLines = inquiry.chromaLines;
    capabilities.hardwareConfig = inquiry.hardwareConfig;
    capabilities.epsonHardwareConfig = inquiry.epsonHardwareConfig;
    // Etappe 8a: TPU-Anwesenheit/Bereich exakt nach SANE ableiten
    // (HCFG_TPO Byte 37; 2580-Umschaltung ueber Epson-HCFG Byte 138).
    capabilities.transparencyPresent =
        transparencyPresentFromConfig(inquiry.hardwareConfig);
    capabilities.adfPresent = adfPresentFromConfig(inquiry.hardwareConfig);
    double tpoWidthMm = 0.0;
    double tpoHeightMm = 0.0;
    if (transparencyRangeFromConfig(inquiry.hardwareConfig, inquiry.epsonHardwareConfig,
                                    tpoWidthMm, tpoHeightMm)) {
        capabilities.transparencyMaxWidthMm = tpoWidthMm;
        capabilities.transparencyMaxHeightMm = tpoHeightMm;
    }
    capabilities.millisecondsPerLine = inquiry.millisecondsPerLine;
    // Statische Fähigkeitsliste aus der zentralen Tabelle (Etappe 6);
    // die INQUIRY liefert nur die Ist-Geometrie dieses Scans.
    capabilities.resolutionsDpi = engineResolutions();
    capabilities.maxWidthMm = capabilityTable2480().maxWidthMm;
    capabilities.maxHeightMm = capabilityTable2480().maxHeightMm;
    return capabilities;
}

ParameterValidation validateScanParameters(const ScanParameters& parameters) {
    ParameterValidation result;
    auto fail = [&](ScanErrorCode code, std::string message) {
        result.code = code;
        result.message = std::move(message);
        return result;
    };
    const auto finiteOrUnset = [](double v) { return v < 0.0 || std::isfinite(v); };
    if (!std::isfinite(parameters.xMm) || !std::isfinite(parameters.yMm) ||
        !std::isfinite(parameters.widthMm) || !std::isfinite(parameters.heightMm) ||
        !std::isfinite(parameters.gamma) || !finiteOrUnset(parameters.gammaR) ||
        !finiteOrUnset(parameters.gammaG) || !finiteOrUnset(parameters.gammaB)) {
        return fail(ScanErrorCode::InvalidParameters, "Geometrie/Gamma ist keine endliche Zahl");
    }
    if (parameters.horizontalDpi != parameters.verticalDpi) {
        return fail(ScanErrorCode::UnsupportedParameter,
                    "Horizontale und vertikale Aufloesung muessen gleich sein (SANE res); "
                    "asymmetrische X/Y-Aufloesungen sind protokollseitig nicht belegt");
    }
    // Auflösung gegen die zentrale Capability-Tabelle: nur die in
    // resolutions_2400 (SANE, PERFECTION2480) gelisteten und von der
    // Engine implementierten Stufen. 800/1600 (nur 1670/3490) und
    // 4800 (nur Micro-Step-Marketing fuer Y) werden ehrlich abgelehnt,
    // nicht interpoliert oder still ersetzt.
    const ResolutionCapability* resolution = findResolutionCapability(parameters.horizontalDpi);
    if (resolution == nullptr || resolution->kind != ResolutionKind::SaneStep ||
        !resolution->engineImplemented) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Aufloesung " + std::to_string(parameters.horizontalDpi) +
                        " dpi ist fuer den Perfection 2480 nicht gelistet/implementiert "
                        "(SANE-Liste: 50/75/100/150/200/300/400/600/1200/2400; "
                        "800/1600/4800 sind nicht belegt)");
    }
    const ModeCapability* modeCapability = findModeCapability(parameters.mode);
    if (modeCapability == nullptr || !modeCapability->engineImplemented) {
        return fail(ScanErrorCode::UnsupportedParameter,
                    std::string("Scanmodus ") +
                        (modeCapability != nullptr ? modeCapability->name : "unbekannt") +
                        " wird von dieser Engine nicht unterstuetzt "
                        "(Halftone braucht Dither-Matrizen; nur Colour/Greyscale/Lineart)");
    }
    if (!modeSupportsBitDepth(parameters.mode, parameters.bitDepth)) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Bit-Tiefe " + std::to_string(parameters.bitDepth) +
                        " ist fuer diesen Modus nicht vorgesehen (Colour/Greyscale: 8 oder 16; "
                        "Lineart: 1)");
    }
    // Etappe 8a: Quelle gegen die zentrale Tabelle. Flatbed und
    // Transparency sind implementiert (TPU-Anwesenheit prueft die Engine
    // gegen die INQUIRY-Vorprobe); ADF bleibt ehrlich abgelehnt.
    const SourceCapability* sourceCapability = findSourceCapability(parameters.source);
    if (sourceCapability == nullptr || !sourceCapability->engineImplemented) {
        return fail(ScanErrorCode::UnsupportedParameter,
                    std::string("Scan-Quelle ") +
                        (sourceCapability != nullptr ? sourceCapability->name : "unbekannt") +
                        " wird von dieser Engine nicht unterstuetzt "
                        "(ADF ist am 2480 nicht vorgesehen; Flatbed/Transparency sind es)");
    }
    // Filmtyp: nur mit Transparency sinnvoll. Die Negativ-
    // Verarbeitung ist Software (Etappe 8b) und laeuft hostseitig
    // auf den Transparency-Rohdaten; das Geraet bekommt unveraendert
    // das Transparency-Kommando. Rohdaten bleiben jederzeit ueber
    // filmProcessing=false ausgebbar.
    const FilmTypeCapability* filmCapability = findFilmTypeCapability(parameters.filmType);
    if (filmCapability == nullptr) {
        return fail(ScanErrorCode::InvalidParameters, "Unbekannter Filmtyp");
    }
    if (parameters.source != ScanSource::Transparency &&
        parameters.filmType != FilmType::PositiveFilm) {
        return fail(ScanErrorCode::UnsupportedParameter,
                    "Filmtypen (Negativ/Positivfilm) sind nur mit der "
                    "Transparency-Quelle sinnvoll, nicht auf Flatbed");
    }
    if (!filmCapability->processingImplemented) {
        return fail(ScanErrorCode::UnsupportedParameter,
                    std::string("Filmverarbeitung fuer '") + filmCapability->name +
                        "' ist nicht implementiert");
    }
    if (parameters.filmType == FilmType::ColourNegative &&
        parameters.mode != ScanMode::Colour) {
        return fail(ScanErrorCode::UnsupportedParameter,
                    "ColourNegative verlangt den Farbmodus (RGB); fuer "
                    "Graustufen BWNegative oder Rohdaten verwenden");
    }
    if (parameters.filmProcessing && parameters.filmType != FilmType::PositiveFilm &&
        parameters.filmBaseMode == FilmBaseMode::Manual && parameters.bitDepth != 1) {
        const std::uint32_t maxSample = parameters.bitDepth == 16 ? 65535U : 255U;
        if (!parameters.hasFilmBase) {
            return fail(ScanErrorCode::InvalidParameters,
                        "Manuelle Filmbasis verlangt filmBase je Kanal "
                        "(1.." +
                            std::to_string(maxSample) + ")");
        }
        for (std::uint32_t ch = 0; ch < parameters.channels(); ++ch) {
            if (parameters.filmBase[ch] == 0 || parameters.filmBase[ch] > maxSample) {
                return fail(ScanErrorCode::InvalidParameters,
                            "Manuelle Filmbasis Kanal " + std::to_string(ch) +
                                " ausserhalb 1.." + std::to_string(maxSample));
            }
        }
    }
    if (parameters.xMm < 0.0 || parameters.yMm < 0.0 ||
        parameters.widthMm <= 0.0 || parameters.heightMm <= 0.0) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Ungueltige Scanflaeche (Start/Breite/Hoehe)");
    }
    const ScannerCapabilityTable& table = capabilityTable2480();
    constexpr double kEpsilon = 1e-9;
    const double sourceMaxWidthMm = sourceCapability->maxWidthMm;
    const double sourceMaxHeightMm = sourceCapability->maxHeightMm;
    if (parameters.xMm + parameters.widthMm > sourceMaxWidthMm + kEpsilon ||
        parameters.yMm + parameters.heightMm > sourceMaxHeightMm + kEpsilon) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Scanflaeche ausserhalb der Maximalflaeche dieser Quelle (" +
                        std::to_string(static_cast<long long>(sourceMaxWidthMm)) + " x " +
                        std::to_string(static_cast<long long>(sourceMaxHeightMm)) + " mm)");
    }
    const ParameterRanges& ranges = table.ranges;
    if (parameters.brightness < ranges.brightnessMinPercent ||
        parameters.brightness > ranges.brightnessMaxPercent) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Helligkeit ausserhalb -400..400 Prozent");
    }
    if (parameters.contrast < ranges.contrastMinPercent ||
        parameters.contrast > ranges.contrastMaxPercent) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Kontrast ausserhalb -100..400 Prozent");
    }
    if (parameters.gamma <= 0.0 || parameters.gamma > ranges.gammaMax) {
        return fail(ScanErrorCode::InvalidParameters, "Gamma ausserhalb (0, 4]");
    }
    const auto channelGammaOk = [&ranges](double g) {
        return g < 0.0 || (g > 0.0 && g <= ranges.gammaMax);
    };
    if (!channelGammaOk(parameters.gammaR) || !channelGammaOk(parameters.gammaG) ||
        !channelGammaOk(parameters.gammaB)) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Kanal-Gamma ausserhalb (0, 4] (negativ = Standard-Gamma)");
    }
    if (parameters.threshold < ranges.thresholdMinPercent ||
        parameters.threshold > ranges.thresholdMaxPercent) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Threshold ausserhalb 0..100 Prozent");
    }
    const double dotsPerMm = static_cast<double>(parameters.horizontalDpi) / 25.4;
    if (parameters.widthMm * dotsPerMm < 1.0 || parameters.heightMm * dotsPerMm < 1.0) {
        return fail(ScanErrorCode::InvalidParameters,
                    "Scanflaeche ist kleiner als ein Pixel");
    }
    return result;
}

std::vector<std::uint8_t> buildGammaTable8(double gamma, int brightness, int contrast,
                                           std::uint32_t bpp) {
    if (gamma <= 0.0 || bpp == 0 || bpp > 20) {
        return {};
    }
    const std::size_t length = static_cast<std::size_t>(1ULL << bpp);
    const double maxValue = static_cast<double>(length - 1);
    const double mid = maxValue / 2.0;
    const double inverseGamma = 1.0 / gamma;
    std::vector<std::uint8_t> table(length, 0);
    for (std::size_t i = 0; i < length; ++i) {
        double value = (static_cast<double>(i) - mid) * (1.0 + contrast / 100.0) +
                       (1.0 + brightness / 100.0) * mid;
        value = std::clamp(value, 0.0, maxValue);
        const double scaled = 255.0 * std::pow(value / maxValue, inverseGamma) + 0.5;
        table[i] = static_cast<std::uint8_t>(std::clamp(scaled, 0.0, 255.0));
    }
    return table;
}

std::vector<std::uint8_t> buildGammaTable16Bytes(double gamma, int brightness, int contrast,
                                                 std::uint32_t bpp) {
    // SANE gamma_n() GAMMA_16BIT-Zweig (snapscan.c): (1<<bpp) Eintraege,
    // je 16 Bit little-endian (low,high) in der SEND-Folge.
    if (!(gamma > 0.0) || bpp == 0 || bpp > 20) {
        return {};
    }
    const std::size_t length = static_cast<std::size_t>(1ULL << bpp);
    const double maxValue = static_cast<double>(length - 1);
    const double mid = maxValue / 2.0;
    const double inverseGamma = 1.0 / gamma;
    std::vector<std::uint8_t> table(length * 2, 0);
    for (std::size_t i = 0; i < length; ++i) {
        double value = (static_cast<double>(i) - mid) * (1.0 + contrast / 100.0) +
                       (1.0 + brightness / 100.0) * mid;
        value = std::clamp(value, 0.0, maxValue);
        const double scaled = 65535.0 * std::pow(value / maxValue, inverseGamma) + 0.5;
        const auto x = static_cast<std::uint16_t>(std::clamp(scaled, 0.0, 65535.0));
        table[2 * i] = static_cast<std::uint8_t>(x & 0xff);
        table[2 * i + 1] = static_cast<std::uint8_t>((x >> 8) & 0xff);
    }
    return table;
}

ScanEngine::ScanEngine(IScannerTransport& transport, SnapScanProtocol& protocol, Logger* logger)
    : transport_(transport), protocol_(protocol), logger_(logger) {}

bool ScanEngine::transitionTo(ScanState next, const std::string& reason) {
    if (!transitionAllowed(state_, next)) {
        if (logger_) {
            logger_->error("ScanStateMachine",
                           "Ungueltiger Uebergang " + scanStateName(state_) + " -> " +
                               scanStateName(next) +
                               (reason.empty() ? "" : " (" + reason + ")"));
        }
        return false;
    }
    if (next != state_) {
        state_ = next;
        if (logger_) {
            logger_->info("ScanStateMachine", scanStateName(next) +
                                                  (reason.empty() ? "" : " (" + reason + ")"));
        }
    }
    return true;
}

bool ScanEngine::cancelled(const ScanOptions& options) const {
    return options.cancelFlag != nullptr && options.cancelFlag->load();
}

void ScanEngine::setState(ScanState next, const std::string& reason,
                          const ScanCallbacks& callbacks) {
    const ScanState previous = state_;
    if (transitionTo(next, reason) && callbacks.onStateChanged && next != previous) {
        callbacks.onStateChanged(next, reason);
    }
}

void ScanEngine::reportProgress(const ScanCallbacks& callbacks,
                                const ScanProgress& progress) const {
    if (callbacks.onProgress) {
        callbacks.onProgress(progress);
    }
}

ScanResult ScanEngine::fail(ScanResult& result, const ScanCallbacks& callbacks,
                            ScanErrorCode code, std::string message,
                            const ProtocolError& protocolError) {
    ScanErrorInfo info = scanError(code, std::move(message), protocolError);
    result.error = info;
    result.message = info.message;
    result.ok = false;
    result.cancelled = code == ScanErrorCode::Cancelled;
    (void)transitionTo(ScanState::Error, info.message);
    if (callbacks.onError) {
        callbacks.onError(info);
    }
    result.state = state_;
    return result;
}

void ScanEngine::finishDeviceInteraction(bool& unitReserved, std::uint32_t waitTimeoutMs) {
    if (unitReserved) {
        const auto released = protocol_.releaseUnit();
        if (!released.ok() && logger_) {
            logger_->warn("ScanEngine", "RELEASE UNIT fehlgeschlagen: " +
                                             released.error.message);
        }
        unitReserved = false;
    }
    if (waitTimeoutMs > 0) {
        const auto ready = protocol_.waitReady(waitTimeoutMs);
        if (!ready.ok() && logger_) {
            logger_->warn("ScanEngine", "Warten auf Bereitschaft nach Scan fehlgeschlagen: " +
                                             ready.error.message);
        }
    }
}

ScanErrorInfo ScanEngine::downloadGammaTables(const ScanParameters& parameters,
                                              const ScanCallbacks& callbacks) {
    (void)callbacks;
    // Perfection 2480: Sensor-Bits pss->bpp = 14 (SANE inquiry()). Die
    // 8-Bit-Ausgabe nutzt 14-Bit-Tabellen (16384 Eintraege, DTCQ
    // RED14/GREEN14/BLUE14/GRAY14 = 0x96/0x97/0x98/0x95); die 16-Bit-
    // Ausgabe nutzt 16-Bit-Daten (DTCQ *_14_16BIT = 0xa6/0xa7/0xa8/0xa5,
    // snapscan.c download_gamma_tables(), Zweig bpp==14 && bpp_scan==16).
    // Helligkeit/Kontrast wirken wie in SANE nur ueber diese Tabellen.
    // Neutrale Einstellung (0/0/1.8) ist eine echte Tabelle, keine
    // Doppelkorrektur: Es wird nichts zusaetzlich hostseitig verrechnet.
    const std::uint32_t effectiveDepth = effectiveBitDepth(parameters);
    const bool sixteenBit = effectiveDepth == 16;
    const auto buildTable = [&](double gamma) {
        return sixteenBit
                   ? buildGammaTable16Bytes(gamma, parameters.brightness, parameters.contrast, 14)
                   : buildGammaTable8(gamma, parameters.brightness, parameters.contrast, 14);
    };
    struct Target {
        std::uint8_t qualifier;
        const char* name;
        double gamma;
    };
    std::vector<Target> targets;
    if (parameters.mode == ScanMode::Colour) {
        const double gr = parameters.gammaR >= 0.0 ? parameters.gammaR : parameters.gamma;
        const double gg = parameters.gammaG >= 0.0 ? parameters.gammaG : parameters.gamma;
        const double gb = parameters.gammaB >= 0.0 ? parameters.gammaB : parameters.gamma;
        if (sixteenBit) {
            targets = {{0xa6, "Gamma R (16 Bit)", gr}, {0xa7, "Gamma G (16 Bit)", gg}, {0xa8, "Gamma B (16 Bit)", gb}};
        } else {
            targets = {{0x96, "Gamma R", gr}, {0x97, "Gamma G", gg}, {0x98, "Gamma B", gb}};
        }
    } else {
        targets = {{static_cast<std::uint8_t>(sixteenBit ? 0xa5 : 0x95),
                    sixteenBit ? "Gamma Grau (16 Bit)" : "Gamma Grau", parameters.gamma}};
    }
    std::size_t tableBytes = 0;
    for (const Target& target : targets) {
        const std::vector<std::uint8_t> table = buildTable(target.gamma);
        if (table.empty()) {
            return scanError(ScanErrorCode::InvalidParameters, "Gamma-Tabelle konnte nicht gebaut werden");
        }
        tableBytes = table.size();
        const auto sent = protocol_.sendData(0x03, target.qualifier, table);
        if (!sent.ok()) {
            return mapProtocolError(target.name, sent.error);
        }
    }
    if (logger_) {
        logger_->info("ScanEngine", "Gamma-Tabellen heruntergeladen (" +
                                         std::to_string(tableBytes) + " Byte je Tabelle, " +
                                         std::to_string(targets.size()) + " Tabelle(n), Tiefe " +
                                         std::to_string(effectiveDepth) + " Bit)");
    }
    return scanError(ScanErrorCode::None, "");
}

ScanErrorInfo ScanEngine::calibrateEpson(const ScanParameters& parameters,
                                         const ScannerCapabilities& capabilities,
                                         const ScanOptions& options,
                                         const ScanCallbacks& callbacks, double& elapsedMs,
                                         double totalStartMs) {
    const auto started = Clock::now();
    elapsedMs = 0.0;
    // Exakt SANE calibrate_epson() (snapscan-scsi.c) fuer den 2480:
    // pixels_per_line = actual_res * 17/4, Mittelung je Bin,
    // Ruecksendung als Differenzen (R/G/B interleaved), auf 256
    // aufgerundete Laenge. Pass 1 (Weisspegel): READ/SEND 0x82, 48
    // Zeilen - immer. Pass 2 (Schwarzpegel): READ/SEND 0x89, 128
    // Zeilen - nur bei Transparency (SANE: "pass 1 is for black level
    // calibration of transparency adaptor"). Flatbed-Kalibrierung wird
    // nie fuer Transparency wiederverwendet und umgekehrt.
    const std::uint32_t optical = capabilities.opticalResolution;
    const std::uint32_t pixelsPerLineCal = optical * 17U / 4U;
    if (pixelsPerLineCal == 0) {
        return scanError(ScanErrorCode::CalibrationFailed,
                         "Kalibrierung nicht moeglich: optische Aufloesung unbekannt");
    }
    std::uint64_t numBins = pixelsPerLineCal;
    if (parameters.mode == ScanMode::Colour) {
        numBins *= 3;
    }
    if (parameters.horizontalDpi >= optical) {
        numBins *= 2;
    }
    // SANE calibrate_epson(): im 16-Bit-Modus zwei Byte je Bin
    // (low,high); Mittelung danach zusaetzlich durch 64.
    const std::size_t bytesPerBin = effectiveBitDepth(parameters) == 16 ? 2U : 1U;
    constexpr std::uint32_t kCalLines = 48;
    const std::size_t chunkBase = static_cast<std::size_t>(pixelsPerLineCal) * 3U * 4U;
    std::size_t loopInc = numBins == 0
                              ? 1
                              : chunkBase / (static_cast<std::size_t>(numBins) * bytesPerBin);
    if (loopInc == 0) {
        loopInc = 1;
    }
    std::vector<long long> bins(static_cast<std::size_t>(numBins), 0);
    std::vector<std::uint8_t> buffer(chunkBase, 0);
    // SANE-passfolge: 0x82/48 Zeilen immer; 0x89/128 Zeilen nur TPO.
    struct CalPass {
        std::uint8_t dtc;
        std::uint32_t lines;
    };
    std::vector<CalPass> passes{{0x82, kCalLines}};
    if (parameters.source == ScanSource::Transparency) {
        passes.push_back({0x89, 128});
    }
    std::uint32_t totalCalLines = 0;
    for (const CalPass& p : passes) {
        totalCalLines += p.lines;
    }
    std::uint32_t completedLines = 0;
    for (const CalPass pass : passes) {
        const std::uint32_t calLines = pass.lines;
        std::fill(bins.begin(), bins.end(), 0);
    std::uint32_t linesDone = 0;
    while (linesDone < calLines) {
        if (cancelled(options)) {
            elapsedMs = elapsedSince(started);
            return scanError(ScanErrorCode::Cancelled, "Kalibrierung abgebrochen");
        }
        const std::uint32_t chunkLines =
            std::min<std::uint32_t>(static_cast<std::uint32_t>(loopInc), calLines - linesDone);
        const std::size_t chunkBytes =
            static_cast<std::size_t>(chunkLines) * static_cast<std::size_t>(numBins) * bytesPerBin;
        if (buffer.size() < chunkBytes) {
            buffer.resize(chunkBytes);
        }
        const auto read = protocol_.readData(pass.dtc, static_cast<std::uint8_t>(calLines),
                                             std::span<std::uint8_t>(buffer.data(), chunkBytes));
        if (!read.ok() || read.bytesRead != chunkBytes) {
            elapsedMs = elapsedSince(started);
            if (read.ok()) {
                return scanError(ScanErrorCode::CalibrationFailed,
                                 "Kalibrier-READ lieferte " + std::to_string(read.bytesRead) +
                                     " statt " + std::to_string(chunkBytes) + " Byte");
            }
            ScanErrorInfo info = mapProtocolError("Kalibrier-READ", read.error);
            info.code = info.code == ScanErrorCode::TransportDisconnected
                            ? ScanErrorCode::TransportDisconnected
                            : ScanErrorCode::CalibrationFailed;
            if (info.code == ScanErrorCode::CalibrationFailed) {
                info.message = "Kalibrierung fehlgeschlagen: " + read.error.message;
            }
            return info;
        }
        // Wie SANE: je gelesener Zeile die Bin-Werte zeilenweise
        // aufaddieren (nicht flach ueber den gesamten Chunk!). Im
        // 16-Bit-Modus je Bin low + high*256 (SANE-Zeilen 1450-1460).
        for (std::uint32_t line = 0; line < chunkLines; ++line) {
            const std::uint8_t* lineData =
                buffer.data() + static_cast<std::size_t>(line) *
                                    static_cast<std::size_t>(numBins) * bytesPerBin;
            if (bytesPerBin == 2) {
                for (std::size_t k = 0; k < static_cast<std::size_t>(numBins); ++k) {
                    bins[k] += static_cast<long long>(lineData[2 * k]) +
                               static_cast<long long>(lineData[2 * k + 1]) * 256;
                }
            } else {
                for (std::size_t k = 0; k < static_cast<std::size_t>(numBins); ++k) {
                    bins[k] += lineData[k];
                }
            }
        }
        linesDone += chunkLines;
        ScanProgress progress;
        progress.phase = ScanState::Calibrating;
        progress.fraction =
            totalCalLines > 0
                ? static_cast<double>(completedLines + linesDone) / totalCalLines
                : 0.0;
        progress.linesReceived = completedLines + linesDone;
        progress.linesTotal = totalCalLines;
        progress.elapsedMilliseconds = totalStartMs + elapsedSince(started);
        reportProgress(callbacks, progress);
        if (logger_) {
            logger_->info("ScanEngine", "Kalibrierung: " + std::to_string(linesDone) + "/" +
                                             std::to_string(kCalLines) + " Zeilen gelesen");
        }
    }
    for (long long& bin : bins) {
        bin /= static_cast<long long>(calLines);
        if (bytesPerBin == 2) {
            bin /= 64; // SANE: auch durch 64 fuer 16-Bit-Bins teilen
        }
    }
    std::vector<std::uint8_t> payload;
    payload.reserve(static_cast<std::size_t>(numBins));
    if (parameters.mode == ScanMode::Colour) {
        long long prevR = 0, prevG = 0, prevB = 0;
        const std::size_t perChannel = static_cast<std::size_t>(numBins / 3);
        for (std::size_t k = 0; k < perChannel; ++k) {
            payload.push_back(static_cast<std::uint8_t>(bins[k] - prevR));
            prevR = bins[k];
            payload.push_back(static_cast<std::uint8_t>(bins[k + perChannel] - prevG));
            prevG = bins[k + perChannel];
            payload.push_back(static_cast<std::uint8_t>(bins[k + 2 * perChannel] - prevB));
            prevB = bins[k + 2 * perChannel];
        }
    } else {
        long long prev = 0;
        for (std::size_t k = 0; k < bins.size(); ++k) {
            payload.push_back(static_cast<std::uint8_t>(bins[k] - prev));
            prev = bins[k];
        }
    }
    const std::size_t transferLength =
        (static_cast<std::size_t>(numBins) + 0xffU) & ~static_cast<std::size_t>(0xffU);
    payload.resize(transferLength, 0); // SANE laesst den Rest undefiniert; hier Nullen.
    if (cancelled(options)) {
        elapsedMs = elapsedSince(started);
        return scanError(ScanErrorCode::Cancelled, "Kalibrierung abgebrochen");
    }
    const auto sent = protocol_.sendData(pass.dtc, 0, payload);
    elapsedMs = elapsedSince(started);
    if (!sent.ok()) {
        ScanErrorInfo info = mapProtocolError("Kalibrier-Ruecksendung", sent.error);
        if (info.code != ScanErrorCode::TransportDisconnected) {
            info.code = ScanErrorCode::CalibrationFailed;
            info.message = "Kalibrierung fehlgeschlagen (Ruecksendung): " + sent.error.message;
        }
        return info;
    }
    if (logger_) {
        logger_->info("ScanEngine",
                      std::string("Kalibrierpass dtc=0x") +
                          (pass.dtc == 0x89 ? "89 (Schwarzpegel/TPO)" : "82 (Weisspegel)") +
                          " abgeschlossen (" + std::to_string(payload.size()) +
                          " Byte gesendet, " + std::to_string(calLines) + " Zeilen)");
    }
    completedLines += calLines;
    } // for passes
    return scanError(ScanErrorCode::None, "");
}

ScanErrorInfo ScanEngine::measureTransferRate(const ScannerCapabilities& capabilities,
                                              const ScanCallbacks& callbacks) {
    (void)callbacks;
    if (capabilities.bytesPerLine == 0) {
        return scanError(ScanErrorCode::WrongLineLength, "bytesPerLine ist 0");
    }
    auto readTransferTime = [&](std::size_t expected) {
        std::vector<std::uint8_t> discard(expected, 0);
        const auto read = protocol_.readData(0x80, 1, discard);
        if (!read.ok() || read.bytesRead != expected) {
            if (read.ok()) {
                return scanError(ScanErrorCode::ProtocolError,
                                 "Transferzeit-READ lieferte " +
                                     std::to_string(read.bytesRead) + " statt " +
                                     std::to_string(expected) + " Byte");
            }
            return mapProtocolError("Transferzeit-READ", read.error);
        }
        return scanError(ScanErrorCode::None, "");
    };
    // SANE measure_transfer_rate(): HCFG_RB (0x10) = Ringpuffer.
    if ((capabilities.hardwareConfig & 0x10) != 0) {
        const std::size_t expected =
            capabilities.bytesPerLine > 0xfff0
                ? 0xfff0
                : (0xfff0 / capabilities.bytesPerLine) * capabilities.bytesPerLine;
        if (auto error = readTransferTime(expected); !error.ok()) {
            return error;
        }
        if (auto error = readTransferTime(0); !error.ok()) {
            return error;
        }
    } else {
        std::size_t expected = capabilities.bytesPerLine;
        if (expected % 128 != 0) {
            expected = (expected / 128 + 1) * 128;
        }
        if (auto error = readTransferTime(expected); !error.ok()) {
            return error;
        }
    }
    return readTransferTime(0);
}

ScanResult ScanEngine::scan(const ScanParameters& parameters, const ScanOptions& options,
                            const ScanCallbacks& callbacks) {
    ScanResult result;
    result.requested = parameters;
    const auto totalStarted = Clock::now();
    auto finishTotal = [&]() {
        result.totalMilliseconds = elapsedSince(totalStarted);
        result.state = state_;
        return result;
    };
    // Neuer Lauf aus jedem stabilen Endzustand (Idle/Completed/Error).
    state_ = ScanState::Idle;
    bool unitReserved = false;

    auto failNow = [&](const ScanErrorInfo& info) -> ScanResult {
        result.error = info;
        result.message = info.message;
        result.ok = false;
        result.cancelled = info.code == ScanErrorCode::Cancelled;
        if (callbacks.onError) {
            callbacks.onError(info);
        }
        if (result.cancelled) {
            setState(ScanState::Cancelling, "Abbruch", callbacks);
            finishDeviceInteraction(unitReserved, options.finishTimeoutMilliseconds);
            setState(ScanState::Idle, "Nach Abbruch erneut bereit", callbacks);
        } else {
            finishDeviceInteraction(unitReserved, 0);
            (void)transitionTo(ScanState::Error, info.message);
        }
        if (logger_) {
            logger_->error("ScanEngine", scanErrorCodeName(info.code) + ": " + info.message);
        }
        return finishTotal();
    };

    const ParameterValidation validation = validateScanParameters(parameters);
    if (!validation.ok()) {
        return failNow(scanError(validation.code, validation.message));
    }
    if (cancelled(options)) {
        return failNow(scanError(ScanErrorCode::Cancelled, "Scan vor Beginn abgebrochen"));
    }
    // Groessenplanung vor jedem Geraetezugriff/Allokation (Etappe 6):
    // 64-Bit-Rechnung + Obergrenze gegen unbeabsichtigte Riesenpuffer.
    {
        const ScanSizePlan plan = planScanSize(parameters, rawByteLimit(options));
        if (!plan.ok) {
            return failNow(scanError(ScanErrorCode::UnsupportedParameter, plan.message));
        }
    }
    if (!transport_.isOpen()) {
        ProtocolError protocolError;
        protocolError.status = ProtocolStatus::TransportError;
        protocolError.transportStatus = TransportStatus::NotOpen;
        protocolError.operation = "SCAN";
        protocolError.message = "Transport ist nicht geoeffnet";
        return failNow(scanError(ScanErrorCode::TransportDisconnected,
                                 "Transport ist nicht geoeffnet", protocolError));
    }

    // Vorprobe wie bei der Initialisierung: ohne geladene Firmware
    // keine weiteren Kommandos an den Bootloader schicken.
    {
        const auto inquiry = protocol_.inquiry(120);
        if (!inquiry.ok()) {
            return failNow(mapProtocolError("INQUIRY (Vorprobe)", inquiry.error));
        }
        if (inquiry.data.firmwareRequired) {
            return failNow(scanError(ScanErrorCode::ScannerNotReady,
                                     "Firmware nicht geladen (HWST & 0x02); "
                                     "zuerst mit --initialize initialisieren"));
        }
        if (inquiry.data.vendor != "EPSON") {
            return failNow(scanError(ScanErrorCode::ProtocolError,
                                     "Nicht unterstuetzter Scanner (vendor=\"" +
                                         inquiry.data.vendor + "\")"));
        }
        result.capabilities = capabilitiesFromInquiry(inquiry.data);
    }

    // Etappe 8a: Transparency nur mit erkannter Durchlichteinheit
    // (INQUIRY-HCFG Bit 0x20, SANE HCFG_TPO). Fruehe, klare Ablehnung
    // vor Warm-up/SET WINDOW - es wird nie gegen die falsche Lampe
    // gearbeitet. Die 120-Byte-Vorprobe kennt Byte 138 noch nicht;
    // die verbindliche Bereichspruefung erfolgt nach SET WINDOW.
    if (parameters.source == ScanSource::Transparency &&
        !result.capabilities.transparencyPresent) {
        return failNow(scanError(ScanErrorCode::UnsupportedParameter,
                                 "Durchlichteinheit (Transparency Adapter) nicht erkannt: "
                                 "INQUIRY-HCFG (Byte 37) Bit 0x20 fehlt - Scan abgebrochen, "
                                 "Flatbed bleibt nutzbar"));
    }

    // Lampen-Aufwaermphase (begrenzt durch warmupTimeout).
    setState(ScanState::WarmingUp, "Lampen-/Bereitschaftspruefung", callbacks);
    {
        const auto phaseStarted = Clock::now();
        const auto ready = protocol_.waitReady(options.warmupTimeoutMilliseconds);
        result.warmupMilliseconds = elapsedSince(phaseStarted);
        if (cancelled(options)) {
            return failNow(scanError(ScanErrorCode::Cancelled, "Scan in Aufwaermphase abgebrochen"));
        }
        if (!ready.ok()) {
            if (ready.error.status == ProtocolStatus::Busy ||
                ready.error.status == ProtocolStatus::ScannerNotReady ||
                ready.error.status == ProtocolStatus::CheckCondition ||
                ready.error.status == ProtocolStatus::Timeout) {
                return failNow(scanError(
                    ScanErrorCode::WarmupTimeout,
                    "Scanner wurde nicht bereit (Aufwaermphase): " + ready.error.message,
                    ready.error));
            }
            return failNow(mapProtocolError("Bereitschaft (TEST UNIT READY)", ready.error));
        }
    }

    // Konfiguration: RESERVE, SET WINDOW (Busy mit begrenzter Wiederholung
    // nach Aufwaerm-Wartezeit wie SANE), INQUIRY 139.
    setState(ScanState::ConfiguringScan, "SET WINDOW vorbereiten", callbacks);
    ScannerCapabilities capabilities;
    {
        const auto phaseStarted = Clock::now();
        const auto reserved = protocol_.reserveUnit();
        unitReserved = true; // RELEASE wird auch nach Reserve-Fehler versucht (SANE-Abbruchpfad)
        if (!reserved.ok() && logger_) {
            logger_->warn("ScanEngine", "RESERVE UNIT meldete einen Fehler (SANE ignoriert "
                                        "das): " +
                                            reserved.error.message);
        }
        constexpr double kInPerMm = 0.03937; // SANE IN_PER_MM
        const std::uint32_t dpi = parameters.horizontalDpi;
        const std::uint32_t posFactor = dpi > 1200 ? 2400 : 1200; // 2480-Regel
        auto toUnits = [&](double mm) {
            return static_cast<std::uint32_t>(static_cast<double>(posFactor) * kInPerMm * mm);
        };
        std::uint32_t tlx = toUnits(parameters.xMm);
        std::uint32_t tly = toUnits(parameters.yMm);
        const std::uint32_t brx = toUnits(parameters.xMm + parameters.widthMm);
        const std::uint32_t bry = toUnits(parameters.yMm + parameters.heightMm);
        if (brx <= tlx) {
            tlx = brx >= 75 ? brx - 75 : 0;
        }
        if (bry <= tly) {
            tly = bry >= 75 ? bry - 75 : 0;
        }
        WindowDescriptor descriptor;
        descriptor.xResolution = static_cast<std::uint16_t>(dpi);
        descriptor.yResolution = static_cast<std::uint16_t>(dpi);
        descriptor.topLeftX = tlx;
        descriptor.topLeftY = tly;
        descriptor.width = std::max(brx - tlx, 75U);
        descriptor.length = std::max(bry - tly, 75U);
        // Composition aus der Capability-Tabelle (SANE set_window()):
        // Colour 0x05, Greyscale 0x02, Lineart 0x00. Das Threshold-Byte
        // wird wie in SANE immer gesendet (255*Prozent/100, trunciert),
        // wirkt aber nur im Lineart-Modus. BPP ist die effektive
        // Geraetetiefe (Vorschau 8 Bit, Lineart 1 Bit, sonst 8/16).
        const ModeCapability* modeCapability = findModeCapability(parameters.mode);
        descriptor.composition = modeCapability != nullptr
                                     ? modeCapability->setWindowComposition
                                     : 0x05;
        descriptor.threshold = static_cast<std::uint8_t>(
            255.0 * (static_cast<double>(parameters.threshold) / 100.0));
        descriptor.bitsPerPixel =
            static_cast<std::uint8_t>(effectiveBitDepth(parameters));
        std::uint8_t operationMode = parameters.preview ? 0x80 : 0x40;
        if (!parameters.highQuality) {
            operationMode = static_cast<std::uint8_t>(operationMode | 0x80);
        }
        operationMode = static_cast<std::uint8_t>(operationMode | 0x40); // 2480 immer
        // Etappe 8a: Durchlicht-Lampe waehlen (SANE set_window():
        // source |= 0x08 bei SRC_TPO). Flatbed bleibt ohne dieses Bit.
        if (parameters.source == ScanSource::Transparency) {
            operationMode =
                static_cast<std::uint8_t>(operationMode | kSetWindowTransparencyBit);
        }
        descriptor.operationMode = operationMode;

        const auto windowDeadline = Clock::now() +
            std::chrono::milliseconds(options.warmupTimeoutMilliseconds);
        for (int attempt = 0;; ++attempt) {
            const auto window = protocol_.setWindow(descriptor);
            if (window.ok()) {
                break;
            }
            const bool busy = window.error.status == ProtocolStatus::Busy ||
                              window.error.status == ProtocolStatus::CheckCondition ||
                              window.error.status == ProtocolStatus::ScannerNotReady;
            const auto now = Clock::now();
            if (!busy || attempt >= 20 || now >= windowDeadline) {
                if (busy) {
                    return failNow(scanError(ScanErrorCode::WarmupTimeout,
                                             "SET WINDOW: Scanner bleibt beschaeftigt: " +
                                                 window.error.message,
                                             window.error));
                }
                return failNow(mapProtocolError("SET WINDOW", window.error));
            }
            if (cancelled(options)) {
                return failNow(scanError(ScanErrorCode::Cancelled, "Abbruch in SET WINDOW"));
            }
            const auto remaining = static_cast<std::uint32_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(windowDeadline - now)
                    .count());
            (void)protocol_.waitReady(remaining);
        }

        const auto inquiry = protocol_.inquiry(139);
        if (!inquiry.ok()) {
            return failNow(mapProtocolError("INQUIRY nach SET WINDOW", inquiry.error));
        }
        capabilities = capabilitiesFromInquiry(inquiry.data);
        if (auto geometryError = validateActualGeometry(
                capabilities, parameters, effectiveBitDepth(parameters));
            !geometryError.ok()) {
            return failNow(geometryError);
        }
        if (capabilities.rawBytesTotal() > rawByteLimit(options)) {
            return failNow(scanError(
                ScanErrorCode::UnsupportedParameter,
                "Geräte-Rohdatenmenge (" +
                    std::to_string(capabilities.rawBytesTotal()) +
                    " Byte) uebersteigt die Grenze (" +
                    std::to_string(rawByteLimit(options)) + " Byte)"));
        }
        // Etappe 8a: Quellenflaeche gegen die Ist-Werte der 139-Byte-
        // INQUIRY pruefen (z. B. 2580-Bereich 55x80 statt 2480 55x125).
        // SANE klemmt brx/bry still auf den Bereich; hier wird ehrlich
        // abgelehnt statt still eine andere Flaeche zu scannen.
        if (parameters.source == ScanSource::Transparency) {
            constexpr double kAreaEpsilon = 1e-9;
            if (parameters.xMm + parameters.widthMm >
                    capabilities.transparencyMaxWidthMm + kAreaEpsilon ||
                parameters.yMm + parameters.heightMm >
                    capabilities.transparencyMaxHeightMm + kAreaEpsilon) {
                return failNow(scanError(
                    ScanErrorCode::UnsupportedParameter,
                    "Scanflaeche ausserhalb des vom Geraet gemeldeten "
                    "Transparency-Bereichs (" +
                        std::to_string(static_cast<long long>(
                            capabilities.transparencyMaxWidthMm)) +
                        " x " +
                        std::to_string(static_cast<long long>(
                            capabilities.transparencyMaxHeightMm)) +
                        " mm)"));
            }
        }
        result.configurationMilliseconds = elapsedSince(phaseStarted);
        result.capabilities = capabilities;
        result.rawBytesExpected = capabilities.rawBytesTotal();
        if (logger_) {
            logger_->info("ScanEngine",
                          "Konfiguriert: quelle=" +
                              std::string(parameters.source == ScanSource::Transparency
                                              ? "Transparency"
                                              : "Flatbed") +
                              " tpu-erkannt=" +
                              (capabilities.transparencyPresent ? "ja" : "nein") +
                              " dpi=" + std::to_string(dpi) +
                              " pixelsPerLine=" + std::to_string(capabilities.pixelsPerLine) +
                              " bytesPerLine=" + std::to_string(capabilities.bytesPerLine) +
                              " lines=" + std::to_string(capabilities.lines) +
                              " chroma=" + std::to_string(capabilities.chromaLines) +
                              " erwartet=" + std::to_string(result.rawBytesExpected) + " Byte");
        }
    }

    // Gamma-Tabellen (Helligkeit/Kontrast/Gamma wirken hier).
    {
        const auto phaseStarted = Clock::now();
        if (cancelled(options)) {
            return failNow(scanError(ScanErrorCode::Cancelled, "Abbruch vor Gamma-Uebertragung"));
        }
        ScanErrorInfo gammaError = downloadGammaTables(parameters, callbacks);
        result.gammaMilliseconds = elapsedSince(phaseStarted);
        if (!gammaError.ok()) {
            return failNow(gammaError);
        }
        ScanProgress progress;
        progress.phase = ScanState::ConfiguringScan;
        progress.fraction = 0.1;
        progress.elapsedMilliseconds = elapsedSince(totalStarted);
        reportProgress(callbacks, progress);
    }

    // Epson-Qualitaetskalibrierung: Weisspegel immer, Schwarzpegel
    // (128 Zeilen, 0x89) zusaetzlich bei Transparency (Etappe 8a).
    if (parameters.qualityCalibration) {
        setState(ScanState::Calibrating,
                 parameters.source == ScanSource::Transparency
                     ? "Epson-Kalibrierung (Weiss 48 + Schwarz 128 Zeilen)"
                     : "Epson-Kalibrierung (48 Zeilen)",
                 callbacks);
        const auto preCalibration = Clock::now();
        (void)preCalibration;
        ScanErrorInfo calibrationError = calibrateEpson(
            parameters, capabilities, options, callbacks, result.calibrationMilliseconds,
            elapsedSince(totalStarted));
        if (!calibrationError.ok()) {
            return failNow(calibrationError);
        }
        if (logger_) {
            logger_->info("ScanEngine", "Kalibrierphase Dauer: " +
                                             std::to_string(static_cast<long long>(
                                                 result.calibrationMilliseconds)) +
                                             " ms");
        }
    } else if (logger_) {
        logger_->info("ScanEngine", "Qualitaetskalibrierung deaktiviert (qualityCalibration=false)");
    }

    // Scan-Startvorbereitung: Transferraten-Messung, erneute INQUIRY, SCAN.
    setState(ScanState::ScanStarting, "Transferrate messen und SCAN senden", callbacks);
    {
        const auto phaseStarted = Clock::now();
        if (parameters.measureTransferRate) {
            ScanErrorInfo rateError = measureTransferRate(capabilities, callbacks);
            if (!rateError.ok()) {
                return failNow(rateError);
            }
        }
        result.transferRateMilliseconds = elapsedSince(phaseStarted);
        const auto inquiry = protocol_.inquiry(139);
        if (!inquiry.ok()) {
            return failNow(mapProtocolError("INQUIRY vor SCAN", inquiry.error));
        }
        capabilities = capabilitiesFromInquiry(inquiry.data);
        if (auto geometryError = validateActualGeometry(
                capabilities, parameters, effectiveBitDepth(parameters));
            !geometryError.ok()) {
            return failNow(geometryError);
        }
        if (capabilities.rawBytesTotal() > rawByteLimit(options)) {
            return failNow(scanError(
                ScanErrorCode::UnsupportedParameter,
                "Geräte-Rohdatenmenge (" +
                    std::to_string(capabilities.rawBytesTotal()) +
                    " Byte) uebersteigt die Grenze (" +
                    std::to_string(rawByteLimit(options)) + " Byte)"));
        }
        result.capabilities = capabilities;
        result.rawBytesExpected = capabilities.rawBytesTotal();
        result.rawBytesReceived = 0;
        const auto scanStarted = Clock::now();
        const auto scanCommand = protocol_.scan();
        result.scanStartMilliseconds = elapsedSince(scanStarted);
        if (!scanCommand.ok()) {
            return failNow(mapProtocolError("SCAN", scanCommand.error));
        }
        if (cancelled(options)) {
            return failNow(scanError(ScanErrorCode::Cancelled, "Abbruch direkt nach SCAN"));
        }
    }

    // Bilddaten empfangen (READY-Chunks sind Zeilenvielfache).
    std::vector<std::uint8_t> rawPlanar;
    setState(ScanState::ReceivingImage, "Bilddaten empfangen", callbacks);
    {
        const auto phaseStarted = Clock::now();
        const std::uint64_t expected = capabilities.rawBytesTotal();
        const std::uint32_t bytesPerLine = capabilities.bytesPerLine;
        try {
            rawPlanar.assign(static_cast<std::size_t>(expected), 0);
        } catch (const std::exception& exception) {
            return failNow(scanError(ScanErrorCode::CorruptImageData,
                                     std::string("Rohpuffer zu gross: ") + exception.what()));
        }
        std::size_t chunk = 0;
        if (options.readChunkBytes > 0) {
            chunk = (options.readChunkBytes / bytesPerLine) * bytesPerLine;
            if (chunk == 0) {
                chunk = bytesPerLine;
            }
        } else {
            chunk = (64512U / bytesPerLine) * bytesPerLine; // SANE phys_buf_sz (63K)
            if (chunk == 0) {
                chunk = bytesPerLine;
            }
        }
        std::uint64_t offset = 0;
        while (offset < expected) {
            if (cancelled(options)) {
                return failNow(scanError(ScanErrorCode::Cancelled, "Scan abgebrochen"));
            }
            const std::size_t thisChunk =
                static_cast<std::size_t>(std::min<std::uint64_t>(chunk, expected - offset));
            const auto read = protocol_.readData(
                0x00, 0, std::span<std::uint8_t>(rawPlanar.data() + offset, thisChunk));
            if (!read.ok() || read.bytesRead != thisChunk) {
                if (read.ok()) {
                    return failNow(scanError(
                        ScanErrorCode::IncompleteImage,
                        "READ lieferte " + std::to_string(read.bytesRead) + " statt " +
                            std::to_string(thisChunk) + " Byte (Zeile unvollstaendig)"));
                }
                ScanErrorInfo info = mapProtocolError("READ (Bilddaten)", read.error);
                if (info.code == ScanErrorCode::ProtocolError &&
                    (read.error.status == ProtocolStatus::Timeout ||
                     read.error.status == ProtocolStatus::InvalidResponse)) {
                    info.code = ScanErrorCode::IncompleteImage;
                    info.message = "Bilduebertragung unvollstaendig: " + read.error.message +
                                   " (empfangen " + std::to_string(offset) + "/" +
                                   std::to_string(expected) + " Byte)";
                }
                return failNow(info);
            }
            offset += thisChunk;
            result.rawBytesReceived = offset;
            ScanProgress progress;
            progress.phase = ScanState::ReceivingImage;
            progress.fraction = expected == 0
                                    ? 1.0
                                    : static_cast<double>(offset) / static_cast<double>(expected);
            progress.linesReceived = bytesPerLine == 0 ? 0 : offset / bytesPerLine;
            progress.linesTotal = static_cast<std::uint64_t>(capabilities.lines) +
                                  capabilities.chromaLines;
            progress.bytesReceived = offset;
            progress.bytesExpected = expected;
            progress.elapsedMilliseconds = elapsedSince(totalStarted);
            reportProgress(callbacks, progress);
        }
        result.receiveMilliseconds = elapsedSince(phaseStarted);
        if (result.receiveMilliseconds > 0.0 && expected > 0) {
            result.receiveBytesPerSecond =
                static_cast<double>(expected) / (result.receiveMilliseconds / 1000.0);
        }
    }

    // Abbruch, der im letzten Empfangschunk gesetzt wurde, noch beachten.
    if (cancelled(options)) {
        return failNow(scanError(ScanErrorCode::Cancelled,
                                 "Abbruch nach Bildempfang (vor Verarbeitung)"));
    }

    // Verarbeitung: planare Rohdaten -> interleaved RGB/Grau(/Lineart).
    // Bei 2400 dpi (Farbe/Grau, 8/16 Bit) folgt der SANE-Deinterlacer
    // (2480@2400, Offset 4, gerade Spalten um 4 Zeilen verschoben).
    // Ohne keepImageInResult wird das Bild nur als Zeilenstream an
    // onImageLine geliefert (kein Vollbildpuffer im Ergebnis); der
    // Deinterlacer laeuft dann mit einem Ringpuffer aus offset+1 Zeilen.
    setState(ScanState::ProcessingImage, "Kanalentflechtung", callbacks);
    {
        const auto phaseStarted = Clock::now();
        const std::uint32_t effectiveDepth = effectiveBitDepth(parameters);
        const bool deinterlace = parameters.horizontalDpi == 2400 && effectiveDepth != 1;
        PlanarGeometry geometry;
        geometry.pixelsPerLine = capabilities.pixelsPerLine;
        geometry.bytesPerLine = capabilities.bytesPerLine;
        geometry.lines = capabilities.lines;
        geometry.channels = parameters.channels();
        geometry.bitDepth = effectiveDepth;
        geometry.lineartInvert = parameters.lineartInvert;
        for (int i = 0; i < 3; ++i) {
            geometry.chromaOffset[i] = capabilities.chromaOffset[i];
        }
        geometry.chromaLines = capabilities.chromaLines;

        // Etappe 8b: Filmverarbeitung hostseitig auf dem interleaved
        // Bild. Aktive Verarbeitung (Auto-Basis braucht den ganzen
        // Rand) materialisiert das Bild auch im Streaming-Modus;
        // Passthrough (filmProcessing=false / alreadyInverted) laeuft
        // im Streaming-Pfad und wird nur berichtet.
        const NegativeKind filmKind =
            parameters.filmType == FilmType::ColourNegative
                ? NegativeKind::ColourNegative
                : (parameters.filmType == FilmType::BWNegative
                       ? NegativeKind::BWNegative
                       : NegativeKind::None);
        const bool filmActive = parameters.filmProcessing && filmKind != NegativeKind::None &&
                                !parameters.filmAlreadyInverted;
        const bool effectiveKeep = options.keepImageInResult || filmActive;

        if (effectiveKeep) {
            ImageProcessResult processed = processPlanarToInterleaved(rawPlanar, geometry);
            result.processMilliseconds = elapsedSince(phaseStarted);
            if (!processed.ok) {
                return failNow(scanError(ScanErrorCode::CorruptImageData, processed.message));
            }
            result.image = std::move(processed.image);
            if (deinterlace && !applyDeinterlacer(result.image)) {
                return failNow(scanError(ScanErrorCode::CorruptImageData,
                                         "Deinterlacer konnte nicht angewendet werden"));
            }
            if (filmKind != NegativeKind::None) {
                FilmProcessingOptions filmOptions;
                filmOptions.kind = filmKind;
                filmOptions.enabled = parameters.filmProcessing;
                filmOptions.alreadyInverted = parameters.filmAlreadyInverted;
                filmOptions.baseMode = parameters.filmBaseMode;
                for (int ch = 0; ch < 3; ++ch) {
                    filmOptions.manualBase[ch] = parameters.filmBase[ch];
                }
                filmOptions.hasManualBase = parameters.hasFilmBase;
                FilmProcessingReport filmReport;
                if (!applyFilmProcessing(result.image, filmOptions, filmReport)) {
                    return failNow(scanError(ScanErrorCode::CorruptImageData,
                                             filmReport.message));
                }
                result.filmReport = filmReport;
                result.processMilliseconds = elapsedSince(phaseStarted);
                if (logger_ && filmReport.applied) {
                    logger_->info("ScanEngine",
                                  "Filmverarbeitung: " + filmReport.message +
                                      " (Basis " +
                                      (filmReport.hasBase
                                           ? filmReport.baseSource + " " +
                                                 std::to_string(filmReport.base[0]) + "/" +
                                                 std::to_string(filmReport.base[1]) + "/" +
                                                 std::to_string(filmReport.base[2])
                                           : std::string("keine")) +
                                      ")");
                }
            }
            if (callbacks.onImageLine) {
                const std::size_t rowBytes = result.image.rowBytes();
                for (std::uint32_t y = 0; y < result.image.height; ++y) {
                    callbacks.onImageLine(
                        std::span<const std::uint8_t>(
                            result.image.pixels.data() + static_cast<std::size_t>(y) * rowBytes,
                            rowBytes),
                        y, result.image.channels);
                }
            }
        } else {
            // Speichersparend: Ergebnis traegt nur die Masse, Pixel
            // gehen zeilenweise an den Aufrufer (sofern einer da ist;
            // ohne Callback wird die Geometrie trotzdem geprueft).
            result.image.width = geometry.pixelsPerLine;
            result.image.height = geometry.lines;
            result.image.channels = geometry.channels;
            result.image.bitDepth = effectiveDepth;
            constexpr std::uint32_t kDeinterlaceOffset = 4;
            std::deque<std::vector<std::uint8_t>> history; // Ringpuffer (Deinterlacer)
            std::string processMessage;
            const bool ok = processPlanarRows(
                rawPlanar, geometry,
                [&](std::uint32_t y, std::span<const std::uint8_t> row) {
                    if (!callbacks.onImageLine) {
                        return;
                    }
                    if (!deinterlace) {
                        callbacks.onImageLine(row, y, geometry.channels);
                        return;
                    }
                    history.emplace_back(row.begin(), row.end());
                    if (history.size() > kDeinterlaceOffset + 1) {
                        history.pop_front();
                    }
                    std::vector<std::uint8_t> outRow(row.begin(), row.end());
                    const std::size_t bytesPerPixel =
                        static_cast<std::size_t>(geometry.channels) * (effectiveDepth / 8);
                    if (y >= kDeinterlaceOffset && !history.empty()) {
                        const std::vector<std::uint8_t>& srcRow = history.front();
                        for (std::uint32_t x = 0; x < geometry.pixelsPerLine; x += 2) {
                            std::memcpy(outRow.data() + static_cast<std::size_t>(x) * bytesPerPixel,
                                        srcRow.data() + static_cast<std::size_t>(x) * bytesPerPixel,
                                        bytesPerPixel);
                        }
                    } else {
                        for (std::uint32_t x = 0; x < geometry.pixelsPerLine; x += 2) {
                            const std::uint32_t srcX =
                                x == 0 ? 1 : x - 1;
                            if (srcX < geometry.pixelsPerLine) {
                                std::memcpy(outRow.data() +
                                                static_cast<std::size_t>(x) * bytesPerPixel,
                                            row.data() +
                                                static_cast<std::size_t>(srcX) * bytesPerPixel,
                                            bytesPerPixel);
                            }
                        }
                    }
                    callbacks.onImageLine(
                        std::span<const std::uint8_t>(outRow.data(), outRow.size()), y,
                        geometry.channels);
                },
                processMessage);
            result.processMilliseconds = elapsedSince(phaseStarted);
            if (!ok) {
                return failNow(scanError(ScanErrorCode::CorruptImageData, processMessage));
            }
            if (filmKind != NegativeKind::None) {
                // Streaming-Passthrough (aktive Verarbeitung lief oben
                // materialisiert): nur den Grund berichten.
                result.filmReport.message =
                    !parameters.filmProcessing
                        ? "Filmverarbeitung deaktiviert (Rohdaten unveraendert)"
                        : "Eingabe gilt als bereits invertiert - keine "
                          "Doppel-Invertierung";
            }
        }
        if (options.keepRawPlanar) {
            result.rawPlanar = std::move(rawPlanar);
        }
    }

    // Abschluss: RELEASE UNIT + begrenzte Bereitschaftsprobe fuer Folgescans.
    setState(ScanState::ScanFinishing, "RELEASE UNIT und Bereitschaft", callbacks);
    {
        const auto phaseStarted = Clock::now();
        finishDeviceInteraction(unitReserved, options.finishTimeoutMilliseconds);
        result.finishingMilliseconds = elapsedSince(phaseStarted);
    }
    setState(ScanState::Completed, "Scan abgeschlossen", callbacks);
    result.ok = true;
    result.message = "Scan erfolgreich abgeschlossen";
    if (logger_) {
        logger_->info("ScanEngine",
                      "Scan abgeschlossen: " + std::to_string(result.image.width) + "x" +
                          std::to_string(result.image.height) + " px, " +
                          std::to_string(result.rawBytesReceived) +
                          " Byte empfangen in " +
                          std::to_string(static_cast<long long>(result.receiveMilliseconds)) +
                          " ms (" +
                          std::to_string(static_cast<long long>(result.receiveBytesPerSecond)) +
                          " Byte/s), gesamt " +
                          std::to_string(static_cast<long long>(elapsedSince(totalStarted))) +
                          " ms");
    }
    return finishTotal();
}

} // namespace snapscan


