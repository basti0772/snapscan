#include "TwainBackend.h"

#include "snapscan/capabilities.h"
#include "snapscan/image.h"
#include "snapscan/initialization.h"
#include "snapscan/log.h"
#include "snapscan/protocol.h"
#include "snapscan/scanner_lock.h"
#include "snapscan/transport.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <thread>
#include <utility>

namespace snapscan::twain {
namespace {

bool cancelledNow(const std::atomic<bool>* cancelFlag) {
    return cancelFlag != nullptr && cancelFlag->load(std::memory_order_relaxed);
}

BackendOutcome failure(TwainBackendError error, std::string message, bool cancelled = false) {
    BackendOutcome outcome;
    outcome.ok = false;
    outcome.cancelled = cancelled;
    outcome.error = error;
    outcome.message = std::move(message);
    return outcome;
}

// Prozessuebergreifende Scanner-Sperre: gemeinsame Implementierung in
// snapscan/scanner_lock.h (Dateisperre %ProgramData% + benannter Mutex),
// dieselbe Sperre wie im WIA-RealBackend. Nicht-blockierend: Wer wartet,
// bekommt Busy auf die TWAIN-Oberflaeche zurueck.

TwainBackendError mapTransportStatus(TransportStatus status) {
    switch (status) {
        case TransportStatus::Ok: return TwainBackendError::None;
        case TransportStatus::NotFound:
        case TransportStatus::DeviceGone: return TwainBackendError::Offline;
        case TransportStatus::AccessDenied: return TwainBackendError::AccessDenied;
        case TransportStatus::Busy: return TwainBackendError::Busy;
        case TransportStatus::InvalidArgument: return TwainBackendError::InvalidSettings;
        default: return TwainBackendError::Communication;
    }
}

TwainBackendError mapProtocolError(const ProtocolError& error) {
    switch (error.status) {
        case ProtocolStatus::Ok: return TwainBackendError::None;
        case ProtocolStatus::FirmwareRequired: return TwainBackendError::FirmwareMissing;
        case ProtocolStatus::Cancelled: return TwainBackendError::Cancelled;
        case ProtocolStatus::Busy:
        case ProtocolStatus::ScannerNotReady: return TwainBackendError::Busy;
        case ProtocolStatus::UnsupportedDevice: return TwainBackendError::Offline;
        case ProtocolStatus::TransportError: return mapTransportStatus(error.transportStatus);
        case ProtocolStatus::InvalidArgument: return TwainBackendError::InvalidSettings;
        default: return TwainBackendError::Communication;
    }
}

TwainBackendError mapScanError(ScanErrorCode code) {
    switch (code) {
        case ScanErrorCode::None: return TwainBackendError::None;
        case ScanErrorCode::InvalidParameters:
        case ScanErrorCode::UnsupportedParameter: return TwainBackendError::InvalidSettings;
        case ScanErrorCode::ScannerNotReady: return TwainBackendError::Busy;
        case ScanErrorCode::TransportDisconnected: return TwainBackendError::Offline;
        case ScanErrorCode::Cancelled: return TwainBackendError::Cancelled;
        default: return TwainBackendError::Communication;
    }
}

void logOutcome(Logger* logger, const char* event, const BackendOutcome& outcome) {
    if (logger == nullptr) {
        return;
    }
    const std::string text = outcome.ok ? "ok" : (outcome.message + " [" +
                                                  twainBackendErrorName(outcome.error) + "]");
    if (outcome.ok) {
        logger->info(event, text);
    } else if (outcome.cancelled) {
        logger->warn(event, text);
    } else {
        logger->error(event, text);
    }
}

std::uint16_t patternChannel8(std::uint32_t x, std::uint32_t y, std::uint32_t width,
                              std::uint32_t height, std::uint32_t channel) {
    const double fx = width > 1 ? static_cast<double>(x) / (width - 1) : 0.0;
    const double fy = height > 1 ? static_cast<double>(y) / (height - 1) : 0.0;
    double v = 0.0;
    if (channel == 0) {
        v = fx;
    } else if (channel == 1) {
        v = fy;
    } else {
        v = (((x / 64) + (y / 64)) % 2 == 0) ? 0.78 : 0.16;
    }
    if (x < 8 || y < 8 || x + 8 >= width || y + 8 >= height) {
        return 255; // weisser Rahmen bei Grau; Farbe setzt unten ab
    }
    return static_cast<std::uint16_t>(std::llround(v * 255.0));
}

void putSample(std::vector<std::uint8_t>& row, std::uint32_t sampleIndex, std::uint32_t depth,
               std::uint16_t value255) {
    if (depth == 16) {
        const std::uint16_t v = static_cast<std::uint16_t>(value255 * 257);
        row[sampleIndex * 2 + 0] = static_cast<std::uint8_t>(v & 0xFF);
        row[sampleIndex * 2 + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    } else {
        row[sampleIndex] = static_cast<std::uint8_t>(value255);
    }
}

} // namespace

std::string twainBackendErrorName(TwainBackendError error) {
    switch (error) {
        case TwainBackendError::None: return "None";
        case TwainBackendError::Busy: return "Busy";
        case TwainBackendError::Offline: return "Offline";
        case TwainBackendError::AccessDenied: return "AccessDenied";
        case TwainBackendError::FirmwareMissing: return "FirmwareMissing";
        case TwainBackendError::Cancelled: return "Cancelled";
        case TwainBackendError::InvalidSettings: return "InvalidSettings";
        case TwainBackendError::Communication: return "Communication";
        case TwainBackendError::General: return "General";
    }
    return "General";
}

std::filesystem::path twainFirmwareDirectory() {
    // Gleicher Ablageort wie beim WIA-Dienst (WiaServiceLog.cpp):
    // %ProgramData%\SnapScan-Windows\Firmware (nur lesend, kein
    // Adminrecht fuer den Normalscan noetig).
    const char* env = std::getenv("ProgramData");
    if (env != nullptr && env[0] != '\0') {
        return std::filesystem::path(env) / "SnapScan-Windows" / "Firmware";
    }
    return std::filesystem::path("C:\\ProgramData\\SnapScan-Windows\\Firmware");
}

// ------------------------------------------------------------------
// SimulatedTwainBackend
// ------------------------------------------------------------------

bool SimulatedTwainBackend::devicePresent(std::string& detail) {
    detail = "SIMULIERT: keine Hardware (SNAPSCAN_TWAIN_BACKEND=SIMULATED)";
    return true;
}

BackendOutcome SimulatedTwainBackend::scan(const ScanParameters& parameters,
                                           const ScanCallbacks& callbacks,
                                           std::atomic<bool>* cancelFlag) {
    std::unique_lock<std::mutex> scanLock(scanMutex_, std::try_to_lock);
    if (!scanLock.owns_lock()) {
        return failure(TwainBackendError::Busy, "Ein anderer Scan laeuft bereits");
    }
    BackendOutcome outcome;
    outcome.simulated = true;
    const ParameterValidation validation = validateScanParameters(parameters);
    if (!validation.ok()) {
        return failure(TwainBackendError::InvalidSettings, validation.message);
    }
    const std::uint32_t dpi = parameters.horizontalDpi;
    const auto pixelsFor = [dpi](double mm) {
        return static_cast<std::uint32_t>(std::max<std::int64_t>(
            std::llround(mm / 25.4 * static_cast<double>(dpi)), 1));
    };
    const std::uint32_t width = pixelsFor(parameters.widthMm);
    const std::uint32_t height = pixelsFor(parameters.heightMm);
    const std::uint32_t channels = parameters.channels();
    const std::uint32_t depth = parameters.mode == ScanMode::Lineart ? 1 : parameters.bitDepth;
    outcome.width = width;
    outcome.height = height;
    outcome.channels = channels;
    outcome.bitDepth = depth;

    // Etappe 8c: Aktive Filmverarbeitung wird auch im simulierten
    // Backend echt angewendet (nie still ignoriert): Das Muster wird
    // als Negativ-Rohdaten mit heller Maske am Rand erzeugt, dann
    // ueber dieselbe FilmProcessor-Funktion verarbeitet wie die
    // Engine (Etappe 8b). Ohne aktive Verarbeitung bleibt der
    //   Streaming-Pfad unveraendert.
    const NegativeKind filmKind =
        parameters.filmType == FilmType::ColourNegative
            ? NegativeKind::ColourNegative
            : (parameters.filmType == FilmType::BWNegative ? NegativeKind::BWNegative
                                                           : NegativeKind::None);
    const bool filmActive = parameters.filmProcessing && filmKind != NegativeKind::None &&
                            !parameters.filmAlreadyInverted;

    if (callbacks.onStateChanged) {
        callbacks.onStateChanged(ScanState::ConfiguringScan, "SIMULIERT: Konfiguration");
        callbacks.onStateChanged(ScanState::Scanning, "SIMULIERT: Mustererzeugung");
    }

    const std::size_t rowBytes =
        depth == 1 ? (static_cast<std::size_t>(width) + 7) / 8
                   : static_cast<std::size_t>(width) * channels * (depth / 8);
    std::vector<std::uint8_t> row(rowBytes, 0);
    const double thresholdByte = parameters.threshold / 100.0 * 255.0;
    ImageBuffer filmImage;
    if (filmActive) {
        filmImage.width = width;
        filmImage.height = height;
        filmImage.channels = channels;
        filmImage.bitDepth = depth;
        filmImage.pixels.reserve(rowBytes * height);
    }
    ScanProgress progress;
    progress.phase = ScanState::Scanning;
    progress.linesTotal = height;
    progress.bytesExpected = static_cast<std::uint64_t>(rowBytes) * height;

    for (std::uint32_t y = 0; y < height; ++y) {
        if (cancelledNow(cancelFlag)) {
            return failure(TwainBackendError::Cancelled, "SIMULIERT: Scan abgebrochen", true);
        }
        if (delayPerRow_.count() > 0) {
            const auto deadline = std::chrono::steady_clock::now() + delayPerRow_;
            while (std::chrono::steady_clock::now() < deadline) {
                if (cancelledNow(cancelFlag)) {
                    return failure(TwainBackendError::Cancelled, "SIMULIERT: Scan abgebrochen", true);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }
        std::fill(row.begin(), row.end(), 0);
        if (depth == 1) {
            for (std::uint32_t x = 0; x < width; ++x) {
                const double fx = width > 1 ? static_cast<double>(x) / (width - 1) : 0.0;
                const double fy = height > 1 ? static_cast<double>(y) / (height - 1) : 0.0;
                const double lum = (fx * 0.6 + fy * 0.4) * 255.0;
                if (lum >= thresholdByte && !(x < 8 || y < 8 || x + 8 >= width || y + 8 >= height)) {
                    row[x / 8] = static_cast<std::uint8_t>(row[x / 8] | (0x80u >> (x % 8)));
                }
            }
        } else if (channels == 3) {
            for (std::uint32_t x = 0; x < width; ++x) {
                const bool frame = (x < 8 || y < 8 || x + 8 >= width || y + 8 >= height);
                for (std::uint32_t c = 0; c < 3; ++c) {
                    std::uint16_t v = patternChannel8(x, y, width, height, c);
                    if (frame) {
                        if (filmActive) {
                            // Negativ-Rohdaten: helle Maske am Rand
                            // (alle Kanaele > 0, damit die Auto-Basis
                            // im simulierten Muster schaetzbar ist).
                            const std::uint16_t mask[3] = {238, 186, 140};
                            v = mask[c];
                        } else {
                            v = (c == 0) ? 255 : 0; // roter Rahmen (wie WIA-Simulation)
                        }
                    } else {
                        if (x == width / 2 || y == height / 2) {
                            v = 255; // Mittelkreuz weiss
                        }
                        if (filmActive) {
                            v = static_cast<std::uint16_t>(255 - v); // Negativ-Rohwert
                        }
                    }
                    putSample(row, x * 3 + c, depth, v);
                }
            }
        } else {
            for (std::uint32_t x = 0; x < width; ++x) {
                const bool frame = (x < 8 || y < 8 || x + 8 >= width || y + 8 >= height);
                const std::uint16_t pattern = patternChannel8(x, y, width, height, 0);
                const std::uint16_t v =
                    filmActive ? (frame ? 240 : static_cast<std::uint16_t>(255 - pattern))
                               : pattern;
                putSample(row, x, depth, v);
            }
        }
        if (filmActive) {
            // Zeilen sammeln; Ausgabe erst nach der Filmverarbeitung.
            filmImage.pixels.insert(filmImage.pixels.end(), row.begin(), row.end());
        } else if (callbacks.onImageLine) {
            callbacks.onImageLine(std::span<const std::uint8_t>(row.data(), row.size()), y, channels);
        }
        progress.linesReceived = y + 1;
        progress.bytesReceived += row.size();
        progress.fraction = height == 0 ? 1.0 : static_cast<double>(y + 1) / height;
        if (callbacks.onProgress) {
            callbacks.onProgress(progress);
        }
    }
    FilmProcessingReport filmReport;
    if (filmActive) {
        FilmProcessingOptions filmOptions;
        filmOptions.kind = filmKind;
        filmOptions.enabled = true;
        filmOptions.alreadyInverted = false;
        filmOptions.baseMode = parameters.filmBaseMode;
        for (int ch = 0; ch < 3; ++ch) {
            filmOptions.manualBase[ch] = parameters.filmBase[ch];
        }
        filmOptions.hasManualBase = parameters.hasFilmBase;
        if (!applyFilmProcessing(filmImage, filmOptions, filmReport)) {
            return failure(TwainBackendError::InvalidSettings,
                           "SIMULIERT: Filmverarbeitung fehlgeschlagen: " + filmReport.message);
        }
        if (callbacks.onImageLine) {
            const std::size_t filmRowBytes = filmImage.rowBytes();
            for (std::uint32_t y = 0; y < filmImage.height; ++y) {
                const std::uint8_t* line =
                    filmImage.pixels.data() + static_cast<std::size_t>(y) * filmRowBytes;
                callbacks.onImageLine(std::span<const std::uint8_t>(line, filmRowBytes), y,
                                      channels);
            }
        }
    }
    if (callbacks.onStateChanged) {
        callbacks.onStateChanged(ScanState::Completed, "SIMULIERT: fertig");
    }
    outcome.ok = true;
    outcome.error = TwainBackendError::None;
    outcome.message = "SIMULIERT: Testmuster erzeugt (keine Hardware)";
    if (filmActive) {
        outcome.message += " [Filmverarbeitung simuliert angewendet: " + filmReport.message + "]";
    }
    outcome.bytesReceived = progress.bytesReceived;
    return outcome;
}

// ------------------------------------------------------------------
// RealTwainBackend
// ------------------------------------------------------------------

RealTwainBackend::RealTwainBackend(Logger* logger) : logger_(logger) {}

RealTwainBackend::~RealTwainBackend() {
    if (transport_ != nullptr) {
        transport_->close();
    }
}

bool RealTwainBackend::devicePresent(std::string& detail) {
    std::unique_ptr<IScannerTransport> probe = createUsbscanTransport();
    const std::vector<DeviceCandidate> devices = probe->enumerateDevices();
    for (const DeviceCandidate& device : devices) {
        if (isSupportedEpson2480(device)) {
            detail = "Epson Perfection 2480 erkannt (" + device.deviceInstanceId + ")";
            return true;
        }
    }
    detail = "Kein unterstuetzter Epson Perfection 2480 gefunden";
    return false;
}

BackendOutcome RealTwainBackend::ensureReady(std::atomic<bool>* cancelFlag) {
    std::lock_guard<std::mutex> lock(initMutex_);
    if (opened_ && transport_ != nullptr && transport_->isOpen()) {
        BackendOutcome outcome;
        outcome.ok = true;
        outcome.error = TwainBackendError::None;
        return outcome;
    }
    if (transport_ == nullptr) {
        transport_ = createUsbscanTransport();
    }
    const std::vector<DeviceCandidate> devices = transport_->enumerateDevices();
    const DeviceCandidate* candidate = nullptr;
    for (const DeviceCandidate& device : devices) {
        if (isSupportedEpson2480(device)) {
            candidate = &device;
            break;
        }
    }
    if (candidate == nullptr) {
        return failure(TwainBackendError::Offline,
                       "Kein unterstuetzter Epson Perfection 2480 (VID_04B8&PID_0121) "
                       "ueber usbscan.sys gefunden");
    }
    const TransportResult opened = transport_->open(*candidate);
    if (!opened.ok()) {
        return failure(mapTransportStatus(opened.error.status),
                       "Scanner konnte nicht geoeffnet werden: " + opened.error.message +
                           " (laeuft ggf. VueScan, WIA oder ein Diagnoseprogramm?)");
    }
    protocol_ = std::make_unique<SnapScanProtocol>(*transport_, logger_);
    initializer_ = std::make_unique<ScannerInitializer>(*transport_, *protocol_, logger_);
    engine_ = std::make_unique<ScanEngine>(*transport_, *protocol_, logger_);

    InitializationOptions options;
    options.firmwareSearchDirectories = {twainFirmwareDirectory().string()};
    options.allowFirmwareUpload = true;
    options.requireFirmwareReferenceMatch = true;
    options.timeoutMilliseconds = 180000;
    options.cancelFlag = cancelFlag;

    const InitializationResult initialized = initializer_->initialize(options);
    if (!initialized.ok) {
        if (logger_ != nullptr) {
            logger_->error("TwainRealBackend.initialize",
                           "Initialisierung fehlgeschlagen: " + initialized.message);
        }
        transport_->close();
        opened_ = false;
        if (initialized.cancelled || cancelledNow(cancelFlag)) {
            return failure(TwainBackendError::Cancelled, "Initialisierung abgebrochen", true);
        }
        TwainBackendError kind = mapProtocolError(initialized.error);
        if (kind == TwainBackendError::Communication &&
            initialized.message.find("Firmware") != std::string::npos) {
            kind = TwainBackendError::FirmwareMissing;
        }
        return failure(kind, "Scanner-Initialisierung fehlgeschlagen: " + initialized.message);
    }
    opened_ = true;
    BackendOutcome outcome;
    outcome.ok = true;
    outcome.error = TwainBackendError::None;
    outcome.firmwareUploaded = initialized.firmwareUploaded;
    if (logger_ != nullptr) {
        logger_->info("TwainRealBackend.initialize",
                      std::string("Scanner bereit") +
                          (initialized.firmwareUploaded ? " (Firmware hochgeladen)" : ""));
    }
    return outcome;
}

BackendOutcome RealTwainBackend::scan(const ScanParameters& parameters,
                                      const ScanCallbacks& callbacks,
                                      std::atomic<bool>* cancelFlag) {
    std::unique_lock<std::mutex> scanLock(scanMutex_, std::try_to_lock);
    if (!scanLock.owns_lock()) {
        return failure(TwainBackendError::Busy, "Ein anderer Scan laeuft bereits");
    }
    ScannerLockGuard scannerLock;
    if (scannerLock.busy()) {
        if (logger_ != nullptr) {
            logger_->warn("TwainBackend.Mutex",
                          "Scanner belegt (prozessuebergreifende Sperre): " +
                              scannerLock.describe());
        }
        return failure(TwainBackendError::Busy,
                       "Scanner wird von einer anderen Anwendung/Treiberinstanz verwendet");
    }
    if (scannerLock.unavailable() && logger_ != nullptr) {
        logger_->warn("TwainBackend.Mutex",
                      "Prozessuebergreifende Scanner-Sperre nicht verfuegbar (" +
                          scannerLock.describe() +
                          "); USB-Exklusivschutz bleibt als Rueckfallebene.");
    }
    BackendOutcome ready = ensureReady(cancelFlag);
    if (!ready.ok) {
        logOutcome(logger_, "TwainRealBackend.ensureReady", ready);
        return ready;
    }

    ScanOptions options;
    options.cancelFlag = cancelFlag;
    // Wie WIA (D-015): bis 2.047 MiB Rohdaten. TWAIN spooliert die
    // Bildzeilen in eine Temp-Datei, RAM bleibt dadurch klein.
    options.maxRawBytes = 2047ULL * 1024ULL * 1024ULL;
    options.keepImageInResult = false;

    const ScanResult result = engine_->scan(parameters, options, callbacks);

    // Transport nach jedem Scan schliessen (Live-Befund Etappe 5):
    // offene usbscan-Handles blockierten Folgescans.
    if (transport_ != nullptr && transport_->isOpen()) {
        transport_->close();
        opened_ = false;
    }

    BackendOutcome outcome;
    outcome.firmwareUploaded = ready.firmwareUploaded;
    outcome.width = result.image.width;
    outcome.height = result.image.height;
    outcome.channels = result.image.channels;
    outcome.bitDepth = result.image.bitDepth;
    outcome.bytesReceived = result.rawBytesReceived;
    if (result.ok) {
        outcome.ok = true;
        outcome.error = TwainBackendError::None;
        outcome.message = result.message;
    } else {
        outcome.ok = false;
        outcome.cancelled = result.cancelled;
        outcome.error = mapScanError(result.error.code);
        if (outcome.error == TwainBackendError::Communication && !result.error.protocol.ok()) {
            outcome.error = mapProtocolError(result.error.protocol);
        }
        outcome.message = result.error.message.empty() ? result.message : result.error.message;
    }
    logOutcome(logger_, "TwainRealBackend.scan", outcome);
    return outcome;
}

std::unique_ptr<ITwainBackend> createSimulatedTwainBackend() {
    return std::make_unique<SimulatedTwainBackend>();
}

std::unique_ptr<RealTwainBackend> createRealTwainBackend(Logger* logger) {
    return std::make_unique<RealTwainBackend>(logger);
}

std::unique_ptr<ITwainBackend> createTwainBackendFromEnvironment(Logger* logger) {
    const char* setting = std::getenv("SNAPSCAN_TWAIN_BACKEND");
    if (setting != nullptr && std::string(setting) == "SIMULATED") {
        if (logger != nullptr) {
            logger->warn("TwainBackend",
                         "SIMULIERTES Backend aktiv (SNAPSCAN_TWAIN_BACKEND=SIMULATED): "
                         "keine Hardware, nur zu Testzwecken");
        }
        return createSimulatedTwainBackend();
    }
    return createRealTwainBackend(logger);
}

} // namespace snapscan::twain
