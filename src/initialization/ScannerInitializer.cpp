#include "snapscan/initialization.h"

#include "snapscan/log.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

namespace snapscan {
namespace {

bool transitionAllowed(ScannerState from, ScannerState to) {
    if (from == to) {
        return true;
    }
    if (to == ScannerState::Error || to == ScannerState::Disconnected) {
        return true;
    }
    switch (from) {
        case ScannerState::Disconnected:
            return to == ScannerState::DeviceDetected || to == ScannerState::TransportOpen;
        case ScannerState::DeviceDetected:
            return to == ScannerState::TransportOpen || to == ScannerState::FirmwareStatusUnknown;
        case ScannerState::TransportOpen:
            return to == ScannerState::FirmwareStatusUnknown || to == ScannerState::Initializing;
        case ScannerState::FirmwareStatusUnknown:
            return to == ScannerState::FirmwareRequired || to == ScannerState::FirmwareLoaded ||
                   to == ScannerState::Initializing;
        case ScannerState::FirmwareRequired:
            return to == ScannerState::FirmwareUploading;
        case ScannerState::FirmwareUploading:
            return to == ScannerState::FirmwareLoaded || to == ScannerState::Reconnecting;
        case ScannerState::FirmwareLoaded:
            return to == ScannerState::Reconnecting || to == ScannerState::Initializing ||
                   to == ScannerState::WarmingUp || to == ScannerState::Ready ||
                   to == ScannerState::FirmwareStatusUnknown;
        case ScannerState::Reconnecting:
            return to == ScannerState::FirmwareStatusUnknown || to == ScannerState::Initializing ||
                   to == ScannerState::WarmingUp || to == ScannerState::Ready;
        case ScannerState::Initializing:
            return to == ScannerState::WarmingUp || to == ScannerState::Ready ||
                   to == ScannerState::Busy || to == ScannerState::FirmwareRequired ||
                   to == ScannerState::FirmwareLoaded;
        case ScannerState::WarmingUp:
            return to == ScannerState::Ready || to == ScannerState::Busy;
        case ScannerState::Busy:
            return to == ScannerState::WarmingUp || to == ScannerState::Initializing ||
                   to == ScannerState::Ready || to == ScannerState::FirmwareStatusUnknown;
        case ScannerState::Ready:
            return to == ScannerState::Initializing || to == ScannerState::WarmingUp ||
                   to == ScannerState::FirmwareStatusUnknown;
        case ScannerState::Error:
            return to == ScannerState::DeviceDetected || to == ScannerState::TransportOpen ||
                   to == ScannerState::FirmwareStatusUnknown || to == ScannerState::Initializing;
    }
    return false;
}

bool isSupportedInquiry(const InquiryData& data) {
    const bool vendorOk = data.vendor == "EPSON";
    // Vor dem Firmware-Upload meldet der 2480 "EPSON Scanner" (Rev 0110,
    // Bootloader), danach "EPSON Scanner1" (Hardwaretest 2026-12-12).
    const bool productOk = data.product == "EPSON Scanner1" ||
                           data.product == "EPSON Scanner" ||
                           data.product.find("Perfection2480") != std::string::npos ||
                           data.product.find("2480") != std::string::npos;
    return vendorOk && productOk;
}

ProtocolError makeError(ProtocolStatus status, std::string operation, std::string message) {
    ProtocolError error;
    error.status = status;
    error.operation = std::move(operation);
    error.message = std::move(message);
    return error;
}

} // namespace

std::string scannerStateName(ScannerState state) {
    switch (state) {
        case ScannerState::Disconnected: return "Disconnected";
        case ScannerState::DeviceDetected: return "DeviceDetected";
        case ScannerState::TransportOpen: return "TransportOpen";
        case ScannerState::FirmwareStatusUnknown: return "FirmwareStatusUnknown";
        case ScannerState::FirmwareRequired: return "FirmwareRequired";
        case ScannerState::FirmwareUploading: return "FirmwareUploading";
        case ScannerState::FirmwareLoaded: return "FirmwareLoaded";
        case ScannerState::Reconnecting: return "Reconnecting";
        case ScannerState::Initializing: return "Initializing";
        case ScannerState::WarmingUp: return "WarmingUp";
        case ScannerState::Ready: return "Ready";
        case ScannerState::Busy: return "Busy";
        case ScannerState::Error: return "Error";
    }
    return "Unknown";
}

ScannerInitializer::ScannerInitializer(IScannerTransport& transport, SnapScanProtocol& protocol,
                                       Logger* logger)
    : transport_(transport), protocol_(protocol), logger_(logger) {}

bool ScannerInitializer::transitionTo(ScannerState next, const std::string& reason) {
    if (!transitionAllowed(state_, next)) {
        if (logger_) {
            logger_->error("StateMachine",
                           "Ungültiger Zustandsübergang " + scannerStateName(state_) + " -> " +
                               scannerStateName(next) + " abgelehnt" +
                               (reason.empty() ? "" : " (" + reason + ")"));
        }
        return false;
    }
    if (next != state_) {
        if (logger_) {
            logger_->info("StateMachine",
                          scannerStateName(state_) + " -> " + scannerStateName(next) +
                              (reason.empty() ? "" : " (" + reason + ")"));
        }
        state_ = next;
    }
    return true;
}

bool ScannerInitializer::cancelled(const InitializationOptions& options) const {
    return options.cancelFlag != nullptr && options.cancelFlag->load();
}

bool ScannerInitializer::reopenTransport(const InitializationOptions& options,
                                         std::string& errorMessage) {
    const DeviceInfo before = transport_.getDeviceInfo();
    const std::uint32_t requested =
        options.timeoutMilliseconds == 0 ? 30000 : options.timeoutMilliseconds;
    const std::uint32_t budget = std::min<std::uint32_t>(requested, 60000);
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(budget);
    int attempt = 0;
    while (!cancelled(options)) {
        ++attempt;
        transport_.close();
        const std::vector<DeviceCandidate> candidates = transport_.enumerateDevices();
        const DeviceCandidate* match = nullptr;
        for (const DeviceCandidate& candidate : candidates) {
            if (!before.deviceInstanceId.empty() &&
                candidate.deviceInstanceId == before.deviceInstanceId) {
                match = &candidate;
                break;
            }
        }
        if (match == nullptr) {
            for (const DeviceCandidate& candidate : candidates) {
                if (candidate.vendorId == before.vendorId &&
                    candidate.productId == before.productId) {
                    match = &candidate;
                    break;
                }
            }
        }
        if (match != nullptr) {
            const TransportResult opened = transport_.open(*match);
            if (opened.ok()) {
                transport_.setTimeout(options.timeoutMilliseconds);
                if (logger_) {
                    logger_->info("Initialize",
                                  "Transport nach Firmware-Upload neu geöffnet (Versuch " +
                                      std::to_string(attempt) + ")");
                }
                return true;
            }
            errorMessage = opened.error.message;
        } else {
            errorMessage = "Kein passender Scannerkandidat nach Firmware-Upload gefunden";
        }
        if (logger_) {
            logger_->warn("Initialize",
                          "Reopen-Versuch " + std::to_string(attempt) +
                              " fehlgeschlagen: " + errorMessage);
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    if (cancelled(options)) {
        errorMessage = "Reopen nach Firmware-Upload abgebrochen";
    }
    return false;
}

void ScannerInitializer::fail(InitializationResult& result, const ProtocolError& error,
                              const std::string& message, ScannerState errorState) {
    result.error = error;
    result.message = message;
    (void)transitionTo(errorState, message);
    result.state = state_;
    if (logger_) {
        logger_->error("Initialize", message);
    }
}

InitializationResult ScannerInitializer::firmwareStatus() {
    InitializationResult result;
    if (!transport_.isOpen()) {
        result.error = makeError(ProtocolStatus::TransportError, "FIRMWARE STATUS",
                                 "Transport ist nicht geöffnet (Scanner nicht verbunden?)");
        result.error.transportStatus = TransportStatus::NotOpen;
        result.message = result.error.message;
        (void)transitionTo(ScannerState::Error, result.message);
        result.state = state_;
        return result;
    }
    if (state_ == ScannerState::Disconnected) {
        (void)transitionTo(ScannerState::DeviceDetected, "Transport bereits geöffnet");
        (void)transitionTo(ScannerState::TransportOpen);
    }
    (void)transitionTo(ScannerState::FirmwareStatusUnknown, "INQUIRY 120 Byte");
    const auto inquiry = protocol_.inquiry(120);
    if (!inquiry.ok()) {
        fail(result, inquiry.error, "INQUIRY fehlgeschlagen: " + inquiry.error.message);
        return result;
    }
    result.inquiry = inquiry.data;
    result.hasInquiry = true;
    if (inquiry.data.firmwareRequired) {
        (void)transitionTo(ScannerState::FirmwareRequired, "HWST & 0x02 gesetzt");
        result.message = "Firmware erforderlich (HWST & 0x02)";
    } else {
        (void)transitionTo(ScannerState::FirmwareLoaded, "HWST & 0x02 klar");
        result.message = "Firmware bereits geladen (HWST & 0x02 klar)";
    }
    result.ok = true;
    result.state = state_;
    return result;
}

LampStatus ScannerInitializer::lampStatus() {
    LampStatus status;
    if (!transport_.isOpen()) {
        status.message = "Transport ist nicht geöffnet; Lampenstatus unbekannt";
        return status;
    }
    const SimpleResult tur = protocol_.testUnitReady();
    if (tur.ok()) {
        status.ready = true;
        status.known = true;
        status.message = "Scanner bereit (TEST UNIT READY erfolgreich); "
                         "kein separater Lampenstatus im Protokoll";
        return status;
    }
    status.sense = protocol_.lastSense();
    if (status.sense.valid && status.sense.senseKey == 0x02) {
        status.warmingUp = true;
        status.known = true;
        status.message = "Scanner im Aufwärmen (Sense-Key 0x02, ASC/ASCQ 0x04/0x01, "
                         "ASI1=" +
                         std::to_string(status.sense.additionalSenseInfo1) + " s)";
        return status;
    }
    status.message = "Bereitschaft unbekannt: " + tur.error.message;
    return status;
}

InitializationResult ScannerInitializer::waitForReady(std::uint32_t timeoutMilliseconds) {
    InitializationResult result;
    if (!transport_.isOpen()) {
        result.error = makeError(ProtocolStatus::TransportError, "WAIT READY",
                                 "Transport ist nicht geöffnet (Scanner nicht verbunden?)");
        result.error.transportStatus = TransportStatus::NotOpen;
        result.message = result.error.message;
        (void)transitionTo(ScannerState::Error, result.message);
        result.state = state_;
        return result;
    }
    if (state_ == ScannerState::Disconnected || state_ == ScannerState::DeviceDetected) {
        (void)transitionTo(ScannerState::DeviceDetected, "Transport bereits geöffnet");
        (void)transitionTo(ScannerState::TransportOpen);
    }
    if (state_ == ScannerState::TransportOpen || state_ == ScannerState::Ready ||
        state_ == ScannerState::Error || state_ == ScannerState::Busy) {
        (void)transitionTo(ScannerState::Initializing, "Bereitschaftsabfrage");
    }
    (void)transitionTo(ScannerState::WarmingUp, "Protokollwartung über TEST UNIT READY/Sense");
    const auto ready = protocol_.waitReady(timeoutMilliseconds);
    if (ready.ok()) {
        (void)transitionTo(ScannerState::Ready, "TEST UNIT READY erfolgreich");
        result.ok = true;
        result.message = "Scanner bereit (TEST UNIT READY erfolgreich)";
    } else if (ready.error.status == ProtocolStatus::Busy ||
               ready.error.status == ProtocolStatus::ScannerNotReady ||
               ready.error.status == ProtocolStatus::CheckCondition) {
        (void)transitionTo(ScannerState::Busy, ready.error.message);
        result.error = ready.error;
        result.message = "Scanner weiterhin beschäftigt/initialisierend: " + ready.error.message;
    } else {
        fail(result, ready.error, "Bereitschaftsabfrage fehlgeschlagen: " + ready.error.message);
        return result;
    }
    result.state = state_;
    return result;
}

InitializationResult ScannerInitializer::initialize(const InitializationOptions& options) {
    InitializationResult result;
    const auto started = std::chrono::steady_clock::now();
    auto finish = [&]() {
        result.state = state_;
        result.elapsedMilliseconds = static_cast<double>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started)
                .count());
        return result;
    };
    auto cancelledResult = [&](const char* where) {
        result.cancelled = true;
        result.error = makeError(ProtocolStatus::Cancelled, "INITIALIZE",
                                 std::string("Initialisierung abgebrochen (") + where + ")");
        result.message = result.error.message;
        (void)transitionTo(ScannerState::Error, result.message);
        return finish();
    };

    if (cancelled(options)) {
        return cancelledResult("vor Beginn");
    }
    if (!transport_.isOpen()) {
        result.error = makeError(ProtocolStatus::TransportError, "INITIALIZE",
                                 "Transport ist nicht geöffnet (Scanner nicht verbunden?)");
        result.error.transportStatus = TransportStatus::NotOpen;
        (void)transitionTo(ScannerState::Error, result.error.message);
        return finish();
    }

    // Einstieg in die Zustandsmaschine (auch für wiederholte Initialisierung).
    if (state_ == ScannerState::Disconnected) {
        (void)transitionTo(ScannerState::DeviceDetected, "Gerät über Transport geöffnet");
        (void)transitionTo(ScannerState::TransportOpen);
    }
    if (!transitionTo(ScannerState::FirmwareStatusUnknown, "Firmwarezustand per INQUIRY prüfen")) {
        // Z. B. nach vorherigem --firmware-status (Zustand FirmwareRequired):
        // über Error (wiederherstellbar) in die Probesequenz zurück.
        (void)transitionTo(ScannerState::Error, "Neustart der Probesequenz");
        (void)transitionTo(ScannerState::FirmwareStatusUnknown, "Firmwarezustand per INQUIRY prüfen");
    }
    (void)transitionTo(ScannerState::Initializing, "INQUIRY-Probe (vor Firmware-Upload kein TUR)");

    // Wichtige Abweichung von der SANE-Reihenfolge (dort: wait_ready vor
    // INQUIRY): Der 2480-Bootloader antwortet vor dem Firmware-Upload
    // nachweislich nicht auf TEST UNIT READY (Hardwaretest 2026-12-12,
    // ReadFile hing >10 min), INQUIRY funktioniert dagegen sofort und
    // meldet HWST & 0x02. Deshalb: erst INQUIRY, bei Bedarf Upload, danach
    // waitReady. Meldet die INQUIRY Busy (Aufwärmen bei bereits geladener
    // Firmware), wird einmalig per waitReady gewartet und wiederholt.
    auto inquiry = protocol_.inquiry(120);
    if (cancelled(options)) {
        return cancelledResult("INQUIRY");
    }
    if (!inquiry.ok() &&
        (inquiry.error.status == ProtocolStatus::Busy ||
         inquiry.error.status == ProtocolStatus::CheckCondition ||
         inquiry.error.status == ProtocolStatus::ScannerNotReady)) {
        const auto ready = protocol_.waitReady(options.timeoutMilliseconds);
        if (!ready.ok()) {
            if (ready.error.status == ProtocolStatus::Busy ||
                ready.error.status == ProtocolStatus::ScannerNotReady ||
                ready.error.status == ProtocolStatus::CheckCondition) {
                (void)transitionTo(ScannerState::Busy, ready.error.message);
            }
            fail(result, ready.error,
                 "Bereitschaft vor INQUIRY fehlgeschlagen: " + ready.error.message);
            return finish();
        }
        inquiry = protocol_.inquiry(120);
        if (cancelled(options)) {
            return cancelledResult("INQUIRY (Wiederholung)");
        }
    }
    if (!inquiry.ok()) {
        fail(result, inquiry.error, "INQUIRY fehlgeschlagen: " + inquiry.error.message);
        return finish();
    }
    if (!isSupportedInquiry(inquiry.data)) {
        ProtocolError error = makeError(ProtocolStatus::UnsupportedDevice, "INQUIRY",
            "Nicht unterstützter Scannertyp: vendor=\"" + inquiry.data.vendor +
                "\" product=\"" + inquiry.data.product + "\"");
        fail(result, error, error.message);
        return finish();
    }
    result.inquiry = inquiry.data;
    result.hasInquiry = true;

    if (inquiry.data.firmwareRequired) {
        (void)transitionTo(ScannerState::FirmwareRequired, "HWST & 0x02 gesetzt");
        if (!options.allowFirmwareUpload) {
            result.message =
                "Firmware erforderlich (HWST & 0x02), aber kein Upload freigegeben. "
                "Mit --upload-firmware (oder --initialize) erneut ausführen.";
            result.error = makeError(ProtocolStatus::FirmwareRequired, "FIRMWARE STATUS",
                                     result.message);
            return finish();
        }
        const auto found = FirmwareManager::findFirmware(options.firmwarePath,
                                                         options.firmwareSearchDirectories);
        if (!found.has_value()) {
            const std::string wanted = options.firmwarePath.value_or(kExpectedFirmwareFileName);
            ProtocolError error = makeError(ProtocolStatus::InvalidArgument, "FIRMWARE",
                "Keine geeignete Firmwaredatei gefunden (gesucht: " + wanted + ")");
            fail(result, error, error.message);
            return finish();
        }
        FirmwareImage image = FirmwareManager::load(*found, options.requireFirmwareReferenceMatch);
        result.firmware = image.info;
        result.hasFirmwareInfo = true;
        if (logger_) {
            logger_->info("Firmware", "Datei=" + image.info.path +
                                          " Größe=" + std::to_string(image.info.fileSize) +
                                          " Payload=" + std::to_string(image.info.payloadLength) +
                                          " SHA256=" + image.info.sha256Hex);
        }
        if (!image.valid()) {
            ProtocolError error = makeError(ProtocolStatus::InvalidArgument, "FIRMWARE",
                "Firmwaredatei ungültig (" + FirmwareManager::statusName(image.info.status) +
                    "): " + image.info.message);
            fail(result, error, error.message);
            return finish();
        }
        (void)transitionTo(ScannerState::FirmwareUploading, "SEND 0x87");
        auto progress = [&](std::size_t sent, std::size_t total) {
            if (cancelled(options)) {
                return false;
            }
            return options.progress ? options.progress(sent, total) : true;
        };
        const FirmwareSendResult sent = protocol_.sendFirmware(image.payload, progress);
        result.firmwareResponseMissing = sent.responseMissing;
        if (!sent.ok()) {
            if (sent.error.status == ProtocolStatus::Cancelled || cancelled(options)) {
                return cancelledResult("Firmware-Upload");
            }
            fail(result, sent.error,
                 "Firmware-Upload fehlgeschlagen bei " + std::to_string(sent.bytesSent) +
                     "/" + std::to_string(image.payload.size()) + " Byte: " + sent.error.message);
            return finish();
        }
        result.firmwareUploaded = true;
        (void)transitionTo(ScannerState::FirmwareLoaded, "Upload abgeschlossen");
        // Das Gerät startet nach dem Upload neu (Hardwaretest 2026-12-12:
        // Abschlussstatus GOOD, danach BulkRead Win32 31 an der alten
        // Handle). Zustand Reconnecting dokumentiert die Neu-Probe; bei
        // Transportfehler wird die Handle über Reopen erneuert.
        (void)transitionTo(ScannerState::Reconnecting,
                          "Neu-Probe nach Upload (Gerät startet neu)");
        (void)transitionTo(ScannerState::FirmwareStatusUnknown, "Verifikation nach Upload");

        auto readyAfter = protocol_.waitReady(options.timeoutMilliseconds);
        if (!readyAfter.ok() &&
            readyAfter.error.status == ProtocolStatus::TransportError && !cancelled(options)) {
            if (logger_) {
                logger_->warn("Initialize",
                              "Transport nach Firmware-Upload fehlgeschlagen (" +
                                  readyAfter.error.message + "); Reopen wird versucht");
            }
            std::string reopenError;
            if (reopenTransport(options, reopenError)) {
                result.transportReopened = true;
                readyAfter = protocol_.waitReady(options.timeoutMilliseconds);
            } else if (logger_) {
                logger_->warn("Initialize", "Reopen nach Upload fehlgeschlagen: " + reopenError);
            }
        }
        if (cancelled(options)) {
            return cancelledResult("Reopen nach Firmware-Upload");
        }
        if (!readyAfter.ok()) {
            fail(result, readyAfter.error,
                 "Nach Firmware-Upload nicht bereit: " + readyAfter.error.message);
            return finish();
        }
        const auto mini = protocol_.miniInquiry();
        if (!mini.ok()) {
            fail(result, mini.error,
                 "Mini-INQUIRY nach Firmware-Upload fehlgeschlagen: " + mini.error.message);
            return finish();
        }
        if (mini.data.model != "EPSON Scanner1" &&
            mini.data.model.find("2480") == std::string::npos &&
            mini.data.model.find("Scanner1") == std::string::npos) {
            ProtocolError error = makeError(ProtocolStatus::UnsupportedDevice, "INQUIRY (mini)",
                "Nach Firmware-Upload nicht unterstütztes Modell: \"" + mini.data.model + "\"");
            fail(result, error, error.message);
            return finish();
        }
        const auto verify = protocol_.inquiry(120);
        if (!verify.ok()) {
            fail(result, verify.error,
                 "INQUIRY nach Firmware-Upload fehlgeschlagen: " + verify.error.message);
            return finish();
        }
        if (verify.data.firmwareRequired) {
            ProtocolError error = makeError(ProtocolStatus::FirmwareRequired, "INQUIRY",
                "Nach Firmware-Upload weiterhin HWST & 0x02 gesetzt");
            fail(result, error, error.message);
            return finish();
        }
        result.inquiry = verify.data;
        result.hasInquiry = true;
        (void)transitionTo(ScannerState::FirmwareLoaded, "Upload verifiziert (HWST klar)");
    } else {
        (void)transitionTo(ScannerState::FirmwareLoaded, "HWST & 0x02 klar, kein Upload nötig");
    }

    if (cancelled(options)) {
        return cancelledResult("vor Lampen-/Bereitschaftsphase");
    }
    (void)transitionTo(ScannerState::WarmingUp,
                      "Lampen-/Bereitschaftsprüfung über TEST UNIT READY");
    const auto lampReady = protocol_.waitReady(options.timeoutMilliseconds);
    if (!lampReady.ok()) {
        if (lampReady.error.status == ProtocolStatus::Busy ||
            lampReady.error.status == ProtocolStatus::ScannerNotReady ||
            lampReady.error.status == ProtocolStatus::CheckCondition) {
            (void)transitionTo(ScannerState::Busy, lampReady.error.message);
        }
        fail(result, lampReady.error,
             "Bereitschaft nach Initialisierung fehlgeschlagen: " + lampReady.error.message);
        return finish();
    }

    // Optionale 139-Byte-INQUIRY (Epson-Zusatzdaten) wie SANE nach geladener
    // Firmware. Ein Fehlschlag hier entwertet die erfolgreiche 120-Byte-
    // INQUIRY nicht, wird aber geloggt.
    const auto inquiry139 = protocol_.inquiry(139);
    if (inquiry139.ok()) {
        result.inquiry = inquiry139.data;
        result.hasInquiry = true;
    } else if (logger_) {
        logger_->warn("Initialize",
                      "INQUIRY 139 Byte fehlgeschlagen (120-Byte-Ergebnis bleibt gültig): " +
                          inquiry139.error.message);
    }

    (void)transitionTo(ScannerState::Ready, "TEST UNIT READY + INQUIRY erfolgreich");
    result.ok = true;
    result.message = result.firmwareUploaded
        ? "Scanner initialisiert und bereit (Firmware hochgeladen und verifiziert)"
        : "Scanner initialisiert und bereit (Firmware war bereits geladen)";
    return finish();
}

} // namespace snapscan
