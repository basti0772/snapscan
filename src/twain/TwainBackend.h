#pragma once

// Backends der TWAIN-Datenquelle (Etappe 7). Strikte Trennung wie beim
// WIA-Treiber (Etappe 5):
//  - RealTwainBackend: vorhandene Scan-Engine in-process
//    (UsbscanTransport -> SnapScanProtocol -> ScannerInitializer ->
//    ScanEngine). Niemals snapscan-diag.exe als Subprozess. Firmware
//    nur aus %ProgramData%\SnapScan-Windows\Firmware (demselben
//    systemweiten Ablageort wie beim WIA-Dienst) bzw. ueber den
//    FirmwareManager (SNAPSCAN_FIRMWARE nur Entwicklung).
//  - SimulatedTwainBackend: deterministisches Testmuster mit korrekten
//    Zeilenformaten je Modus/Tiefe (8/16 Bit je Kanal, 1 Bit gepackt).
//    Aktiv nur explizit per SNAPSCAN_TWAIN_BACKEND=SIMULATED oder in
//    Unit-Tests. Der produktive Treiber faellt niemals still auf
//    Simulation zurueck; jede Simulation wird geloggt.
//
// Prozessuebergreifende Verriegelung (Etappe 7, §19): Das RealBackend
// haelt waehrend Firmware-Initialisierung + Scan die gemeinsame
// Scanner-Sperre (snapscan/scanner_lock.h: Dateisperre in
// %ProgramData%\SnapScan-Windows\scanner.lock + benannter Mutex
// Global\SnapScanWindowsScannerMutex). Damit schliessen sich
// TWAIN-32, TWAIN-64 und der WIA-Dienst gegenseitig aus; die
// Dateisperre traegt sessionuebergreifend (App-Prozess gegen
// SYSTEM-Dienst), was der Mutex allein live nicht leistete (.41-
// Befund 2026-12-14). Externe Programme (VueScan, Diag), die die
// Sperre nicht kennen, bleiben Grund fuer USB-Busy-Meldungen; das
// wird in docs/device_locking.md dokumentiert.

#include "snapscan/scan.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

namespace snapscan {
class IScannerTransport;
class SnapScanProtocol;
class ScannerInitializer;
class ScanEngine;
class Logger;
} // namespace snapscan

namespace snapscan::twain {

enum class TwainBackendError {
    None,
    Busy,
    Offline,
    AccessDenied,
    FirmwareMissing,
    Cancelled,
    InvalidSettings,
    Communication,
    General
};

[[nodiscard]] std::string twainBackendErrorName(TwainBackendError error);

struct BackendOutcome {
    bool ok = false;
    bool cancelled = false;
    TwainBackendError error = TwainBackendError::General;
    std::string message;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t channels = 0;
    std::uint32_t bitDepth = 8; // Bit je Kanal (Lineart: 1)
    std::uint64_t bytesReceived = 0;
    bool firmwareUploaded = false;
    bool simulated = false;
};

class ITwainBackend {
public:
    virtual ~ITwainBackend() = default;
    [[nodiscard]] virtual const char* name() const = 0;
    [[nodiscard]] virtual bool simulated() const = 0;
    // Kurze Anwesenheitspruefung (kein open, keine Kommandos).
    virtual bool devicePresent(std::string& detail) = 0;
    // Scan ausfuehren; Zeilen kommen ueber callbacks.onImageLine
    // (interleaved, von oben nach unten) exakt im Engine-Format.
    virtual BackendOutcome scan(const ScanParameters& parameters,
                                const ScanCallbacks& callbacks,
                                std::atomic<bool>* cancelFlag) = 0;
};

class SimulatedTwainBackend final : public ITwainBackend {
public:
    [[nodiscard]] const char* name() const override { return "simulated"; }
    [[nodiscard]] bool simulated() const override { return true; }
    bool devicePresent(std::string& detail) override;
    BackendOutcome scan(const ScanParameters& parameters,
                        const ScanCallbacks& callbacks,
                        std::atomic<bool>* cancelFlag) override;
    // Nur fuer Tests/Abbruchpruefungen: kuenstliche Zeilenpause.
    void setDelayPerRow(std::chrono::milliseconds delay) { delayPerRow_ = delay; }

private:
    std::mutex scanMutex_;
    std::chrono::milliseconds delayPerRow_{0};
};

class RealTwainBackend final : public ITwainBackend {
public:
    explicit RealTwainBackend(Logger* logger);
    ~RealTwainBackend() override;
    [[nodiscard]] const char* name() const override { return "real-usbscan"; }
    [[nodiscard]] bool simulated() const override { return false; }
    bool devicePresent(std::string& detail) override;
    BackendOutcome scan(const ScanParameters& parameters,
                        const ScanCallbacks& callbacks,
                        std::atomic<bool>* cancelFlag) override;

private:
    BackendOutcome ensureReady(std::atomic<bool>* cancelFlag);
    Logger* logger_ = nullptr;
    std::mutex scanMutex_;
    std::mutex initMutex_;
    std::unique_ptr<IScannerTransport> transport_;
    std::unique_ptr<SnapScanProtocol> protocol_;
    std::unique_ptr<ScannerInitializer> initializer_;
    std::unique_ptr<ScanEngine> engine_;
    bool opened_ = false;
};

// Systemweiter Firmware-Ablageort (gleich WIA): %ProgramData%\...
[[nodiscard]] std::filesystem::path twainFirmwareDirectory();

// Erzeugung: SNAPSCAN_TWAIN_BACKEND=SIMULATED -> simuliert (laut
// geloggt), sonst echt. Niemals stiller Fallback auf Simulation.
[[nodiscard]] std::unique_ptr<ITwainBackend> createTwainBackendFromEnvironment(Logger* logger);
[[nodiscard]] std::unique_ptr<ITwainBackend> createSimulatedTwainBackend();
[[nodiscard]] std::unique_ptr<RealTwainBackend> createRealTwainBackend(Logger* logger);

} // namespace snapscan::twain
