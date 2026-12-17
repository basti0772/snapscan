// Automatisierte Tests (Etappe 2) - ausschlieÃŸlich Mock-Transport, KEINE Hardware.
// Abgedeckt: disconnected, falsche VID/PID, open Erfolg/Fehler/AccessDenied,
// ungÃ¼ltige Antwort, Timeout, Disconnect, Partial Transfer, close,
// Parser (Mini-/Full-INQUIRY, Sense), Happy-Path INQUIRY/TEST UNIT READY,
// CHECK CONDITION -> REQUEST SENSE (Busy beim AufwÃ¤rmen), waitReady-Retry.

#include "snapscan/capabilities.h"
#include "snapscan/firmware.h"
#include "snapscan/image.h"
#include "snapscan/initialization.h"
#include "snapscan/log.h"
#include "snapscan/protocol.h"
#include "snapscan/scan.h"
#include "snapscan/scanner_lock.h"
#include "snapscan/transport.h"

#include <array>
#include <atomic>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace snapscan;

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* name) {
    ++g_checks;
    if (condition) {
        std::cout << "  PASS " << name << std::endl;
    } else {
        ++g_failures;
        std::cout << "  FAIL " << name << std::endl;
    }
}

std::array<std::uint8_t, 8> statusBlock(std::uint8_t transaction, std::uint8_t scsiStatus) {
    std::array<std::uint8_t, 8> block{};
    block[0] = transaction;
    block[1] = static_cast<std::uint8_t>((scsiStatus << 1) & 0x3e);
    return block;
}

std::vector<std::uint8_t> toVec(const std::array<std::uint8_t, 8>& block) {
    return {block.begin(), block.end()};
}

void putString(std::vector<std::uint8_t>& data, std::size_t offset, const std::string& text) {
    for (std::size_t i = 0; i < text.size() && offset + i < data.size(); ++i) {
        data[offset + i] = static_cast<std::uint8_t>(text[i]);
    }
}

std::vector<std::uint8_t> makeInquiry120(std::uint8_t hwst) {
    std::vector<std::uint8_t> data(120, 0);
    putString(data, 8, "EPSON  ");
    putString(data, 16, "Perfection2480  ");
    putString(data, 32, "1.00");
    data[37] = 0x21; // HCFG
    data[40] = hwst; // HWST
    data[41] = 0x06; // HWMI (Beispielwert fÃ¼r Tests)
    data[42] = 0x3d; data[43] = 0x09; // pixelsPerLine
    data[44] = 0x00; data[45] = 0x64; // bytesPerLine low
    data[46] = 0x00; data[47] = 0x64; // lines
    data[48] = 0x04; data[49] = 0xb0; // 1200 dpi
    return data;
}

std::vector<std::uint8_t> makeSense(std::uint8_t key, std::uint8_t asc, std::uint8_t ascq,
                                    std::uint8_t asi1) {
    std::vector<std::uint8_t> data(20, 0);
    data[0] = 0x80;
    data[2] = key;
    data[12] = asc;
    data[13] = ascq;
    data[18] = asi1;
    return data;
}

std::vector<std::uint8_t> makeInquiry139(std::uint8_t hwst) {
    std::vector<std::uint8_t> data = makeInquiry120(hwst);
    data.resize(139, 0);
    data[138] = 0x01; // Epson-HCFG
    return data;
}

// Synthetische "Epson-artige" Firmwaredatei: Payload zuerst, Info-Block
// mit LE16-PayloadlÃ¤nge bei DateigrÃ¶ÃŸe-0x64 (wie SANE/Epson).
std::string writeSyntheticFirmware(const std::string& name, std::size_t payloadSize,
                                   std::uint16_t declaredLengthOverride = 0) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / name;
    const std::size_t totalSize = payloadSize + 200;
    std::vector<std::uint8_t> data(totalSize, 0);
    for (std::size_t i = 0; i < payloadSize; ++i) {
        data[i] = static_cast<std::uint8_t>(i % 251);
    }
    const std::uint16_t declared = declaredLengthOverride == 0
        ? static_cast<std::uint16_t>(payloadSize)
        : declaredLengthOverride;
    data[totalSize - 0x64] = static_cast<std::uint8_t>(declared & 0xff);
    data[totalSize - 0x64 + 1] = static_cast<std::uint8_t>((declared >> 8) & 0xff);
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(data.data()),
                 static_cast<std::streamsize>(data.size()));
    return path.string();
}

DeviceInfo supportedDevice() {
    DeviceInfo device;
    device.vendorId = 0x04b8;
    device.productId = 0x0121;
    device.productName = "Epson Perfection2480";
    device.deviceInstanceId = "USB\\VID_04B8&PID_0121\\TEST";
    device.deviceInterfacePath = "\\\\?\\USB#VID_04B8&PID_0121#TEST#{a5dcbf10-6530-11d2-901f-00c04fb951ed}";
    device.interfacePaths = {device.deviceInterfacePath};
    device.driver.service = "usbscan";
    device.driver.available = true;
    device.recognized2480 = true;
    device.usbscanBound = true;
    device.supportedScanner = true;
    device.supportReason = "test";
    return device;
}

enum class OpenMode { Success, AccessDenied, NotFound, IoError };
enum class TransferError { None, Timeout, DeviceGone, AccessDenied };

class MockTransport final : public IScannerTransport {
public:
    std::vector<DeviceCandidate> candidates;
    OpenMode openMode = OpenMode::Success;
    TransferError writeError = TransferError::None;
    TransferError readError = TransferError::None;
    bool partialWrite = false;
    std::size_t failWriteAtCall = 0; // 1-basiert, 0 = nie
    TransferError failWriteError = TransferError::DeviceGone;
    std::deque<std::vector<std::uint8_t>> readQueue;
    std::vector<std::uint8_t> written;
    std::size_t writeCalls = 0;
    std::size_t readCalls = 0;

    std::vector<DeviceCandidate> enumerateDevices() override { return candidates; }

    TransportResult open(const DeviceCandidate& candidate) override {
        TransportResult result;
        switch (openMode) {
            case OpenMode::Success:
                current_ = candidate;
                open_ = true;
                return result;
            case OpenMode::AccessDenied:
                result.error = {TransportStatus::AccessDenied, 5, "Zugriff verweigert (Mock)"};
                break;
            case OpenMode::NotFound:
                result.error = {TransportStatus::NotFound, 2, "Nicht gefunden (Mock)"};
                break;
            case OpenMode::IoError:
                result.error = {TransportStatus::IoError, 31, "IO-Fehler (Mock)"};
                break;
        }
        lastError_ = result.error;
        return result;
    }

    void close() override {
        open_ = false;
        current_ = DeviceInfo{};
    }

    bool isOpen() const override { return open_; }

    TransportResult bulkRead(std::span<std::uint8_t> buffer, std::size_t& bytesRead,
                             std::uint8_t) override {
        ++readCalls;
        bytesRead = 0;
        TransportResult result;
        if (!open_) {
            result.error = {TransportStatus::NotOpen, 6, "Nicht geÃ¶ffnet (Mock)"};
            lastError_ = result.error;
            return result;
        }
        if (readError != TransferError::None) {
            result.error = errorFor(readError, "BulkRead (Mock)");
            lastError_ = result.error;
            return result;
        }
        if (readQueue.empty()) {
            result.error = {TransportStatus::Timeout, 1460, "Keine Mock-Antwort mehr (Mock-Timeout)"};
            lastError_ = result.error;
            return result;
        }
        const std::vector<std::uint8_t> chunk = readQueue.front();
        readQueue.pop_front();
        const std::size_t copied = std::min(chunk.size(), buffer.size());
        if (copied > 0) {
            std::copy(chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(copied), buffer.begin());
        }
        bytesRead = copied;
        result.bytesTransferred = copied;
        return result;
    }

    TransportResult bulkWrite(std::span<const std::uint8_t> data, std::size_t& bytesWritten,
                              std::uint8_t) override {
        ++writeCalls;
        bytesWritten = 0;
        TransportResult result;
        if (!open_) {
            result.error = {TransportStatus::NotOpen, 6, "Nicht geÃ¶ffnet (Mock)"};
            lastError_ = result.error;
            return result;
        }
        if (writeError != TransferError::None) {
            result.error = errorFor(writeError, "BulkWrite (Mock)");
            lastError_ = result.error;
            return result;
        }
        if (failWriteAtCall > 0 && writeCalls == failWriteAtCall) {
            result.error = errorFor(failWriteError, "BulkWrite (Mock, gezielter Fehler)");
            lastError_ = result.error;
            return result;
        }
        if (partialWrite && data.size() > 1) {
            bytesWritten = data.size() - 1;
            written.insert(written.end(), data.begin(),
                           data.begin() + static_cast<std::ptrdiff_t>(bytesWritten));
            result.bytesTransferred = bytesWritten;
            result.error = {TransportStatus::Ok, 0, ""};
            return result;
        }
        written.insert(written.end(), data.begin(), data.end());
        bytesWritten = data.size();
        result.bytesTransferred = bytesWritten;
        return result;
    }

    TransportResult controlTransfer(const ControlTransferRequest& request,
                                    std::size_t& bytesTransferred) override {
        bytesTransferred = request.data.size();
        TransportResult result;
        result.bytesTransferred = bytesTransferred;
        return result;
    }

    DeviceInfo getDeviceInfo() const override { return current_; }
    TransportError getLastError() const override { return lastError_; }
    void setTimeout(std::uint32_t milliseconds) override { timeout_ = milliseconds; }
    std::uint32_t getTimeout() const override { return timeout_; }
    std::string transportName() const override { return "MockTransport"; }
    void setLogger(Logger*) override {}

private:
    static TransportError errorFor(TransferError error, const std::string& what) {
        switch (error) {
            case TransferError::Timeout:
                return {TransportStatus::Timeout, 1460, what + " Timeout (Mock)"};
            case TransferError::DeviceGone:
                return {TransportStatus::DeviceGone, 1167, what + " GerÃ¤t getrennt (Mock)"};
            case TransferError::AccessDenied:
                return {TransportStatus::AccessDenied, 5, what + " verweigert (Mock)"};
            case TransferError::None:
                break;
        }
        return {};
    }

    bool open_ = false;
    DeviceInfo current_;
    TransportError lastError_;
    std::uint32_t timeout_ = 10000;
};

void queueTurOk(MockTransport& mock) {
    mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
}

void queueInquiry(MockTransport& mock, const std::vector<std::uint8_t>& data) {
    mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00)));
    mock.readQueue.push_back(data);
    mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
}

void testIdentification() {
    std::cout << "-- Identifikation / falsche IDs --\n";
    check(isSupportedEpson2480(supportedDevice()), "unterstÃ¼tzte 2480 erkannt");

    DeviceInfo wrongPid = supportedDevice();
    wrongPid.productId = 0x0122;
    wrongPid.recognized2480 = false;
    wrongPid.supportedScanner = false;
    check(!isSupportedEpson2480(wrongPid), "falsche PID abgelehnt");

    DeviceInfo wrongVid = supportedDevice();
    wrongVid.vendorId = 0x1234;
    check(!isSupportedEpson2480(wrongVid), "falsche VID abgelehnt");

    DeviceInfo wrongService = supportedDevice();
    wrongService.driver.service = "winusb";
    wrongService.usbscanBound = false;
    wrongService.supportedScanner = false;
    check(!isSupportedEpson2480(wrongService), "2480 ohne usbscan-Service abgelehnt");

    DeviceInfo empty;
    check(!isSupportedEpson2480(empty), "leeres GerÃ¤t abgelehnt");
}

void testOpenClose() {
    std::cout << "-- Open / Close / AccessDenied / disconnected --\n";
    MockTransport mock;
    mock.candidates = {supportedDevice()};
    check(mock.enumerateDevices().size() == 1, "enumerate liefert Kandidat");
    check(!mock.isOpen(), "vor open geschlossen");

    auto ok = mock.open(supportedDevice());
    check(ok.ok() && mock.isOpen(), "open Erfolg");
    mock.close();
    check(!mock.isOpen(), "close schlieÃŸt GerÃ¤t");

    MockTransport denied;
    denied.openMode = OpenMode::AccessDenied;
    auto deniedResult = denied.open(supportedDevice());
    check(!deniedResult.ok() && deniedResult.error.status == TransportStatus::AccessDenied &&
              deniedResult.error.win32Error == 5,
          "open AccessDenied (Win32=5)");

    MockTransport missing;
    missing.openMode = OpenMode::NotFound;
    auto missingResult = missing.open(supportedDevice());
    check(!missingResult.ok() && missingResult.error.status == TransportStatus::NotFound,
          "open disconnected -> NotFound");

    MockTransport emptyMock;
    check(emptyMock.enumerateDevices().empty(), "disconnected: enumerate leer");

    // Protokoll auf geschlossenem Transport.
    MockTransport closed;
    SnapScanProtocol protocol(closed);
    auto tur = protocol.testUnitReady();
    check(!tur.ok() && tur.error.status == ProtocolStatus::TransportError &&
              tur.error.transportStatus == TransportStatus::NotOpen,
          "TEST UNIT READY ohne open -> TransportError/NotOpen");
}

void testParsers() {
    std::cout << "-- Parser --\n";
    const auto inquiry = makeInquiry120(0x00);
    InquiryData parsed;
    std::string error;
    check(SnapScanProtocol::parseInquiry(inquiry, parsed, error), "parseInquiry 120 OK");
    check(parsed.vendor == "EPSON" && parsed.product == "Perfection2480" && parsed.revision == "1.00",
          "parseInquiry Felder vendor/product/revision");
    check(!parsed.firmwareRequired && parsed.firmwareLoaded, "HWST=0x00 -> firmwareLoaded");
    check(parsed.pixelsPerLine == 0x3d09 && parsed.opticalResolution == 1200, "parseInquiry Zahlenfelder");

    const auto inquiryFw = makeInquiry120(0x02);
    InquiryData parsedFw;
    check(SnapScanProtocol::parseInquiry(inquiryFw, parsedFw, error) && parsedFw.firmwareRequired &&
              !parsedFw.firmwareLoaded,
          "HWST & 0x02 -> firmwareRequired");

    check(!SnapScanProtocol::parseInquiry(std::vector<std::uint8_t>(10, 0), parsed, error),
          "parseInquiry zu kurz -> Fehler");

    std::vector<std::uint8_t> bad = makeInquiry120(0x00);
    bad[10] = 0x01; // nicht druckbar im Vendor-Feld
    check(!SnapScanProtocol::parseInquiry(bad, parsed, error), "parseInquiry nicht druckbar -> Fehler");

    std::vector<std::uint8_t> mini(inquiry.begin(), inquiry.begin() + 36);
    MiniInquiryData miniParsed;
    check(SnapScanProtocol::parseMiniInquiry(mini, miniParsed, error) && miniParsed.vendor == "EPSON" &&
              miniParsed.model == "Perfection2480",
          "parseMiniInquiry OK");
    check(!SnapScanProtocol::parseMiniInquiry(std::vector<std::uint8_t>(20, 0), miniParsed, error),
          "parseMiniInquiry zu kurz -> Fehler");

    SenseData sense;
    check(SnapScanProtocol::parseSense(makeSense(0x02, 0x04, 0x01, 3), sense) && sense.valid &&
              sense.senseKey == 0x02 && sense.additionalSenseCode == 0x04 &&
              sense.additionalSenseQualifier == 0x01 && sense.additionalSenseInfo1 == 3,
          "parseSense warming up OK");
    std::vector<std::uint8_t> invalidSense = makeSense(0x02, 0x04, 0x01, 0);
    invalidSense[0] = 0x00;
    check(!SnapScanProtocol::parseSense(invalidSense, sense), "parseSense ohne Bit7 ungÃ¼ltig");
}

void testProtocolHappyPaths() {
    std::cout << "-- Protokoll Happy Paths (Mock) --\n";
    {
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(tur.ok(), "TEST UNIT READY OK");
        check(mock.written.size() == 6 && mock.written[0] == 0x00, "TUR-Kommando 6 Byte gesendet");
    }
    {
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00)));
        mock.readQueue.push_back(makeInquiry120(0x00));
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        auto result = protocol.inquiry(120);
        check(result.ok() && result.data.vendor == "EPSON" && result.data.product == "Perfection2480",
              "INQUIRY 120 OK Ã¼ber Mock");
        check(mock.written.size() == 6 && mock.written[0] == 0x12 && mock.written[4] == 120,
              "INQUIRY-Kommando korrekt");
    }
    {
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00)));
        const std::vector<std::uint8_t> fullInquiry = makeInquiry120(0x00);
        std::vector<std::uint8_t> miniData(fullInquiry.begin(), fullInquiry.begin() + 36);
        mock.readQueue.push_back(miniData);
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        auto result = protocol.miniInquiry();
        check(result.ok() && result.data.model == "Perfection2480", "Mini-INQUIRY OK Ã¼ber Mock");
    }
}

void testProtocolFailures() {
    std::cout << "-- Protokoll FehlerfÃ¤lle (Mock) --\n";
    {
        // Timeout beim Statuslesen
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readError = TransferError::Timeout;
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.status == ProtocolStatus::Timeout, "Timeout beim Lesen -> Timeout");
    }
    {
        // Disconnect beim Schreiben
        MockTransport mock;
        mock.open(supportedDevice());
        mock.writeError = TransferError::DeviceGone;
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.status == ProtocolStatus::TransportError &&
                  tur.error.transportStatus == TransportStatus::DeviceGone,
              "Disconnect beim Schreiben -> TransportError/DeviceGone");
    }
    {
        // Partial Write: weniger Bytes geschrieben als gesendet
        MockTransport mock;
        mock.open(supportedDevice());
        mock.partialWrite = true;
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.status == ProtocolStatus::InvalidResponse &&
                  tur.error.transportStatus == TransportStatus::ShortTransfer,
              "Partial Write -> InvalidResponse/ShortTransfer");
    }
    {
        // Partial Read: Statusblock nur 3 Byte
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back({0xfb, 0x00, 0x00});
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.status == ProtocolStatus::InvalidResponse,
              "Partial Read (Statusblock 3/8) -> InvalidResponse");
    }
    {
        // UngÃ¼ltige Antwort: Transaktion nicht abgeschlossen (0xf8 statt 0xfb)
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.status == ProtocolStatus::InvalidResponse &&
                  tur.error.transactionStatus == 0xf8,
              "Nicht abgeschlossene Transaktion -> InvalidResponse");
    }
    {
        // UngÃ¼ltige INQUIRY-Antwort: nicht druckbare Felder
        MockTransport mock;
        mock.open(supportedDevice());
        std::vector<std::uint8_t> bad = makeInquiry120(0x00);
        bad[9] = 0x07;
        mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00)));
        mock.readQueue.push_back(bad);
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        auto result = protocol.inquiry(120);
        check(!result.ok() && result.error.status == ProtocolStatus::InvalidResponse,
              "INQUIRY ungÃ¼ltige ASCII-Felder -> InvalidResponse");
    }
    {
        // CHECK CONDITION -> verschachteltes REQUEST SENSE -> Busy (AufwÃ¤rmen)
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x01))); // CHECK CONDITION
        mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00))); // REQUEST SENSE: Read erwartet
        mock.readQueue.push_back(makeSense(0x02, 0x04, 0x01, 2));
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00))); // REQUEST SENSE abgeschlossen
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.status == ProtocolStatus::Busy,
              "CHECK CONDITION + Sense 0x02/0x04/0x01 -> Busy");
        check(protocol.lastSense().valid && protocol.lastSense().additionalSenseInfo1 == 2,
              "Sense-Daten (Wartezeit) gespeichert");
    }
    {
        // BUSY-Status direkt
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x04)));
        SnapScanProtocol protocol(mock);
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.status == ProtocolStatus::Busy, "SCSI BUSY -> Busy");
    }
    {
        // waitReady: erster TUR BUSY, zweiter OK
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x04)));
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        auto ready = protocol.waitReady(5000);
        check(ready.ok(), "waitReady erfolgreich nach BUSY-Retry");
    }
    {
        // close wÃ¤hrend/nach Betrieb: danach keine Kommandos mehr
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        check(protocol.testUnitReady().ok(), "vor close OK");
        mock.close();
        auto tur = protocol.testUnitReady();
        check(!tur.ok() && tur.error.transportStatus == TransportStatus::NotOpen,
              "nach close -> NotOpen");
    }
}

void testFirmwareManager() {
    std::cout << "-- FirmwareManager --\n";
    const std::vector<std::uint8_t> abc{'a', 'b', 'c'};
    check(FirmwareManager::sha256Hex(abc) ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA256 Testvektor \"abc\"");
    check(FirmwareManager::sha256Hex({}) ==
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "SHA256 leerer Daten");

    const std::string missing =
        (std::filesystem::temp_directory_path() / "snapscan-fw-missing.bin").string();
    std::filesystem::remove(missing);
    const FirmwareInfo missingInfo = FirmwareManager::inspect(missing);
    check(missingInfo.status == FirmwareStatus::FileNotFound, "Firmware fehlt -> FileNotFound");
    check(!FirmwareManager::load(missing).valid(), "Firmware fehlt -> load ungÃ¼ltig");

    const std::string smallPath = writeSyntheticFirmware("snapscan-fw-small.bin", 1);
    {
        // Datei auf 10 Byte kÃ¼rzen: zu klein fÃ¼r Info-Block.
        std::filesystem::resize_file(smallPath, 10);
    }
    check(FirmwareManager::inspect(smallPath).status == FirmwareStatus::TooSmall,
          "Firmware zu klein -> TooSmall");

    const std::string zeroPath = writeSyntheticFirmware("snapscan-fw-zero.bin", 50, 0);
    // declaredLengthOverride=0 bedeutet in der Hilfsfunktion "echte LÃ¤nge";
    // daher LÃ¤nge hier manuell auf 0 setzen:
    {
        std::vector<std::uint8_t> bytes(250, 0);
        std::ofstream stream(zeroPath, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
    }
    check(FirmwareManager::inspect(zeroPath).status == FirmwareStatus::InvalidLengthField,
          "LÃ¤ngenfeld 0 -> InvalidLengthField");

    const std::string overPath = writeSyntheticFirmware("snapscan-fw-over.bin", 40, 500);
    check(FirmwareManager::inspect(overPath).status == FirmwareStatus::LengthExceedsFile,
          "PayloadlÃ¤nge > DateigrÃ¶ÃŸe -> LengthExceedsFile");

    const std::string validPath = writeSyntheticFirmware("snapscan-fw-valid.bin", 200);
    const FirmwareInfo validInfo = FirmwareManager::inspect(validPath);
    check(validInfo.structurallyValid && validInfo.payloadLength == 200,
          "synthetische Firmware strukturell gÃ¼ltig (PayloadlÃ¤nge)");
    check(!validInfo.referenceMatch &&
              validInfo.status == FirmwareStatus::ReferenceMismatch,
          "synthetische Datei ist keine Referenzfirmware");
    const FirmwareImage permissive = FirmwareManager::load(validPath, false);
    check(permissive.valid() && permissive.payload.size() == 200 &&
              permissive.payload[10] == static_cast<std::uint8_t>(10 % 251),
          "load (permissiv) liefert Payload unverÃ¤ndert");
    check(!FirmwareManager::load(validPath, true).valid(),
          "load mit Referenzpflicht lehnt synthetische Datei ab");
    std::filesystem::remove(validPath);
}

void testProtocolFirmwareSend() {
    std::cout << "-- Protokoll Firmware-SEND (Mock) --\n";
    const std::vector<std::uint8_t> payload(300, 0x5a);
    {
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        std::size_t seenTotal = 0;
        auto result = protocol.sendFirmware(payload, [&](std::size_t, std::size_t total) {
            seenTotal = total;
            return true;
        });
        check(result.ok() && result.bytesSent == payload.size() && !result.responseMissing,
              "Firmware-SEND erfolgreich inkl. Abschlussstatus");
        check(seenTotal == payload.size(), "Fortschrittsmeldung mit GesamtlÃ¤nge");
        check(mock.written.size() == 10 + payload.size() && mock.written[0] == 0x2a &&
                  mock.written[2] == 0x87 && mock.written[6] == 0 &&
                  mock.written[7] == 1 && mock.written[8] == 44,
              "SEND-CDB (0x2a, 0x87, LÃ¤nge BE24) korrekt");
    }
    {
        // Keine Abschlussantwort (SANE: FW-Timeout -> GOOD, danach Verifikation).
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        SnapScanProtocol protocol(mock);
        auto result = protocol.sendFirmware(payload);
        check(result.ok() && result.responseMissing && result.bytesSent == payload.size(),
              "fehlende Abschlussantwort -> responseMissing (SANE-Verhalten)");
    }
    {
        // Scanner erwartet keine Daten (falscher Transaktionsstatus).
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        SnapScanProtocol protocol(mock);
        auto result = protocol.sendFirmware(payload);
        check(!result.ok() && result.error.status == ProtocolStatus::InvalidResponse,
              "kein TRANSACTION_WRITE -> InvalidResponse");
    }
    {
        // Abbruch vor Beginn Ã¼ber Fortschritts-Callback.
        MockTransport mock;
        mock.open(supportedDevice());
        SnapScanProtocol protocol(mock);
        auto result = protocol.sendFirmware(
            payload, [](std::size_t, std::size_t) { return false; });
        check(!result.ok() && result.error.status == ProtocolStatus::Cancelled &&
                  mock.written.empty(),
              "Abbruch vor Upload -> Cancelled, keine Bytes gesendet");
    }
    {
        // Timeout wÃ¤hrend der Payload-Ãœbertragung (2. Write = erster Block).
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        mock.failWriteAtCall = 2;
        mock.failWriteError = TransferError::Timeout;
        SnapScanProtocol protocol(mock);
        auto result = protocol.sendFirmware(payload);
        check(!result.ok() && result.error.status == ProtocolStatus::Timeout,
              "Timeout wÃ¤hrend Payload -> Fehler");
    }
}

InitializationOptions baseInitOptions() {
    InitializationOptions options;
    options.allowFirmwareUpload = true;
    options.requireFirmwareReferenceMatch = false;
    options.timeoutMilliseconds = 5000;
    return options;
}

void testInitialization() {
    std::cout << "-- ScannerInitializer / Zustandsmaschine --\n";
    {
        MockTransport mock;
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        check(!initializer.transitionTo(ScannerState::Ready),
              "ungÃ¼ltiger Ãœbergang Disconnected->Ready abgelehnt");
        check(initializer.state() == ScannerState::Disconnected, "Zustand nach Ablehnung unverÃ¤ndert");
        auto result = initializer.initialize(baseInitOptions());
        check(!result.ok && result.error.transportStatus == TransportStatus::NotOpen,
              "Initialisierung ohne Verbindung -> NotOpen");
    }
    {
        // Bereits geladene Firmware: kein Upload, Zustand Ready.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x00));
        queueTurOk(mock);
        queueInquiry(mock, makeInquiry139(0x00));
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.firmwarePath = "C:\\nonexistent\\esfw41.bin"; // wird nicht gebraucht
        auto result = initializer.initialize(options);
        check(result.ok && result.state == ScannerState::Ready, "bereits geladen -> Ready");
        check(!result.firmwareUploaded, "bereits geladen -> kein Upload");
        check(std::find(mock.written.begin(), mock.written.end(), 0x2a) == mock.written.end(),
              "bereits geladen -> kein SEND-Kommando geschrieben");
    }
    {
        // Firmware erforderlich, aber Upload nicht erlaubt.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x02));
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.allowFirmwareUpload = false;
        auto result = initializer.initialize(options);
        check(!result.ok && result.state == ScannerState::FirmwareRequired &&
                  result.error.status == ProtocolStatus::FirmwareRequired,
              "Firmware erforderlich ohne Freigabe -> FirmwareRequired");
    }
    {
        // Erfolgreicher Upload + Verifikation.
        const std::string fwPath = writeSyntheticFirmware("snapscan-fw-init-ok.bin", 300);
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x02));
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        queueTurOk(mock);
        {
            auto full = makeInquiry120(0x00);
            queueInquiry(mock, std::vector<std::uint8_t>(full.begin(), full.begin() + 36));
        }
        queueInquiry(mock, makeInquiry120(0x00));
        queueTurOk(mock);
        queueInquiry(mock, makeInquiry139(0x00));
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.firmwarePath = fwPath;
        std::size_t progressCalls = 0;
        options.progress = [&progressCalls](std::size_t, std::size_t) {
            ++progressCalls;
            return true;
        };
        auto result = initializer.initialize(options);
        check(result.ok && result.state == ScannerState::Ready, "Upload + Verifikation -> Ready");
        check(result.firmwareUploaded, "Upload wurde durchgefÃ¼hrt");
        check(progressCalls > 0, "Upload-Fortschritt gemeldet");
        check(result.hasInquiry && !result.inquiry.firmwareRequired,
              "INQUIRY nach Upload zeigt Firmware geladen");
        std::filesystem::remove(fwPath);
    }
    {
        // Upload ok, aber Transport danach ungültig (Gerät startet neu):
        // erster TUR-Write nach dem Upload scheitert, Reopen stellt wieder her.
        const std::string fwPath = writeSyntheticFirmware("snapscan-fw-init-reopen.bin", 300);
        MockTransport mock;
        mock.candidates = {supportedDevice()};
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x02));
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        queueTurOk(mock);
        {
            auto full = makeInquiry120(0x00);
            queueInquiry(mock, std::vector<std::uint8_t>(full.begin(), full.begin() + 36));
        }
        queueInquiry(mock, makeInquiry120(0x00));
        queueTurOk(mock);
        queueInquiry(mock, makeInquiry139(0x00));
        // Writes: 1=INQUIRY, 2=Firmware-CDB, 3=Payload, 4=erster TUR nach Upload
        mock.failWriteAtCall = 4;
        mock.failWriteError = TransferError::DeviceGone;
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.firmwarePath = fwPath;
        auto result = initializer.initialize(options);
        check(result.ok && result.state == ScannerState::Ready,
              "Upload + Reopen nach Transportfehler -> Ready");
        check(result.firmwareUploaded && result.transportReopened,
              "Reopen wurde durchgeführt und gemeldet");
        std::filesystem::remove(fwPath);
    }
    {
        // Firmware erforderlich, Datei fehlt.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x02));
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.firmwarePath =
            (std::filesystem::temp_directory_path() / "snapscan-fw-not-there.bin").string();
        std::filesystem::remove(options.firmwarePath.value());
        auto result = initializer.initialize(options);
        check(!result.ok && result.state == ScannerState::Error, "Firmwaredatei fehlt -> Error");
        check(!result.firmwareUploaded, "Firmwaredatei fehlt -> kein Upload");
    }
    {
        // UnvollstÃ¤ndiger Upload: USB-Disconnect beim ersten Payload-Block.
        const std::string fwPath = writeSyntheticFirmware("snapscan-fw-init-disc.bin", 300);
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x02));
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        mock.failWriteAtCall = 3; // 1=INQUIRY, 2=Firmware-CDB, 3=erster Payload-Block
        mock.failWriteError = TransferError::DeviceGone;
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.firmwarePath = fwPath;
        auto result = initializer.initialize(options);
        check(!result.ok && result.state == ScannerState::Error,
              "Disconnect wÃ¤hrend Upload -> Error (kein Ready)");
        check(!result.firmwareUploaded, "Disconnect wÃ¤hrend Upload -> nicht als geladen markiert");
        std::filesystem::remove(fwPath);
    }
    {
        // UngÃ¼ltige Scannerantwort (INQUIRY nicht druckbar).
        MockTransport mock;
        mock.open(supportedDevice());
        auto bad = makeInquiry120(0x00);
        bad[9] = 0x07;
        queueInquiry(mock, bad);
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto result = initializer.initialize(baseInitOptions());
        check(!result.ok && result.error.status == ProtocolStatus::InvalidResponse,
              "ungÃ¼ltige INQUIRY-Antwort -> InvalidResponse");
    }
    {
        // Falscher Scannertyp.
        MockTransport mock;
        mock.open(supportedDevice());
        auto other = makeInquiry120(0x00);
        putString(other, 16, "OtherScannerXXXX");
        queueInquiry(mock, other);
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto result = initializer.initialize(baseInitOptions());
        check(!result.ok && result.error.status == ProtocolStatus::UnsupportedDevice,
              "falscher Scannertyp -> UnsupportedDevice");
    }
    {
        // Dauerhaft beschÃ¤ftigt: TUR immer BUSY.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x00));
        for (int i = 0; i < 12; ++i) {
            mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x04)));
        }
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.timeoutMilliseconds = 700;
        auto result = initializer.initialize(options);
        check(!result.ok && result.state != ScannerState::Ready,
              "dauerhaft BUSY -> kein Ready");
    }
    {
        // Lampenstatus: aufwÃ¤rmend (Sense) und bereit.
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x01))); // CHECK CONDITION
        mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00))); // SENSE liest
        mock.readQueue.push_back(makeSense(0x02, 0x04, 0x01, 7));
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
        queueTurOk(mock);
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        const LampStatus warming = initializer.lampStatus();
        check(warming.warmingUp && !warming.ready && warming.known &&
                  warming.sense.additionalSenseInfo1 == 7,
              "Lampenstatus: aufwÃ¤rmend mit ASI1=7 erkannt");
        const LampStatus ready = initializer.lampStatus();
        check(ready.ready && !ready.warmingUp, "Lampenstatus: bereit bei TUR OK");
    }
    {
        // Wiederholte Initialisierung: zweiter Lauf ohne Upload.
        MockTransport mock;
        mock.open(supportedDevice());
        for (int run = 0; run < 2; ++run) {
            queueInquiry(mock, makeInquiry120(0x00));
            queueTurOk(mock);
            queueInquiry(mock, makeInquiry139(0x00));
        }
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto first = initializer.initialize(baseInitOptions());
        auto second = initializer.initialize(baseInitOptions());
        check(first.ok && second.ok && second.state == ScannerState::Ready,
              "zweifache Initialisierung erfolgreich");
        check(!second.firmwareUploaded, "zweite Initialisierung ohne erneuten Upload");
    }
    {
        // Abbruch vor Beginn Ã¼ber cancelFlag.
        MockTransport mock;
        mock.open(supportedDevice());
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        std::atomic<bool> cancel{true};
        auto options = baseInitOptions();
        options.cancelFlag = &cancel;
        auto result = initializer.initialize(options);
        check(!result.ok && result.cancelled, "Abbruch vor Beginn -> cancelled");
        check(mock.written.empty(), "Abbruch vor Beginn -> keine Kommandos gesendet");
    }
    {
        // Abbruch wÃ¤hrend Upload Ã¼ber Fortschritts-Callback.
        const std::string fwPath = writeSyntheticFirmware("snapscan-fw-init-cancel.bin", 300);
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x02));
        mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
        SnapScanProtocol protocol(mock);
        ScannerInitializer initializer(mock, protocol);
        auto options = baseInitOptions();
        options.firmwarePath = fwPath;
        options.progress = [](std::size_t sent, std::size_t) { return sent > 0; };
        auto result = initializer.initialize(options);
        check(!result.ok && result.cancelled && !result.firmwareUploaded,
              "Abbruch wÃ¤hrend Upload -> cancelled, nicht geladen");
        std::filesystem::remove(fwPath);
    }
}

// --- Etappe 4: Scan-Engine / Bildverarbeitung / BMP ---------------------

void putBe16At(std::vector<std::uint8_t>& data, std::size_t offset, std::uint16_t value) {
    data[offset] = static_cast<std::uint8_t>((value >> 8) & 0xff);
    data[offset + 1] = static_cast<std::uint8_t>(value & 0xff);
}

std::vector<std::uint8_t> makeScanInquiry(std::size_t allocation, std::uint16_t pixelsPerLine,
                                          std::uint32_t bytesPerLine, std::uint16_t rawLines,
                                          std::uint16_t optical, std::uint8_t hcfg,
                                          std::uint8_t g2rRaw, std::uint8_t b2rRaw) {
    std::vector<std::uint8_t> data(allocation, 0);
    putString(data, 8, "EPSON  ");
    putString(data, 16, "EPSON Scanner1  ");
    putString(data, 32, "1.14");
    data[37] = hcfg;
    data[40] = 0x00; // HWST: Firmware geladen
    data[41] = 0x06;
    putBe16At(data, 42, pixelsPerLine);
    putBe16At(data, 44, static_cast<std::uint16_t>(bytesPerLine & 0xffff));
    putBe16At(data, 46, rawLines);
    putBe16At(data, 48, optical);
    data[51] = 1; // Scan-Geschwindigkeit (SANE-Feld)
    data[52] = 1; // Exposure-Ziffern "1.0"
    data[53] = 0;
    if (allocation > 55) {
        data[54] = g2rRaw;
        data[55] = b2rRaw;
    }
    if (allocation > 132) {
        data[132] = static_cast<std::uint8_t>((bytesPerLine >> 16) & 0xff);
    }
    if (allocation > 138) {
        data[138] = 0x01;
    }
    return data;
}

// Standard-Mock-Geometrie: 4 Pixel, 3 Ausgabezeilen, Chroma R0/G1/B2
// (G2R=+1, B2R=+2), Rohzeilen = 5, u. a. fuer Farb-Engine-Tests.
std::vector<std::uint8_t> scanInquiryColour(std::size_t allocation = 139) {
    return makeScanInquiry(allocation, 4, 12, 5, 1200, 0x11, 0x01, 0x02);
}

// Planare Rohdaten mit eindeutiger Kodierung (Zeile*40 + Kanal*10 + x).
std::vector<std::uint8_t> makePlanarColour() {
    std::vector<std::uint8_t> raw;
    for (std::uint32_t line = 0; line < 5; ++line) {
        for (std::uint32_t ch = 0; ch < 3; ++ch) {
            for (std::uint32_t x = 0; x < 4; ++x) {
                raw.push_back(static_cast<std::uint8_t>(line * 40 + ch * 10 + x));
            }
        }
    }
    return raw;
}

void queueSimpleOk(MockTransport& mock) {
    mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
}

void queuePayloadOk(MockTransport& mock) {
    mock.readQueue.push_back(toVec(statusBlock(0xf8, 0x00)));
    mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
}

void queueReadOk(MockTransport& mock, std::vector<std::uint8_t> data) {
    mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00)));
    mock.readQueue.push_back(std::move(data));
    mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x00)));
}

// Warteschlange fuer den Anfang eines erfolgreichen Farb-Scans bis
// einschliesslich SCAN-Kommando (ohne die abschliessenden Bilddaten).
// Optik 1200 dpi, daher Kalibrier-READs zu je 61200 Byte.
void queueScanPrefix(MockTransport& mock, bool withCalibration, bool withTransferRate,
                     bool grey = false) {
    queueInquiry(mock, scanInquiryColour(120)); // Vorprobe
    queueSimpleOk(mock);                        // TUR (Aufwärmen)
    queueSimpleOk(mock);                        // RESERVE
    queuePayloadOk(mock);                       // SET WINDOW
    queueInquiry(mock, grey ? makeScanInquiry(139, 4, 4, 3, 1200, 0x11, 0x00, 0x00)
                            : scanInquiryColour(139));
    const int gammaTables = grey ? 1 : 3;
    for (int i = 0; i < gammaTables; ++i) {
        queuePayloadOk(mock);
    }
    if (withCalibration) {
        const int calReads = grey ? 4 : 12;
        for (int i = 0; i < calReads; ++i) {
            queueReadOk(mock, std::vector<std::uint8_t>(61200, 100));
        }
        queuePayloadOk(mock); // Kalibrier-Rücksendung
    }
    if (withTransferRate) {
        // RB-Pfad (HCFG 0x11): expected = (0xfff0 / bytesPerLine) * bytesPerLine
        const std::size_t bpl = grey ? 4 : 12;
        const std::size_t expected = (0xfff0 / bpl) * bpl;
        queueReadOk(mock, std::vector<std::uint8_t>(expected, 0));
        queueSimpleOk(mock); // Laenge 0
        queueSimpleOk(mock); // Abschluss-Laenge 0
    }
    queueInquiry(mock, grey ? makeScanInquiry(139, 4, 4, 3, 1200, 0x11, 0x00, 0x00)
                            : scanInquiryColour(139));
    queueSimpleOk(mock); // SCAN
}

void queueScanTail(MockTransport& mock, const std::vector<std::uint8_t>& planar) {
    queueReadOk(mock, planar);
    queueSimpleOk(mock); // RELEASE UNIT
    queueSimpleOk(mock); // TUR nach dem Scan
}

// Variaabler Scan-Anfang (Etappe 6) ohne Kalibrierung/Transferrate:
// Vorprobe -> TUR -> RESERVE -> SET WINDOW -> INQUIRY(post) ->
// gammaTables Gamma-SENDs -> INQUIRY(post) -> SCAN.
void queueCustomScanPrefix(MockTransport& mock, const std::vector<std::uint8_t>& postInquiry,
                           int gammaTables) {
    queueInquiry(mock, scanInquiryColour(120));
    queueSimpleOk(mock);
    queueSimpleOk(mock);
    queuePayloadOk(mock);
    queueInquiry(mock, postInquiry);
    for (int i = 0; i < gammaTables; ++i) {
        queuePayloadOk(mock);
    }
    queueInquiry(mock, postInquiry);
    queueSimpleOk(mock); // SCAN
}

ScanParameters validColourParams() {
    ScanParameters params;
    params.horizontalDpi = 300;
    params.verticalDpi = 300;
    params.mode = ScanMode::Colour;
    params.xMm = 0.0;
    params.yMm = 0.0;
    params.widthMm = 50.0;
    params.heightMm = 50.0;
    return params;
}

ScanOptions fastScanOptions() {
    ScanOptions options;
    options.warmupTimeoutMilliseconds = 3000;
    options.finishTimeoutMilliseconds = 3000;
    return options;
}

void testScanValidation() {
    std::cout << "-- Scan-Validierung / Capabilities --\n";
    check(validateScanParameters(validColourParams()).ok(), "Standardparameter gueltig");
    {
        auto p = validColourParams();
        p.horizontalDpi = 123;
        p.verticalDpi = 123;
        const auto v = validateScanParameters(p);
        check(!v.ok() && v.code == ScanErrorCode::InvalidParameters, "123 dpi abgelehnt");
    }
    {
        // Etappe 6: 2400 dpi ist mit Deinterlacer implementiert (SANE-Liste).
        auto p = validColourParams();
        p.horizontalDpi = 2400;
        p.verticalDpi = 2400;
        check(validateScanParameters(p).ok(), "2400 dpi gueltig (Deinterlacer implementiert)");
    }
    for (std::uint32_t dpi : {800U, 1600U, 4800U}) {
        // Nicht in der 2480-SANE-Liste: ehrlich ablehnen, keine Interpolation.
        auto p = validColourParams();
        p.horizontalDpi = dpi;
        p.verticalDpi = dpi;
        const auto v = validateScanParameters(p);
        check(!v.ok() && v.code == ScanErrorCode::InvalidParameters,
              (std::to_string(dpi) + " dpi (nicht 2480-gelistet) abgelehnt").c_str());
    }
    {
        auto p = validColourParams();
        p.verticalDpi = 600;
        const auto v = validateScanParameters(p);
        check(!v.ok() && v.code == ScanErrorCode::UnsupportedParameter,
              "horizontale != vertikale Aufloesung abgelehnt");
    }
    {
        // Etappe 6: 16 Bit/Kanal fuer Colour (RGB48) und Greyscale gueltig.
        auto p = validColourParams();
        p.bitDepth = 16;
        check(validateScanParameters(p).ok(), "Colour 16 Bit (RGB48) gueltig");
        p.mode = ScanMode::Greyscale;
        check(validateScanParameters(p).ok(), "Greyscale 16 Bit gueltig");
        p.mode = ScanMode::Lineart;
        check(!validateScanParameters(p).ok(), "Lineart mit 16 Bit abgelehnt");
        p.bitDepth = 1;
        check(validateScanParameters(p).ok(), "Lineart 1 Bit gueltig");
        p.bitDepth = 8;
        check(!validateScanParameters(p).ok(), "Lineart mit 8 Bit abgelehnt");
        p.mode = ScanMode::Colour;
        p.bitDepth = 1;
        check(!validateScanParameters(p).ok(), "Colour mit 1 Bit abgelehnt");
        p.mode = ScanMode::HalftoneColour;
        p.bitDepth = 1;
        const auto v = validateScanParameters(p);
        check(!v.ok() && v.code == ScanErrorCode::UnsupportedParameter,
              "Halftone ehrlich abgelehnt (keine Dither-Matrizen)");
    }
    {
        // Threshold nur 0..100; Kanal-Gamma (0,4] oder negativ = Standard.
        auto p = validColourParams();
        p.mode = ScanMode::Lineart;
        p.bitDepth = 1;
        p.threshold = 100;
        check(validateScanParameters(p).ok(), "Lineart Threshold 100 gueltig");
        p.threshold = 101;
        check(!validateScanParameters(p).ok(), "Threshold 101 abgelehnt");
        p.threshold = -1;
        check(!validateScanParameters(p).ok(), "Threshold -1 abgelehnt");
        p = validColourParams();
        p.gammaR = 2.2;
        check(validateScanParameters(p).ok(), "Kanal-Gamma R 2.2 gueltig");
        p.gammaG = 0.0;
        check(!validateScanParameters(p).ok(), "Kanal-Gamma 0 abgelehnt");
        p.gammaG = 4.5;
        check(!validateScanParameters(p).ok(), "Kanal-Gamma 4.5 abgelehnt");
    }
    {
        // Etappe 8a: Transparency ist implementiert (50x50 mm passt in
        // den 2480-TPO-Bereich 55x125); ADF bleibt abgelehnt.
        auto p = validColourParams();
        p.source = ScanSource::Transparency;
        check(validateScanParameters(p).ok(), "TPO 50x50 mm gueltig (8a)");
        p.source = ScanSource::ADF;
        const auto v = validateScanParameters(p);
        check(!v.ok() && v.code == ScanErrorCode::UnsupportedParameter,
              "ADF abgelehnt (8a)");
    }
    {
        auto p = validColourParams();
        p.xMm = 210.0;
        p.widthMm = 10.0;
        const auto v = validateScanParameters(p);
        check(!v.ok() && v.code == ScanErrorCode::InvalidParameters,
              "Scanflaeche > 216 mm abgelehnt");
    }
    {
        auto p = validColourParams();
        p.widthMm = 0.0;
        check(!validateScanParameters(p).ok(), "Breite 0 abgelehnt");
    }
    {
        auto p = validColourParams();
        p.brightness = 401;
        check(!validateScanParameters(p).ok(), "Helligkeit 401 abgelehnt");
        p = validColourParams();
        p.contrast = -101;
        check(!validateScanParameters(p).ok(), "Kontrast -101 abgelehnt");
        p = validColourParams();
        p.gamma = 0.0;
        check(!validateScanParameters(p).ok(), "Gamma 0 abgelehnt");
        p = validColourParams();
        p.gamma = 4.5;
        check(!validateScanParameters(p).ok(), "Gamma 4.5 abgelehnt");
    }
    {
        // Chroma-Dekodierung: G2R = -1 (0x81 Vorzeichen-Betrag), B2R = +2.
        const auto raw = makeScanInquiry(139, 4, 12, 10, 1200, 0x11, 0x81, 0x02);
        InquiryData parsed;
        std::string error;
        check(SnapScanProtocol::parseInquiry(raw, parsed, error), "Scan-INQUIRY parsebar");
        check(parsed.greenToRedDiff == -1 && parsed.blueToRedDiff == 2 &&
                  parsed.chromaOffset[0] == 1 && parsed.chromaOffset[1] == 0 &&
                  parsed.chromaOffset[2] == 3 && parsed.chromaLines == 3,
              "Chroma-Offsets R1/G0/B3 dekodiert");
        const auto caps = capabilitiesFromInquiry(parsed);
        check(caps.lines == 7 && caps.rawBytesTotal() == 12ULL * 10ULL,
              "Capabilities: Zeilen um Chroma bereinigt, Rohbytes inkl. Chroma");
    }
    {
        // Gamma-Tabelle wie SANE gamma_n: monoton, Endpunkte 0/255.
        const auto table = buildGammaTable8(1.8, 0, 0, 8);
        check(table.size() == 256 && table.front() == 0 && table.back() == 255 &&
                  table[128] > 100 && table[128] < 200,
              "Gamma-Tabelle 8 Bit: Endpunkte und Mittelwert");
        const auto table14 = buildGammaTable8(1.8, 0, 0, 14);
        check(table14.size() == 16384, "Gamma-Tabelle 14 Bit hat 16384 Eintraege");
    }
    {
        // 16-Bit-Gamma wie SANE GAMMA_16BIT: low,high je Eintrag, Endpunkte 0/65535.
        const auto table16 = buildGammaTable16Bytes(1.8, 0, 0, 8);
        const auto entry = [&table16](std::size_t i) {
            return static_cast<unsigned>(table16[2 * i]) |
                   (static_cast<unsigned>(table16[2 * i + 1]) << 8);
        };
        check(table16.size() == 512 && entry(0) == 0 && entry(255) == 65535 &&
                  entry(128) > 20000 && entry(128) < 50000,
              "Gamma-Tabelle 16 Bit: LE-Bytefolge, Endpunkte und Mittelwert");
        check(buildGammaTable16Bytes(0.0, 0, 0, 8).empty(), "Gamma 0 -> leere 16-Bit-Tabelle");
        check(buildGammaTable16Bytes(1.8, 0, 0, 14).size() == 32768,
              "Gamma-Tabelle 16 Bit/14 Bit Sensor hat 32768 Byte");
    }
    {
        // Zentrale Capability-Tabelle (Etappe 6): SANE-Liste ohne 800/1600/4800.
        const std::vector<std::uint32_t> expected{50, 75, 100, 150, 200, 300, 400, 600, 1200, 2400};
        check(saneListedResolutions() == expected, "Capability: SANE-2480-Aufloesungsliste exakt");
        check(engineResolutions() == expected, "Capability: Engine-Liste = SANE-Liste (inkl. 2400)");
        const auto* r800 = findResolutionCapability(800);
        check(r800 != nullptr && r800->kind == ResolutionKind::NotListedFor2480 &&
                  !r800->engineImplemented,
              "Capability: 800 dpi als nicht gelistet markiert");
        check(!isSaneListedResolution(4800), "Capability: 4800 dpi nicht SANE-gelistet");
        check(bitsPerPixel(ScanMode::Colour, 16) == 48 &&
                  bitsPerPixel(ScanMode::Colour, 8) == 24 &&
                  bitsPerPixel(ScanMode::Greyscale, 16) == 16 &&
                  bitsPerPixel(ScanMode::Lineart, 1) == 1,
              "Capability: Bits je Pixel (RGB48/RGB24/Grau16/BW1)");
        check(modeSupportsBitDepth(ScanMode::Colour, 16) &&
                  !modeSupportsBitDepth(ScanMode::Colour, 1) &&
                  modeSupportsBitDepth(ScanMode::Lineart, 1),
              "Capability: Modus/Tiefen-Kombinationen aus der Tabelle");
        const auto* m = findModeCapability(ScanMode::Lineart);
        check(m != nullptr && m->setWindowComposition == 0x00,
              "Capability: Lineart-Composition 0x00 aus der Tabelle");
        // Groessenplanung: Overflow und Rohdaten-Obergrenze.
        ScanParameters huge;
        huge.horizontalDpi = 2400;
        huge.verticalDpi = 2400;
        huge.mode = ScanMode::Colour;
        huge.bitDepth = 16;
        huge.widthMm = 1e12;
        huge.heightMm = 1e12;
        const auto overflowPlan = planScanSize(huge, 0);
        check(!overflowPlan.ok, "Planung: 64-Bit-Ueberlauf wird erkannt");
        const auto limitedPlan = planScanSize(validColourParams(), 1024);
        check(!limitedPlan.ok, "Planung: Rohdaten-Obergrenze wird durchgesetzt");
        const auto okPlan = planScanSize(validColourParams(), 768ULL * 1024 * 1024);
        check(okPlan.ok && okPlan.widthPx == 591 && okPlan.heightPx == 591 &&
                  okPlan.imageBytes == 591ULL * 591 * 3,
              "Planung: 50x50 mm @300 dpi Farbe = 591x591 px (kaufmaennisch gerundet)");
        check(checkedMultiply(std::numeric_limits<std::uint64_t>::max(), 2) == std::nullopt,
              "64-Bit: checkedMultiply erkennt Ueberlauf");
    }
}

void testImageProcessing() {
    std::cout << "-- Bildverarbeitung (planar -> interleaved) --\n";
    PlanarGeometry geometry;
    geometry.pixelsPerLine = 4;
    geometry.bytesPerLine = 12;
    geometry.lines = 3;
    geometry.channels = 3;
    geometry.chromaOffset[0] = 0;
    geometry.chromaOffset[1] = 1;
    geometry.chromaOffset[2] = 2;
    geometry.chromaLines = 2;
    const auto raw = makePlanarColour();
    const auto processed = processPlanarToInterleaved(raw, geometry);
    check(processed.ok && processed.image.width == 4 && processed.image.height == 3 &&
              processed.image.channels == 3,
          "Farbverarbeitung erfolgreich (4x3)");
    bool pixelsOk = processed.ok;
    if (pixelsOk) {
        for (std::uint32_t y = 0; y < 3 && pixelsOk; ++y) {
            for (std::uint32_t x = 0; x < 4 && pixelsOk; ++x) {
                for (std::uint32_t ch = 0; ch < 3; ++ch) {
                    const std::uint32_t srcLine = y + geometry.chromaOffset[ch];
                    const std::uint8_t expected =
                        static_cast<std::uint8_t>(srcLine * 40 + ch * 10 + x);
                    const std::uint8_t actual =
                        processed.image.pixels[(y * 4 + x) * 3 + ch];
                    pixelsOk = pixelsOk && actual == expected;
                }
            }
        }
    }
    check(pixelsOk, "Kanalreihenfolge, Chroma-Versatz und Orientierung korrekt");
    {
        auto shortRaw = raw;
        shortRaw.pop_back();
        const auto bad = processPlanarToInterleaved(shortRaw, geometry);
        check(!bad.ok, "Unvollstaendige Rohdaten abgelehnt");
    }
    {
        PlanarGeometry bad = geometry;
        bad.pixelsPerLine = 5; // 5 > 12/3
        check(!processPlanarToInterleaved(raw, bad).ok,
              "pixelsPerLine > Kanalbreite abgelehnt");
    }
    {
        PlanarGeometry grey;
        grey.pixelsPerLine = 4;
        grey.bytesPerLine = 4;
        grey.lines = 3;
        grey.channels = 1;
        grey.chromaOffset[1] = 1;
        grey.chromaLines = 1;
        const std::vector<std::uint8_t> greyRaw = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
        const auto processedGrey = processPlanarToInterleaved(greyRaw, grey);
        check(processedGrey.ok && processedGrey.image.pixels.size() == 12 &&
                  processedGrey.image.pixels[0] == 5 && processedGrey.image.pixels[11] == 16,
              "Graustufen: G-Versatz angewendet");
    }
    {
        // 16 Bit Farbe: planar je Kanal LE (low,high), Ausgabe interleaved LE.
        PlanarGeometry g16;
        g16.pixelsPerLine = 2;
        g16.bytesPerLine = 12; // 3 Kanaele x 2 px x 2 Byte
        g16.lines = 1;
        g16.channels = 3;
        g16.bitDepth = 16;
        const std::vector<std::uint8_t> raw16 = {
            0x11, 0x11, 0x22, 0x22, // R: 0x1111, 0x2222
            0x33, 0x33, 0x44, 0x44, // G
            0x55, 0x55, 0x66, 0x66  // B
        };
        const auto p16 = processPlanarToInterleaved(raw16, g16);
        const std::vector<std::uint8_t> expected16 = {0x11, 0x11, 0x33, 0x33, 0x55, 0x55,
                                                      0x22, 0x22, 0x44, 0x44, 0x66, 0x66};
        check(p16.ok && p16.image.bitDepth == 16 && p16.image.pixels == expected16,
              "16-Bit-Farbe: Kanalentflechtung, LE-Bytefolge erhalten (keine 48->24-Reduktion)");
        // Zeilen-Streaming liefert dieselben Zeilen ohne Vollbildkopie.
        std::vector<std::vector<std::uint8_t>> streamed;
        std::string msg;
        const bool streamOk =
            processPlanarRows(raw16, g16,
                              [&streamed](std::uint32_t, std::span<const std::uint8_t> row) {
                                  streamed.emplace_back(row.begin(), row.end());
                              },
                              msg);
        check(streamOk && streamed.size() == 1 && streamed[0] == expected16,
              "processPlanarRows: 16-Bit-Zeilenstream identisch");
        // Grey16: Rohbytes 1:1 (LE), G-Versatz 0.
        PlanarGeometry grey16;
        grey16.pixelsPerLine = 2;
        grey16.bytesPerLine = 4;
        grey16.lines = 1;
        grey16.channels = 1;
        grey16.bitDepth = 16;
        const std::vector<std::uint8_t> grey16Raw = {0x34, 0x12, 0x78, 0x56};
        const auto pg16 = processPlanarToInterleaved(grey16Raw, grey16);
        check(pg16.ok && pg16.image.pixels == grey16Raw && pg16.image.bitDepth == 16,
              "Grey16: LE-Werte unveraendert");
    }
    {
        // 1 Bit Lineart: gepackt MSB zuerst, Polaritaet + Padding-Maskierung.
        PlanarGeometry bw;
        bw.pixelsPerLine = 9;
        bw.bytesPerLine = 2;
        bw.lines = 2;
        bw.channels = 1;
        bw.bitDepth = 1;
        bw.lineartInvert = true;
        const std::vector<std::uint8_t> bwRaw = {0xff, 0xff, 0x00, 0x00};
        const auto pbw = processPlanarToInterleaved(bwRaw, bw);
        // Invertiert: Zeile0 -> 00 00; Zeile1 -> FF FF maskiert auf {FF,80}.
        check(pbw.ok && pbw.image.bitDepth == 1 && pbw.image.channels == 1 &&
                  pbw.image.pixels == std::vector<std::uint8_t>({0x00, 0x00, 0xff, 0x80}),
              "Lineart invertiert: Bits umgekehrt, Padding-Bits genullt");
        bw.lineartInvert = false;
        const auto pbw2 = processPlanarToInterleaved(bwRaw, bw);
        check(pbw2.ok && pbw2.image.pixels == std::vector<std::uint8_t>({0xff, 0x80, 0x00, 0x00}),
              "Lineart nicht invertiert: Bits direkt, Padding genullt");
        // 1 Bit mit abgeschnittener Zeile wird abgelehnt.
        PlanarGeometry badBw = bw;
        badBw.bytesPerLine = 1;
        check(!processPlanarToInterleaved(bwRaw, badBw).ok,
              "Lineart: bytesPerLine < gepackte Zeile abgelehnt");
    }
    {
        // Deinterlacer (2480@2400, Offset 4): gerade Spalten um 4 Zeilen
        // verschoben; erste Zeilen SANE-Fudge (x0<-x1, x2<-x1).
        ImageBuffer img;
        img.width = 4;
        img.height = 6;
        img.channels = 1;
        img.bitDepth = 8;
        img.pixels.resize(24);
        for (std::uint32_t y = 0; y < 6; ++y) {
            for (std::uint32_t x = 0; x < 4; ++x) {
                img.pixels[y * 4 + x] = static_cast<std::uint8_t>(y * 10 + x);
            }
        }
        check(applyDeinterlacer(img), "Deinterlacer auf 8-Bit-Grau angewendet");
        const auto at = [&img](std::uint32_t y, std::uint32_t x) { return img.pixels[y * 4 + x]; };
        // Zeile 0: x0<-x1(=1), x2<-x1(=1); ungerade unveraendert.
        const bool fudgeOk = at(0, 0) == 1 && at(0, 1) == 1 && at(0, 2) == 1 && at(0, 3) == 3;
        // Zeile 4 gerade aus Zeile 0 original (0,2); Zeile 5 gerade aus Zeile 1 (10,12).
        const bool shiftOk = at(4, 0) == 0 && at(4, 2) == 2 && at(4, 1) == 41 &&
                             at(5, 0) == 10 && at(5, 2) == 12 && at(5, 3) == 53;
        check(fudgeOk && shiftOk, "Deinterlacer: Fudge Zeile 0 und Verschiebung um 4 korrekt");
        ImageBuffer bwImg;
        bwImg.width = 8;
        bwImg.height = 2;
        bwImg.channels = 1;
        bwImg.bitDepth = 1;
        bwImg.pixels = {0xff, 0x00};
        check(!applyDeinterlacer(bwImg), "Deinterlacer gibt 1-Bit ehrlich zurueck (nicht anwendbar)");
        check(bwImg.pixels == std::vector<std::uint8_t>({0xff, 0x00}),
              "Deinterlacer laesst ungeeignetes Bild unveraendert");
    }
}

void testBmpWriter() {
    std::cout << "-- BMP-Schreiber --\n";
    ImageBuffer image;
    image.width = 2;
    image.height = 2;
    image.channels = 3;
    image.bitDepth = 8;
    // Zeile 0 (oben): Rot, Gruen. Zeile 1 (unten): Blau, (10,20,30).
    image.pixels = {255, 0, 0, 0, 255, 0, 0, 0, 255, 10, 20, 30};
    const std::string path =
        (std::filesystem::temp_directory_path() / "snapscan-test-2x2.bmp").string();
    const auto written = writeBmp24(path, image, 300, 300);
    check(written.ok && written.bytesWritten == 54 + 16, "BMP 2x2 geschrieben (70 Byte)");
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    in.close();
    auto le16 = [&](std::size_t off) {
        return static_cast<std::uint16_t>(bytes[off] | (bytes[off + 1] << 8));
    };
    auto le32 = [&](std::size_t off) {
        return static_cast<std::uint32_t>(bytes[off]) |
               (static_cast<std::uint32_t>(bytes[off + 1]) << 8) |
               (static_cast<std::uint32_t>(bytes[off + 2]) << 16) |
               (static_cast<std::uint32_t>(bytes[off + 3]) << 24);
    };
    check(bytes.size() == 70 && bytes[0] == 'B' && bytes[1] == 'M' && le32(2) == 70 &&
              le32(10) == 54 && le32(18) == 2 && le32(22) == 2 && le16(28) == 24 &&
              le32(38) == 11811 && le32(42) == 11811,
          "BMP-Kopf, Masse und Aufloesung (11811 px/m bei 300 dpi) korrekt");
    // Dateizeile 1 = unterste Bildzeile (Blau, 10/20/30) als BGR + Padding.
    const std::vector<std::uint8_t> expectedRow0 = {255, 0, 0, 30, 20, 10, 0, 0};
    const std::vector<std::uint8_t> expectedRow1 = {0, 0, 255, 0, 255, 0, 0, 0};
    const bool rowsOk = bytes.size() == 70 &&
        std::equal(expectedRow0.begin(), expectedRow0.end(), bytes.begin() + 54) &&
        std::equal(expectedRow1.begin(), expectedRow1.end(), bytes.begin() + 54 + 8);
    check(rowsOk, "BMP: Bottom-up Reihenfolge und RGB->BGR korrekt");
    std::filesystem::remove(path);
    {
        ImageBuffer broken = image;
        broken.pixels.pop_back();
        const std::string badPath =
            (std::filesystem::temp_directory_path() / "snapscan-test-broken.bmp").string();
        std::filesystem::remove(badPath);
        const auto bad = writeBmp24(badPath, broken, 300, 300);
        check(!bad.ok && !std::filesystem::exists(badPath),
              "Unvollstaendiges Bild: BMP-Schreiben abgelehnt, keine Datei");
    }
    {
        const std::string badPath =
            (std::filesystem::temp_directory_path() / "snapscan-no-dir-xyz" / "x.bmp").string();
        const auto bad = writeBmp24(badPath, image, 300, 300);
        check(!bad.ok, "Nicht schreibbarer Pfad -> Fehler");
    }
    {
        // 48-Bit-BMP: 16 Bit je Kanal, BGR low,high, keine 48->24-Reduktion.
        ImageBuffer img48;
        img48.width = 2;
        img48.height = 1;
        img48.channels = 3;
        img48.bitDepth = 16;
        // Pixel0: R=0x1234 G=0x5678 B=0x9abc (LE); Pixel1: alle 0xffff.
        img48.pixels = {0x34, 0x12, 0x78, 0x56, 0xbc, 0x9a, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
        const std::string path48 =
            (std::filesystem::temp_directory_path() / "snapscan-test-48.bmp").string();
        const auto w48 = writeBmp(path48, img48, 600, 600);
        std::ifstream in48(path48, std::ios::binary);
        const std::vector<std::uint8_t> b48((std::istreambuf_iterator<char>(in48)),
                                            std::istreambuf_iterator<char>());
        in48.close();
        const auto le16At = [&b48](std::size_t off) {
            return static_cast<std::uint16_t>(b48[off] | (b48[off + 1] << 8));
        };
        const std::vector<std::uint8_t> expected48 = {0xbc, 0x9a, 0x78, 0x56, 0x34, 0x12,
                                                      0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
        check(w48.ok && b48.size() == 54 + 12 && le16At(28) == 48 &&
                  std::equal(expected48.begin(), expected48.end(), b48.begin() + 54),
              "BMP48: Kopf 48 Bit, BGR-LE-Bytefolge korrekt");
        std::filesystem::remove(path48);
        // Falsche Tiefe fuer writeBmp48 wird abgelehnt, keine Datei.
        const std::string bad48Path =
            (std::filesystem::temp_directory_path() / "snapscan-test-48bad.bmp").string();
        std::filesystem::remove(bad48Path);
        const auto bad48 = writeBmp48(bad48Path, image, 300, 300);
        check(!bad48.ok && !std::filesystem::exists(bad48Path),
              "BMP48 lehnt 8-Bit-Quelle ab statt zu konvertieren");
    }
    {
        // 1-Bit-BMP: Palette (0=schwarz,1=weiss), Offset 62, Zeile gepolstert.
        ImageBuffer img1;
        img1.width = 9;
        img1.height = 1;
        img1.channels = 1;
        img1.bitDepth = 1;
        img1.pixels = {0xaa, 0x80};
        const std::string path1 =
            (std::filesystem::temp_directory_path() / "snapscan-test-1.bmp").string();
        const auto w1 = writeBmp(path1, img1, 300, 300);
        std::ifstream in1(path1, std::ios::binary);
        const std::vector<std::uint8_t> b1((std::istreambuf_iterator<char>(in1)),
                                           std::istreambuf_iterator<char>());
        in1.close();
        const auto le16At1 = [&b1](std::size_t off) {
            return static_cast<std::uint16_t>(b1[off] | (b1[off + 1] << 8));
        };
        const auto le32At1 = [&b1](std::size_t off) {
            return static_cast<std::uint32_t>(b1[off]) |
                   (static_cast<std::uint32_t>(b1[off + 1]) << 8) |
                   (static_cast<std::uint32_t>(b1[off + 2]) << 16) |
                   (static_cast<std::uint32_t>(b1[off + 3]) << 24);
        };
        check(w1.ok && b1.size() == 62 + 4 && le16At1(28) == 1 && le32At1(10) == 62 &&
                  b1[58] == 255 && b1[59] == 255 && b1[60] == 255 &&
                  b1[62] == 0xaa && b1[63] == 0x80 && b1[64] == 0 && b1[65] == 0,
              "BMP1: Palette weiss bei Index 1, gepackte Zeile + Padding auf 4 Byte");
        std::filesystem::remove(path1);
    }
}

void testProtocolScanCommands() {
    std::cout << "-- Protokoll-Scan-Kommandos --\n";
    {
        WindowDescriptor descriptor;
        descriptor.xResolution = 300;
        descriptor.yResolution = 300;
        descriptor.topLeftX = 100;
        descriptor.topLeftY = 200;
        descriptor.width = 591;
        descriptor.length = 700;
        descriptor.composition = 0x05;
        descriptor.bitsPerPixel = 8;
        descriptor.operationMode = 0xc0;
        const auto transfer = SnapScanProtocol::buildSetWindowTransfer(descriptor);
        check(transfer.size() == 66 && transfer[0] == 0x24 && transfer[6] == 0 &&
                  transfer[7] == 0 && transfer[8] == 56 && transfer[17] == 48,
              "SET-WINDOW-Transfer: Laenge 66, Transfer-/Deskriptorlaengen");
        check(transfer[20] == 0x01 && transfer[21] == 0x2c && // xRes 300 BE16 @ desc+2
                  transfer[43] == 0x05 && transfer[44] == 0x08 && // composition/bpp @ desc+25/26
                  transfer[61] == 0xff && transfer[63] == 0xff, // UnderColors @ desc+43/45
              "SET-WINDOW-Transfer: Aufloesung, Modus und UnderColor");
    }
    {
        MockTransport mock;
        mock.open(supportedDevice());
        SnapScanProtocol protocol(mock);
        queuePayloadOk(mock);
        WindowDescriptor descriptor;
        const auto set = protocol.setWindow(descriptor);
        check(set.ok() && mock.written.size() == 66 && mock.written[0] == 0x24,
              "SET WINDOW ueber Mock (66 Byte)");
        queueSimpleOk(mock);
        const std::size_t beforeScan = mock.written.size();
        check(protocol.scan().ok() && mock.written.size() == beforeScan + 6 &&
                  mock.written[beforeScan] == 0x1b,
              "SCAN-Kommando (0x1b)");
        queueSimpleOk(mock);
        check(protocol.reserveUnit().ok(), "RESERVE UNIT OK");
        queueSimpleOk(mock);
        check(protocol.releaseUnit().ok(), "RELEASE UNIT OK");
        queueSimpleOk(mock);
        std::array<std::uint8_t, 0> empty{};
        const auto zero = protocol.readData(0x80, 1, empty);
        check(zero.ok() && zero.bytesRead == 0, "READ Laenge 0 (Transferzeit) OK");
        queuePayloadOk(mock);
        std::array<std::uint8_t, 4> payload{1, 2, 3, 4};
        const auto sent = protocol.sendData(0x03, 0x96, payload);
        check(sent.ok(), "SEND Gamma ueber Mock OK");
    }
}

void testScanEngine() {
    std::cout << "-- Scan-Engine (Mock, vollstaendig) --\n";
    {
        // Ungueltige Parameter: Ablehnung vor jedem Geraetezugriff.
        MockTransport mock;
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.horizontalDpi = 123;
        params.verticalDpi = 123;
        const auto result = engine.scan(params, fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::InvalidParameters,
              "Engine lehnt ungueltige Parameter ab");
        check(!engine.transitionTo(ScanState::Completed),
              "Engine: ungueltiger Uebergang Idle->Completed abgelehnt");
    }
    {
        // Firmware nicht geladen (HWST 0x02 in der Vorprobe).
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeInquiry120(0x02));
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        const auto result = engine.scan(validColourParams(), fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::ScannerNotReady,
              "Engine: Firmware fehlt -> ScannerNotReady");
    }
    {
        // Fehlerhafte Scannerantwort (falscher Hersteller in INQUIRY).
        MockTransport mock;
        mock.open(supportedDevice());
        auto inquiry = scanInquiryColour(120);
        putString(inquiry, 8, "CANON  ");
        queueInquiry(mock, inquiry);
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        const auto result = engine.scan(validColourParams(), fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::ProtocolError,
              "Engine: falsche Scannerantwort -> ProtocolError");
    }
    {
        // USB-Disconnect: jeder Bulk-Read schlaegt mit DeviceGone fehl.
        MockTransport mock;
        mock.open(supportedDevice());
        mock.readError = TransferError::DeviceGone;
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        const auto result = engine.scan(validColourParams(), fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::TransportDisconnected,
              "Engine: USB-Disconnect -> TransportDisconnected");
    }
    {
        // Aufwaerm-Timeout: TUR meldet staendig BUSY (begrenztes Timeout).
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, scanInquiryColour(120));
        for (int i = 0; i < 6; ++i) {
            mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x04))); // SCSI BUSY
        }
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto options = fastScanOptions();
        options.warmupTimeoutMilliseconds = 300;
        const auto result = engine.scan(validColourParams(), options);
        check(!result.ok && result.error.code == ScanErrorCode::WarmupTimeout,
              "Engine: Aufwaerm-Busy -> WarmupTimeout");
    }
    {
        // Falsche Zeilenlaenge: bytesPerLine (10) nicht durch 3 teilbar.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, scanInquiryColour(120));
        queueSimpleOk(mock); // TUR
        queueSimpleOk(mock); // RESERVE
        queuePayloadOk(mock); // SET WINDOW
        queueInquiry(mock, makeScanInquiry(139, 4, 10, 5, 1200, 0x11, 0x01, 0x02));
        queueSimpleOk(mock); // RELEASE in der Fehlerbehandlung
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        const auto result = engine.scan(validColourParams(), fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::WrongLineLength,
              "Engine: bytesPerLine % 3 != 0 -> WrongLineLength");
    }
    {
        // Kalibrierfehler: Kalibrier-READ meldet BUSY statt Daten.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, scanInquiryColour(120));
        queueSimpleOk(mock); // TUR
        queueSimpleOk(mock); // RESERVE
        queuePayloadOk(mock); // SET WINDOW
        queueInquiry(mock, scanInquiryColour(139));
        for (int i = 0; i < 3; ++i) {
            queuePayloadOk(mock); // Gamma R/G/B
        }
        mock.readQueue.push_back(toVec(statusBlock(0xfb, 0x04))); // Kalibrier-READ BUSY
        queueSimpleOk(mock); // RELEASE in der Fehlerbehandlung
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        const auto result = engine.scan(validColourParams(), fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::CalibrationFailed,
              "Engine: Kalibrier-Busy -> CalibrationFailed");
    }
    {
        // Unvollstaendige Bilduebertragung: READ liefert zu wenige Byte.
        MockTransport mock;
        mock.open(supportedDevice());
        queueScanPrefix(mock, true, true);
        mock.readQueue.push_back(toVec(statusBlock(0xf9, 0x00))); // READ: Daten erwartet
        auto shortRaw = makePlanarColour();
        shortRaw.pop_back(); // 59 statt 60 Byte
        mock.readQueue.push_back(shortRaw);
        mock.readQueue.push_back(std::vector<std::uint8_t>{}); // vorzeitiges Ende
        queueSimpleOk(mock); // RELEASE in der Fehlerbehandlung
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        const auto result = engine.scan(validColourParams(), fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::IncompleteImage,
              "Engine: kurze Bilddaten -> IncompleteImage");
    }
    {
        // Erfolgreicher Farb-Scan mit Kalibrierung + Transferraten-Messung.
        MockTransport mock;
        mock.open(supportedDevice());
        queueScanPrefix(mock, true, true);
        queueScanTail(mock, makePlanarColour());
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        std::uint64_t linesCallback = 0;
        std::vector<std::uint8_t> firstLine;
        ScanCallbacks callbacks;
        callbacks.onImageLine = [&](std::span<const std::uint8_t> pixels,
                                    std::uint64_t line, std::uint32_t) {
            ++linesCallback;
            if (line == 0) {
                firstLine.assign(pixels.begin(), pixels.end());
            }
        };
        const auto result = engine.scan(validColourParams(), fastScanOptions(), callbacks);
        check(result.ok && result.state == ScanState::Completed,
              "Engine: Farb-Scan erfolgreich, Zustand Completed");
        check(result.image.width == 4 && result.image.height == 3 &&
                  result.image.channels == 3 && result.rawBytesReceived == 60 &&
                  result.rawBytesExpected == 60,
              "Engine: Bildmasse und Bytezaehler korrekt (4x3, 60 Byte)");
        // Zeile 0: R aus Rohzeile 0, G aus Rohzeile 1, B aus Rohzeile 2.
        const std::vector<std::uint8_t> expectedFirst = {0, 50, 100, 1, 51, 101,
                                                         2, 52, 102, 3, 53, 103};
        check(firstLine == expectedFirst && linesCallback == 3,
              "Engine: Zeilen-Callback mit korrekter Kanalzuordnung");
        check(result.calibrationMilliseconds >= 0 && result.receiveMilliseconds >= 0 &&
                  result.totalMilliseconds >= 0,
              "Engine: Phasendauern erfasst");
    }
    {
        // Erfolgreicher Scan ohne Kalibrierung/Transferraten-Messung.
        MockTransport mock;
        mock.open(supportedDevice());
        queueScanPrefix(mock, false, false);
        queueScanTail(mock, makePlanarColour());
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.qualityCalibration = false;
        params.measureTransferRate = false;
        const auto result = engine.scan(params, fastScanOptions());
        check(result.ok && result.image.pixels.size() == 36,
              "Engine: Scan ohne Kalibrierung/Transferrate OK");
    }
    {
        // Graustufen-Scan (Mock-Geometrie ohne Chroma).
        MockTransport mock;
        mock.open(supportedDevice());
        queueScanPrefix(mock, true, true, true);
        const std::vector<std::uint8_t> greyRaw = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
        queueScanTail(mock, greyRaw);
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.mode = ScanMode::Greyscale;
        const auto result = engine.scan(params, fastScanOptions());
        check(result.ok && result.image.channels == 1 && result.image.pixels == greyRaw,
              "Engine: Graustufen-Scan OK (Werte unveraendert)");
    }
    {
        // Abbruch vor Beginn (gesetztes Cancel-Flag).
        MockTransport mock;
        mock.open(supportedDevice());
        queueSimpleOk(mock); // TUR in der Abschlussbehandlung
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        std::atomic<bool> cancel{true};
        auto options = fastScanOptions();
        options.cancelFlag = &cancel;
        const auto result = engine.scan(validColourParams(), options);
        check(!result.ok && result.cancelled &&
                  result.error.code == ScanErrorCode::Cancelled &&
                  result.state == ScanState::Idle,
              "Engine: Abbruch vor Beginn -> Cancelled, Zustand Idle");
    }
    {
        // Abbruch waehrend der Kalibrierung (Progress-Callback setzt Flag).
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, scanInquiryColour(120));
        queueSimpleOk(mock); // TUR
        queueSimpleOk(mock); // RESERVE
        queuePayloadOk(mock); // SET WINDOW
        queueInquiry(mock, scanInquiryColour(139));
        for (int i = 0; i < 3; ++i) {
            queuePayloadOk(mock); // Gamma
        }
        queueReadOk(mock, std::vector<std::uint8_t>(61200, 100)); // 1. Kalibrier-READ
        queueSimpleOk(mock); // RELEASE bei Abbruch
        queueSimpleOk(mock); // TUR bei Abbruch
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        std::atomic<bool> cancel{false};
        auto options = fastScanOptions();
        options.cancelFlag = &cancel;
        ScanCallbacks callbacks;
        callbacks.onProgress = [&cancel](const ScanProgress& progress) {
            if (progress.phase == ScanState::Calibrating) {
                cancel.store(true);
            }
        };
        const auto result = engine.scan(validColourParams(), options, callbacks);
        check(!result.ok && result.cancelled &&
                  result.error.code == ScanErrorCode::Cancelled,
              "Engine: Abbruch in Kalibrierung -> Cancelled");
    }
    {
        // Wiederholter Scan mit derselben Engine (zwei volle Durchlaeufe).
        MockTransport mock;
        mock.open(supportedDevice());
        queueScanPrefix(mock, true, true);
        queueScanTail(mock, makePlanarColour());
        queueScanPrefix(mock, false, false);
        queueScanTail(mock, makePlanarColour());
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        const auto first = engine.scan(validColourParams(), fastScanOptions());
        check(first.ok, "Engine: erster Scan OK");
        auto params = validColourParams();
        params.qualityCalibration = false;
        params.measureTransferRate = false;
        const auto second = engine.scan(params, fastScanOptions());
        check(second.ok && second.image.width == 4,
              "Engine: zweiter Scan (Wiederholung) OK");
    }
    {
        // Rohauszug fuer Diagnose bleibt erhalten, wenn angefordert.
        MockTransport mock;
        mock.open(supportedDevice());
        queueScanPrefix(mock, false, false);
        queueScanTail(mock, makePlanarColour());
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.qualityCalibration = false;
        params.measureTransferRate = false;
        auto options = fastScanOptions();
        options.keepRawPlanar = true;
        const auto result = engine.scan(params, options);
        check(result.ok && result.rawPlanar == makePlanarColour(),
              "Engine: Rohdaten auf Wunsch erhalten");
    }
    {
        // Etappe 6: Rohdaten-Obergrenze -> Ablehnung vor Geraetezugriff.
        MockTransport mock;
        mock.open(supportedDevice());
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto options = fastScanOptions();
        options.maxRawBytes = 1;
        const auto result = engine.scan(validColourParams(), options);
        check(!result.ok && result.error.code == ScanErrorCode::UnsupportedParameter &&
                  mock.written.empty(),
              "Engine: maxRawBytes zu klein -> UnsupportedParameter vor Zugriff");
    }
    {
        // Etappe 6: Streaming ohne Ergebnis-Pixelpuffer (keepImageInResult=false).
        MockTransport mock;
        mock.open(supportedDevice());
        queueScanPrefix(mock, false, false);
        queueScanTail(mock, makePlanarColour());
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.qualityCalibration = false;
        params.measureTransferRate = false;
        auto options = fastScanOptions();
        options.keepImageInResult = false;
        std::uint64_t streamedLines = 0;
        std::vector<std::uint8_t> streamedFirst;
        ScanCallbacks callbacks;
        callbacks.onImageLine = [&](std::span<const std::uint8_t> pixels,
                                    std::uint64_t line, std::uint32_t) {
            ++streamedLines;
            if (line == 0) {
                streamedFirst.assign(pixels.begin(), pixels.end());
            }
        };
        const auto result = engine.scan(params, options, callbacks);
        const std::vector<std::uint8_t> expectedFirst = {0, 50, 100, 1, 51, 101,
                                                         2, 52, 102, 3, 53, 103};
        check(result.ok && result.image.pixels.empty() && result.image.width == 4 &&
                  result.image.height == 3 && streamedLines == 3 &&
                  streamedFirst == expectedFirst,
              "Engine: Streaming liefert Zeilen, Ergebnis ohne Pixelpuffer");
    }
    {
        // Etappe 6: Grey16-Mock-Scan (4 px, 2 Byte/px, 3 Zeilen, LE).
        MockTransport mock;
        mock.open(supportedDevice());
        const auto post = makeScanInquiry(139, 4, 8, 3, 1200, 0x11, 0x00, 0x00);
        queueCustomScanPrefix(mock, post, 1);
        std::vector<std::uint8_t> grey16Raw;
        for (std::uint32_t i = 0; i < 12; ++i) {
            grey16Raw.push_back(static_cast<std::uint8_t>(i * 17 + 1)); // low
            grey16Raw.push_back(static_cast<std::uint8_t>(i));          // high
        }
        queueScanTail(mock, grey16Raw);
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.mode = ScanMode::Greyscale;
        params.bitDepth = 16;
        params.qualityCalibration = false;
        params.measureTransferRate = false;
        const auto result = engine.scan(params, fastScanOptions());
        check(result.ok && result.image.channels == 1 && result.image.bitDepth == 16 &&
                  result.image.pixels == grey16Raw,
              "Engine: Grey16-Scan OK (LE unveraendert)");
        // Vorschau erzwingt 8 Bit (effectiveBitDepth): gleiche Geometrie 8 Bit.
        MockTransport mock2;
        mock2.open(supportedDevice());
        const auto post8 = makeScanInquiry(139, 4, 4, 3, 1200, 0x11, 0x00, 0x00);
        queueCustomScanPrefix(mock2, post8, 1);
        const std::vector<std::uint8_t> grey8Raw = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
        queueScanTail(mock2, grey8Raw);
        SnapScanProtocol protocol2(mock2);
        ScanEngine engine2(mock2, protocol2);
        auto previewParams = params;
        previewParams.preview = true; // bitDepth bleibt 16 angefordert
        const auto previewResult = engine2.scan(previewParams, fastScanOptions());
        check(previewResult.ok && previewResult.image.bitDepth == 8 &&
                  previewResult.image.pixels == grey8Raw,
              "Engine: Vorschau erzwingt 8 Bit (SANE-Regel)");
    }
    {
        // Etappe 6: Lineart-Mock-Scan (8 px/Zeile gepackt, invertiert).
        MockTransport mock;
        mock.open(supportedDevice());
        const auto post = makeScanInquiry(139, 8, 1, 2, 1200, 0x11, 0x00, 0x00);
        queueCustomScanPrefix(mock, post, 1);
        queueScanTail(mock, {0xf0, 0x0f});
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.mode = ScanMode::Lineart;
        params.bitDepth = 1;
        params.threshold = 30;
        params.qualityCalibration = false;
        params.measureTransferRate = false;
        const auto result = engine.scan(params, fastScanOptions());
        check(result.ok && result.image.bitDepth == 1 && result.image.channels == 1 &&
                  result.image.pixels == std::vector<std::uint8_t>({0x0f, 0xf0}),
              "Engine: Lineart-Scan OK (invertiert nach SANE-Standard)");
    }
    {
        // Etappe 6: 2400-dpi-Farb-Scan mit Deinterlacer (Fudge in Zeile 0).
        MockTransport mock;
        mock.open(supportedDevice());
        const auto post = makeScanInquiry(139, 4, 12, 7, 2400, 0x11, 0x01, 0x02);
        queueCustomScanPrefix(mock, post, 3);
        std::vector<std::uint8_t> raw2400;
        for (std::uint32_t line = 0; line < 7; ++line) {
            for (std::uint32_t ch = 0; ch < 3; ++ch) {
                for (std::uint32_t x = 0; x < 4; ++x) {
                    raw2400.push_back(static_cast<std::uint8_t>(line * 40 + ch * 10 + x));
                }
            }
        }
        queueScanTail(mock, raw2400);
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.horizontalDpi = 2400;
        params.verticalDpi = 2400;
        params.qualityCalibration = false;
        params.measureTransferRate = false;
        const auto result = engine.scan(params, fastScanOptions());
        bool deinterlaced = result.ok && result.image.height == 5 && result.image.pixels.size() == 60;
        if (deinterlaced) {
            const auto px = [&result](std::uint32_t y, std::uint32_t x, std::uint32_t ch) {
                return result.image.pixels[(y * 4 + x) * 3 + ch];
            };
            // Zeile 0 Fudge: x0 und x2 <- x1 (1,51,101); x3 bleibt (3,53,103).
            deinterlaced = px(0, 0, 0) == 1 && px(0, 0, 1) == 51 && px(0, 0, 2) == 101 &&
                           px(0, 2, 0) == 1 && px(0, 3, 0) == 3 && px(0, 3, 2) == 103;
            // Zeile 4: gerade Spalten aus Original-Zeile 0 (0 / 2), ungerade aus Zeile 4.
            deinterlaced = deinterlaced && px(4, 0, 0) == 0 && px(4, 0, 1) == 50 &&
                           px(4, 2, 0) == 2 && px(4, 1, 0) == 161 && px(4, 3, 1) == 213;
        }
        check(deinterlaced, "Engine: 2400 dpi mit Deinterlacer (Fudge + Versatz)");
    }
}

void testScannerLock() {
    std::cout << "-- Scanner-Sperre (Etappe 7, prozessuebergreifend) --\n";
    // Regression zum .41-Live-Befund (2026-12-14): Der benannte Mutex
    // allein schloss WIA-Dienst (SYSTEM) und TWAIN-App nicht aus.
    // Die Dateisperre muss in jedem Kontext greifen.
    {
        ScannerLockGuard holder;
        check(!holder.busy(), "ScannerLock: erste Sperre wird erworben");
        check(holder.describe().find("file=locked") != std::string::npos,
              "ScannerLock: Dateisperre in %ProgramData% aktiv");
        bool contenderBusy = false;
        bool contenderByFile = false;
        std::thread contender([&holder, &contenderBusy, &contenderByFile]() {
            // Zweite Instanz (anderer Thread = anderer Mutex-Owner):
            // muss busy melden (Dateisperre greift handle-gebunden).
            ScannerLockGuard second;
            contenderBusy = second.busy();
            contenderByFile =
                second.describe().find("file=busy") != std::string::npos;
        });
        contender.join();
        check(contenderBusy, "ScannerLock: zweite Sperre meldet busy");
        check(contenderByFile, "ScannerLock: busy kommt von der Dateisperre");
    }
    {
        ScannerLockGuard again;
        check(!again.busy(), "ScannerLock: nach Freigabe wieder erwerbbar");
    }
}

void testLogger() {
    std::cout << "-- Logger/Hexdump --\n";
    const std::array<std::uint8_t, 4> data{0x12, 0x00, 0x41, 0xff};
    const std::string dump = hexDump(data);
    check(dump.find("12") != std::string::npos && dump.find('A') != std::string::npos,
          "hexDump enthÃ¤lt Bytes und ASCII");
    check(hexDump(std::span<const std::uint8_t>{}).empty(), "hexDump leer bei leeren Daten");
}

// --- Etappe 8a: Transparency-Quelle (nur Mock, keine Hardware) -----------

// Findet alle SET-WINDOW-Transfers (Opcode 0x24, Transferlaenge 56) in
// den geschriebenen Bytes und liefert ihre Operationsmodus-Bytes
// (Descriptor-Offset +42, s. buildSetWindowTransfer).
std::vector<std::uint8_t> setWindowOperationModes(const std::vector<std::uint8_t>& written) {
    std::vector<std::uint8_t> modes;
    for (std::size_t i = 0; i + 66 <= written.size(); ++i) {
        if (written[i] == 0x24 && written[i + 6] == 0 && written[i + 7] == 0 &&
            written[i + 8] == 56) {
            modes.push_back(written[i + 60]);
        }
    }
    return modes;
}

bool writtenContainsPass(const std::vector<std::uint8_t>& written, std::uint8_t dtc) {
    // SEND-CDB: 0x2A, 0, dtc, ... (Gamma/Firmware nutzen andere dtc).
    for (std::size_t i = 0; i + 2 < written.size(); ++i) {
        if (written[i] == 0x2a && written[i + 1] == 0 && written[i + 2] == dtc) {
            return true;
        }
    }
    return false;
}

void testTransparency8a() {
    std::cout << "-- Etappe 8a: Transparency/TPU (Mock) --\n";
    {
        // Zentrale Tabelle: Quellen + Filmtypen.
        const SourceCapability* flatbed = findSourceCapability(ScanSource::Flatbed);
        const SourceCapability* tpo = findSourceCapability(ScanSource::Transparency);
        const SourceCapability* adf = findSourceCapability(ScanSource::ADF);
        check(flatbed != nullptr && flatbed->engineImplemented && flatbed->maxWidthMm == 216.0 &&
                  flatbed->maxHeightMm == 297.0,
              "8a: Flatbed-Quelle 216x297 in Tabelle");
        check(tpo != nullptr && tpo->engineImplemented && tpo->conditionalOnInquiryBit &&
                  tpo->maxWidthMm == 55.0 && tpo->maxHeightMm == 125.0 &&
                  tpo->setWindowOperationModeBit == 0x08,
              "8a: Transparency-Quelle 55x125, Bit 0x08, bedingt");
        check(adf != nullptr && !adf->engineImplemented, "8a: ADF nicht implementiert");
        const FilmTypeCapability* positive = findFilmTypeCapability(FilmType::PositiveFilm);
        const FilmTypeCapability* colourNeg = findFilmTypeCapability(FilmType::ColourNegative);
        const FilmTypeCapability* bwNeg = findFilmTypeCapability(FilmType::BWNegative);
        check(positive != nullptr && positive->processingImplemented &&
                  positive->hardwareSource == ScanSource::Transparency,
              "8a: PositiveFilm = Rohpfad an Transparency");
        check(colourNeg != nullptr && colourNeg->processingImplemented && bwNeg != nullptr &&
                  bwNeg->processingImplemented && !colourNeg->hardwareTested &&
                  !bwNeg->hardwareTested,
              "8a/8b: Negativverarbeitung implementiert, HW-Film ausstehend");
        check(engineSources().size() == 2, "8a: Engine-Quellen = Flatbed+Transparency");
    }
    {
        // Erkennung aus HCFG/Epson-HCFG (SANE-Logik).
        check(transparencyPresentFromConfig(0xBD) && !transparencyPresentFromConfig(0x11) &&
                  adfPresentFromConfig(0x40) && !adfPresentFromConfig(0xBD),
              "8a: HCFG-Bits 0x20/0x40 erkannt");
        double w = 0.0;
        double h = 0.0;
        check(transparencyRangeFromConfig(0xBD, 0x01, w, h) && w == 55.0 && h == 125.0,
              "8a: 2480-Bereich 55x125");
        check(transparencyRangeFromConfig(0xBD, 0x21, w, h) && w == 55.0 && h == 80.0,
              "8a: Byte-138-Bit -> 2580-Bereich 55x80");
        check(!transparencyRangeFromConfig(0x11, 0x01, w, h) && w == 0.0 && h == 0.0,
              "8a: kein TPO-Bit -> kein Bereich");
        // Parser + capabilitiesFromInquiry.
        auto raw = makeScanInquiry(139, 4, 12, 5, 1200, 0x31, 0x01, 0x02);
        InquiryData parsed;
        std::string error;
        check(SnapScanProtocol::parseInquiry(raw, parsed, error) && parsed.transparencyPresent() &&
                  !parsed.adfPresent(),
              "8a: parseInquiry meldet TPU vorhanden");
        const auto caps = capabilitiesFromInquiry(parsed);
        check(caps.transparencyPresent && caps.transparencyMaxWidthMm == 55.0 &&
                  caps.transparencyMaxHeightMm == 125.0 &&
                  caps.sourceMaxHeightMm(ScanSource::Transparency) == 125.0 &&
                  caps.sourceMaxHeightMm(ScanSource::Flatbed) == 297.0,
              "8a: capabilitiesFromInquiry TPU-Istwerte");
    }
    {
        // Validierung je Quelle/Filmtyp.
        auto p = validColourParams();
        p.source = ScanSource::Transparency;
        p.widthMm = 36.0;
        p.heightMm = 24.0;
        check(validateScanParameters(p).ok(), "8a: Dia-Frame 36x24 gueltig");
        p = validColourParams();
        p.source = ScanSource::Transparency;
        p.widthMm = 56.0; // > 55 mm TPO-Breite (aber < Flatbed!)
        check(!validateScanParameters(p).ok(), "8a: TPO-Breite 56 mm abgelehnt");
        p = validColourParams();
        p.source = ScanSource::Transparency;
        p.heightMm = 130.0;
        check(!validateScanParameters(p).ok(), "8a: TPO-Hoehe 130 mm abgelehnt");
        p = validColourParams();
        p.source = ScanSource::Transparency;
        p.filmType = FilmType::ColourNegative;
        check(validateScanParameters(p).ok(), "8b: ColourNegative (Farbmodus) gueltig");
        p = validColourParams();
        p.source = ScanSource::Transparency;
        p.filmType = FilmType::BWNegative;
        check(validateScanParameters(p).ok(), "8b: BWNegative gueltig");
        p = validColourParams(); // ColourNegative im Graumodus: sinnlos
        p.source = ScanSource::Transparency;
        p.mode = ScanMode::Greyscale;
        p.filmType = FilmType::ColourNegative;
        const auto vGrey = validateScanParameters(p);
        check(!vGrey.ok() && vGrey.code == ScanErrorCode::UnsupportedParameter,
              "8b: ColourNegative im Graumodus ehrlich abgelehnt");
        p = validColourParams(); // Manuelle Basis ohne Werte
        p.source = ScanSource::Transparency;
        p.filmType = FilmType::ColourNegative;
        p.filmBaseMode = FilmBaseMode::Manual;
        check(!validateScanParameters(p).ok(),
              "8b: manuelle Filmbasis ohne Werte abgelehnt");
        p.filmBase[0] = p.filmBase[1] = p.filmBase[2] = 200;
        p.hasFilmBase = true;
        check(validateScanParameters(p).ok(), "8b: manuelle Filmbasis 200 gueltig");
        p.filmBase[1] = 0;
        check(!validateScanParameters(p).ok(),
              "8b: manuelle Filmbasis 0 im Kanal abgelehnt");
        p = validColourParams(); // Flatbed + Filmtyp
        p.filmType = FilmType::ColourNegative;
        check(!validateScanParameters(p).ok(), "8a: Filmtyp auf Flatbed abgelehnt");
    }
    {
        // Fehlende TPU: klare Ablehnung vor jedem SET WINDOW.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeScanInquiry(120, 4, 12, 5, 1200, 0x11, 0x00, 0x00)); // kein TPO-Bit
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.source = ScanSource::Transparency;
        const auto result = engine.scan(params, fastScanOptions());
        check(!result.ok && result.error.code == ScanErrorCode::UnsupportedParameter &&
                  result.error.message.find("Durchlichteinheit") != std::string::npos,
              "8a: fehlende TPU -> klare Ablehnung");
        check(setWindowOperationModes(mock.written).empty(),
              "8a: fehlende TPU -> kein SET WINDOW gesendet");
    }
    {
        // Vollstaendiger TPO-Scan (Mock): SET-WINDOW-Bit 0x08, Weiss-
        // pass 0x82 (48 Zeilen = 12 READs) + Schwarzpass 0x89
        // (128 Zeilen = 32 READs), danach zurueck zu Flatbed.
        MockTransport mock;
        mock.open(supportedDevice());
        queueInquiry(mock, makeScanInquiry(120, 4, 12, 5, 1200, 0x31, 0x01, 0x02)); // Vorprobe
        queueSimpleOk(mock);                        // TUR
        queueSimpleOk(mock);                        // RESERVE
        queuePayloadOk(mock);                       // SET WINDOW
        queueInquiry(mock, makeScanInquiry(139, 4, 12, 5, 1200, 0x31, 0x01, 0x02));
        for (int i = 0; i < 3; ++i) {
            queuePayloadOk(mock); // Gamma R/G/B
        }
        for (int i = 0; i < 12; ++i) {
            queueReadOk(mock, std::vector<std::uint8_t>(61200, 100)); // Weiss 48 Zeilen
        }
        queuePayloadOk(mock); // SEND 0x82
        for (int i = 0; i < 32; ++i) {
            queueReadOk(mock, std::vector<std::uint8_t>(61200, 50)); // Schwarz 128 Zeilen
        }
        queuePayloadOk(mock); // SEND 0x89
        queueInquiry(mock, makeScanInquiry(139, 4, 12, 5, 1200, 0x31, 0x01, 0x02));
        queueSimpleOk(mock); // SCAN
        queueScanTail(mock, makePlanarColour());
        SnapScanProtocol protocol(mock);
        ScanEngine engine(mock, protocol);
        auto params = validColourParams();
        params.source = ScanSource::Transparency;
        params.widthMm = 36.0;
        params.heightMm = 24.0;
        params.measureTransferRate = false;
        const auto result = engine.scan(params, fastScanOptions());
        check(result.ok, "8a: TPO-Mockscan erfolgreich");
        check(result.capabilities.transparencyPresent, "8a: TPO-Scan meldet TPU erkannt");
        check(result.image.width == 4 && result.image.height == 3,
              "8a: TPO-Mockscan Bildmasse aus INQUIRY");
        const auto modes = setWindowOperationModes(mock.written);
        check(modes.size() == 1 && (modes[0] & 0x08) != 0,
              "8a: SET WINDOW mit Transparency-Bit 0x08");
        check(writtenContainsPass(mock.written, 0x82) && writtenContainsPass(mock.written, 0x89),
              "8a: Kalibrierpaesse 0x82+0x89 gesendet");

        // Rueckkehr zu Flatbed auf derselben Engine/Transport:
        queueScanPrefix(mock, false, false);
        queueScanTail(mock, makePlanarColour());
        auto flat = validColourParams();
        flat.qualityCalibration = false;
        flat.measureTransferRate = false;
        const auto flatResult = engine.scan(flat, fastScanOptions());
        check(flatResult.ok, "8a: Rueckkehr zu Flatbed erfolgreich");
        const auto modes2 = setWindowOperationModes(mock.written);
        check(modes2.size() == 2 && (modes2[1] & 0x08) == 0,
              "8a: Flatbed-SET-WINDOW ohne 0x08 danach");
    }
}

// --- Etappe 8b: Filmverarbeitung (synthetisch, keine Hardware) ------------

ImageBuffer makeFilmImage(std::uint32_t w, std::uint32_t h, std::uint32_t channels,
                          std::uint32_t depth, std::vector<std::uint8_t> pixels) {
    ImageBuffer image;
    image.width = w;
    image.height = h;
    image.channels = channels;
    image.bitDepth = depth;
    image.pixels = std::move(pixels);
    return image;
}

std::uint32_t filmSample(const ImageBuffer& image, std::size_t pixel, std::uint32_t channel) {
    const std::size_t bps = image.bitDepth / 8;
    const std::size_t off = pixel * image.channels * bps + channel * bps;
    if (bps == 1) return image.pixels[off];
    return static_cast<std::uint32_t>(image.pixels[off]) |
           (static_cast<std::uint32_t>(image.pixels[off + 1]) << 8);
}

void testFilmProcessing8b() {
    std::cout << "-- Etappe 8b: Filmverarbeitung (synthetisch) --\n";
    {
        // S/W-Negativ, reine Invertierung (keine Maskenkorrektur).
        auto image = makeFilmImage(3, 1, 1, 8, {0, 10, 255});
        FilmProcessingOptions options;
        options.kind = NegativeKind::BWNegative;
        options.baseMode = FilmBaseMode::None;
        FilmProcessingReport report;
        check(applyFilmProcessing(image, options, report) && report.inverted &&
                  !report.maskCorrected && image.pixels == std::vector<std::uint8_t>{255, 245, 0} &&
                  image.bitDepth == 8,
              "8b: BW-Negativ invertiert (8 Bit erhalten)");
        // Keine Doppel-Invertierung: bereits invertierte Eingabe bleibt.
        auto again = makeFilmImage(3, 1, 1, 8, {0, 10, 255});
        options.alreadyInverted = true;
        FilmProcessingReport report2;
        check(applyFilmProcessing(again, options, report2) && !report2.applied &&
                  again.pixels == std::vector<std::uint8_t>{0, 10, 255} &&
                  report2.message.find("bereits invertiert") != std::string::npos,
              "8b: alreadyInverted -> keine Doppel-Invertierung");
        // Roh-Passthrough: Verarbeitung aus = Werte unveraendert.
        auto raw = makeFilmImage(3, 1, 1, 8, {0, 10, 255});
        options.alreadyInverted = false;
        options.enabled = false;
        FilmProcessingReport report3;
        check(applyFilmProcessing(raw, options, report3) && !report3.applied &&
                  raw.pixels == std::vector<std::uint8_t>{0, 10, 255},
              "8b: --no-film-processing = Rohdaten unveraendert");
    }
    {
        // Farbe, manuelle Basis: (base-in)*max/base je Kanal.
        auto image = makeFilmImage(2, 1, 3, 8, {100, 75, 50, 255, 75, 50});
        FilmProcessingOptions options;
        options.kind = NegativeKind::ColourNegative;
        options.baseMode = FilmBaseMode::Manual;
        options.manualBase[0] = 200;
        options.manualBase[1] = 150;
        options.manualBase[2] = 100;
        options.hasManualBase = true;
        FilmProcessingReport report;
        check(applyFilmProcessing(image, options, report) && report.maskCorrected &&
                  report.baseSource == "manual" &&
                  image.pixels == std::vector<std::uint8_t>({128, 128, 128, 0, 128, 128}),
              "8b: Farbnegativ manuelle Basis, Ueber-Basis -> 0");
        // Ohne Basis: reine Invertierung je Kanal.
        auto plain = makeFilmImage(1, 1, 3, 8, {10, 20, 30});
        options.baseMode = FilmBaseMode::None;
        FilmProcessingReport reportPlain;
        check(applyFilmProcessing(plain, options, reportPlain) && !reportPlain.maskCorrected &&
                  plain.pixels == std::vector<std::uint8_t>{245, 235, 225},
              "8b: Farbnegativ ohne Maskenkorrektur = Invertierung");
        // Manuell ohne Werte wird ehrlich abgelehnt.
        auto missing = makeFilmImage(1, 1, 3, 8, {1, 2, 3});
        options.baseMode = FilmBaseMode::Manual;
        options.hasManualBase = false;
        FilmProcessingReport reportMissing;
        check(!applyFilmProcessing(missing, options, reportMissing),
              "8b: fehlende manuelle Basis abgelehnt");
        // ColourNegative an Graustufen ist sinnlos.
        auto grey = makeFilmImage(1, 1, 1, 8, {42});
        options.hasManualBase = true;
        options.baseMode = FilmBaseMode::None;
        FilmProcessingReport reportGrey;
        check(!applyFilmProcessing(grey, options, reportGrey),
              "8b: ColourNegative auf Graustufen abgelehnt");
    }
    {
        // Automatische Basis aus dem Bildrand (Median, robust):
        // Rand = {180,120,60}, ein Ausreisser-Pixel (255,255,255)
        // darf den Median nicht verschieben; Mitte {90,60,30} -> 128.
        std::vector<std::uint8_t> pixels;
        for (std::uint32_t y = 0; y < 5; ++y) {
            for (std::uint32_t x = 0; x < 5; ++x) {
                const bool border = x == 0 || y == 0 || x == 4 || y == 4;
                if (x == 2 && y == 2) {
                    pixels.insert(pixels.end(), {90, 60, 30});
                } else if (border && x == 1 && y == 0) {
                    pixels.insert(pixels.end(), {255, 255, 255});
                } else {
                    pixels.insert(pixels.end(), {180, 120, 60});
                }
            }
        }
        auto image = makeFilmImage(5, 5, 3, 8, pixels);
        FilmProcessingOptions options;
        options.kind = NegativeKind::ColourNegative;
        options.baseMode = FilmBaseMode::AutomaticEdge;
        FilmProcessingReport report;
        const std::size_t centre = (2 * 5 + 2) * 3;
        check(applyFilmProcessing(image, options, report) && report.baseSource == "auto-edge" &&
                  report.base[0] == 180 && report.base[1] == 120 && report.base[2] == 60 &&
                  image.pixels[centre] == 128 && image.pixels[centre + 1] == 128 &&
                  image.pixels[centre + 2] == 128 && image.pixels[0] == 0 &&
                  image.pixels[1] == 0 && image.pixels[2] == 0,
              "8b: Auto-Basis = Rand-Median, Mitte normiert, Rand -> 0");
    }
    {
        // 16 Bit bleibt 16 Bit (keine 48->24-Reduktion): je Kanal die
        // Haelfte der Basis -> exakt 32768 nach der Normalisierung.
        auto image = makeFilmImage(1, 1, 3, 16,
                                   {0x20, 0x4e, 0x10, 0x27, 0x30, 0x75}); // 20000/10000/30000 LE
        FilmProcessingOptions options;
        options.kind = NegativeKind::ColourNegative;
        options.baseMode = FilmBaseMode::Manual;
        options.manualBase[0] = 40000;
        options.manualBase[1] = 20000;
        options.manualBase[2] = 60000;
        options.hasManualBase = true;
        FilmProcessingReport report;
        check(applyFilmProcessing(image, options, report) && image.bitDepth == 16 &&
                  filmSample(image, 0, 0) == 32768 && filmSample(image, 0, 1) == 32768 &&
                  filmSample(image, 0, 2) == 32768,
              "8b: 16-Bit-Pipeline erhaelt Tiefe und Werte");
        // 1-Bit-S/W: gepackte Bits invertieren, Padding 0 bleibt 0.
        auto lineart = makeFilmImage(8, 1, 1, 1, {0x0f});
        FilmProcessingOptions bwOptions;
        bwOptions.kind = NegativeKind::BWNegative;
        bwOptions.baseMode = FilmBaseMode::None;
        FilmProcessingReport lwReport;
        check(applyFilmProcessing(lineart, bwOptions, lwReport) && lineart.pixels[0] == 0xf0,
              "8b: 1-Bit-BW invertiert gepackte Bits");
    }
    {
        // Manueller Rahmen-Ausschnitt (Filmfenster) + Ablehnung draussen.
        std::vector<std::uint8_t> pixels;
        for (int i = 0; i < 24; ++i) {
            pixels.push_back(static_cast<std::uint8_t>(i));
        }
        const auto image = makeFilmImage(4, 2, 3, 8, pixels);
        ImageBuffer out;
        std::string message;
        check(cropImage(image, ImageRect{1, 0, 2, 2}, out, message) && out.width == 2 &&
                  out.height == 2 && out.pixels.size() == 12 && out.pixels[0] == 3 &&
                  out.pixels[3] == 6 && out.pixels[6] == 15 && out.pixels[11] == 20,
              "8b: manueller Rahmen ausgeschnitten (bekannte Werte)");
        ImageBuffer out2;
        check(!cropImage(image, ImageRect{3, 0, 2, 1}, out2, message),
              "8b: Rahmen ausserhalb des Bildes abgelehnt");
    }
    {
        // Engine (Mock): TPO-Farbnegativ wird ueber denselben
        // Hardwarepfad wie 8a gescannt und hostseitig mit manueller
        // Basis 255 invertiert; Rohvariante bleibt unveraendert.
        const auto queueTpo = [](MockTransport& mock) {
            mock.open(supportedDevice());
            queueInquiry(mock, makeScanInquiry(120, 4, 12, 5, 1200, 0x31, 0x01, 0x02));
            queueSimpleOk(mock); // TUR
            queueSimpleOk(mock); // RESERVE
            queuePayloadOk(mock); // SET WINDOW
            queueInquiry(mock, makeScanInquiry(139, 4, 12, 5, 1200, 0x31, 0x01, 0x02));
            for (int i = 0; i < 3; ++i) {
                queuePayloadOk(mock); // Gamma
            }
            for (int i = 0; i < 12; ++i) {
                queueReadOk(mock, std::vector<std::uint8_t>(61200, 100));
            }
            queuePayloadOk(mock); // SEND 0x82
            for (int i = 0; i < 32; ++i) {
                queueReadOk(mock, std::vector<std::uint8_t>(61200, 50));
            }
            queuePayloadOk(mock); // SEND 0x89
            queueInquiry(mock, makeScanInquiry(139, 4, 12, 5, 1200, 0x31, 0x01, 0x02));
            queueSimpleOk(mock); // SCAN
            queueScanTail(mock, makePlanarColour());
        };
        {
            MockTransport mock;
            queueTpo(mock);
            SnapScanProtocol protocol(mock);
            ScanEngine engine(mock, protocol);
            auto params = validColourParams();
            params.source = ScanSource::Transparency;
            params.widthMm = 36.0;
            params.heightMm = 24.0;
            params.measureTransferRate = false;
            params.filmType = FilmType::ColourNegative;
            params.filmBaseMode = FilmBaseMode::Manual;
            params.filmBase[0] = params.filmBase[1] = params.filmBase[2] = 255;
            params.hasFilmBase = true;
            const auto result = engine.scan(params, fastScanOptions());
            check(result.ok && result.filmReport.applied && result.filmReport.inverted &&
                      result.filmReport.maskCorrected &&
                      result.filmReport.baseSource == "manual" && result.image.pixels.size() >= 6 &&
                      result.image.pixels[0] == 255 && result.image.pixels[1] == 205 &&
                      result.image.pixels[2] == 155,
                  "8b: Engine-Farbnegativ Mockscan invertiert (255er-Basis)");
        }
        {
            MockTransport mock;
            queueTpo(mock);
            SnapScanProtocol protocol(mock);
            ScanEngine engine(mock, protocol);
            auto params = validColourParams();
            params.source = ScanSource::Transparency;
            params.widthMm = 36.0;
            params.heightMm = 24.0;
            params.measureTransferRate = false;
            params.filmType = FilmType::ColourNegative;
            params.filmProcessing = false; // Roh-Negativ
            const auto result = engine.scan(params, fastScanOptions());
            check(result.ok && !result.filmReport.applied && result.image.pixels.size() >= 3 &&
                      result.image.pixels[0] == 0 && result.image.pixels[1] == 50 &&
                      result.image.pixels[2] == 100,
                  "8b: Engine-Rohscan (ohne Verarbeitung) unveraendert");
        }
    }
}

void testTiffWriter8b() {
    std::cout << "-- Etappe 8b: TIFF-Schreiber (synthetisch) --\n";
    const auto readFile = [](const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    };
    const auto u16At = [](const std::vector<std::uint8_t>& data, std::size_t off) {
        return static_cast<std::uint32_t>(data[off]) |
               (static_cast<std::uint32_t>(data[off + 1]) << 8);
    };
    const auto u32At = [](const std::vector<std::uint8_t>& data, std::size_t off) {
        return static_cast<std::uint32_t>(data[off]) |
               (static_cast<std::uint32_t>(data[off + 1]) << 8) |
               (static_cast<std::uint32_t>(data[off + 2]) << 16) |
               (static_cast<std::uint32_t>(data[off + 3]) << 24);
    };
    {
        // RGB48: 2x2, Pixelbytes 0..23 muessen im Strip identisch liegen.
        std::vector<std::uint8_t> pixels;
        for (int i = 0; i < 24; ++i) {
            pixels.push_back(static_cast<std::uint8_t>(i));
        }
        const auto image = makeFilmImage(2, 2, 3, 16, pixels);
        const std::string path =
            (std::filesystem::temp_directory_path() / "snapscan-test-2x2.tiff").string();
        const auto written = writeTiff(path, image, 1200, 1200);
        const auto data = readFile(path);
        std::uint32_t bitsOffset = 0;
        std::uint32_t stripOffset = 0;
        std::uint32_t stripBytes = 0;
        bool headerOk = data.size() > 8 && data[0] == 'I' && data[1] == 'I' &&
                        u16At(data, 2) == 42 && u32At(data, 4) == 8;
        if (headerOk) {
            const std::uint32_t entries = u16At(data, 8);
            for (std::uint32_t i = 0; i < entries; ++i) {
                const std::size_t off = 10 + static_cast<std::size_t>(i) * 12;
                const std::uint32_t tag = u16At(data, off);
                if (tag == 258) bitsOffset = u32At(data, off + 8);
                if (tag == 273) stripOffset = u32At(data, off + 8);
                if (tag == 279) stripBytes = u32At(data, off + 8);
            }
        }
        const bool pixelsOk =
            stripOffset != 0 && stripBytes == pixels.size() &&
            stripOffset + stripBytes <= data.size() &&
            std::equal(pixels.begin(), pixels.end(), data.begin() + stripOffset);
        check(written.ok && headerOk && bitsOffset != 0 && u16At(data, bitsOffset) == 16 &&
                  u16At(data, bitsOffset + 2) == 16 && u16At(data, bitsOffset + 4) == 16 &&
                  pixelsOk && written.bytesWritten == data.size(),
              "8b: TIFF RGB48 Strip/Pixel exakt (synthetisch)");
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    {
        const auto grey = makeFilmImage(2, 1, 1, 8, {9, 250});
        const std::string path =
            (std::filesystem::temp_directory_path() / "snapscan-test-grey.tiff").string();
        const auto written = writeTiff(path, grey, 300, 300);
        const auto data = readFile(path);
        std::uint32_t photo = 99;
        if (data.size() > 10) {
            const std::uint32_t entries = u16At(data, 8);
            for (std::uint32_t i = 0; i < entries; ++i) {
                const std::size_t off = 10 + static_cast<std::size_t>(i) * 12;
                if (u16At(data, off) == 262) photo = u16At(data, off + 8);
            }
        }
        check(written.ok && photo == 1, "8b: TIFF Grau Photometric=BlackIsZero");
        std::error_code ec;
        std::filesystem::remove(path, ec);
        const std::string badPath =
            (std::filesystem::temp_directory_path() / "snapscan-no-dir-xyz" / "x.tiff").string();
        check(!writeTiff(badPath, grey, 300, 300).ok &&
                  !writeTiff(badPath, ImageBuffer{}, 300, 300).ok,
              "8b: TIFF Fehlerfaelle ehrlich (kein Erfolg)");
    }
}

} // namespace

int main() {
    std::cout << "SnapScan Mock-Tests (keine Hardware)\n";
    testIdentification();
    testOpenClose();
    testParsers();
    testProtocolHappyPaths();
    testProtocolFailures();
    testFirmwareManager();
    testProtocolFirmwareSend();
    testInitialization();
    testScanValidation();
    testImageProcessing();
    testBmpWriter();
    testProtocolScanCommands();
    testScanEngine();
    testTransparency8a();
    testFilmProcessing8b();
    testTiffWriter8b();
    testScannerLock();
    testLogger();
    std::cout << "Ergebnis: " << (g_checks - g_failures) << "/" << g_checks << " bestanden";
    if (g_failures > 0) {
        std::cout << " (" << g_failures << " FEHLER)\n";
        return 1;
    }
    std::cout << "\n";
    return 0;
}
