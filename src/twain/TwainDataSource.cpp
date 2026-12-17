#include "TwainDataSource.h"

#include "TwainUI.h"

#include "snapscan/log.h"
#include "snapscan/version.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <thread>

namespace snapscan::twain {
namespace {

std::filesystem::path twainLogDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD len = ::GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    std::filesystem::path base = len > 0 ? std::filesystem::path(buffer)
                                         : std::filesystem::temp_directory_path();
    return base / "SnapScan-Windows" / "Logs";
}

std::string twainLogFileName() {
    SYSTEMTIME now{};
    ::GetLocalTime(&now);
    char text[64] = {};
#if defined(_WIN64)
    const char* arch = "64";
#else
    const char* arch = "32";
#endif
    std::snprintf(text, sizeof(text), "twain%s-%04u-%02u-%02u.log", arch, now.wYear, now.wMonth,
                  now.wDay);
    return text;
}

void copyTwStr(char* dest, std::size_t destSize, const char* src) {
    if (destSize == 0) {
        return;
    }
    std::strncpy(dest, src, destSize - 1);
    dest[destSize - 1] = '\0';
}

TW_UINT16 conditionForBackendError(TwainBackendError error, bool cancelled) {
    if (cancelled) {
        return TWCC_OPERATIONERROR;
    }
    switch (error) {
        case TwainBackendError::Busy: return TWCC_MAXCONNECTIONS;
        case TwainBackendError::Offline: return TWCC_CHECKDEVICEONLINE;
        case TwainBackendError::AccessDenied: return TWCC_DENIED;
        case TwainBackendError::InvalidSettings: return TWCC_BADVALUE;
        case TwainBackendError::FirmwareMissing: return TWCC_OPERATIONERROR;
        default: return TWCC_OPERATIONERROR;
    }
}

TW_UINT16 pixelTypeForMode(ScanMode mode) {
    switch (mode) {
        case ScanMode::Colour: return TWPT_RGB;
        case ScanMode::Greyscale: return TWPT_GRAY;
        case ScanMode::Lineart: return TWPT_BW;
        default: return TWPT_RGB;
    }
}

} // namespace

TwainDataSource::TwainDataSource(std::unique_ptr<ITwainBackend> backend, Logger* logger)
    : backend_(std::move(backend)), logger_(logger), settings_(defaultTwainSettings()) {}

TwainDataSource::~TwainDataSource() {
    scanCancel_.store(true);
    if (scanThread_.joinable()) {
        scanThread_.join();
    }
    if (HWND window = uiWindow_.load()) {
        ::PostMessageW(window, WM_CLOSE, 0, 0);
    }
    if (uiThread_.joinable()) {
        uiThread_.join();
    }
    std::error_code ec;
    if (!spoolPath_.empty()) {
        std::filesystem::remove(spoolPath_, ec);
    }
}

void TwainDataSource::setBackendForTest(std::unique_ptr<ITwainBackend> backend) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    backend_ = std::move(backend);
}

void TwainDataSource::fillIdentity(pTW_IDENTITY identity) {
    if (identity == nullptr) {
        return;
    }
    std::memset(identity, 0, sizeof(TW_IDENTITY));
    identity->Id = 0; // wird vom DSM beim Laden gesetzt/vergeben
    identity->Version.MajorNum = 2;
    identity->Version.MinorNum = 4;
    identity->Version.Language = TWLG_ENGLISH_USA;
    identity->Version.Country = TWCY_USA;
    copyTwStr(identity->Version.Info, sizeof(identity->Version.Info),
              "SnapScan-Windows " SNAPSCAN_PRODUCT_VERSION);
    identity->ProtocolMajor = 2;
    identity->ProtocolMinor = 4;
    identity->SupportedGroups = DG_CONTROL | DG_IMAGE;
    copyTwStr(identity->Manufacturer, sizeof(identity->Manufacturer), "SnapScan-Windows");
    copyTwStr(identity->ProductFamily, sizeof(identity->ProductFamily),
              "Epson Perfection 2480 Photo");
    // TW_STR32 fasst 33 sichtbare Zeichen: Name muessig da hineinpassen
    // (der lange Name wuerde zu "(Snap" abgeschnitten, Live-Befund).
    copyTwStr(identity->ProductName, sizeof(identity->ProductName),
              "Epson 2480 Photo (SnapScan)");
}

TW_UINT16 TwainDataSource::fail(TW_UINT16 conditionCode) {
    lastCondition_.store(conditionCode);
    return TWRC_FAILURE;
}

TW_UINT16 TwainDataSource::succeed(TW_UINT16 conditionCode) {
    lastCondition_.store(conditionCode);
    return conditionCode == TWCC_SUCCESS ? TWRC_SUCCESS : TWRC_FAILURE;
}

void TwainDataSource::collectFinishedScan() {
    if (scanRunning_.load() || !scanDone_.load()) {
        return;
    }
    scanDone_.store(false);
    if (pendingOutcome_.ok && pendingOutcome_.totalBytes > 0) {
        image_ = pendingOutcome_;
        hasImage_ = true;
        transferOffset_ = 0;
        spoolPath_ = spoolPath_; // bereits gesetzt (Thread-Pfad)
        if (state_.load() == static_cast<int>(TwainState::Enabled)) {
            state_.store(static_cast<int>(TwainState::TransferReady));
        }
        lastCondition_.store(TWCC_SUCCESS);
    } else {
        hasImage_ = false;
        lastCondition_.store(pendingOutcome_.conditionCode);
    }
}

void TwainDataSource::collectFinishedScanIfDone() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    collectFinishedScan();
}

void TwainDataSource::finishModelessUiIfDone() {
    if (!uiDone_.load()) {
        return;
    }
    if (uiThread_.joinable()) {
        uiThread_.join();
    }
    uiDone_.store(false);
    collectFinishedScan();
    if (uiScanned_.load()) {
        if (hasImage_ && !uiXferSent_.load()) {
            uiXferSent_.store(true);
            sendEvent(MSG_XFERREADY);
        }
    } else if (!uiCloseSent_.load()) {
        uiCloseSent_.store(true);
        uiClosePending_.store(true);
        sendEvent(MSG_CLOSEDSREQ);
    }
}

void TwainDataSource::stopUiThread() {
    HWND window = uiWindow_.load();
    if (window != nullptr) {
        ::PostMessageW(window, WM_CLOSE, 0, 0);
    }
    if (scanRunning_.load()) {
        scanCancel_.store(true);
        (void)waitScanIdle(60000);
        window = uiWindow_.load();
        if (window != nullptr) {
            ::PostMessageW(window, WM_CLOSE, 0, 0);
        }
    }
    if (uiThread_.joinable()) {
        uiThread_.join();
    }
    uiWindow_.store(nullptr);
    uiDone_.store(false);
}

bool TwainDataSource::hasImage() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return hasImage_;
}

bool TwainDataSource::setSettings(const TwainSettings& settings) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    ScanParameters parameters;
    std::string error;
    if (!buildScanParameters(settings, parameters, error)) {
        lastCondition_.store(TWCC_BADVALUE);
        if (logger_ != nullptr) {
            logger_->warn("TwainDS.setSettings", error);
        }
        return false;
    }
    settings_ = settings;
    return true;
}

void TwainDataSource::discardImageLocked() {
    hasImage_ = false;
    transferOffset_ = 0;
    std::error_code ec;
    if (!spoolPath_.empty()) {
        std::filesystem::remove(spoolPath_, ec);
        spoolPath_.clear();
    }
}

std::filesystem::path TwainDataSource::makeSpoolPath() const {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "SnapScanTWAIN";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return dir / ("snapscan-" + std::to_string(::GetCurrentProcessId()) + "-" +
                  std::to_string(static_cast<long long>(stamp)) + ".raw");
}

void TwainDataSource::sendEvent(TW_UINT16 twMessage) {
    if (logger_ != nullptr) {
        char detail[160] = {};
        std::snprintf(detail, sizeof(detail), "msg=%u registered=%d proc=%p", twMessage,
                      callbackRegistered_ ? 1 : 0, callbackProc_);
        logger_->info("TwainDS.sendEvent", detail);
    }
    if (!callbackRegistered_ || callbackProc_ == nullptr) {
        // Kein Callback registriert: Die Anwendung muss MSG_XFERREADY
        // per PROCESSEVENT-Polling erfahren. Wartet sie (wie die
        // offizielle TWAIN-Sample-App) in GetMessage blockiert auf
        // Nachrichten, kommt ohne Weckruf nie ein Poll zustande
        // (Live-Befund Sample-App x64, 2026-12-15). Harmlosen
        // WM_NULL-Thread-Weckruf an den ENABLEDS-Thread senden.
        const DWORD tid = appThreadId_.load();
        if (tid != 0) {
            const BOOL posted = ::PostThreadMessage(tid, WM_NULL, 0, 0);
            if (logger_ != nullptr) {
                logger_->info("TwainDS.sendEvent",
                              posted ? "kein Callback; App-Thread geweckt (WM_NULL)"
                                     : "kein Callback; Weckruf fehlgeschlagen");
            }
        }
        return;
    }
    TW_IDENTITY origin{};
    TW_IDENTITY dest{};
    fillIdentity(&origin);
    fillIdentity(&dest);
    copyTwStr(dest.ProductName, sizeof(dest.ProductName), "TWAIN Application");
    dest.Id = originId_;
    auto proc = reinterpret_cast<TWAINCALLBACKPROC>(callbackProc_);
    TW_EVENT event{};
    event.pEvent = nullptr;
    event.TWMessage = twMessage;
    proc(&origin, &dest, DG_CONTROL, DAT_NULL, twMessage, reinterpret_cast<TW_MEMREF>(&event));
}

bool TwainDataSource::startScanAsync() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (scanRunning_.load()) {
        lastCondition_.store(TWCC_MAXCONNECTIONS);
        return false;
    }
    ScanParameters parameters;
    std::string error;
    if (!buildScanParameters(settings_, parameters, error)) {
        lastCondition_.store(TWCC_BADVALUE);
        if (logger_ != nullptr) {
            logger_->warn("TwainDS.startScan", error);
        }
        return false;
    }
    if (backend_ == nullptr) {
        backend_ = createTwainBackendFromEnvironment(logger_);
    }
    discardImageLocked();
    spoolPath_ = makeSpoolPath();
    scanCancel_.store(false);
    scanDone_.store(false);
    scanOk_.store(false);
    scanProgress_.store(0.0);
    scanRunning_.store(true);
    try {
        scanThread_ = std::thread(&TwainDataSource::scanThreadMain, this, parameters, spoolPath_);
    } catch (...) {
        scanRunning_.store(false);
        lastCondition_.store(TWCC_OPERATIONERROR);
        return false;
    }
    return true;
}

bool TwainDataSource::waitScanIdle(std::uint32_t timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (scanRunning_.load() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (scanThread_.joinable() && !scanRunning_.load()) {
        scanThread_.join();
    }
    return !scanRunning_.load();
}

void TwainDataSource::scanThreadMain(ScanParameters parameters, std::filesystem::path spoolPath) {
    ScanOutcomeData out;
    out.dpi = parameters.horizontalDpi;
    out.pixelType = pixelTypeForMode(parameters.mode);
    out.channels = parameters.channels();
    out.bitDepth = parameters.mode == ScanMode::Lineart ? 1 : parameters.bitDepth;

    std::ofstream spool(spoolPath, std::ios::binary | std::ios::trunc);
    if (!spool) {
        out.message = "Spool-Datei nicht erzeugbar: " + spoolPath.string();
        out.conditionCode = TWCC_FILEWRITEERROR;
        pendingOutcome_ = out;
        scanRunning_.store(false);
        scanDone_.store(true);
        return;
    }
    std::uint64_t written = 0;
    std::uint64_t rowBytes = 0;
    ScanCallbacks callbacks;
    callbacks.onImageLine = [&](std::span<const std::uint8_t> row, std::uint64_t,
                                std::uint32_t) {
        if (rowBytes == 0) {
            rowBytes = row.size();
        }
        spool.write(reinterpret_cast<const char*>(row.data()),
                    static_cast<std::streamsize>(row.size()));
        written += row.size();
    };
    callbacks.onProgress = [&](const ScanProgress& progress) {
        if (progress.linesTotal > 0) {
            scanProgress_.store(static_cast<double>(progress.linesReceived) /
                                static_cast<double>(progress.linesTotal));
        }
    };
    callbacks.onStateChanged = [&](ScanState, const std::string&) {};

    const BackendOutcome result = backend_->scan(parameters, callbacks, &scanCancel_);
    spool.close();
    out.ok = result.ok;
    out.cancelled = result.cancelled;
    out.message = result.message;
    out.width = result.width;
    out.height = result.height;
    out.channels = result.channels != 0 ? result.channels : out.channels;
    out.bitDepth = result.bitDepth != 0 ? result.bitDepth : out.bitDepth;
    out.rowBytes = rowBytes;
    out.totalBytes = written;
    out.simulated = result.simulated;
    if (out.ok) {
        if (out.width == 0 || out.height == 0 || rowBytes == 0 || written == 0 ||
            written != rowBytes * out.height) {
            out.ok = false;
            out.conditionCode = TWCC_OPERATIONERROR;
            out.message = "Bilddaten inkonsistent (Geometrie/Bytezahl)";
        } else {
            out.conditionCode = TWCC_SUCCESS;
            scanProgress_.store(1.0);
        }
    } else {
        out.conditionCode = conditionForBackendError(result.error, result.cancelled);
    }
    pendingOutcome_ = out;
    scanOk_.store(out.ok);
    scanRunning_.store(false);
    scanDone_.store(true, std::memory_order_release);
    if (out.ok && !uiActive_.load()) {
        sendEvent(MSG_XFERREADY);
    }
}

bool TwainDataSource::runPreview(ImageBuffer& out, std::string& error) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    out = ImageBuffer{};
    TwainSettings previewSettings = settings_;
    previewSettings.xDpi = 100;
    previewSettings.yDpi = 100;
    previewSettings.pixelType = TWPT_GRAY;
    previewSettings.bitDepth = 8;
    previewSettings.frameLeftMm = 0.0;
    previewSettings.frameTopMm = 0.0;
    // Etappe 8c: Vorschau ueber die volle Flaeche der gewaehlten
    // Quelle (Flatbed 216x297, Transparency 55x125 mm) und als
    // Roh-Grau ohne Filmtyp-Interpretation (das Negativbild faellt
    // in der Vorschau nicht mit dem Positiv zusammen; die Auswahl
    // bleibt manuell moeglich).
    double previewMaxW = kMaxWidthMm;
    double previewMaxH = kMaxHeightMm;
    sourceMaxAreaMm(previewSettings.lightPath, previewMaxW, previewMaxH);
    previewSettings.frameWidthMm = previewMaxW;
    previewSettings.frameHeightMm = previewMaxH;
    previewSettings.filmType = FilmType::PositiveFilm;
    ScanParameters parameters;
    if (!buildScanParameters(previewSettings, parameters, error)) {
        return false;
    }
    parameters.preview = true;
    parameters.filmProcessing = false; // Vorschau zeigt Rohdaten (s. o.)
    if (backend_ == nullptr) {
        backend_ = createTwainBackendFromEnvironment(logger_);
    }
    if (scanRunning_.load()) {
        error = "Ein Scan laeuft bereits";
        return false;
    }
    ScanCallbacks callbacks;
    callbacks.onImageLine = [&](std::span<const std::uint8_t> row, std::uint64_t,
                                std::uint32_t channels) {
        out.channels = channels;
        out.pixels.insert(out.pixels.end(), row.begin(), row.end());
    };
    const BackendOutcome result = backend_->scan(parameters, callbacks, &scanCancel_);
    if (!result.ok) {
        error = result.message;
        return false;
    }
    out.width = result.width;
    out.height = result.height;
    out.bitDepth = result.bitDepth;
    if (out.channels == 0) {
        out.channels = result.channels;
    }
    return true;
}

TW_UINT16 TwainDataSource::entry(pTW_IDENTITY origin, TW_UINT32 dg, TW_UINT16 dat,
                                 TW_UINT16 msg, TW_MEMREF data) {
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        collectFinishedScan();
        finishModelessUiIfDone();
        if (origin != nullptr) {
            originId_ = origin->Id;
        }
        // Eingangs-Logging (App-Kompatibilitaet, z. B. IrfanView-Sequenz
        // nach ENABLEDS): Logger frueh erzeugen, damit auch Aufrufe vor
        // OPENDS (z. B. Callback-Registrierung) sichtbar werden.
        // MEM-Transfer-Schleife nur am Anfang loggen.
        if (logger_ == nullptr && ownedLogger_ == nullptr) {
            ownedLogger_ = std::make_unique<Logger>();
            ownedLogger_->configureFile((twainLogDirectory() / twainLogFileName()).string(),
                                         false);
            logger_ = ownedLogger_.get();
        }
        if (logger_ != nullptr &&
            !(dg == DG_IMAGE && dat == DAT_IMAGEMEMXFER && transferOffset_ > 0)) {
            char detail[160] = {};
            std::snprintf(detail, sizeof(detail),
                          "dg=%u dat=%u msg=%u state=%d hasImage=%d originId=%u", dg, dat,
                          msg, state_.load(), hasImage_ ? 1 : 0, originId_);
            logger_->info("TwainDS.entry", detail);
        }
        if (dg == DG_CONTROL) {
            switch (dat) {
                case DAT_IDENTITY: return handleIdentity(msg, data);
                case DAT_USERINTERFACE: return handleUserInterface(msg, data);
                case DAT_CAPABILITY: return handleCapability(msg, data);
                case DAT_PENDINGXFERS: return handlePendingXfers(msg, data);
                case DAT_SETUPMEMXFER:
                    return msg == MSG_GET ? handleSetupMemXfer(data) : fail(TWCC_BADPROTOCOL);
                case DAT_SETUPFILEXFER:
                    return msg == MSG_SET ? handleSetupFileXfer(data) : fail(TWCC_BADPROTOCOL);
                case DAT_STATUS:
                    return msg == MSG_GET ? handleStatus(data) : fail(TWCC_BADPROTOCOL);
                case DAT_STATUSUTF8:
                    return msg == MSG_GET ? handleStatusUtf8(data) : fail(TWCC_BADPROTOCOL);
                case DAT_EVENT:
                    return msg == MSG_PROCESSEVENT ? handleEventMsg(data) : fail(TWCC_BADPROTOCOL);
                case DAT_CALLBACK:
                case DAT_CALLBACK2:
                    return msg == MSG_REGISTER_CALLBACK ? handleCallback(data)
                                                        : fail(TWCC_BADPROTOCOL);
                default: return fail(TWCC_BADPROTOCOL);
            }
        }
        if (dg == DG_IMAGE) {
            switch (dat) {
                case DAT_IMAGEINFO:
                    return msg == MSG_GET ? handleImageInfo(data) : fail(TWCC_BADPROTOCOL);
                case DAT_IMAGELAYOUT: return handleImageLayout(msg, data);
                case DAT_IMAGEMEMXFER:
                    return msg == MSG_GET ? handleMemXfer(data) : fail(TWCC_BADPROTOCOL);
                case DAT_IMAGENATIVEXFER:
                    return msg == MSG_GET ? handleNativeXfer(data) : fail(TWCC_BADPROTOCOL);
                case DAT_IMAGEFILEXFER:
                    return msg == MSG_GET ? handleFileXfer(data) : fail(TWCC_BADPROTOCOL);
                default: return fail(TWCC_BADPROTOCOL);
            }
        }
        return fail(TWCC_BADPROTOCOL);
    } catch (...) {
        lastCondition_.store(TWCC_BUMMER);
        return TWRC_FAILURE;
    }
}

TW_UINT16 TwainDataSource::handleIdentity(TW_UINT16 msg, TW_MEMREF data) {
    if (msg == MSG_GET) {
        if (data == nullptr) {
            return fail(TWCC_BADPROTOCOL);
        }
        fillIdentity(reinterpret_cast<pTW_IDENTITY>(data));
        return succeed();
    }
    if (msg == MSG_USERSELECT) {
        if (data != nullptr) {
            fillIdentity(reinterpret_cast<pTW_IDENTITY>(data));
        }
        return succeed();
    }
    if (msg == MSG_OPENDS) {
        if (state_.load() != static_cast<int>(TwainState::Loaded)) {
            return fail(TWCC_SEQERROR);
        }
        if (logger_ == nullptr && ownedLogger_ == nullptr) {
            ownedLogger_ = std::make_unique<Logger>();
            const std::filesystem::path logDir = twainLogDirectory();
            ownedLogger_->configureFile((logDir / twainLogFileName()).string(), false);
            logger_ = ownedLogger_.get();
        }
        if (backend_ == nullptr) {
            backend_ = createTwainBackendFromEnvironment(logger_);
        }
        settings_ = defaultTwainSettings();
        callbackProc_ = nullptr;
        callbackRef_ = 0;
        callbackRegistered_ = false;
        appThreadId_.store(0);
        discardImageLocked();
        state_.store(static_cast<int>(TwainState::Open));
        if (logger_ != nullptr) {
            std::string detail;
            const bool present = backend_->devicePresent(detail);
            logger_->info("TwainDS.open",
                          std::string(backend_->simulated() ? "SIMULIERT oeffnet. " : "") + detail);
            (void)present;
        }
        return succeed();
    }
    if (msg == MSG_CLOSEDS) {
        if (scanRunning_.load()) {
            return fail(TWCC_SEQERROR);
        }
        if (state_.load() != static_cast<int>(TwainState::Open)) {
            return fail(TWCC_SEQERROR);
        }
        stopUiThread();
        discardImageLocked();
        callbackProc_ = nullptr;
        callbackRegistered_ = false;
        appThreadId_.store(0);
        state_.store(static_cast<int>(TwainState::Loaded));
        return succeed();
    }
    return fail(TWCC_BADPROTOCOL);
}

TW_UINT16 TwainDataSource::handleUserInterface(TW_UINT16 msg, TW_MEMREF data) {
    if (msg == MSG_DISABLEDS) {
        const int state = state_.load();
        if (state != static_cast<int>(TwainState::Enabled) &&
            state != static_cast<int>(TwainState::TransferReady) &&
            state != static_cast<int>(TwainState::Transferring)) {
            return fail(TWCC_SEQERROR);
        }
        stopUiThread();
        collectFinishedScan();
        discardImageLocked();
        appThreadId_.store(0);
        state_.store(static_cast<int>(TwainState::Open));
        return succeed();
    }
    if (msg != MSG_ENABLEDS && msg != MSG_ENABLEDSUIONLY) {
        return fail(TWCC_BADPROTOCOL);
    }
    if (state_.load() != static_cast<int>(TwainState::Open)) {
        return fail(TWCC_SEQERROR);
    }
    appThreadId_.store(::GetCurrentThreadId());
    auto* ui = reinterpret_cast<pTW_USERINTERFACE>(data);
    const bool showUi = msg == MSG_ENABLEDSUIONLY || (ui != nullptr && ui->ShowUI != 0);
    HWND parent = nullptr;
    if (ui != nullptr && ui->hParent != nullptr) {
        parent = static_cast<HWND>(ui->hParent);
    } else if (originId_ != 0 && ::IsWindow(reinterpret_cast<HWND>(static_cast<UINT_PTR>(originId_)))) {
        parent = reinterpret_cast<HWND>(static_cast<UINT_PTR>(originId_));
    }
    state_.store(static_cast<int>(TwainState::Enabled));
    if (!showUi) {
        if (!startScanAsync()) {
            state_.store(static_cast<int>(TwainState::Open));
            return TWRC_FAILURE;
        }
        return succeed();
    }
    const bool modalUi = ui != nullptr && ui->ModalUI != 0;
    if (!modalUi && msg == MSG_ENABLEDS) {
        // Modellose Oberflaeche (ModalUI=FALSE, z. B. IrfanView): UI auf
        // eigenem Thread zeigen und sofort zurueckkehren. Die Anwendung
        // pollt danach PROCESSEVENT/PENDINGXFERS oder erhaelt
        // MSG_XFERREADY per Callback. Blockierendes ENABLEDS wuerde
        // solche Anwendungen ohne jeden Transfer-Call in DISABLEDS
        // laufen lassen (Live-Befund IrfanView 2026-12-14: ENABLEDS ->
        // UI-Scan ok -> DISABLEDS, kein PENDINGXFERS).
        stopUiThread();
        uiDone_.store(false);
        uiScanned_.store(false);
        uiXferSent_.store(false);
        uiClosePending_.store(false);
        uiCloseSent_.store(false);
        try {
            uiThread_ = std::thread([this, parent]() {
                uiActive_.store(true);
                const bool scanned = showTwainUi(*this, parent);
                uiActive_.store(false);
                uiScanned_.store(scanned);
                if (scanned) {
                    std::unique_lock<std::recursive_mutex> lock(mutex_, std::try_to_lock);
                    if (lock.owns_lock()) {
                        collectFinishedScan();
                        if (hasImage_ && state_.load() ==
                                             static_cast<int>(TwainState::TransferReady)) {
                            uiXferSent_.store(true);
                            sendEvent(MSG_XFERREADY);
                        }
                    }
                }
                uiDone_.store(true);
            });
        } catch (...) {
            state_.store(static_cast<int>(TwainState::Open));
            lastCondition_.store(TWCC_LOWMEMORY);
            return TWRC_FAILURE;
        }
        if (logger_ != nullptr) {
            logger_->info("TwainDS.enableUi", "Modellose Oberflaeche gestartet (ModalUI=FALSE)");
        }
        return succeed();
    }
    uiActive_.store(true);
    const bool scanned = showTwainUi(*this, parent);
    uiActive_.store(false);
    collectFinishedScan();
    if (logger_ != nullptr) {
        char detail[160] = {};
        std::snprintf(detail, sizeof(detail), "uiDone scanned=%d hasImage=%d state=%d cb=%d",
                      scanned ? 1 : 0, hasImage_ ? 1 : 0, state_.load(),
                      callbackRegistered_ ? 1 : 0);
        logger_->info("TwainDS.enableUi", detail);
    }
    if (scanned && hasImage_) {
        state_.store(static_cast<int>(TwainState::TransferReady));
        sendEvent(MSG_XFERREADY);
        return succeed();
    }
    if (scanned) {
        // Scan aus der Oberflaeche ist fehlgeschlagen/abgebrochen.
        return TWRC_FAILURE;
    }
    // Benutzer hat die Oberflaeche abgebrochen.
    state_.store(static_cast<int>(TwainState::Open));
    sendEvent(MSG_CLOSEDSREQ);
    lastCondition_.store(TWCC_OPERATIONERROR);
    return TWRC_CANCEL;
}

} // namespace snapscan::twain
