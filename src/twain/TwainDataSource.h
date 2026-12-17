#pragma once

// TWAIN-Datenquelle (Etappe 7): DS_Entry-Kern mit eigener
// Zustandsmaschine (von der Scanner-Engine getrennt), Capability-
// Verwaltung aus der zentralen Capability-Tabelle, Transfer von
// NATIVE/MEMORY/FILE (BMP) aus einer Zeilen-Spool-Datei (kein
// Vollbild im RAM waehrend des Scans) und optionaler Win32-Oberflaeche.
// Keine C++-Ausnahmen ueber DS_Entry (siehe DsEntry.cpp).

#include "TwainBackend.h"
#include "TwainTranslation.h"

#include "snapscan/image.h"
#include "twain.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace snapscan {
class Logger;
}

namespace snapscan::twain {

// TWAIN-Zustandswerte entsprechen der Spezifikation (DS-relevant):
// 3 = DS geladen, 4 = DS offen, 5 = DS aktiviert, 6 = Transfer
// bereit, 7 = Transfer laeuft.
enum class TwainState {
    Loaded = 3,
    Open = 4,
    Enabled = 5,
    TransferReady = 6,
    Transferring = 7
};

class TwainDataSource {
public:
    // backend == nullptr: Erzeugung aus Umgebung beim MSG_OPENDS.
    explicit TwainDataSource(std::unique_ptr<ITwainBackend> backend = nullptr,
                             Logger* logger = nullptr);
    ~TwainDataSource();
    TwainDataSource(const TwainDataSource&) = delete;
    TwainDataSource& operator=(const TwainDataSource&) = delete;

    // Zentraler Einstieg (von DS_Entry aufgerufen). Gibt TWRC_*
    // zurueck, setzt zusaetzlich lastConditionCode (DAT_STATUS).
    TW_UINT16 entry(pTW_IDENTITY origin, TW_UINT32 dg, TW_UINT16 dat, TW_UINT16 msg,
                    TW_MEMREF data);

    [[nodiscard]] int stateValue() const { return static_cast<int>(state_.load()); }
    [[nodiscard]] TW_UINT16 lastConditionCode() const { return lastCondition_.load(); }
    [[nodiscard]] TwainSettings settings() const {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        return settings_;
    }
    [[nodiscard]] bool scanInProgress() const { return scanRunning_.load(); }
    [[nodiscard]] double scanProgress() const { return scanProgress_.load(); }
    [[nodiscard]] bool hasImage() const;
    // Uebernimmt ein fertig gewordenes Async-Scan-Ergebnis, ohne
    // dass ein DS-Entry laeuft (Oberflaeche pollt per Timer; im
    // modalen UI-Pfad ist ENABLEDS blockiert und kein Entry kommt).
    void collectFinishedScanIfDone();
    // Uebernimmt einen vollstaendigen Einstellungsstand (Oberflaeche).
    // false + ConditionCode, wenn die Kombination ungueltig ist.
    bool setSettings(const TwainSettings& settings);
    // Startet den Scan asynchron (aus UI heraus oder MSG_ENABLEDS
    // ohne UI). false, wenn bereits laeuft oder Parameter ungueltig.
    bool startScanAsync();
    // Auf Scanende warten (fuer UI-Polling joining-freundlich).
    bool waitScanIdle(std::uint32_t timeoutMs);
    void cancelScan() { scanCancel_.store(true); }
    // Modellose Oberflaeche meldet ihr Fenster (gezieltes Schliessen
    // z. B. bei DISABLEDS aus dem Anwendungs-Thread).
    void noteUiWindow(HWND window) { uiWindow_.store(window); }
    [[nodiscard]] HWND uiWindow() const { return uiWindow_.load(); }
    // Vorschau fuer die Oberflaeche: 100 dpi, Tiefe 8 (Lineart: 1),
    // volle Flaeche; Ergebnis als Engine-ImageBuffer (klein).
    bool runPreview(ImageBuffer& out, std::string& error);
    // Nur Tests: simuliertes Backend direkt uebergeben (vor Open).
    void setBackendForTest(std::unique_ptr<ITwainBackend> backend);

    // Identitaet (TWAIN 2.4, siehe DECISIONS D-016).
    static void fillIdentity(pTW_IDENTITY identity);

private:
    struct ScanOutcomeData {
        bool ok = false;
        bool cancelled = false;
        std::string message;
        TW_UINT16 conditionCode = TWCC_OPERATIONERROR;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::uint32_t channels = 0;
        std::uint32_t bitDepth = 8;
        std::uint64_t rowBytes = 0;
        std::uint64_t totalBytes = 0;
        std::uint32_t dpi = 300;
        TW_UINT16 pixelType = TWPT_RGB;
        bool simulated = false;
    };

    TW_UINT16 fail(TW_UINT16 conditionCode);
    TW_UINT16 succeed(TW_UINT16 conditionCode = TWCC_SUCCESS);
    void collectFinishedScan();
    void discardImageLocked();
    void sendEvent(TW_UINT16 twMessage);
    // Modellose Oberflaeche beenden (Fenster schliessen, Thread joinen).
    void stopUiThread();
    // Fertig gewordene modellose Oberflaeche einsammeln und Events
    // ausloesen (mutex_ wird vom Aufrufer gehalten).
    void finishModelessUiIfDone();
    // Scan-Thread: schreibt Zeilen in die Spool-Datei, setzt nur
    // atomare Ergebnisflags (kein Lock auf mutex_, s. collect...).
    void scanThreadMain(ScanParameters parameters, std::filesystem::path spoolPath);
    [[nodiscard]] std::filesystem::path makeSpoolPath() const;

    // Teilhandler (mutex_ wird vom Aufrufer gehalten).
    TW_UINT16 handleIdentity(TW_UINT16 msg, TW_MEMREF data);
    TW_UINT16 handleUserInterface(TW_UINT16 msg, TW_MEMREF data);
    TW_UINT16 handleCapability(TW_UINT16 msg, TW_MEMREF data);
    TW_UINT16 handlePendingXfers(TW_UINT16 msg, TW_MEMREF data);
    TW_UINT16 handleSetupMemXfer(TW_MEMREF data);
    TW_UINT16 handleSetupFileXfer(TW_MEMREF data);
    TW_UINT16 handleImageInfo(TW_MEMREF data);
    TW_UINT16 handleImageLayout(TW_UINT16 msg, TW_MEMREF data);
    TW_UINT16 handleMemXfer(TW_MEMREF data);
    TW_UINT16 handleNativeXfer(TW_MEMREF data);
    TW_UINT16 handleFileXfer(TW_MEMREF data);
    TW_UINT16 handleEventMsg(TW_MEMREF data);
    TW_UINT16 handleStatus(TW_MEMREF data);
    TW_UINT16 handleStatusUtf8(TW_MEMREF data);
    TW_UINT16 handleCallback(TW_MEMREF data);

    // Capability-Hilfen.
    bool capSupported(TW_UINT16 cap) const;
    TW_UINT16 capQuerySupportBits(TW_UINT16 cap) const;
    // Fuellt appContainer (HGLOBAL) fuer GET/GETCURRENT/GETDEFAULT;
    // false + ConditionCode wenn nicht unterstuetzt.
    bool queryCapability(TW_UINT16 cap, TW_UINT16 conType, TW_UINT16 msg, HGLOBAL& out,
                         TW_UINT16& actualConType);
    bool setCapability(TW_UINT16 cap, TW_UINT16 conType, HGLOBAL container);
    void resetCapability(TW_UINT16 cap);
    TW_UINT16 currentDepthForPixelType() const;

    mutable std::recursive_mutex mutex_;
    std::unique_ptr<ITwainBackend> backend_;
    Logger* logger_ = nullptr;
    std::unique_ptr<Logger> ownedLogger_;
    std::atomic<int> state_{static_cast<int>(TwainState::Loaded)};
    std::atomic<TW_UINT16> lastCondition_{TWCC_SUCCESS};
    TwainSettings settings_;
    TW_UINT32 originId_ = 0;

    // Callback-Registrierung des Applicationsfensters.
    TW_MEMREF callbackProc_ = nullptr;
    TW_UINTPTR callbackRef_ = 0;
    TW_INT16 callbackMessage_ = 0;
    bool callbackRegistered_ = false;
    // Thread der Anwendung am ENABLEDS-Aufruf (fuer Weckruf ohne
    // registrierten Callback, siehe sendEvent).
    std::atomic<DWORD> appThreadId_{0};

    // Scan/Spool-Zustand (Thread schreibt nur atomare Teile).
    std::thread scanThread_;
    std::atomic<bool> scanRunning_{false};
    std::atomic<bool> scanDone_{false};
    std::atomic<bool> scanOk_{false};
    std::atomic<bool> scanCancel_{false};
    std::atomic<double> scanProgress_{0.0};
    std::atomic<bool> uiActive_{false};
    // Modellose Oberflaeche (ENABLEDS mit ModalUI=FALSE auf eigenem
    // Thread; ENABLEDS kehrt sofort zurueck, Fertigstellung laeuft
    // ueber finishModelessUiIfDone im Anwendungs-Thread).
    std::thread uiThread_;
    std::atomic<HWND> uiWindow_{nullptr};
    std::atomic<bool> uiDone_{false};
    std::atomic<bool> uiScanned_{false};
    std::atomic<bool> uiXferSent_{false};
    std::atomic<bool> uiClosePending_{false};
    std::atomic<bool> uiCloseSent_{false};
    ScanOutcomeData pendingOutcome_; // vor scanDone.store gueltig
    std::filesystem::path spoolPath_;
    ScanOutcomeData image_;          // gueltig nach collectFinishedScan
    bool hasImage_ = false;
    std::uint64_t transferOffset_ = 0;
    std::string fileXferPath_;       // DAT_SETUPFILEXFER (UTF-8/ANSI)
    TW_UINT16 fileXferFormat_ = TWFF_BMP;
};

} // namespace snapscan::twain
