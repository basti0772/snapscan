#pragma once

#include "snapscan/transport.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace snapscan {

class Logger;

enum class ProtocolStatus {
    Ok,
    InvalidArgument,
    TransportError,
    Timeout,
    InvalidResponse,
    CheckCondition,
    Busy,
    ScannerNotReady,
    ScannerError,
    FirmwareRequired,
    UnsupportedDevice,
    Cancelled
};

struct ProtocolError {
    ProtocolStatus status = ProtocolStatus::Ok;
    TransportStatus transportStatus = TransportStatus::Ok;
    std::uint32_t win32Error = 0;
    std::uint8_t scannerStatusByte = 0;   // SCSI-Statusfeld aus dem 8-Byte-Statusblock
    std::uint8_t transactionStatus = 0;   // SnapScan-Transaktionsstatus (0xf8/0xf9/0xfb)
    std::string operation;
    std::string message;

    [[nodiscard]] bool ok() const { return status == ProtocolStatus::Ok; }
    explicit operator bool() const { return ok(); }
};

struct MiniInquiryData {
    std::string vendor;  // Inquiry-Bytes 8..14
    std::string model;   // Inquiry-Bytes 16..31
    std::vector<std::uint8_t> raw;
};

struct InquiryData {
    std::string vendor;
    std::string product;
    std::string revision;
    std::uint8_t deviceType = 0;
    std::uint8_t hardwareConfig = 0;       // Byte 37
    std::uint8_t hardwareStatus = 0;       // Byte 40 (HWST)
    std::uint8_t hardwareModelId = 0;      // Byte 41 (HWMI)
    std::uint8_t epsonHardwareConfig = 0;  // Byte 138, nur bei 139-Byte-Antwort
    std::uint16_t pixelsPerLine = 0;
    std::uint32_t bytesPerLine = 0;
    std::uint16_t lines = 0;
    std::uint16_t opticalResolution = 0;
    // Etappe 4 (SANE snapscan-scsi.c inquiry()): Chroma-Versatz der
    // RGB-Sensorzeilen aus Bytes 54/55 (G2R/B2R, vorzeichenbehaftete
    // Betragsdarstellung), daraus abgeleitete Zeilenoffsets pro Kanal.
    std::int8_t greenToRedDiff = 0;   // Byte 54, dekodiert
    std::int8_t blueToRedDiff = 0;    // Byte 55, dekodiert
    std::uint8_t chromaOffset[3] = {0, 0, 0}; // R, G, B (Zeilen)
    std::uint8_t chromaLines = 0;     // max(chromaOffset)
    std::uint16_t scanSpeed = 0;      // Byte 51 (AGFA-Feld, von SANE gelesen)
    double millisecondsPerLine = 0.0; // Bytes 51-53 wie SANE berechnet (0 = unbekannt)
    bool firmwareRequired = false;         // HWST & 0x02 gesetzt: Firmware-Download nötig (Etappe 3)
    bool firmwareLoaded = false;           // USB und HWST-Bit 0x02 nicht gesetzt (SANE-Definition)
    std::vector<std::uint8_t> raw;

    // Etappe 8a (SANE snapscan.c HCFG_TPO/HCFG_ADF, Byte 37):
    [[nodiscard]] bool transparencyPresent() const { return (hardwareConfig & 0x20) != 0; }
    [[nodiscard]] bool adfPresent() const { return (hardwareConfig & 0x40) != 0; }
};

struct SenseData {
    bool valid = false;
    std::uint8_t senseKey = 0;
    std::uint8_t additionalSenseCode = 0;
    std::uint8_t additionalSenseQualifier = 0;
    std::uint8_t additionalSenseInfo1 = 0; // z. B. Warm-up-Restsekunden bei 2480
    std::uint8_t additionalSenseInfo2 = 0;
    std::vector<std::uint8_t> raw;
};

struct MiniInquiryResult {
    ProtocolError error;
    MiniInquiryData data;
    [[nodiscard]] bool ok() const { return error.ok(); }
};

struct InquiryResult {
    ProtocolError error;
    InquiryData data;
    [[nodiscard]] bool ok() const { return error.ok(); }
};

struct SenseResult {
    ProtocolError error;
    SenseData data;
    [[nodiscard]] bool ok() const { return error.ok(); }
};

struct SimpleResult {
    ProtocolError error;
    [[nodiscard]] bool ok() const { return error.ok(); }
};

// Ergebnis eines Firmware-Uploads (SEND 0x2a, Subkommando 0x87).
// responseMissing=true: Der Scanner antwortete nach der Nutzlast nicht mehr
// innerhalb der kurzen SANE-Firmware-Timeouts (2 s) - SANE wertet auch das
// als Erfolg, weil der Scanner danach neu startet/initialisiert. Der
// Upload gilt erst nach anschließender INQUIRY (HWST) als verifiziert.
// Fensterbeschreibung fuer SET WINDOW (0x24), Etappe 4. Positionen/Laengen
// in Geraeteeinheiten (pos_factor des 2480, von der Scan-Engine berechnet);
// alle Felder entsprechen den Offsets in SANE prepare_set_window()
// (snapscan-scsi.c) zur Fensterbeschreibung (Deskriptor-Start = Byte 18
// der Gesamtuebertragung).
struct WindowDescriptor {
    std::uint16_t windowId = 0;
    std::uint16_t xResolution = 300;
    std::uint16_t yResolution = 300;
    std::uint32_t topLeftX = 0;
    std::uint32_t topLeftY = 0;
    std::uint32_t width = 0;    // in Geraeteeinheiten, mind. 75 (SANE)
    std::uint32_t length = 0;   // Zeilen in Geraeteeinheiten, mind. 75 (SANE)
    std::uint8_t brightness = 128;          // SANE: konstant 128
    std::uint8_t threshold = 127;           // SANE: 255*50/100 (Default)
    std::uint8_t contrast = 128;            // SANE: konstant 128
    std::uint8_t composition = 0x05;        // 0x05=RGB mehrstufig, 0x02=Graustufen
    std::uint8_t bitsPerPixel = 8;
    std::uint16_t halftonePattern = 0;
    std::uint8_t paddingType = 0;
    std::uint16_t bitOrdering = 0;
    std::uint8_t compressionType = 0;       // 0 = keine (SANE)
    std::uint8_t compressionArgument = 0;
    std::uint8_t halftoneFlag = 0x80;       // SANE: immer gesetzt
    std::uint8_t debugMode = 2;             // SANE: 2 (128k-Puffer nutzen)
    std::uint8_t gammaTableNumber = 1;      // 1 = heruntergeladene Tabelle
    std::uint8_t operationMode = 0x40;      // 2480: Bit 0x40 immer gesetzt; 0x08 = Transparency (8a)
    std::uint8_t redUnderColor = 0xff;      // SANE-Vorgaben (Offsets 43/44/45)
    std::uint8_t greenUnderColor = 0xff;
    std::uint8_t blueUnderColor = 0xff;
};

struct ReadDataResult {
    ProtocolError error;
    std::size_t bytesRead = 0;
    [[nodiscard]] bool ok() const { return error.ok(); }
};

struct FirmwareSendResult {
    ProtocolError error;
    std::size_t bytesSent = 0;
    bool responseMissing = false;
    [[nodiscard]] bool ok() const { return error.ok(); }
};

// SnapScan-Protokollschicht (Epson Perfection 2480 Photo), vollständig
// transportunabhängig. Implementierte Kommandos:
//   Etappe 2/3: TEST UNIT READY (0x00), INQUIRY (0x12, 36/120/139 Byte),
//     REQUEST SENSE (0x03), SEND Firmware (0x2a/0x87).
//   Etappe 4: RESERVE/RELEASE UNIT (0x16/0x17), SET WINDOW (0x24),
//     SCAN (0x1b), READ (0x28: Bild 0x00, Transferzeit 0x80,
//     Epson-Kalibrierung 0x82), SEND-Tabellen (0x2a: Gamma 0x03,
//     Kalibrierung 0x82).
//   Etappe 8a: READ/SEND 0x89 (Schwarzpegel-Kalibrierung Transparency,
//     SANE calibrate_epson() Pass 2); SET-WINDOW-Operationsbit 0x08.
// Weiterhin ausgeschlossen: SEND DIAGNOSTIC (Selbsttest ist zustandsändernd
// und wird im Linux-USB-Pfad von SANE übersprungen), OBJECT POSITION
// (Fokus/Rahmen, nur ScanWit2720S), GET DATA BUFFER STATUS (in SANE nur
// definiert, nicht verwendet).
//
// Herkunft (GPL-2.0-or-later, SANE-Backend snapscan):
//   backend/snapscan-scsi.c: mini_inquiry(), inquiry(), test_unit_ready(),
//     wait_scanner_ready(), reserve_unit(), release_unit(),
//     prepare_set_window(), set_window(), scan(), scsi_read(),
//     calibrate_epson(), send() (SEND-Tabellen),
//     REQUEST_SENSE-Auswertung (sense_handler)
//   backend/snapscan.c: sane_start()-Ablauf, download_gamma_tables(),
//     gamma_n(), measure_transfer_rate(), calibration_line_length()
//   backend/snapscan-sources.c: RGBRouter (planare Daten, Chroma-Offsets)
//   backend/snapscan-usb.c: usb_cmd()/usb_read_status() Transaktionsrahmen
//   backend/snapscan-usb.h: Status-/Transaktionskonstanten
//   backend/snapscan.h: USB_PRODUCT_PERFECTION2480 = 0x0121, HWST-Belegung
// Version: sane-backends master, snapscan Build 53 (MINOR_VERSION 4),
// Datei-Commit bfa69c26 (2022-03-08). Siehe docs/scanner_protocol.md
// und docs/scan_sequence.md.
class SnapScanProtocol {
public:
    explicit SnapScanProtocol(IScannerTransport& transport, Logger* logger = nullptr);

    [[nodiscard]] MiniInquiryResult miniInquiry();
    [[nodiscard]] InquiryResult inquiry(std::uint16_t allocationLength = 120);
    [[nodiscard]] SimpleResult testUnitReady();
    [[nodiscard]] SenseResult requestSense();
    // Pollt TEST UNIT READY; bei BUSY wird die Sense-Wartezeit (Byte 18)
    // berücksichtigt. SEND DIAGNOSTIC wird bewusst nicht gesendet.
    [[nodiscard]] SimpleResult waitReady(std::uint32_t timeoutMilliseconds = 30000);

    // Firmware-Upload nach SANE snapscan-scsi.c download_firmware() +
    // snapscan-usb.c usb_cmd() (Firmwarezweig): 10-Byte-SEND-CDB
    // (0x2a, Byte 2 = 0x87, Bytes 6-8 = Payloadlänge big-endian),
    // dann Payload in Blöcken. progress(sent,total) wird vor jedem Block
    // und nach jedem Block aufgerufen; false = Abbruch. Die Payload wird
    // niemals vollständig ins Log geschrieben (Transport-Logger kürzt).
    [[nodiscard]] FirmwareSendResult sendFirmware(
        std::span<const std::uint8_t> payload,
        const std::function<bool(std::size_t sent, std::size_t total)>& progress = nullptr);

    // --- Etappe 4: Scan-Kommandos (Ablauf gemaess SANE sane_start()) ---
    // RESERVE/RELEASE UNIT: 6-Byte-CDBs. RELEASE beendet einen laufenden
    // Scan (SANE-Kommentar in sane_start/sane_cancel).
    [[nodiscard]] SimpleResult reserveUnit();
    [[nodiscard]] SimpleResult releaseUnit();

    // SET WINDOW: 10-Byte-CDB (Transferlaenge 56) + Fensterbeschreibung.
    // Reine Builder-Funktion fuer Tests:
    [[nodiscard]] static std::vector<std::uint8_t> buildSetWindowTransfer(
        const WindowDescriptor& descriptor);
    [[nodiscard]] SimpleResult setWindow(const WindowDescriptor& descriptor);

    // SCAN (0x1b): startet den Scan nach SET WINDOW/Gamma/Kalibrierung.
    [[nodiscard]] SimpleResult scan();

    // READ (0x28): CDB-Byte 2 = Datenart (0x00 Bild, 0x80 Transferzeit,
    // 0x82 Epson-Kalibrierung weiss, 0x89 Epson-Kalibrierung schwarz/TPO),
    // Byte 5 = Zusatzwert (Kalibrierzeilen bzw. 1 fuer Transferzeit beim
    // 2480, sonst 0), Bytes 6-8 = Laenge BE24.
    // Liest exakt buffer.size() Byte; Teilleistung ergibt einen Fehler.
    [[nodiscard]] ReadDataResult readData(std::uint8_t readType, std::uint8_t byte5,
                                          std::span<std::uint8_t> buffer);

    // SEND (0x2a) mit Datenart-Code (Byte 2) und Qualifier (Byte 5):
    // Gamma-Tabellen (dtc=0x03) und Kalibrier-Ruecksendung (dtc=0x82).
    [[nodiscard]] SimpleResult sendData(std::uint8_t dataTypeCode, std::uint8_t qualifier,
                                        std::span<const std::uint8_t> payload);

    [[nodiscard]] const SenseData& lastSense() const { return lastSense_; }
    [[nodiscard]] IScannerTransport& transport() { return transport_; }

    // Reine Parser (ohne Hardwarezugriff), für automatisierte Tests.
    static bool parseMiniInquiry(std::span<const std::uint8_t> raw, MiniInquiryData& out, std::string& error);
    static bool parseInquiry(std::span<const std::uint8_t> raw, InquiryData& out, std::string& error);
    static bool parseSense(std::span<const std::uint8_t> raw, SenseData& out);

    static std::string protocolStatusName(ProtocolStatus status);

private:
    [[nodiscard]] ProtocolError performCommand(std::string_view operation,
                                               std::span<const std::uint8_t> command,
                                               std::size_t commandLength,
                                               std::span<std::uint8_t> responseData);
    [[nodiscard]] ProtocolError readStatusBlock(std::string_view operation,
                                                std::uint8_t& transactionStatus,
                                                std::uint8_t& scsiStatus);
    [[nodiscard]] ProtocolError handleScsiStatus(std::string_view operation,
                                                  std::uint8_t opcode,
                                                  std::uint8_t transactionStatus,
                                                  std::uint8_t scsiStatus,
                                                  bool& stopTransaction);
    [[nodiscard]] ProtocolError failTransport(std::string_view operation, const TransportResult& result);

    IScannerTransport& transport_;
    Logger* logger_ = nullptr;
    SenseData lastSense_;
};

} // namespace snapscan
