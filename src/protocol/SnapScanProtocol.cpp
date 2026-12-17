#include "snapscan/protocol.h"

#include "snapscan/log.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <sstream>
#include <thread>

namespace snapscan {
namespace {

constexpr std::uint8_t kOpcodeTestUnitReady = 0x00;
constexpr std::uint8_t kOpcodeRequestSense = 0x03;
constexpr std::uint8_t kOpcodeInquiry = 0x12;
constexpr std::uint8_t kOpcodeReserveUnit = 0x16;
constexpr std::uint8_t kOpcodeReleaseUnit = 0x17;
constexpr std::uint8_t kOpcodeScan = 0x1b;
constexpr std::uint8_t kOpcodeSetWindow = 0x24;
constexpr std::uint8_t kOpcodeRead = 0x28;
constexpr std::uint8_t kOpcodeSend = 0x2a;

constexpr std::uint8_t kScsiGood = 0x00;
constexpr std::uint8_t kScsiCheckCondition = 0x01;
constexpr std::uint8_t kScsiBusy = 0x04;

// Bulk-Endpunkte des Perfection 2480 laut USB-Deskriptor/Pipe-Konfiguration
// (Hardwaretest 2026-12-11: OUT 0x02, IN 0x81). Über usbscan.sys wählt der
// Treiber die Pipe selbst; die Adresse dient der korrekten Protokollierung.
constexpr std::uint8_t kEndpointOut = 0x02;
constexpr std::uint8_t kEndpointIn = 0x81;

constexpr std::uint8_t kTransactionWrite = 0xf8;
constexpr std::uint8_t kTransactionRead = 0xf9;
constexpr std::uint8_t kTransactionCompleted = 0xfb;

std::size_t commandLengthForOpcode(std::uint8_t opcode) {
    switch (opcode) {
        case 0x00: // TEST UNIT READY
        case 0x03: // REQUEST SENSE
        case 0x12: // INQUIRY
        case 0x16: // RESERVE UNIT (nur dokumentiert, in Etappe 2 nicht gesendet)
        case 0x17: // RELEASE UNIT (nur dokumentiert, in Etappe 2 nicht gesendet)
        case 0x1d: // SEND DIAGNOSTIC (bewusst nicht verwendet)
        case 0x1b: // SCAN (Etappe 3+)
            return 6;
        case 0x2a: // SEND (Etappe 3+)
        case 0x24: // SET WINDOW (Etappe 3+)
        case 0x28: // READ (Etappe 3+)
        case 0x34: // GET DATA BUFFER STATUS
            return 10;
        default:
            return 0;
    }
}

bool readField(std::span<const std::uint8_t> raw, std::size_t offset, std::size_t length,
               std::string& out) {
    if (offset + length > raw.size()) {
        return false;
    }
    std::string value;
    value.reserve(length);
    for (std::size_t i = 0; i < length; ++i) {
        const std::uint8_t byte = raw[offset + i];
        if (byte == 0) {
            break;
        }
        if (byte < 0x20 || byte > 0x7e) {
            return false;
        }
        value.push_back(static_cast<char>(byte));
    }
    while (!value.empty() && value.back() == ' ') {
        value.pop_back();
    }
    out = value;
    return true;
}

std::uint16_t be16(std::span<const std::uint8_t> raw, std::size_t offset) {
    return static_cast<std::uint16_t>((raw[offset] << 8) | raw[offset + 1]);
}

void putBe16(std::span<std::uint8_t> target, std::size_t offset, std::uint16_t value) {
    target[offset] = static_cast<std::uint8_t>((value >> 8) & 0xff);
    target[offset + 1] = static_cast<std::uint8_t>(value & 0xff);
}

void putBe24(std::span<std::uint8_t> target, std::size_t offset, std::uint32_t value) {
    target[offset] = static_cast<std::uint8_t>((value >> 16) & 0xff);
    target[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xff);
    target[offset + 2] = static_cast<std::uint8_t>(value & 0xff);
}

void putBe32(std::span<std::uint8_t> target, std::size_t offset, std::uint32_t value) {
    target[offset] = static_cast<std::uint8_t>((value >> 24) & 0xff);
    target[offset + 1] = static_cast<std::uint8_t>((value >> 16) & 0xff);
    target[offset + 2] = static_cast<std::uint8_t>((value >> 8) & 0xff);
    target[offset + 3] = static_cast<std::uint8_t>(value & 0xff);
}

ProtocolError makeProtocolError(ProtocolStatus status, std::string_view operation,
                                 std::string message) {
    ProtocolError error;
    error.status = status;
    error.operation = std::string(operation);
    error.message = std::move(message);
    return error;
}

} // namespace

SnapScanProtocol::SnapScanProtocol(IScannerTransport& transport, Logger* logger)
    : transport_(transport), logger_(logger) {}

bool SnapScanProtocol::parseMiniInquiry(std::span<const std::uint8_t> raw, MiniInquiryData& out,
                                        std::string& error) {
    out = MiniInquiryData{};
    if (raw.size() < 36) {
        error = "Mini-INQUIRY-Antwort ist kürzer als 36 Byte";
        return false;
    }
    if (!readField(raw, 8, 7, out.vendor) || !readField(raw, 16, 16, out.model)) {
        error = "Mini-INQUIRY enthält nicht druckbare Hersteller-/Modellfelder";
        return false;
    }
    out.raw.assign(raw.begin(), raw.end());
    return true;
}

bool SnapScanProtocol::parseInquiry(std::span<const std::uint8_t> raw, InquiryData& out,
                                    std::string& error) {
    out = InquiryData{};
    if (raw.size() < 41) {
        error = "INQUIRY-Antwort ist kürzer als 41 Byte (HWST-Byte fehlt)";
        return false;
    }
    if (!readField(raw, 8, 7, out.vendor) || !readField(raw, 16, 16, out.product) ||
        !readField(raw, 32, 4, out.revision)) {
        error = "INQUIRY enthält nicht druckbare ASCII-Felder";
        return false;
    }
    out.raw.assign(raw.begin(), raw.end());
    out.deviceType = raw.size() > 0 ? raw[0] : 0;
    out.hardwareConfig = raw[37];
    out.hardwareStatus = raw[40];
    out.hardwareModelId = raw.size() > 41 ? raw[41] : 0;
    if (raw.size() >= 44) {
        out.pixelsPerLine = be16(raw, 42);
    }
    if (raw.size() >= 46) {
        out.bytesPerLine = be16(raw, 44);
    }
    if (raw.size() > 132) {
        out.bytesPerLine += static_cast<std::uint32_t>(raw[132]) << 16;
    }
    if (raw.size() >= 48) {
        out.lines = be16(raw, 46);
    }
    if (raw.size() >= 50) {
        out.opticalResolution = be16(raw, 48);
    }
    if (raw.size() > 138) {
        out.epsonHardwareConfig = raw[138];
    }
    // Etappe 4: Scan-/Sensorgeometrie wie SANE inquiry() (snapscan-scsi.c):
    // Byte 51 Scan-Geschwindigkeit, Bytes 52/53 Exposure-Ziffern,
    // Bytes 54/55 G2R-/B2R-Differenzen als Vorzeichen-Betrag (Bit 7 = negativ).
    if (raw.size() >= 56) {
        out.scanSpeed = raw[51];
        const double exposure = static_cast<double>(raw[52]) +
                                static_cast<double>(raw[53]) / 10.0;
        out.millisecondsPerLine = exposure * static_cast<double>(out.scanSpeed);
        auto signMagnitude = [](std::uint8_t byte) -> std::int8_t {
            return (byte & 0x80) != 0 ? static_cast<std::int8_t>(-(byte & 0x7f))
                                     : static_cast<std::int8_t>(byte & 0x7f);
        };
        out.greenToRedDiff = signMagnitude(raw[54]);
        out.blueToRedDiff = signMagnitude(raw[55]);
        const std::int8_t minDiff = std::min({out.greenToRedDiff, out.blueToRedDiff,
                                              static_cast<std::int8_t>(0)});
        out.chromaOffset[0] = static_cast<std::uint8_t>(-minDiff);
        out.chromaOffset[1] = static_cast<std::uint8_t>(out.greenToRedDiff - minDiff);
        out.chromaOffset[2] = static_cast<std::uint8_t>(out.blueToRedDiff - minDiff);
        out.chromaLines = std::max({out.chromaOffset[0], out.chromaOffset[1],
                                    out.chromaOffset[2]});
    }
    out.firmwareRequired = (out.hardwareStatus & 0x02) != 0;
    out.firmwareLoaded = !out.firmwareRequired;
    return true;
}

bool SnapScanProtocol::parseSense(std::span<const std::uint8_t> raw, SenseData& out) {
    out = SenseData{};
    if (raw.size() < 20 || (raw[0] & 0x80) == 0) {
        return false;
    }
    out.valid = true;
    out.senseKey = static_cast<std::uint8_t>(raw[2] & 0x0f);
    out.additionalSenseCode = raw[12];
    out.additionalSenseQualifier = raw[13];
    out.additionalSenseInfo1 = raw[18];
    out.additionalSenseInfo2 = raw[19];
    out.raw.assign(raw.begin(), raw.end());
    return true;
}

MiniInquiryResult SnapScanProtocol::miniInquiry() {
    MiniInquiryResult result;
    const std::array<std::uint8_t, 6> command{ kOpcodeInquiry, 0, 0, 0, 36, 0 };
    std::array<std::uint8_t, 36> data{};
    result.error = performCommand("INQUIRY (mini, 36 Byte)", command, command.size(), data);
    if (!result.error.ok()) {
        return result;
    }
    std::string parseError;
    if (!parseMiniInquiry(data, result.data, parseError)) {
        result.error = makeProtocolError(ProtocolStatus::InvalidResponse, "INQUIRY (mini)",
                                         parseError);
    }
    return result;
}

InquiryResult SnapScanProtocol::inquiry(std::uint16_t allocationLength) {
    InquiryResult result;
    if (allocationLength < 36 || allocationLength > 139) {
        result.error = makeProtocolError(ProtocolStatus::InvalidArgument, "INQUIRY",
                                         "Allokationslänge muss zwischen 36 und 139 Byte liegen");
        return result;
    }
    const std::array<std::uint8_t, 6> command{ kOpcodeInquiry, 0, 0, 0,
                                               static_cast<std::uint8_t>(allocationLength), 0 };
    std::vector<std::uint8_t> data(allocationLength, 0);
    result.error = performCommand("INQUIRY", command, command.size(), data);
    if (!result.error.ok()) {
        return result;
    }
    std::string parseError;
    if (!parseInquiry(data, result.data, parseError)) {
        result.error = makeProtocolError(ProtocolStatus::InvalidResponse, "INQUIRY", parseError);
    }
    return result;
}

SimpleResult SnapScanProtocol::testUnitReady() {
    const std::array<std::uint8_t, 6> command{ kOpcodeTestUnitReady, 0, 0, 0, 0, 0 };
    SimpleResult result;
    result.error = performCommand("TEST UNIT READY", command, command.size(), {});
    return result;
}

SenseResult SnapScanProtocol::requestSense() {
    SenseResult result;
    const std::array<std::uint8_t, 6> command{ kOpcodeRequestSense, 0, 0, 0, 20, 0 };
    std::array<std::uint8_t, 20> data{};
    result.error = performCommand("REQUEST SENSE", command, command.size(), data);
    if (!result.error.ok()) {
        return result;
    }
    if (!parseSense(data, result.data)) {
        result.error = makeProtocolError(ProtocolStatus::InvalidResponse, "REQUEST SENSE",
                                         "Sense-Antwort ist ungültig (Bit 7 oder Länge)");
        return result;
    }
    lastSense_ = result.data;
    return result;
}

SimpleResult SnapScanProtocol::waitReady(std::uint32_t timeoutMilliseconds) {
    SimpleResult result;
    const auto started = std::chrono::steady_clock::now();
    auto elapsed = [&]() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - started)
            .count();
    };

    TransportStatus lastTransportStatus = TransportStatus::Ok;
    while (elapsed() < static_cast<long long>(timeoutMilliseconds)) {
        SimpleResult ready = testUnitReady();
        lastTransportStatus = ready.error.transportStatus;
        if (ready.error.ok()) {
            result.error = ProtocolError{};
            return result;
        }
        result.error = ready.error;
        if (ready.error.status == ProtocolStatus::TransportError) {
            return result;
        }
        // Timeout wie SANE wait_scanner_ready weiter versuchen (der Scanner
        // startet z. B. nach dem Firmware-Upload neu und antwortet zeitweise
        // nicht); nur das Gesamt-Timeout begrenzt die Schleife.

        long long delay = 250;
        if (ready.error.status == ProtocolStatus::Busy ||
            ready.error.status == ProtocolStatus::CheckCondition) {
            if (lastSense_.valid && lastSense_.additionalSenseInfo1 > 0) {
                // SANE wait_scanner_ready schläft die vom Scanner gemeldete
                // Wartezeit (Sense-Byte 18) voll aus; Hardwaretest 2026-12-11:
                // Perfection 2480 meldet bis zu ~16 s Aufwärmzeit. Nur durch
                // das Gesamt-Timeout begrenzt (unten), keine 5-s-Kappe.
                delay = static_cast<long long>(lastSense_.additionalSenseInfo1) * 1000LL;
            }
        } else if (ready.error.status == ProtocolStatus::ScannerError) {
            return result;
        }
        const long long remaining = static_cast<long long>(timeoutMilliseconds) - elapsed();
        if (remaining <= 0) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(delay, remaining)));
    }

    result.error = makeProtocolError(ProtocolStatus::ScannerNotReady, "TEST UNIT READY",
                                     "Scanner wurde innerhalb des Timeouts nicht bereit");
    result.error.transportStatus = lastTransportStatus;
    return result;
}

std::string SnapScanProtocol::protocolStatusName(ProtocolStatus status) {
    switch (status) {
        case ProtocolStatus::Ok: return "Ok";
        case ProtocolStatus::InvalidArgument: return "InvalidArgument";
        case ProtocolStatus::TransportError: return "TransportError";
        case ProtocolStatus::Timeout: return "Timeout";
        case ProtocolStatus::InvalidResponse: return "InvalidResponse";
        case ProtocolStatus::CheckCondition: return "CheckCondition";
        case ProtocolStatus::Busy: return "Busy";
        case ProtocolStatus::ScannerNotReady: return "ScannerNotReady";
        case ProtocolStatus::ScannerError: return "ScannerError";
        case ProtocolStatus::FirmwareRequired: return "FirmwareRequired";
        case ProtocolStatus::UnsupportedDevice: return "UnsupportedDevice";
        case ProtocolStatus::Cancelled: return "Cancelled";
    }
    return "Unknown";
}

ProtocolError SnapScanProtocol::failTransport(std::string_view operation,
                                              const TransportResult& result) {
    ProtocolError error;
    error.operation = std::string(operation);
    error.transportStatus = result.error.status;
    error.win32Error = result.error.win32Error;
    error.message = result.error.message.empty() ? transportStatusName(result.error.status)
                                                 : result.error.message;
    switch (result.error.status) {
        case TransportStatus::Timeout:
            error.status = ProtocolStatus::Timeout;
            break;
        case TransportStatus::ShortTransfer:
        case TransportStatus::InvalidResponse:
            error.status = ProtocolStatus::InvalidResponse;
            break;
        case TransportStatus::Busy:
            error.status = ProtocolStatus::Busy;
            break;
        case TransportStatus::InvalidArgument:
            error.status = ProtocolStatus::InvalidArgument;
            break;
        default:
            error.status = ProtocolStatus::TransportError;
            break;
    }
    return error;
}

ProtocolError SnapScanProtocol::readStatusBlock(std::string_view operation,
                                                std::uint8_t& transactionStatus,
                                                std::uint8_t& scsiStatus) {
    std::array<std::uint8_t, 8> buffer{};
    std::size_t bytesRead = 0;
    TransportResult result = transport_.bulkRead(buffer, bytesRead, kEndpointIn);
    if (!result.ok()) {
        return failTransport(operation, result);
    }
    if (bytesRead != buffer.size()) {
        ProtocolError error = makeProtocolError(
            ProtocolStatus::InvalidResponse, operation,
            "Statusblock enthält nur " + std::to_string(bytesRead) + " statt 8 Byte");
        error.transportStatus = TransportStatus::ShortTransfer;
        return error;
    }
    transactionStatus = buffer[0];
    scsiStatus = static_cast<std::uint8_t>((buffer[1] & 0x3e) >> 1);
    return ProtocolError{};
}

ProtocolError SnapScanProtocol::handleScsiStatus(std::string_view operation,
                                                 std::uint8_t opcode,
                                                 std::uint8_t transactionStatus,
                                                 std::uint8_t scsiStatus,
                                                 bool& stopTransaction) {
    stopTransaction = false;
    if (scsiStatus == kScsiGood) {
        return ProtocolError{};
    }

    ProtocolError error;
    error.operation = std::string(operation);
    error.transactionStatus = transactionStatus;
    error.scannerStatusByte = scsiStatus;
    stopTransaction = true;

    if (scsiStatus == kScsiCheckCondition) {
        if (opcode == kOpcodeRequestSense) {
            error.status = ProtocolStatus::CheckCondition;
            error.message = "REQUEST SENSE meldete erneut CHECK CONDITION";
            return error;
        }
        SenseResult sense = requestSense();
        if (sense.ok()) {
            lastSense_ = sense.data;
            error.win32Error = 0;
            std::ostringstream stream;
            stream << "CHECK CONDITION (Sense-Key 0x" << std::hex << static_cast<int>(lastSense_.senseKey)
                   << ", ASC/ASCQ 0x" << static_cast<int>(lastSense_.additionalSenseCode) << "/0x"
                   << static_cast<int>(lastSense_.additionalSenseQualifier) << ")";
            error.message = stream.str();
            error.status = lastSense_.senseKey == 0x02 ? ProtocolStatus::Busy
                                                       : ProtocolStatus::CheckCondition;
            return error;
        }
        error = sense.error;
        error.operation = std::string(operation);
        error.transactionStatus = transactionStatus;
        error.scannerStatusByte = scsiStatus;
        if (error.message.empty()) {
            error.message = "CHECK CONDITION und REQUEST SENSE fehlgeschlagen";
        }
        return error;
    }
    if (scsiStatus == kScsiBusy) {
        error.status = ProtocolStatus::Busy;
        error.message = "Scanner meldete BUSY";
        return error;
    }
    error.status = ProtocolStatus::ScannerError;
    error.message = "Scanner meldete SCSI-Status 0x" +
                    std::to_string(scsiStatus);
    return error;
}

ProtocolError SnapScanProtocol::performCommand(std::string_view operation,
                                               std::span<const std::uint8_t> command,
                                               std::size_t commandLength,
                                               std::span<std::uint8_t> responseData) {
    if (command.empty()) {
        return makeProtocolError(ProtocolStatus::InvalidArgument, operation, "Leeres Kommando");
    }
    const std::uint8_t opcode = command[0];
    const std::size_t expectedLength = commandLengthForOpcode(opcode);
    if (expectedLength == 0 || commandLength != expectedLength || command.size() < commandLength) {
        return makeProtocolError(ProtocolStatus::InvalidArgument, operation,
                                 "Kommando-Länge passt nicht zum Opcode");
    }
    if (!transport_.isOpen()) {
        ProtocolError error = makeProtocolError(ProtocolStatus::TransportError, operation,
                                                 "Transport ist nicht geöffnet");
        error.transportStatus = TransportStatus::NotOpen;
        return error;
    }
    if (logger_) {
        logger_->debug("Protocol", std::string(operation) + ": starte Transaktion");
    }

    std::size_t written = 0;
    TransportResult writeResult = transport_.bulkWrite(command.first(commandLength), written, kEndpointOut);
    if (!writeResult.ok() || written != commandLength) {
        if (!writeResult.ok()) {
            return failTransport(operation, writeResult);
        }
        ProtocolError error = makeProtocolError(ProtocolStatus::InvalidResponse, operation,
                                                 "Kommando wurde unvollständig übertragen");
        error.transportStatus = TransportStatus::ShortTransfer;
        return error;
    }

    std::uint8_t transactionStatus = 0;
    std::uint8_t scsiStatus = 0;
    ProtocolError statusError = readStatusBlock(operation, transactionStatus, scsiStatus);
    if (!statusError.ok()) {
        return statusError;
    }
    bool stop = false;
    ProtocolError handled = handleScsiStatus(operation, opcode, transactionStatus, scsiStatus, stop);
    if (!handled.ok() || stop) {
        return handled;
    }

    const std::size_t payloadSize = command.size() - commandLength;
    if (payloadSize > 0) {
        if (transactionStatus != kTransactionWrite) {
            ProtocolError error = makeProtocolError(
                ProtocolStatus::InvalidResponse, operation,
                "Scanner erwartet keine Schreibdaten (Transaktionsstatus 0x" +
                    std::to_string(transactionStatus) + ")");
            error.transactionStatus = transactionStatus;
            error.scannerStatusByte = scsiStatus;
            return error;
        }
        std::size_t payloadWritten = 0;
        TransportResult payloadResult =
            transport_.bulkWrite(command.subspan(commandLength), payloadWritten, kEndpointOut);
        if (!payloadResult.ok() || payloadWritten != payloadSize) {
            if (!payloadResult.ok()) {
                return failTransport(operation, payloadResult);
            }
            ProtocolError error = makeProtocolError(ProtocolStatus::InvalidResponse, operation,
                                                     "Nutzlast wurde unvollständig übertragen");
            error.transportStatus = TransportStatus::ShortTransfer;
            return error;
        }
        statusError = readStatusBlock(operation, transactionStatus, scsiStatus);
        if (!statusError.ok()) {
            return statusError;
        }
        handled = handleScsiStatus(operation, opcode, transactionStatus, scsiStatus, stop);
        if (!handled.ok() || stop) {
            return handled;
        }
    }

    if (!responseData.empty()) {
        if (transactionStatus != kTransactionRead) {
            ProtocolError error = makeProtocolError(
                ProtocolStatus::InvalidResponse, operation,
                "Scanner liefert keine Lesedaten (Transaktionsstatus 0x" +
                    std::to_string(transactionStatus) + ")");
            error.transactionStatus = transactionStatus;
            error.scannerStatusByte = scsiStatus;
            return error;
        }
        std::size_t total = 0;
        while (total < responseData.size()) {
            std::size_t chunk = 0;
            TransportResult readResult =
                transport_.bulkRead(responseData.subspan(total), chunk, kEndpointIn);
            if (!readResult.ok()) {
                return failTransport(operation, readResult);
            }
            if (chunk == 0) {
                ProtocolError error = makeProtocolError(
                    ProtocolStatus::InvalidResponse, operation,
                    "Scanner lieferte vorzeitig keine weiteren Daten");
                error.transportStatus = TransportStatus::ShortTransfer;
                error.transactionStatus = transactionStatus;
                error.scannerStatusByte = scsiStatus;
                return error;
            }
            total += chunk;
        }
        statusError = readStatusBlock(operation, transactionStatus, scsiStatus);
        if (!statusError.ok()) {
            return statusError;
        }
        handled = handleScsiStatus(operation, opcode, transactionStatus, scsiStatus, stop);
        if (!handled.ok() || stop) {
            return handled;
        }
    }

    if (transactionStatus != kTransactionCompleted) {
        ProtocolError error = makeProtocolError(
            ProtocolStatus::InvalidResponse, operation,
            "Transaktion wurde nicht abgeschlossen (Status 0x" +
                std::to_string(transactionStatus) + ")");
        error.transactionStatus = transactionStatus;
        error.scannerStatusByte = scsiStatus;
        return error;
    }
    return ProtocolError{};
}

FirmwareSendResult SnapScanProtocol::sendFirmware(
    std::span<const std::uint8_t> payload,
    const std::function<bool(std::size_t sent, std::size_t total)>& progress) {
    FirmwareSendResult result;
    const std::string operation = "SEND FIRMWARE (0x87)";
    if (payload.empty() || payload.size() > 0xffffffU) {
        result.error = makeProtocolError(ProtocolStatus::InvalidArgument, operation,
                                         "Firmware-Payload ist leer oder größer als 2^24-1 Byte");
        return result;
    }
    if (!transport_.isOpen()) {
        result.error = makeProtocolError(ProtocolStatus::TransportError, operation,
                                         "Transport ist nicht geöffnet");
        result.error.transportStatus = TransportStatus::NotOpen;
        return result;
    }
    // Vorprüfung, damit ein Abbruch vor dem ersten Byte sauber ist.
    if (progress && !progress(0, payload.size())) {
        result.error = makeProtocolError(ProtocolStatus::Cancelled, operation,
                                         "Firmware-Upload vom Benutzer abgebrochen (vor Beginn)");
        return result;
    }

    // CDB exakt wie SANE download_firmware(): SEND, Byte2=0x87, Länge BE24.
    std::array<std::uint8_t, 10> cdb{};
    cdb[0] = 0x2a;
    cdb[2] = 0x87;
    cdb[6] = static_cast<std::uint8_t>((payload.size() >> 16) & 0xff);
    cdb[7] = static_cast<std::uint8_t>((payload.size() >> 8) & 0xff);
    cdb[8] = static_cast<std::uint8_t>(payload.size() & 0xff);

    std::size_t written = 0;
    TransportResult writeResult = transport_.bulkWrite(cdb, written, kEndpointOut);
    if (!writeResult.ok() || written != cdb.size()) {
        result.error = writeResult.ok()
            ? makeProtocolError(ProtocolStatus::InvalidResponse, operation,
                                "Firmware-CDB wurde unvollständig übertragen")
            : failTransport(operation, writeResult);
        if (result.error.status == ProtocolStatus::InvalidResponse) {
            result.error.transportStatus = TransportStatus::ShortTransfer;
        }
        return result;
    }

    std::uint8_t transactionStatus = 0;
    std::uint8_t scsiStatus = 0;
    ProtocolError statusError = readStatusBlock(operation, transactionStatus, scsiStatus);
    if (!statusError.ok()) {
        result.error = statusError;
        return result;
    }
    bool stop = false;
    ProtocolError handled = handleScsiStatus(operation, 0x2a, transactionStatus, scsiStatus, stop);
    if (!handled.ok() || stop) {
        result.error = handled;
        return result;
    }
    if (transactionStatus != kTransactionWrite) {
        result.error = makeProtocolError(ProtocolStatus::InvalidResponse, operation,
            "Scanner erwartet keine Firmware-Daten (Transaktionsstatus 0x" +
                std::to_string(transactionStatus) + ")");
        result.error.transactionStatus = transactionStatus;
        result.error.scannerStatusByte = scsiStatus;
        return result;
    }

    // Payload in EINER Bulk-Übertragung wie SANE usb_write() (ein
    // sanei_usb_write_bulk der gesamten Länge). Eine Chunk-Aufteilung in
    // mehrere WriteFile-Aufrufe wurde am 2480-Bootloader als mögliche
    // Ursache verworfen, dass die übertragene Firmware nicht startet
    // (Hardwaretest 2026-12-12 18:00: GOOD-Status, danach weiter
    // Bootloader/HWST 0x02). Fortschritt/Abbruch daher nur vor/nach der
    // Übertragung; die Übertragung selbst ist kurz (~0,5 s).
    std::size_t payloadWritten = 0;
    TransportResult payloadResult =
        transport_.bulkWrite(payload, payloadWritten, kEndpointOut);
    result.bytesSent = payloadWritten;
    if (!payloadResult.ok() || payloadWritten != payload.size()) {
        result.error = payloadResult.ok()
            ? makeProtocolError(ProtocolStatus::InvalidResponse, operation,
                                "Firmware-Daten wurden unvollständig übertragen")
            : failTransport(operation, payloadResult);
        if (result.error.status == ProtocolStatus::InvalidResponse) {
            result.error.transportStatus = TransportStatus::ShortTransfer;
        }
        return result;
    }
    if (progress) {
        (void)progress(payloadWritten, payload.size());
    }

    // SANE usb_cmd(): nach Firmwaredaten nur FW_DOWNLOAD_TIMEOUT (2 s)
    // warten; fehlende/fehlerhafte Antwort = GOOD (Scanner startet neu).
    // Verifikation erfolgt danach über waitReady + INQUIRY (HWST).
    const std::uint32_t previousTimeout = transport_.getTimeout();
    transport_.setTimeout(2000);
    statusError = readStatusBlock(operation, transactionStatus, scsiStatus);
    transport_.setTimeout(previousTimeout);
    if (!statusError.ok()) {
        if (statusError.status == ProtocolStatus::Timeout ||
            statusError.status == ProtocolStatus::InvalidResponse) {
            result.responseMissing = true;
            if (logger_) {
                logger_->warn("Protocol",
                              "Keine Abschlussantwort nach Firmware-Upload (SANE-Verhalten, "
                              "timeout/IO 2 s); Verifikation per INQUIRY folgt");
            }
            return result;
        }
        result.error = statusError;
        return result;
    }
    handled = handleScsiStatus(operation, 0x2a, transactionStatus, scsiStatus, stop);
    if (!handled.ok() || stop) {
        result.error = handled;
        return result;
    }
    if (transactionStatus != kTransactionCompleted) {
        result.error = makeProtocolError(ProtocolStatus::InvalidResponse, operation,
            "Firmware-Transaktion wurde nicht abgeschlossen (Status 0x" +
                std::to_string(transactionStatus) + " statt 0xfb)");
        result.error.transactionStatus = transactionStatus;
        result.error.scannerStatusByte = scsiStatus;
        return result;
    }
    return result;
}

SimpleResult SnapScanProtocol::reserveUnit() {
    const std::array<std::uint8_t, 6> command{kOpcodeReserveUnit, 0, 0, 0, 0, 0};
    SimpleResult result;
    result.error = performCommand("RESERVE UNIT", command, command.size(), {});
    return result;
}

SimpleResult SnapScanProtocol::releaseUnit() {
    const std::array<std::uint8_t, 6> command{kOpcodeReleaseUnit, 0, 0, 0, 0, 0};
    SimpleResult result;
    result.error = performCommand("RELEASE UNIT", command, command.size(), {});
    return result;
}

std::vector<std::uint8_t> SnapScanProtocol::buildSetWindowTransfer(
    const WindowDescriptor& descriptor) {
    // Gesamtlaenge 66: CDB (10) + Header (8) + Fensterbeschreibung (48).
    // Offsets wie SANE snapscan-scsi.c SET_WINDOW_* (Transfer gesamt).
    std::vector<std::uint8_t> transfer(66, 0);
    transfer[0] = kOpcodeSetWindow;
    putBe24(transfer, 6, 56);                    // SET_WINDOW_P_TRANSFER_LEN
    putBe16(transfer, 10 + 6, 48);               // SET_WINDOW_P_DESC_LEN
    const std::size_t desc = 18;                 // SET_WINDOW_DESC
    transfer[desc + 0] = static_cast<std::uint8_t>(descriptor.windowId & 0xff);
    putBe16(transfer, desc + 2, descriptor.xResolution);
    putBe16(transfer, desc + 4, descriptor.yResolution);
    putBe32(transfer, desc + 6, descriptor.topLeftX);
    putBe32(transfer, desc + 10, descriptor.topLeftY);
    putBe32(transfer, desc + 14, descriptor.width);
    putBe32(transfer, desc + 18, descriptor.length);
    transfer[desc + 22] = descriptor.brightness;
    transfer[desc + 23] = descriptor.threshold;
    transfer[desc + 24] = descriptor.contrast;
    transfer[desc + 25] = descriptor.composition;
    transfer[desc + 26] = descriptor.bitsPerPixel;
    putBe16(transfer, desc + 27, descriptor.halftonePattern);
    transfer[desc + 29] = descriptor.paddingType;
    putBe16(transfer, desc + 30, descriptor.bitOrdering);
    transfer[desc + 32] = descriptor.compressionType;
    transfer[desc + 33] = descriptor.compressionArgument;
    transfer[desc + 35] = descriptor.halftoneFlag;
    transfer[desc + 40] = descriptor.debugMode;
    transfer[desc + 41] = descriptor.gammaTableNumber;
    transfer[desc + 42] = descriptor.operationMode;
    transfer[desc + 43] = descriptor.redUnderColor;
    transfer[desc + 44] = descriptor.greenUnderColor;
    transfer[desc + 45] = descriptor.blueUnderColor;
    return transfer;
}

SimpleResult SnapScanProtocol::setWindow(const WindowDescriptor& descriptor) {
    const std::vector<std::uint8_t> transfer = buildSetWindowTransfer(descriptor);
    SimpleResult result;
    result.error = performCommand("SET WINDOW", transfer, 10, {});
    return result;
}

SimpleResult SnapScanProtocol::scan() {
    const std::array<std::uint8_t, 6> command{kOpcodeScan, 0, 0, 0, 0, 0};
    SimpleResult result;
    result.error = performCommand("SCAN", command, command.size(), {});
    return result;
}

ReadDataResult SnapScanProtocol::readData(std::uint8_t readType, std::uint8_t byte5,
                                          std::span<std::uint8_t> buffer) {
    ReadDataResult result;
    if (buffer.size() > 0xffffffU) {
        result.error = makeProtocolError(ProtocolStatus::InvalidArgument, "READ",
                                         "Leselaenge ueberschreitet 24 Bit");
        return result;
    }
    std::vector<std::uint8_t> command(10, 0);
    command[0] = kOpcodeRead;
    command[2] = readType;
    command[5] = byte5;
    putBe24(command, 6, static_cast<std::uint32_t>(buffer.size()));
    result.error = performCommand("READ", command, command.size(), buffer);
    if (result.error.ok()) {
        result.bytesRead = buffer.size();
    }
    return result;
}

SimpleResult SnapScanProtocol::sendData(std::uint8_t dataTypeCode, std::uint8_t qualifier,
                                        std::span<const std::uint8_t> payload) {
    SimpleResult result;
    if (payload.size() > 0xffffffU) {
        result.error = makeProtocolError(ProtocolStatus::InvalidArgument, "SEND",
                                         "Nutzlast ueberschreitet 24 Bit");
        return result;
    }
    std::vector<std::uint8_t> command(10 + payload.size(), 0);
    command[0] = kOpcodeSend;
    command[2] = dataTypeCode;
    command[5] = qualifier;
    putBe24(command, 6, static_cast<std::uint32_t>(payload.size()));
    std::copy(payload.begin(), payload.end(), command.begin() + 10);
    result.error = performCommand("SEND", command, 10, {});
    return result;
}

} // namespace snapscan
