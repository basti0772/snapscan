#pragma once

#include "snapscan/firmware.h"
#include "snapscan/protocol.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace snapscan {

class Logger;

// Zustände der Scannerinitialisierung (Etappe 3). Die Zustandsmaschine ist
// unabhängig von WIA, TWAIN und GUI; Übergänge werden validiert und geloggt.
enum class ScannerState {
    Disconnected,
    DeviceDetected,
    TransportOpen,
    FirmwareStatusUnknown,
    FirmwareRequired,
    FirmwareUploading,
    FirmwareLoaded,
    Reconnecting,
    Initializing,
    WarmingUp,
    Ready,
    Busy,
    Error
};

[[nodiscard]] std::string scannerStateName(ScannerState state);

struct InitializationOptions {
    std::optional<std::string> firmwarePath;     // explizit per --firmware-path
    std::vector<std::string> firmwareSearchDirectories;
    bool allowFirmwareUpload = false;            // nur mit ausdrücklicher Freigabe
    bool requireFirmwareReferenceMatch = true;   // für echte Hardware-Uploads
    std::uint32_t timeoutMilliseconds = 30000;
    // Fortschritt 0..1 Byte-genau; Rückgabe false = Abbruch.
    std::function<bool(std::size_t sent, std::size_t total)> progress;
    std::atomic<bool>* cancelFlag = nullptr;     // optionaler Abbruchschalter
};

struct LampStatus {
    bool ready = false;      // TEST UNIT READY erfolgreich (kein künstlicher Ready-Zustand)
    bool warmingUp = false;  // Sense-Key 0x02 (Not ready, typisch CCFL-Aufwärmphase)
    bool known = false;      // Gerät hat einen auswertbaren Status geliefert
    SenseData sense;
    std::string message;
};

struct InitializationResult {
    bool ok = false;
    bool cancelled = false;
    ScannerState state = ScannerState::Disconnected;
    bool firmwareUploaded = false;
    bool firmwareResponseMissing = false;
    bool transportReopened = false; // Handle nach Upload-Neustart erneuert
    InquiryData inquiry;
    bool hasInquiry = false;
    FirmwareInfo firmware;
    bool hasFirmwareInfo = false;
    ProtocolError error;
    std::string message;
    double elapsedMilliseconds = 0.0;
};

// ScannerInitializer orchestriert: Bereitschaft -> INQUIRY -> ggf.
// Firmware-Upload (nur wenn erlaubt und HWST & 0x02) -> Verifikation ->
// Aufwärmphase -> Ready. Reihenfolge nach SANE snapscan.c (open_scanner/
// sane_open) und snapscan-scsi.c download_firmware().
class ScannerInitializer {
public:
    ScannerInitializer(IScannerTransport& transport, SnapScanProtocol& protocol,
                       Logger* logger = nullptr);

    [[nodiscard]] ScannerState state() const { return state_; }

    // Validierter Zustandsübergang; ungültige Übergänge werden abgelehnt
    // und geloggt (Rückgabe false, Zustand unverändert).
    bool transitionTo(ScannerState next, const std::string& reason = "");

    // Nur Metadaten: öffnet nichts, sendet INQUIRY 120 und meldet den
    // Firmwarezustand aus HWST. Voraussetzung: Transport ist geöffnet.
    [[nodiscard]] InitializationResult firmwareStatus();

    // Einmalige Lampen-/Bereitschaftsabfrage (TEST UNIT READY + Sense).
    // Kein Warten in Schleife, kein künstlicher Ready-Zustand.
    [[nodiscard]] LampStatus lampStatus();

    // Warten bis bereit (protokollbasiert über TUR/Sense-Countdown).
    [[nodiscard]] InitializationResult waitForReady(std::uint32_t timeoutMilliseconds);

    // Vollständige Initialisierung nach SANE-Vorbild.
    [[nodiscard]] InitializationResult initialize(const InitializationOptions& options);

private:
    [[nodiscard]] bool cancelled(const InitializationOptions& options) const;
    // Nach dem Firmware-Upload startet das Gerät neu; die vorhandene
    // USB-Handle kann ungültig werden (Win32 31). Diese Routine schließt,
    // zählt das Gerät erneut auf und öffnet dasselbe Gerät wieder.
    [[nodiscard]] bool reopenTransport(const InitializationOptions& options,
                                       std::string& errorMessage);
    void fail(InitializationResult& result, const ProtocolError& error,
              const std::string& message, ScannerState errorState = ScannerState::Error);

    IScannerTransport& transport_;
    SnapScanProtocol& protocol_;
    Logger* logger_ = nullptr;
    ScannerState state_ = ScannerState::Disconnected;
};

} // namespace snapscan
