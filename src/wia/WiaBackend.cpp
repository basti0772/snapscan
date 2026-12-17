#include "WiaBackend.h"

#include <windows.h>

#include "WiaServiceLog.h"

#include "snapscan/image.h"
#include "snapscan/initialization.h"
#include "snapscan/protocol.h"
#include "snapscan/scanner_lock.h"
#include "snapscan/transport.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace snapscan::wia {
namespace {

bool cancelledNow(const std::atomic<bool>* cancelFlag) {
    return cancelFlag != nullptr && cancelFlag->load(std::memory_order_relaxed);
}

BackendScanOutcome failure(WiaErrorKind kind, std::string message, bool cancelled = false) {
    BackendScanOutcome outcome;
    outcome.ok = false;
    outcome.cancelled = cancelled;
    outcome.errorKind = kind;
    outcome.message = std::move(message);
    return outcome;
}

// Prozessuebergreifende Scanner-Sperre: gemeinsame Implementierung in
// snapscan/scanner_lock.h (Dateisperre %ProgramData% + benannter Mutex),
// dieselbe Sperre wie im TWAIN-RealBackend. Damit schliessen sich
// WIA-Dienst, TWAIN32/64 gegenseitig aus; blockierte Scans melden
// ehrlich "Busy" statt parallel auf das USB-Geraet zuzugreifen.

WiaErrorKind mapProtocolError(const ProtocolError& error) {
    switch (error.status) {
        case ProtocolStatus::Ok: return WiaErrorKind::None;
        case ProtocolStatus::FirmwareRequired: return WiaErrorKind::FirmwareMissing;
        case ProtocolStatus::Cancelled: return WiaErrorKind::Cancelled;
        case ProtocolStatus::Busy:
        case ProtocolStatus::ScannerNotReady: return WiaErrorKind::Busy;
        case ProtocolStatus::UnsupportedDevice: return WiaErrorKind::Offline;
        case ProtocolStatus::Timeout: return WiaErrorKind::Communication;
        case ProtocolStatus::TransportError:
            return mapTransportStatus(error.transportStatus);
        case ProtocolStatus::InvalidArgument: return WiaErrorKind::InvalidSettings;
        case ProtocolStatus::InvalidResponse:
        case ProtocolStatus::CheckCondition:
        case ProtocolStatus::ScannerError: return WiaErrorKind::Communication;
    }
    return WiaErrorKind::General;
}

void logOutcome(WiaServiceLogger* logger, const char* event, const BackendScanOutcome& outcome) {
    if (logger == nullptr) {
        return;
    }
    const std::string text = outcome.ok ? "ok" : (outcome.message + " [" +
                                                  wiaErrorKindName(outcome.errorKind) + "]");
    if (outcome.ok) {
        logger->info(event, text);
    } else if (outcome.cancelled) {
        logger->warn(event, text);
    } else {
        logger->error(event, text);
    }
}

} // namespace

// ------------------------------------------------------------------
// SimulatedBackend
// ------------------------------------------------------------------

bool SimulatedBackend::devicePresent(std::string& detail) {
    detail = "SIMULIERT: keine Hardware (SNAPSCAN_WIA_BACKEND=SIMULATED)";
    return true;
}

BackendScanOutcome SimulatedBackend::scan(const ScanParameters& parameters,
                                          const ScanCallbacks& callbacks,
                                          std::atomic<bool>* cancelFlag) {
    // Gleicher Exklusivschutz wie das RealBackend (kein Parallel-Scan).
    std::unique_lock<std::mutex> scanLock(scanMutex_, std::try_to_lock);
    if (!scanLock.owns_lock()) {
        return failure(WiaErrorKind::Busy, "Ein anderer Scan laeuft bereits");
    }
    BackendScanOutcome outcome;
    outcome.simulated = true;

    const ParameterValidation validation = validateScanParameters(parameters);
    if (!validation.ok()) {
        return failure(WiaErrorKind::InvalidSettings, validation.message);
    }

    const std::uint32_t dpi = parameters.horizontalDpi;
    const auto pixelsFor = [dpi](double mm) {
        return static_cast<std::uint32_t>(std::llround(mm / 25.4 * static_cast<double>(dpi)));
    };
    const std::uint32_t width = std::max<std::uint32_t>(pixelsFor(parameters.widthMm), 1);
    const std::uint32_t height = std::max<std::uint32_t>(pixelsFor(parameters.heightMm), 1);
    const std::uint32_t channels = parameters.channels();

    // Etappe 8c: Aktive Filmverarbeitung wird auch im simulierten
    // Backend echt angewendet (nie still ignoriert): Muster als
    // Negativ-Rohdaten mit heller Maske am Rand, danach dieselbe
    // FilmProcessor-Funktion wie die Engine (Etappe 8b).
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

    std::vector<std::uint8_t> line(static_cast<std::size_t>(width) * channels);
    ImageBuffer filmImage;
    if (filmActive) {
        filmImage.width = width;
        filmImage.height = height;
        filmImage.channels = channels;
        filmImage.bitDepth = 8; // Simulationsmuster ist 8 Bit/Kanal
        filmImage.pixels.reserve(line.size() * height);
    }
    ScanProgress progress;
    progress.phase = ScanState::Scanning;
    progress.linesTotal = height;
    progress.bytesExpected = static_cast<std::uint64_t>(line.size()) * height;

    for (std::uint32_t y = 0; y < height; ++y) {
        if (cancelledNow(cancelFlag)) {
            return failure(WiaErrorKind::Cancelled, "SIMULIERT: Scan abgebrochen", true);
        }
        for (std::uint32_t x = 0; x < width; ++x) {
            const double fx = width > 1 ? static_cast<double>(x) / (width - 1) : 0.0;
            const double fy = height > 1 ? static_cast<double>(y) / (height - 1) : 0.0;
            std::uint8_t r = 0;
            std::uint8_t g = 0;
            std::uint8_t b = 0;
            if (channels == 3) {
                r = static_cast<std::uint8_t>(fx * 255.0);
                g = static_cast<std::uint8_t>(fy * 255.0);
                b = static_cast<std::uint8_t>(((x / 64) + (y / 64)) % 2 == 0 ? 200 : 40);
                // Fester Rahmen + Mittelkreuz, damit Geometrie sichtbar ist.
                const bool frame = (x < 8 || y < 8 || x + 8 >= width || y + 8 >= height);
                if (frame) {
                    if (filmActive) {
                        r = 238; g = 186; b = 140; // Negativ-Maske (hell)
                    } else {
                        r = 255; g = 0; b = 0;
                    }
                } else {
                    if (x == width / 2 || y == height / 2) {
                        r = 255; g = 255; b = 255;
                    }
                    if (filmActive) {
                        r = static_cast<std::uint8_t>(255 - r);
                        g = static_cast<std::uint8_t>(255 - g);
                        b = static_cast<std::uint8_t>(255 - b);
                    }
                }
                line[x * 3 + 0] = r;
                line[x * 3 + 1] = g;
                line[x * 3 + 2] = b;
            } else {
                std::uint8_t gray =
                    static_cast<std::uint8_t>((fx * 0.6 + fy * 0.4) * 255.0);
                if (filmActive) {
                    const bool frame = (x < 8 || y < 8 || x + 8 >= width || y + 8 >= height);
                    gray = frame ? 232 : static_cast<std::uint8_t>(255 - gray);
                }
                line[x] = gray;
            }
        }
        if (filmActive) {
            filmImage.pixels.insert(filmImage.pixels.end(), line.begin(), line.end());
        } else if (callbacks.onImageLine) {
            callbacks.onImageLine(std::span<const std::uint8_t>(line.data(), line.size()),
                                  y, channels);
        }
        progress.linesReceived = y + 1;
        progress.bytesReceived += line.size();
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
            return failure(WiaErrorKind::InvalidSettings,
                           "SIMULIERT: Filmverarbeitung fehlgeschlagen: " + filmReport.message);
        }
        if (callbacks.onImageLine) {
            const std::size_t filmRowBytes = filmImage.rowBytes();
            for (std::uint32_t y = 0; y < filmImage.height; ++y) {
                const std::uint8_t* row =
                    filmImage.pixels.data() + static_cast<std::size_t>(y) * filmRowBytes;
                callbacks.onImageLine(std::span<const std::uint8_t>(row, filmRowBytes), y,
                                      channels);
            }
        }
    }
    if (callbacks.onStateChanged) {
        callbacks.onStateChanged(ScanState::Completed, "SIMULIERT: fertig");
    }
    outcome.ok = true;
    outcome.errorKind = WiaErrorKind::None;
    outcome.message = "SIMULIERT: Testmuster erzeugt (keine Hardware)";
    if (filmActive) {
        outcome.message +=
            " [Filmverarbeitung simuliert angewendet: " + filmReport.message + "]";
    }
    outcome.width = width;
    outcome.height = height;
    outcome.channels = channels;
    return outcome;
}

// ------------------------------------------------------------------
// RealBackend
// ------------------------------------------------------------------

RealBackend::RealBackend(WiaServiceLogger* logger) : logger_(logger) {}

RealBackend::~RealBackend() {
    if (transport_ != nullptr) {
        transport_->close();
    }
}

bool RealBackend::devicePresent(std::string& detail) {
    // Bewusst nur Aufzaehlung (kein open, keine Kommandos) auf einem
    // eigenen, kurzlebigen Transport (thread-sicher neben einem Scan).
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

BackendScanOutcome RealBackend::ensureReady(std::atomic<bool>* cancelFlag) {
    std::lock_guard<std::mutex> lock(initMutex_);
    if (opened_ && transport_ != nullptr && transport_->isOpen()) {
        return BackendScanOutcome{true, false, WiaErrorKind::None, "", 0, 0, 0, false, false};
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
        return failure(WiaErrorKind::Offline,
                       "Kein unterstuetzter Epson Perfection 2480 (VID_04B8&PID_0121) "
                       "ueber usbscan.sys gefunden");
    }
    openedInstanceId_ = candidate->deviceInstanceId;

    const TransportResult opened = transport_->open(*candidate);
    if (!opened.ok()) {
        // AccessDenied hier heisst praktisch immer: VueScan/Diag haelt das Geraet.
        return failure(mapTransportStatus(opened.error.status),
                       "Scanner konnte nicht geoeffnet werden: " + opened.error.message +
                           " (laeuft ggf. VueScan oder ein Diagnoseprogramm?)");
    }

    protocol_ = std::make_unique<SnapScanProtocol>(*transport_, nullptr);
    initializer_ = std::make_unique<ScannerInitializer>(*transport_, *protocol_, nullptr);
    engine_ = std::make_unique<ScanEngine>(*transport_, *protocol_, nullptr);

    InitializationOptions options;
    options.firmwareSearchDirectories = {defaultFirmwareDirectory().string()};
    options.allowFirmwareUpload = true; // Dienst muss nach Kaltstart selbststaendig bereit sein
    options.requireFirmwareReferenceMatch = true; // nur die gepruefte Originaldatei hochladen
    options.timeoutMilliseconds = 180000; // Kaltstart-Upload inkl. Neustart/Warmup (DIAG: ~43 s)
    options.cancelFlag = cancelFlag;

    const InitializationResult initialized = initializer_->initialize(options);
    if (!initialized.ok) {
        if (logger_ != nullptr) {
            logger_->error("RealBackend.initialize",
                           "Initialisierung fehlgeschlagen: " + initialized.message);
        }
        transport_->close();
        opened_ = false;
        if (initialized.cancelled || cancelledNow(cancelFlag)) {
            return failure(WiaErrorKind::Cancelled, "Initialisierung abgebrochen", true);
        }
        WiaErrorKind kind = mapProtocolError(initialized.error);
        if (kind == WiaErrorKind::Communication &&
            initialized.message.find("Firmware") != std::string::npos) {
            kind = WiaErrorKind::FirmwareMissing;
        }
        return failure(kind, "Scanner-Initialisierung fehlgeschlagen: " + initialized.message);
    }

    opened_ = true;
    BackendScanOutcome outcome;
    outcome.ok = true;
    outcome.firmwareUploaded = initialized.firmwareUploaded;
    if (logger_ != nullptr) {
        logger_->info("RealBackend.initialize",
                      std::string("Scanner bereit") +
                          (initialized.firmwareUploaded ? " (Firmware hochgeladen)" : ""));
    }
    return outcome;
}

BackendScanOutcome RealBackend::scan(const ScanParameters& parameters,
                                     const ScanCallbacks& callbacks,
                                     std::atomic<bool>* cancelFlag) {
    // Exklusivschutz: kein paralleler Scan, kein paralleler Upload.
    std::unique_lock<std::mutex> scanLock(scanMutex_, std::try_to_lock);
    if (!scanLock.owns_lock()) {
        return failure(WiaErrorKind::Busy, "Ein anderer Scan laeuft bereits");
    }

    // Prozessuebergreifend (TWAIN32/64): dieselbe Scanner-Sperre wie im
    // TWAIN-RealBackend (Dateisperre + benannter Mutex). Haelt ein
    // anderer Prozess die Sperre, ehrlich Busy melden statt parallel
    // aufs Geraet zuzugreifen.
    ScannerLockGuard crossGuard;
    if (crossGuard.busy()) {
        if (logger_ != nullptr) {
            logger_->warn("RealBackend.Mutex",
                          "Scanner belegt (prozessuebergreifende Sperre): " +
                              crossGuard.describe());
        }
        return failure(WiaErrorKind::Busy,
                       "Scanner durch eine andere SnapScan-Komponente belegt (z. B. TWAIN)");
    }
    if (crossGuard.unavailable() && logger_ != nullptr) {
        logger_->warn("RealBackend.Mutex",
                      "Prozessuebergreifende Scanner-Sperre nicht verfuegbar (" +
                          crossGuard.describe() +
                          "); USB-Exklusivitaet bleibt als Rueckfallebene.");
    }

    BackendScanOutcome ready = ensureReady(cancelFlag);
    if (!ready.ok) {
        logOutcome(logger_, "RealBackend.ensureReady", ready);
        return ready;
    }

    ScanOptions options;
    options.cancelFlag = cancelFlag;
    // WIA-Rohdaten-Obergrenze (D-015, auf Benutzeranweisung
    // 2026-12-14): Die Engine-Standardgrenze (768 MiB) lehnte einen
    // A4-Vollscan bei 2400 dpi (~1,72 GB Rohdaten) vor Scanstart ab.
    // Fuer WIA wird die Grenze auf 2047 MiB angehoben: knapp unter
    // dem WIA-LONG-Maximum fuer ITEM_SIZE (2.147.483.647 Byte), der
    // durch die Geometrieobergrenzen (216x297 mm) maximal moegliche
    // WIA-Scan (2400 dpi, Farbe 8 Bit) braucht ~1,72 GB und bleibt
    // darunter. Die Engine prueft die Grenze weiter vor Allokation;
    // der Diag behalt seinen eigenen --max-raw-mb-Schalter.
    options.maxRawBytes = 2047ULL * 1024ULL * 1024ULL;

    const ScanResult result = engine_->scan(parameters, options, callbacks);

    // Transport nach jedem Scan schliessen (Live-Befund 2026-12-13,
    // Test D): Ein offen gehaltenes usbscan-Handle blockierte spaetere
    // Scans (DeviceLocked bei TUR, BulkWrite-Zeitueberschreitung bei
    // INQUIRY). Das erneute Oeffnen inkl. INQUIRY-Init ist bei geladener
    // Firmware kurz; nach Fehler/Abbruch ist ein frischer Init ausserdem
    // sicherer als ein halb offener Zustand.
    if (transport_ != nullptr && transport_->isOpen()) {
        transport_->close();
        opened_ = false;
    }

    BackendScanOutcome outcome;
    outcome.firmwareUploaded = ready.firmwareUploaded;
    if (result.ok) {
        outcome.ok = true;
        outcome.errorKind = WiaErrorKind::None;
        outcome.width = result.image.width;
        outcome.height = result.image.height;
        outcome.channels = result.image.channels;
        outcome.message = result.message;
    } else {
        outcome.ok = false;
        outcome.cancelled = result.cancelled;
        outcome.errorKind = mapScanError(result.error.code);
        if (outcome.errorKind == WiaErrorKind::Communication &&
            !result.error.protocol.ok() &&
            result.error.protocol.status == ProtocolStatus::FirmwareRequired) {
            outcome.errorKind = WiaErrorKind::FirmwareMissing;
        }
        if (outcome.errorKind == WiaErrorKind::Communication &&
            !result.error.protocol.ok()) {
            outcome.errorKind = mapProtocolError(result.error.protocol);
        }
        outcome.message = result.error.message;
        if (outcome.message.empty()) {
            outcome.message = result.message;
        }
    }
    logOutcome(logger_, "RealBackend.scan", outcome);
    return outcome;
}

std::unique_ptr<IScanBackend> createSimulatedBackend() {
    return std::make_unique<SimulatedBackend>();
}

std::unique_ptr<RealBackend> createRealBackend(WiaServiceLogger* logger) {
    return std::make_unique<RealBackend>(logger);
}

std::unique_ptr<IScanBackend> createBackendFromEnvironment(WiaServiceLogger* logger) {
    const char* setting = std::getenv("SNAPSCAN_WIA_BACKEND");
    if (setting != nullptr && std::string(setting) == "SIMULATED") {
        if (logger != nullptr) {
            logger->warn("Backend",
                         "SIMULIERTES Backend aktiv (SNAPSCAN_WIA_BACKEND=SIMULATED): "
                         "keine Hardware, nur zu Testzwecken");
        }
        return createSimulatedBackend();
    }
    return createRealBackend(logger);
}

} // namespace snapscan::wia
