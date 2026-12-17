#pragma once

// WIA-2.0-Minidriver (Etappe 5) als COM-InprocServer SnapScanWIA.dll.
// Das Objekt implementiert IStiUSD (STI-Hostschnittstelle des
// WIA-Dienstes) und IWiaMiniDrv (eigentlicher Minidriver). Item-Baum:
// Wurzelgeraet + Flatbed-Item (WIA_CATEGORY_FLATBED) + Film-Item
// (WIA_CATEGORY_FILM, Etappe 8c; 55x125 mm, FILM_SCAN_MODE). Kein
// ADF, keine Duplexeinheit.
//
// Die Klasse ist bewusst in einer .cpp-Datei mit eigener
// Property-Initialisierung ueber CWiauPropertyList (wiautil.lib)
// implementiert; die reine Parameteruebersetzung liegt in
// WiaTranslation, die Scanmechanik in WiaBackend (Etappe-4-Engine).

#include <windows.h>
#include <objbase.h>
#include <sti.h>
#include <stiusd.h>
#include <wiamindr.h>

#include "WiaBackend.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace snapscan::wia {

// {F8C684D3-F81F-4A56-A96C-04C6FD3699E5} - eigener CLSID dieses
// Minidrivers (in der INF als USDClass registriert). Muss mit der
// INF und driver/README.md uebereinstimmen.
inline constexpr const wchar_t* kSnapScanWiaClsidString =
    L"{F8C684D3-F81F-4A56-A96C-04C6FD3699E5}";

struct SnapScanItemContext {
    GUID guidItemCategory;
};

// Innere (nicht-delegierende) Identity des Objekts bei Aggregation,
// Muster wie im Microsoft-Sample wiadriverex: eigene Basisklasse mit
// eigener VTable (drei Slots wie IUnknown), damit der STI-Dienst als
// Outer die inneren Referenzen direkt anfassen kann, ohne dass die
// delegierenden QueryInterface/AddRef/Release der IStiUSD-/
// IWiaMiniDrv-Schnittstellen in eine Rekursion geraten.
class INonDelegatingUnknown {
public:
    virtual STDMETHODIMP NonDelegatingQueryInterface(REFIID riid, void** ppvObj) = 0;
    virtual STDMETHODIMP_(ULONG) NonDelegatingAddRef() = 0;
    virtual STDMETHODIMP_(ULONG) NonDelegatingRelease() = 0;
};

class CSnapScanWiaDriver final : public INonDelegatingUnknown,
                                 public IStiUSD,
                                 public IWiaMiniDrv {
public:
    // Aggregationsfaehig: Der STI-Dienst erzeugt den USD aggregiert
    // mit seinem STI-Geraeteobjekt als Outer (wie im Microsoft-Sample
    // wiadriverex). Bei gesetztem Outer delegieren QueryInterface/
    // AddRef/Release dorthin; die NonDelegating*-Methoden enthalten
    // die eigentliche Implementierung.
    explicit CSnapScanWiaDriver(IUnknown* outerUnknown = nullptr);
    ~CSnapScanWiaDriver();

    // Fuer die Klassenfabrik bei aggregierter Erzeugung
    // (COM-Vertrag: Fabrik ruft die NonDelegating-Methoden).
    STDMETHODIMP NonDelegatingQueryInterface(REFIID riid, void** ppvObject) override;
    STDMETHODIMP_(ULONG) NonDelegatingAddRef() override;
    STDMETHODIMP_(ULONG) NonDelegatingRelease() override;

    CSnapScanWiaDriver(const CSnapScanWiaDriver&) = delete;
    CSnapScanWiaDriver& operator=(const CSnapScanWiaDriver&) = delete;

    // ---- IUnknown (fuer beide Basen; MSVC-Thunk) ----
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObject) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ---- IStiUSD ----
    STDMETHODIMP Initialize(PSTIDEVICECONTROL pHelDcb, DWORD dwStiVersion, HKEY hParametersKey) override;
    STDMETHODIMP GetCapabilities(PSTI_USD_CAPS pDevCaps) override;
    STDMETHODIMP GetStatus(PSTI_DEVICE_STATUS pDevStatus) override;
    STDMETHODIMP DeviceReset() override;
    STDMETHODIMP Diagnostic(LPSTI_DIAG pBuffer) override;
    STDMETHODIMP Escape(STI_RAW_CONTROL_CODE EscapeFunction, LPVOID lpInData, DWORD cbInDataSize,
                        LPVOID lpOutData, DWORD cbOutDataSize, LPDWORD pdwActualData) override;
    STDMETHODIMP GetLastError(LPDWORD pdwLastDeviceError) override;
    STDMETHODIMP LockDevice() override;
    STDMETHODIMP UnLockDevice() override;
    STDMETHODIMP RawReadData(LPVOID lpBuffer, LPDWORD lpdwNumberOfBytes, LPOVERLAPPED lpOverlapped) override;
    STDMETHODIMP RawWriteData(LPVOID lpBuffer, DWORD nNumberOfBytes, LPOVERLAPPED lpOverlapped) override;
    STDMETHODIMP RawReadCommand(LPVOID lpBuffer, LPDWORD lpdwNumberOfBytes, LPOVERLAPPED lpOverlapped) override;
    STDMETHODIMP RawWriteCommand(LPVOID lpBuffer, DWORD nNumberOfBytes, LPOVERLAPPED lpOverlapped) override;
    STDMETHODIMP SetNotificationHandle(HANDLE hEvent) override;
    STDMETHODIMP GetNotificationData(LPSTINOTIFY lpNotify) override;
    STDMETHODIMP GetLastErrorInfo(STI_ERROR_INFO* pLastErrorInfo) override;

    // ---- IWiaMiniDrv ----
    STDMETHODIMP drvInitializeWia(BYTE* pWiasContext, LONG lFlags, BSTR bstrDeviceID,
                                  BSTR bstrRootFullItemName, IUnknown* pStiDevice,
                                  IUnknown* pIUnknownOuter, IWiaDrvItem** ppIDrvItemRoot,
                                  IUnknown** ppIUnknownInner, LONG* plDevErrVal) override;
    STDMETHODIMP drvAcquireItemData(BYTE* pWiasContext, LONG lFlags,
                                    PMINIDRV_TRANSFER_CONTEXT pmdtc, LONG* plDevErrVal) override;
    STDMETHODIMP drvInitItemProperties(BYTE* pWiasContext, LONG lFlags, LONG* plDevErrVal) override;
    STDMETHODIMP drvValidateItemProperties(BYTE* pWiasContext, LONG lFlags, ULONG nPropSpec,
                                           const PROPSPEC* pPropSpec, LONG* plDevErrVal) override;
    STDMETHODIMP drvWriteItemProperties(BYTE* pWiasContext, LONG lFlags,
                                        PMINIDRV_TRANSFER_CONTEXT pmdtc, LONG* plDevErrVal) override;
    STDMETHODIMP drvReadItemProperties(BYTE* pWiasContext, LONG lFlags, ULONG nPropSpec,
                                       const PROPSPEC* pPropSpec, LONG* plDevErrVal) override;
    STDMETHODIMP drvLockWiaDevice(BYTE* pWiasContext, LONG lFlags, LONG* plDevErrVal) override;
    STDMETHODIMP drvUnLockWiaDevice(BYTE* pWiasContext, LONG lFlags, LONG* plDevErrVal) override;
    STDMETHODIMP drvAnalyzeItem(BYTE* pWiasContext, LONG lFlags, LONG* plDevErrVal) override;
    STDMETHODIMP drvGetDeviceErrorStr(LONG lFlags, LONG lDevErrVal, LPOLESTR* ppDevErrStr,
                                      LONG* plDevErrVal) override;
    STDMETHODIMP drvDeviceCommand(BYTE* pWiasContext, LONG lFlags, const GUID* pCmdGUID,
                                  IWiaDrvItem** ppIDrvItem, LONG* plDevErrVal) override;
    STDMETHODIMP drvGetCapabilities(BYTE* pWiasContext, LONG lFlags, LONG* plDevErrVal,
                                    WIA_DEV_CAP_DRV** ppWiaCap, LONG* plDevErrVal2) override;
    STDMETHODIMP drvDeleteItem(BYTE* pWiasContext, LONG lFlags, LONG* plDevErrVal) override;
    STDMETHODIMP drvFreeDrvItemContext(LONG lFlags, BYTE* pSpecContext, LONG* plDevErrVal) override;
    STDMETHODIMP drvGetWiaFormatInfo(BYTE* pWiasContext, LONG lFlags, LONG* pcelt,
                                     WIA_FORMAT_INFO** ppwfi, LONG* plDevErrVal) override;
    STDMETHODIMP drvNotifyPnpEvent(const GUID* pEventGUID, BSTR bstrDeviceID, ULONG ulReserved) override;
    STDMETHODIMP drvUnInitializeWia(BYTE* pWiasContext) override;

private:
    // ---- Hilfsfunktionen (in WiaMiniDrv.cpp) ----
    HRESULT buildItemTree(const wchar_t* rootFullItemName);
    HRESULT initRootProperties(BYTE* pWiasContext);
    HRESULT initFlatbedProperties(BYTE* pWiasContext);
    HRESULT initFilmProperties(BYTE* pWiasContext);
    // Gemeinsame Scan-Item-Initialisierung (Flatbed/Film, Etappe 8c):
    // gleiche Property-Struktur, aber Kategorie, Maximalflaeche und
    // zusaetzlich FILM_SCAN_MODE nur am Film-Item.
    HRESULT initScanItemProperties(BYTE* pWiasContext, const GUID& category, double maxWidthMm,
                                   double maxHeightMm, bool filmItem);
    HRESULT refreshDerivedProperties(BYTE* pWiasContext);
    HRESULT readItemCategory(BYTE* pWiasContext, GUID& category);
    HRESULT readSettings(BYTE* pWiasContext, WiaScanSettings& settings);
    HRESULT transferScan(BYTE* pWiasContext, LONG lFlags, PMINIDRV_TRANSFER_CONTEXT pmdtc,
                         LONG* plDevErrVal);
    [[nodiscard]] IScanBackend& backend();
    void logInfo(const char* event, const std::string& message);
    void logWarn(const char* event, const std::string& message);
    void logError(const char* event, const std::string& message);

    IUnknown* outerUnknown_ = nullptr; // nicht besitzend (Outer gehoert dem Dienst)
    std::atomic<long> refCount_{1};
    std::mutex stateMutex_;
    BSTR deviceId_ = nullptr;
    BSTR rootFullItemName_ = nullptr;
    IWiaDrvItem* rootItem_ = nullptr;
    IStiDeviceControl* stiDeviceControl_ = nullptr;
    IStiDevice* stiDevice_ = nullptr; // aus drvInitializeWia (pStiDevice-QI)
    HANDLE notificationHandle_ = nullptr;
    long clientsConnected_ = 0;
    DWORD lastError_ = 0;
    WiaErrorKind lastErrorKind_ = WiaErrorKind::None;
    std::string lastErrorText_;
    std::atomic<bool> scanActive_{false};
    std::atomic<bool> cancelRequested_{false};
    std::unique_ptr<IScanBackend> backend_;
    std::once_flag backendOnce_;
};

// CLSID des Minidrivers (Definition in WiaMiniDrv.cpp).
extern const CLSID CLSID_SnapScanWia;

} // namespace snapscan::wia
