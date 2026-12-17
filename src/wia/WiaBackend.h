#pragma once

// Scan-Backends des WIA-Minidrivers (Etappe 5). Zwei strikt getrennte
// Implementierungen einer Schnittstelle:
//
//  - RealBackend: bestehende Etappe-4-Bausteine in einem Prozess
//    (UsbscanTransport -> SnapScanProtocol -> ScannerInitializer ->
//    ScanEngine). Es wird niemals snapscan-diag.exe gestartet.
//    Firmware-Suche: %ProgramData%\SnapScan-Windows\Firmware zuerst
//    (Diensttauglich, keine CWD-/Profilabhaengigkeit), danach die
//    Uebergangs-Fallbacks des FirmwareManagers (Entwicklung).
//  - SimulatedBackend: deterministisches Testmuster ohne Hardware.
//    Nur aktiv, wenn SNAPSCAN_WIA_BACKEND=SIMULATED explizit gesetzt
//    ist (oder in Unit-Tests direkt erzeugt). Der echte Treiber
//    faellt niemals still auf Simulation zurueck; jede Simulation
//    wird im Dienst-Log als simuliert markiert.
//
// Beide Backends sind exklusiv: Ein gleichzeitiger zweiter Scan wird
// mit Busy abgelehnt statt parallel zu fahren. Firmware-Uploads
// finden nur in der Initialisierung des RealBackends statt und
// ebenfalls nur unter demselben Exklusivschutz.

#include "WiaTranslation.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace snapscan {
class IScannerTransport;
class SnapScanProtocol;
class ScannerInitializer;
class ScanEngine;
} // namespace snapscan

namespace snapscan::wia {

class WiaServiceLogger;

struct BackendScanOutcome {
    bool ok = false;
    bool cancelled = false;
    WiaErrorKind errorKind = WiaErrorKind::General;
    std::string message;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t channels = 0;
    bool firmwareUploaded = false;
    bool simulated = false;
};

class IScanBackend {
public:
    virtual ~IScanBackend() = default;

    [[nodiscard]] virtual const char* name() const = 0;
    [[nodiscard]] virtual bool simulated() const = 0;

    // Kurze Anwesenheitspruefung fuer Statusauskuenfte (kein Scan,
    // keine Firmware-Aktion). Detail ist eine menschliche Kurzmeldung.
    virtual bool devicePresent(std::string& detail) = 0;

    // Fuehrt einen Scan aus. Die Callbacks der Engine werden 1:1
    // durchgereicht (Zeilen von oben nach unten, Fortschritt in
    // ScanProgress). cancelFlag wird an Engine/Initialisierer
    // weitergereicht; ein Abbruch ist kein Erfolg.
    virtual BackendScanOutcome scan(const ScanParameters& parameters,
                                    const ScanCallbacks& callbacks,
                                    std::atomic<bool>* cancelFlag) = 0;
};

// Deterministisches Testmuster (Farbverlaeufe + Balken + Rahmen),
// keine Hardware, kein Firmwarezugriff. Auf Abbruch zwischen Zeilen
// reagiert es sofort.
class SimulatedBackend final : public IScanBackend {
public:
    [[nodiscard]] const char* name() const override { return "simulated"; }
    [[nodiscard]] bool simulated() const override { return true; }
    bool devicePresent(std::string& detail) override;
    BackendScanOutcome scan(const ScanParameters& parameters,
                            const ScanCallbacks& callbacks,
                            std::atomic<bool>* cancelFlag) override;

private:
    std::mutex scanMutex_; // wie RealBackend: nur ein Scan gleichzeitig
};

// Echtes Backend auf Basis der Etappe-2..4-Bibliotheken.
class RealBackend final : public IScanBackend {
public:
    explicit RealBackend(WiaServiceLogger* logger = nullptr);
    ~RealBackend() override;

    RealBackend(const RealBackend&) = delete;
    RealBackend& operator=(const RealBackend&) = delete;

    [[nodiscard]] const char* name() const override { return "real-usbscan"; }
    [[nodiscard]] bool simulated() const override { return false; }
    bool devicePresent(std::string& detail) override;
    BackendScanOutcome scan(const ScanParameters& parameters,
                            const ScanCallbacks& callbacks,
                            std::atomic<bool>* cancelFlag) override;

private:
    // Oeffnet (falls noetig) Transport + Initialisierer + Engine und
    // bringt das Geraet auf Ready (inkl. Firmware-Upload, falls die
    // Firmware fehlt und die Datei im Firmwareverzeichnis liegt).
    // Schlaegt fehl -> Outcome mit genauer Fehlerart (nie "Ready" ueben).
    [[nodiscard]] BackendScanOutcome ensureReady(std::atomic<bool>* cancelFlag);

    WiaServiceLogger* logger_ = nullptr;
    std::mutex scanMutex_; // exklusiver Scan (keine Parallel-Aufloesung)
    std::mutex initMutex_; // schuetzt die einmalige Oeffnung
    std::unique_ptr<IScannerTransport> transport_;
    std::unique_ptr<SnapScanProtocol> protocol_;
    std::unique_ptr<ScannerInitializer> initializer_;
    std::unique_ptr<ScanEngine> engine_;
    bool opened_ = false;
    std::string openedInstanceId_;
};

[[nodiscard]] std::unique_ptr<IScanBackend> createSimulatedBackend();
[[nodiscard]] std::unique_ptr<RealBackend> createRealBackend(WiaServiceLogger* logger = nullptr);

// Auswahl aus der Umgebung: nur der explizite Wert SIMULATED waehlt
// die Simulation; alles andere (auch leer/fehlerhaft) ist der echte
// Backend-Pfad. Die getroffene Wahl wird beim ersten Scan geloggt.
[[nodiscard]] std::unique_ptr<IScanBackend> createBackendFromEnvironment(WiaServiceLogger* logger);

} // namespace snapscan::wia
