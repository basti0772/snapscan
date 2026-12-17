#define INITGUID
#include "WiaMiniDrv.h"

#include "BmpTransfer.h"
#include "WiaServiceLog.h"
#include "WiaTranslation.h"
#include "snapscan/version.h"

#include <WiaDef.h>
#include <wia_lh.h>
#include <wiamdef.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <vector>

namespace snapscan::wia {

DEFINE_GUID(CLSID_SnapScanWia, 0xF8C684D3, 0xF81F, 0x4A56, 0xA9, 0x6C, 0x04, 0xC6, 0xFD, 0x36, 0x99, 0xE5);
namespace {

HINSTANCE g_hModule = nullptr;
volatile long g_serverLocks = 0;
volatile long g_objects = 0;
std::once_flag g_loggerOnce;

const GUID kNullGuid{}; // kNullGuid-Ersatz (Makro in C++ nicht immer gesetzt)

WiaServiceLogger& logger() {
    std::call_once(g_loggerOnce, [] {
        serviceLogger().configure();
        serviceLogger().info("DllMain", "Logger konfiguriert, Verzeichnis: " +
                                            serviceLogger().currentFile().string());
    });
    return serviceLogger();
}

std::string narrow(const wchar_t* text) {
    if (text == nullptr) {
        return "<null>";
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return "<unlesbar>";
    }
    std::string out(static_cast<std::size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

std::string guidToString(const GUID& guid) {
    wchar_t buffer[64] = {};
    StringFromGUID2(guid, buffer, static_cast<int>(std::size(buffer)));
    return narrow(buffer);
}

// WIA-Fehlerart -> HRESULT (WIA_ERROR_* aus WiaDef.h).
LONG hrFromKind(WiaErrorKind kind) {
    switch (kind) {
        case WiaErrorKind::None: return S_OK;
        case WiaErrorKind::InvalidSettings: return WIA_ERROR_INVALID_COMMAND;
        case WiaErrorKind::UnsupportedFormat: return WIA_ERROR_INVALID_COMMAND;
        case WiaErrorKind::Busy: return WIA_ERROR_BUSY;
        case WiaErrorKind::DeviceLocked: return WIA_ERROR_DEVICE_LOCKED;
        case WiaErrorKind::Offline: return WIA_ERROR_OFFLINE;
        case WiaErrorKind::Communication: return WIA_ERROR_DEVICE_COMMUNICATION;
        case WiaErrorKind::FirmwareMissing: return WIA_ERROR_GENERAL_ERROR;
        case WiaErrorKind::Cancelled: return WIA_ERROR_USER_INTERVENTION;
        case WiaErrorKind::General: return WIA_ERROR_GENERAL_ERROR;
        case WiaErrorKind::Exception: return WIA_ERROR_EXCEPTION_IN_DRIVER;
    }
    return WIA_ERROR_GENERAL_ERROR;
}

const wchar_t* userMessageForKind(WiaErrorKind kind) {
    switch (kind) {
        case WiaErrorKind::None: return L"Kein Fehler.";
        case WiaErrorKind::InvalidSettings:
            return L"Ungueltige Scaneinstellung (Auflosung, Intent, Flache oder Tiefe).";
        case WiaErrorKind::UnsupportedFormat:
            return L"Das angeforderte Bildformat wird von diesem Treiber nicht geliefert (nur BMP).";
        case WiaErrorKind::Busy: return L"Der Scanner fuhrt bereits einen Vorgang aus.";
        case WiaErrorKind::DeviceLocked:
            return L"Der Scanner wird von einem anderen Programm verwendet (z. B. VueScan).";
        case WiaErrorKind::Offline:
            return L"Der Scanner (Epson Perfection 2480) wurde nicht gefunden oder ist offline.";
        case WiaErrorKind::Communication:
            return L"Kommunikation mit dem Scanner fehlgeschlagen (USB getrennt oder Geraetefehler).";
        case WiaErrorKind::FirmwareMissing:
            return L"Scanner-Firmware fehlt oder konnte nicht geladen werden "
                   L"(erwartet unter %ProgramData%\\SnapScan-Windows\\Firmware\\esfw41.bin).";
        case WiaErrorKind::Cancelled: return L"Scan wurde durch den Benutzer abgebrochen.";
        case WiaErrorKind::General: return L"Allgemeiner Scannerfehler.";
        case WiaErrorKind::Exception: return L"Interner Fehler im Scannertreiber.";
    }
    return L"Unbekannter Fehler.";
}

template <typename F>
HRESULT guarded(const char* method, LONG* plDevErrVal, F&& body) {
    try {
        return body();
    } catch (...) {
        logger().error(method, "C++-Ausnahme im Minidriver abgefangen");
        if (plDevErrVal != nullptr) {
            *plDevErrVal = WIA_ERROR_EXCEPTION_IN_DRIVER;
        }
        return WIA_ERROR_EXCEPTION_IN_DRIVER;
    }
}

HRESULT readLongOr(BYTE* ctx, PROPID id, LONG& value, bool mustExist) {
    value = 0;
    return wiasReadPropLong(ctx, id, &value, nullptr, mustExist ? TRUE : FALSE);
}

// Eigener Property-Aufbau statt CWiauPropertyList aus wiautil.lib:
// Die mitgelieferte wiautil.lib ist mit wchar_t==unsigned short gebaut
// (Namensmangling passt nicht zu wchar_t-Strings) und zieht ein
// nicht aufloesbares _vsnprintf nach sich. Diese Klasse bietet die
// gleiche Semantik (Define/SetCurrent/SetValid/Send) und sendet ueber
// die Dokumentations-Helfer wiasSetItemPropNames / wiasWriteProp* /
// wiasSetItemPropAttribs; der WIA-Dienst kopiert alle Angaben.
class SnapPropertyList {
public:
    HRESULT Init(int capacity) {
        entries_.reserve(capacity > 0 ? static_cast<std::size_t>(capacity) : 0);
        return S_OK;
    }

    HRESULT DefineProperty(int* pIdx, PROPID id, LPOLESTR name, ULONG access, ULONG subtype) {
        if (pIdx == nullptr || name == nullptr) {
            return E_INVALIDARG;
        }
        Entry entry;
        entry.id = id;
        entry.name = name;
        entry.access = access;
        entry.subtype = subtype;
        entries_.push_back(std::move(entry));
        *pIdx = static_cast<int>(entries_.size() - 1);
        return S_OK;
    }

    HRESULT SetCurrentValue(int idx, LONG value) {
        Entry* e = at(idx);
        if (e == nullptr) return E_INVALIDARG;
        e->vt = VT_I4;
        e->longCurrent = value;
        e->hasLong = true;
        return S_OK;
    }

    HRESULT SetCurrentValue(int idx, GUID* value) {
        Entry* e = at(idx);
        if (e == nullptr || value == nullptr) return E_INVALIDARG;
        e->vt = VT_CLSID;
        e->guidCurrent = *value;
        e->hasGuid = true;
        return S_OK;
    }

    HRESULT SetCurrentValue(int idx, BSTR value) {
        Entry* e = at(idx);
        if (e == nullptr) return E_INVALIDARG;
        e->vt = VT_BSTR;
        e->strCurrent = value != nullptr ? value : L"";
        e->hasStr = true;
        return S_OK;
    }

    // Flag: defaultValue -> Nom, currentValue -> aktueller Wert.
    HRESULT SetValidValues(int idx, LONG defaultValue, LONG currentValue, LONG validFlags) {
        Entry* e = at(idx);
        if (e == nullptr) return E_INVALIDARG;
        e->vt = VT_I4;
        e->subtype = WIA_PROP_FLAG;
        e->flagNom = defaultValue;
        e->flagValid = validFlags;
        e->hasFlag = true;
        e->longCurrent = currentValue;
        e->hasLong = true;
        return S_OK;
    }

    // Range: defaultValue -> Nom, currentValue -> aktueller Wert.
    HRESULT SetValidValues(int idx, LONG defaultValue, LONG currentValue,
                           LONG minValue, LONG maxValue, LONG stepValue) {
        Entry* e = at(idx);
        if (e == nullptr) return E_INVALIDARG;
        e->vt = VT_I4;
        e->subtype = WIA_PROP_RANGE;
        e->rangeNom = defaultValue;
        e->rangeMin = minValue;
        e->rangeMax = maxValue;
        e->rangeInc = stepValue;
        e->hasRange = true;
        e->longCurrent = currentValue;
        e->hasLong = true;
        return S_OK;
    }

    // Liste (LONG): defaultValue -> Nom, currentValue -> aktueller Wert.
    HRESULT SetValidValues(int idx, LONG defaultValue, LONG currentValue,
                           INT numValues, LONG* values) {
        Entry* e = at(idx);
        if (e == nullptr || values == nullptr || numValues <= 0) return E_INVALIDARG;
        e->vt = VT_I4;
        e->subtype = WIA_PROP_LIST;
        e->listNom = defaultValue;
        e->listLong.assign(values, values + numValues);
        e->hasListLong = true;
        e->longCurrent = currentValue;
        e->hasLong = true;
        return S_OK;
    }

    // Liste (CLSID): defaultValue -> Nom, currentValue -> aktueller Wert.
    HRESULT SetValidValues(int idx, GUID* defaultValue, GUID* currentValue,
                           INT numValues, GUID** values) {
        Entry* e = at(idx);
        if (e == nullptr || defaultValue == nullptr || currentValue == nullptr ||
            values == nullptr || numValues <= 0) {
            return E_INVALIDARG;
        }
        e->vt = VT_CLSID;
        e->subtype = WIA_PROP_LIST;
        e->listGuidNom = *defaultValue;
        e->listGuid.clear();
        for (int i = 0; i < numValues; ++i) {
            e->listGuid.push_back(values[i] != nullptr ? *values[i] : GUID{});
        }
        e->hasListGuid = true;
        e->guidCurrent = *currentValue;
        e->hasGuid = true;
        return S_OK;
    }

    HRESULT SendToWia(BYTE* pWiasContext) {
        if (pWiasContext == nullptr || entries_.empty()) {
            return E_INVALIDARG;
        }
        std::vector<PROPID> ids;
        std::vector<LPOLESTR> names;
        ids.reserve(entries_.size());
        names.reserve(entries_.size());
        for (Entry& e : entries_) {
            ids.push_back(e.id);
            names.push_back(e.name.data());
        }
        HRESULT hr = wiasSetItemPropNames(pWiasContext, static_cast<LONG>(ids.size()),
                                          ids.data(), names.data());
        if (FAILED(hr)) {
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer),
                          "wiasSetItemPropNames fehlgeschlagen (%zu Props), hr=0x%08lx",
                          ids.size(), static_cast<unsigned long>(hr));
            logger().error("SendToWia", buffer);
            return hr;
        }
        for (Entry& e : entries_) {
            if (e.hasLong) {
                hr = wiasWritePropLong(pWiasContext, e.id, e.longCurrent);
            } else if (e.hasGuid) {
                hr = wiasWritePropGuid(pWiasContext, e.id, e.guidCurrent);
            } else if (e.hasStr) {
                BSTR copy = SysAllocString(e.strCurrent.c_str());
                if (copy == nullptr) return E_OUTOFMEMORY;
                hr = wiasWritePropStr(pWiasContext, e.id, copy);
                SysFreeString(copy);
            }
            if (FAILED(hr)) {
                char buffer[192];
                std::snprintf(buffer, sizeof(buffer),
                              "Wert schreiben fehlgeschlagen, PROPID=0x%lx vt=0x%x, hr=0x%08lx",
                              static_cast<unsigned long>(e.id), static_cast<unsigned int>(e.vt),
                              static_cast<unsigned long>(hr));
                logger().error("SendToWia", buffer);
                return hr;
            }
        }
        for (Entry& e : entries_) {
            WIA_PROPERTY_INFO info{};
            info.lAccessFlags = e.access | e.subtype;
            info.vt = e.vt != VT_EMPTY ? e.vt : VT_I4;
            switch (e.subtype) {
                case WIA_PROP_RANGE:
                    info.ValidVal.Range.Min = e.rangeMin;
                    info.ValidVal.Range.Nom = e.rangeNom;
                    info.ValidVal.Range.Max = e.rangeMax;
                    info.ValidVal.Range.Inc = e.rangeInc;
                    break;
                case WIA_PROP_FLAG:
                    info.ValidVal.Flag.Nom = e.flagNom;
                    info.ValidVal.Flag.ValidBits = e.flagValid;
                    break;
                case WIA_PROP_LIST:
                    if (e.hasListGuid) {
                        info.ValidVal.ListGuid.cNumList = static_cast<LONG>(e.listGuid.size());
                        info.ValidVal.ListGuid.Nom = e.listGuidNom;
                        info.ValidVal.ListGuid.pList = e.listGuid.data();
                    } else {
                        info.ValidVal.List.cNumList = static_cast<LONG>(e.listLong.size());
                        info.ValidVal.List.Nom = e.listNom;
                        info.ValidVal.List.pList =
                            reinterpret_cast<BYTE*>(e.listLong.data());
                    }
                    break;
                case WIA_PROP_NONE:
                default:
                    info.ValidVal.None.Dummy = 0;
                    break;
            }
            PROPSPEC spec{};
            spec.ulKind = PRSPEC_PROPID;
            spec.propid = e.id;
            hr = wiasSetItemPropAttribs(pWiasContext, 1, &spec, &info);
            if (FAILED(hr)) {
                char buffer[256];
                std::snprintf(buffer, sizeof(buffer),
                              "Attribute setzen fehlgeschlagen, PROPID=0x%lx access=0x%lx "
                              "subtype=0x%lx vt=0x%x, hr=0x%08lx",
                              static_cast<unsigned long>(e.id),
                              static_cast<unsigned long>(e.access),
                              static_cast<unsigned long>(e.subtype),
                              static_cast<unsigned int>(e.vt), static_cast<unsigned long>(hr));
                logger().error("SendToWia", buffer);
                return hr;
            }
        }
        return S_OK;
    }

private:
    struct Entry {
        PROPID id = 0;
        std::wstring name;
        ULONG access = WIA_PROP_READ;
        ULONG subtype = WIA_PROP_NONE;
        VARTYPE vt = VT_EMPTY;
        LONG longCurrent = 0;
        bool hasLong = false;
        GUID guidCurrent{};
        bool hasGuid = false;
        std::wstring strCurrent;
        bool hasStr = false;
        LONG rangeMin = 0;
        LONG rangeNom = 0;
        LONG rangeMax = 0;
        LONG rangeInc = 0;
        bool hasRange = false;
        LONG flagNom = 0;
        LONG flagValid = 0;
        bool hasFlag = false;
        LONG listNom = 0;
        std::vector<LONG> listLong;
        bool hasListLong = false;
        GUID listGuidNom{};
        std::vector<GUID> listGuid;
        bool hasListGuid = false;
    };

    Entry* at(int idx) {
        if (idx < 0 || static_cast<std::size_t>(idx) >= entries_.size()) {
            return nullptr;
        }
        return &entries_[static_cast<std::size_t>(idx)];
    }

    std::vector<Entry> entries_;
};

void defineLongNone(SnapPropertyList& list, PROPID id, const wchar_t* name, ULONG access, LONG value) {
    int idx = -1;
    if (SUCCEEDED(list.DefineProperty(&idx, id, const_cast<LPWSTR>(name), access, WIA_PROP_NONE))) {
        list.SetCurrentValue(idx, value);
    }
}

} // namespace

CSnapScanWiaDriver::CSnapScanWiaDriver(IUnknown* outerUnknown) : outerUnknown_(outerUnknown) {
    InterlockedIncrement(&g_objects);
    logger().info("Driver.ctor", outerUnknown != nullptr
                                     ? "Minidriver-Objekt erzeugt (aggregiert, Outer gesetzt)"
                                     : "Minidriver-Objekt erzeugt (nicht aggregiert)");
}

CSnapScanWiaDriver::~CSnapScanWiaDriver() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (rootItem_ != nullptr) {
        rootItem_->Release();
        rootItem_ = nullptr;
    }
    if (deviceId_ != nullptr) {
        SysFreeString(deviceId_);
        deviceId_ = nullptr;
    }
    if (rootFullItemName_ != nullptr) {
        SysFreeString(rootFullItemName_);
        rootFullItemName_ = nullptr;
    }
    if (stiDeviceControl_ != nullptr) {
        stiDeviceControl_->Release();
        stiDeviceControl_ = nullptr;
    }
    if (stiDevice_ != nullptr) {
        stiDevice_->Release();
        stiDevice_ = nullptr;
    }
    InterlockedDecrement(&g_objects);
    logger().info("Driver.dtor", "Minidriver-Objekt zerstoert");
}

void CSnapScanWiaDriver::logInfo(const char* event, const std::string& message) {
    logger().info(event, message);
}
void CSnapScanWiaDriver::logWarn(const char* event, const std::string& message) {
    logger().warn(event, message);
}
void CSnapScanWiaDriver::logError(const char* event, const std::string& message) {
    logger().error(event, message);
}

IScanBackend& CSnapScanWiaDriver::backend() {
    // Prozessweit ein Backend fuer alle Treiber-Objekte (Live-Befund
    // 2026-12-13, Test D): Der Dienst erzeugt laufend neue USD-Objekte;
    // haelt jedes sein eigenes RealBackend mit offenem usbscan-Handle,
    // blockieren verwaiste Handles spaetere Scans (DeviceLocked,
    // BulkWrite-Zeitueberschreitung in INQUIRY). Ein gemeinsames Backend
    // (Lebensdauer = Dienstprozess) vermeidet das; das RealBackend
    // schliesst seinen Transport zusaetzlich nach jedem Scan. Die
    // Mitglieder backend_/backendOnce_ werden nicht mehr benutzt.
    static std::unique_ptr<IScanBackend> sharedBackend;
    static std::once_flag sharedOnce;
    std::call_once(sharedOnce, [] {
        sharedBackend = createBackendFromEnvironment(&serviceLogger());
        serviceLogger().info("Backend", std::string("Backend gewaehlt: ") + sharedBackend->name() +
                                            (sharedBackend->simulated() ? " (SIMULATION)" : ""));
    });
    return *sharedBackend;
}

STDMETHODIMP CSnapScanWiaDriver::QueryInterface(REFIID riid, void** ppvObject) {
    if (outerUnknown_ != nullptr) {
        return outerUnknown_->QueryInterface(riid, ppvObject);
    }
    return NonDelegatingQueryInterface(riid, ppvObject);
}

STDMETHODIMP CSnapScanWiaDriver::NonDelegatingQueryInterface(REFIID riid, void** ppvObject) {
    if (ppvObject == nullptr) {
        return E_POINTER;
    }
    *ppvObject = nullptr;
    // Wie im Microsoft-Sample (wiadriverex): IID_IUnknown liefert die
    // INonDelegatingUnknown-Basis (eigene VTable mit den NonDelegating-
    // Slots). Nur so kann der aggregierende STI-Dienst das innere
    // Objekt erreichen, ohne ueber die delegierenden Methoden zu
    // laufen (sonst: Outer -> inner -> Outer -> ... Stack-Ueberlauf).
    void* result = nullptr;
    if (riid == IID_IUnknown) {
        result = static_cast<INonDelegatingUnknown*>(this);
    } else if (riid == IID_IStiUSD) {
        result = static_cast<IStiUSD*>(this);
    } else if (riid == IID_IWiaMiniDrv) {
        result = static_cast<IWiaMiniDrv*>(this);
    } else {
        return E_NOINTERFACE;
    }
    // AddRef ueber die VTable des zurueckgegebenen Zeigers (Sample-
    // Muster): INonDelegatingUnknown -> innere Zaehlung, IStiUSD/
    // IWiaMiniDrv -> delegierend an den Outer (bzw. innere Zaehlung
    // ohne Outer).
    reinterpret_cast<IUnknown*>(result)->AddRef();
    *ppvObject = result;
    return S_OK;
}

STDMETHODIMP_(ULONG) CSnapScanWiaDriver::AddRef() {
    if (outerUnknown_ != nullptr) {
        return outerUnknown_->AddRef();
    }
    return NonDelegatingAddRef();
}

STDMETHODIMP_(ULONG) CSnapScanWiaDriver::NonDelegatingAddRef() {
    return static_cast<ULONG>((refCount_.fetch_add(1) + 1));
}

STDMETHODIMP_(ULONG) CSnapScanWiaDriver::Release() {
    if (outerUnknown_ != nullptr) {
        return outerUnknown_->Release();
    }
    return NonDelegatingRelease();
}

STDMETHODIMP_(ULONG) CSnapScanWiaDriver::NonDelegatingRelease() {
    const long remaining = (refCount_.fetch_sub(1) - 1);
    if (remaining == 0) {
        delete this;
    }
    return static_cast<ULONG>(remaining < 0 ? 0 : remaining);
}

// ------------------------------------------------------------------
// IStiUSD
// ------------------------------------------------------------------

STDMETHODIMP CSnapScanWiaDriver::Initialize(PSTIDEVICECONTROL pHelDcb, DWORD dwStiVersion,
                                            HKEY hParametersKey) {
    (void)hParametersKey;
    return guarded("IStiUSD.Initialize", nullptr, [&] {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (stiDeviceControl_ != nullptr) {
            stiDeviceControl_->Release();
            stiDeviceControl_ = nullptr;
        }
        if (pHelDcb != nullptr) {
            stiDeviceControl_ = pHelDcb;
            stiDeviceControl_->AddRef();
        }
        logInfo("IStiUSD.Initialize", "STI-Version 0x" +
                                          [&] {
                                              char b[16];
                                              std::snprintf(b, sizeof(b), "%lx",
                                                            static_cast<unsigned long>(dwStiVersion));
                                              return std::string(b);
                                          }());
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::GetCapabilities(PSTI_USD_CAPS pDevCaps) {
    return guarded("IStiUSD.GetCapabilities", nullptr, [&] {
        if (pDevCaps == nullptr) {
            return E_POINTER;
        }
        // Live-Befund 2026-12-13: Mit STI_VERSION (2) stufte der Dienst
        // uns als Legacy-Treiber ein: kein WIA_MINIDRV_TRANSFER_DOWNLOAD-
        // Flag, Callback ohne IWiaMiniDrvTransferCallback (E_NOINTERFACE),
        // zusaetzlich drvWriteItemProperties. Erst STI_VERSION_3 meldet
        // das Vista-WIA-Modell mit IStream-Transfers (MS-Doku "WIA Driver
        // Versioning"; MS-Sample wiadriverex setzt denselben Wert).
        pDevCaps->dwVersion = STI_VERSION_3;
        pDevCaps->dwGenericCaps = STI_GENCAP_WIA | STI_GENCAP_POLLING_NEEDED;
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::GetStatus(PSTI_DEVICE_STATUS pDevStatus) {
    return guarded("IStiUSD.GetStatus", nullptr, [&] {
        if (pDevStatus == nullptr) {
            return E_POINTER;
        }
        pDevStatus->dwSize = sizeof(STI_DEVICE_STATUS);
        logInfo("IStiUSD.GetStatus", "StatusMask=0x" +
                                        [&] {
                                            char b[16];
                                            std::snprintf(b, sizeof(b), "%lx",
                                                          static_cast<unsigned long>(pDevStatus->StatusMask));
                                            return std::string(b);
                                        }());
        std::string detail;
        const bool present = backend().devicePresent(detail);
        logInfo("IStiUSD.GetStatus", std::string("present=") + (present ? "1" : "0") + ": " + detail);
        if ((pDevStatus->StatusMask & STI_DEVSTATUS_ONLINE_STATE) != 0) {
            if (scanActive_.load()) {
                pDevStatus->dwOnlineState = STI_ONLINESTATE_TRANSFERRING;
            } else if (present) {
                pDevStatus->dwOnlineState = STI_ONLINESTATE_OPERATIONAL;
            } else {
                pDevStatus->dwOnlineState = STI_ONLINESTATE_OFFLINE;
            }
            pDevStatus->dwHardwareStatusCode = present ? 0 : 1;
        }
        if ((pDevStatus->StatusMask & STI_DEVSTATUS_EVENTS_STATE) != 0) {
            pDevStatus->dwEventHandlingState = STI_EVENTHANDLING_ENABLED | STI_EVENTHANDLING_POLLING;
            pDevStatus->dwPollingInterval = 5000;
        }
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::DeviceReset() {
    // Es gibt kein dokumentiertes Reset-Kommando des 2480 in der
    // Engine; wir behaupten daher nichts - S_OK heisst hier nur
    // "keine Aktion noetig/unterstuetzt", der Zustand aendert sich nicht.
    logInfo("IStiUSD.DeviceReset", "Kein Hardware-Reset unterstuetzt (No-Op protokolliert)");
    return S_OK;
}

STDMETHODIMP CSnapScanWiaDriver::Diagnostic(LPSTI_DIAG pBuffer) {
    return guarded("IStiUSD.Diagnostic", nullptr, [&] {
        if (pBuffer == nullptr) {
            return E_POINTER;
        }
        if (pBuffer->dwBasicDiagCode == STI_DIAGCODE_HWPRESENCE) {
            std::string detail;
            pBuffer->dwVendorDiagCode = backend().devicePresent(detail) ? 0 : 1;
            return S_OK;
        }
        return E_INVALIDARG;
    });
}

STDMETHODIMP CSnapScanWiaDriver::Escape(STI_RAW_CONTROL_CODE, LPVOID, DWORD, LPVOID, DWORD, LPDWORD) {
    return E_NOTIMPL; // kein undokumentierter Escape-Pfad; USB laeuft ueber usbscan.sys im Backend
}
STDMETHODIMP CSnapScanWiaDriver::GetLastError(LPDWORD pdwLastDeviceError) {
    if (pdwLastDeviceError == nullptr) {
        return E_POINTER;
    }
    *pdwLastDeviceError = lastError_;
    return S_OK;
}
STDMETHODIMP CSnapScanWiaDriver::LockDevice() {
    // Wie im Microsoft-Sample (wiadriverex): Die STI-Sperre verwaltet
    // der STI-Dienst selbst ueber das Geraeteobjekt; der USD fuehrt
    // hier keinen eigenen Zustand (ein eigenes Flag wuerde mit der
    // WIA-Sperre in drvLockWiaDevice kollidieren -> DEVICE_LOCKED
    // bereits beim oeffnenden Client, hardware-live beobachtet).
    logInfo("IStiUSD.LockDevice", "STI-Sperre (zustandslos, S_OK)");
    return S_OK;
}
STDMETHODIMP CSnapScanWiaDriver::UnLockDevice() {
    logInfo("IStiUSD.UnLockDevice", "STI-Entsperrung (zustandslos, S_OK)");
    return S_OK;
}
STDMETHODIMP CSnapScanWiaDriver::RawReadData(LPVOID, LPDWORD, LPOVERLAPPED) { return E_NOTIMPL; }
STDMETHODIMP CSnapScanWiaDriver::RawWriteData(LPVOID, DWORD, LPOVERLAPPED) { return E_NOTIMPL; }
STDMETHODIMP CSnapScanWiaDriver::RawReadCommand(LPVOID, LPDWORD, LPOVERLAPPED) { return E_NOTIMPL; }
STDMETHODIMP CSnapScanWiaDriver::RawWriteCommand(LPVOID, DWORD, LPOVERLAPPED) { return E_NOTIMPL; }
STDMETHODIMP CSnapScanWiaDriver::SetNotificationHandle(HANDLE hEvent) {
    notificationHandle_ = hEvent;
    return S_OK;
}
STDMETHODIMP CSnapScanWiaDriver::GetNotificationData(LPSTINOTIFY) { return E_NOTIMPL; }
STDMETHODIMP CSnapScanWiaDriver::GetLastErrorInfo(STI_ERROR_INFO*) { return E_NOTIMPL; }

// ------------------------------------------------------------------
// Item-Baum
// ------------------------------------------------------------------

HRESULT CSnapScanWiaDriver::buildItemTree(const wchar_t* rootFullItemName) {
    if (rootItem_ != nullptr) {
        return S_OK;
    }
    BYTE* rootContext = nullptr;
    HRESULT hr = wiasCreateDrvItem(WiaItemTypeFolder | WiaItemTypeDevice | WiaItemTypeRoot,
                                   const_cast<BSTR>(L"Root"),
                                   const_cast<BSTR>(rootFullItemName),
                                   static_cast<IWiaMiniDrv*>(this),
                                   static_cast<LONG>(sizeof(SnapScanItemContext)),
                                   &rootContext, &rootItem_);
    if (FAILED(hr) || rootItem_ == nullptr) {
        logError("BuildItemTree", "Wurzel-Item konnte nicht erzeugt werden");
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    if (rootContext != nullptr) {
        reinterpret_cast<SnapScanItemContext*>(rootContext)->guidItemCategory = WIA_CATEGORY_ROOT;
    }

    std::wstring flatbedFull = std::wstring(rootFullItemName) + L"\\Flatbed";
    BYTE* flatbedContext = nullptr;
    IWiaDrvItem* flatbed = nullptr;
    const LONG flatbedFlags = WiaItemTypeImage | WiaItemTypeTransfer | WiaItemTypeFile |
                              WiaItemTypeProgrammableDataSource | WiaItemTypeFolder;
    hr = wiasCreateDrvItem(flatbedFlags, const_cast<BSTR>(L"Flatbed"),
                           const_cast<BSTR>(flatbedFull.c_str()),
                           static_cast<IWiaMiniDrv*>(this),
                           static_cast<LONG>(sizeof(SnapScanItemContext)),
                           &flatbedContext, &flatbed);
    if (FAILED(hr) || flatbed == nullptr) {
        logError("BuildItemTree", "Flatbed-Item konnte nicht erzeugt werden");
        rootItem_->Release();
        rootItem_ = nullptr;
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    if (flatbedContext != nullptr) {
        reinterpret_cast<SnapScanItemContext*>(flatbedContext)->guidItemCategory =
            WIA_CATEGORY_FLATBED;
    }
    hr = flatbed->AddItemToFolder(rootItem_);
    flatbed->Release();
    if (FAILED(hr)) {
        logError("BuildItemTree", "Flatbed-Item konnte nicht in den Baum eingehangen werden");
        rootItem_->Release();
        rootItem_ = nullptr;
        return hr;
    }

    // Etappe 8c: Film-Item (WIA_CATEGORY_FILM) als zweites Kind der
    // Wurzel: Transparency-Quelle 55x125 mm mit WIA_IPS_FILM_SCAN_MODE.
    // Das Flatbed-Item bleibt erstes Kind (bestehende App-Reihenfolge).
    std::wstring filmFull = std::wstring(rootFullItemName) + L"\\Film";
    BYTE* filmContext = nullptr;
    IWiaDrvItem* film = nullptr;
    hr = wiasCreateDrvItem(flatbedFlags, const_cast<BSTR>(L"Film"),
                           const_cast<BSTR>(filmFull.c_str()),
                           static_cast<IWiaMiniDrv*>(this),
                           static_cast<LONG>(sizeof(SnapScanItemContext)), &filmContext, &film);
    if (FAILED(hr) || film == nullptr) {
        logError("BuildItemTree", "Film-Item konnte nicht erzeugt werden");
        rootItem_->Release();
        rootItem_ = nullptr;
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    if (filmContext != nullptr) {
        reinterpret_cast<SnapScanItemContext*>(filmContext)->guidItemCategory = WIA_CATEGORY_FILM;
    }
    hr = film->AddItemToFolder(rootItem_);
    film->Release();
    if (FAILED(hr)) {
        logError("BuildItemTree", "Film-Item konnte nicht in den Baum eingehangen werden");
        rootItem_->Release();
        rootItem_ = nullptr;
        return hr;
    }
    logInfo("BuildItemTree", "Item-Baum: Root + Flatbed + Film");
    return S_OK;
}

HRESULT CSnapScanWiaDriver::readItemCategory(BYTE* pWiasContext, GUID& category) {
    category = kNullGuid;
    HRESULT hr = wiasReadPropGuid(pWiasContext, WIA_IPA_ITEM_CATEGORY, &category, nullptr, TRUE);
    // Die Kategorie-Property wird erst in drvInitItemProperties selbst
    // definiert; beim allerersten Init-Aufruf existiert sie noch nicht
    // (Lesen schlaegt fehl). Massgeblich ist daher der private
    // Item-Kontext, den wir in buildItemTree gefuellt haben (wie im
    // Microsoft-Sample: Kategorie aus dem Driver-Item-Kontext).
    if (FAILED(hr) || category == kNullGuid) {
        IWiaDrvItem* drvItem = nullptr;
        if (SUCCEEDED(wiasGetDrvItem(pWiasContext, &drvItem)) && drvItem != nullptr) {
            BYTE* spec = nullptr;
            if (SUCCEEDED(drvItem->GetDeviceSpecContext(&spec)) && spec != nullptr) {
                category = reinterpret_cast<SnapScanItemContext*>(spec)->guidItemCategory;
                if (category != kNullGuid) {
                    hr = S_OK;
                }
            }
            drvItem->Release();
        }
    }
    return hr;
}

HRESULT CSnapScanWiaDriver::readSettings(BYTE* pWiasContext, WiaScanSettings& settings) {
    settings = WiaScanSettings{};
    struct LongProp {
        PROPID id;
        std::int32_t WiaScanSettings::*field;
    };
    const LongProp props[] = {
        {WIA_IPS_XRES, &WiaScanSettings::xRes},       {WIA_IPS_YRES, &WiaScanSettings::yRes},
        {WIA_IPS_XPOS, &WiaScanSettings::xPos},       {WIA_IPS_YPOS, &WiaScanSettings::yPos},
        {WIA_IPS_XEXTENT, &WiaScanSettings::xExtent}, {WIA_IPS_YEXTENT, &WiaScanSettings::yExtent},
        {WIA_IPS_CUR_INTENT, &WiaScanSettings::curIntent},
        {WIA_IPS_PREVIEW, &WiaScanSettings::preview},
        {WIA_IPS_BRIGHTNESS, &WiaScanSettings::brightness},
        {WIA_IPS_CONTRAST, &WiaScanSettings::contrast},
        {WIA_IPA_DEPTH, &WiaScanSettings::depth},
    };
    for (const LongProp& prop : props) {
        LONG value = 0;
        const HRESULT hr = wiasReadPropLong(pWiasContext, prop.id, &value, nullptr, TRUE);
        if (FAILED(hr)) {
            return hr;
        }
        settings.*(prop.field) = static_cast<std::int32_t>(value);
    }
    // Etappe 8c: Quelle aus der Item-Kategorie (Film-Item ->
    // Transparency). FILM_SCAN_MODE ist nur am Film-Item definiert;
    // am Flatbed-Item bleibt der Default (Slide) stehen, ein
    // Lesefehler dort ist kein Abbruchgrund.
    GUID category = kNullGuid;
    if (SUCCEEDED(readItemCategory(pWiasContext, category))) {
        settings.transparency = (category == WIA_CATEGORY_FILM);
    }
    if (settings.transparency) {
        LONG filmMode = kFilmColorSlide;
        if (SUCCEEDED(wiasReadPropLong(pWiasContext, WIA_IPS_FILM_SCAN_MODE, &filmMode, nullptr,
                                       TRUE))) {
            settings.filmScanMode = static_cast<std::int32_t>(filmMode);
        }
    }
    return S_OK;
}

HRESULT CSnapScanWiaDriver::refreshDerivedProperties(BYTE* pWiasContext) {
    WiaScanSettings settings;
    const HRESULT hr = readSettings(pWiasContext, settings);
    if (FAILED(hr)) {
        return hr;
    }
    const DerivedDimensions derived = deriveDimensions(settings);
    const bool colour = intentIsColour(settings.curIntent);
    HRESULT result = S_OK;
    const auto writeLong = [&](PROPID id, LONG value) {
        const HRESULT w = wiasWritePropLong(pWiasContext, id, value);
        if (FAILED(w)) {
            result = w;
        }
    };
    writeLong(WIA_IPA_DATATYPE, colour ? WIA_DATA_COLOR : WIA_DATA_GRAYSCALE);
    writeLong(WIA_IPA_CHANNELS_PER_PIXEL, static_cast<LONG>(derived.channelsPerPixel));
    writeLong(WIA_IPA_BITS_PER_CHANNEL, 8);
    writeLong(WIA_IPA_PIXELS_PER_LINE, static_cast<LONG>(derived.pixelsPerLine));
    writeLong(WIA_IPA_NUMBER_OF_LINES, static_cast<LONG>(derived.numberOfLines));
    writeLong(WIA_IPA_BYTES_PER_LINE, static_cast<LONG>(derived.bytesPerLine));
    writeLong(WIA_IPA_ITEM_SIZE, static_cast<LONG>(derived.itemSize));
    return result;
}

// ------------------------------------------------------------------
// Property-Initialisierung
// ------------------------------------------------------------------

HRESULT CSnapScanWiaDriver::initRootProperties(BYTE* pWiasContext) {
    SnapPropertyList list;
    HRESULT hr = list.Init(8);
    if (FAILED(hr)) {
        return hr;
    }
    int idx = -1;

    GUID rootCategory = WIA_CATEGORY_ROOT;
    hr = list.DefineProperty(&idx, WIA_IPA_ITEM_CATEGORY, const_cast<LPWSTR>(WIA_IPA_ITEM_CATEGORY_STR),
                             WIA_PROP_READ, WIA_PROP_NONE);
    if (SUCCEEDED(hr)) {
        hr = list.SetCurrentValue(idx, &rootCategory);
    }
    if (SUCCEEDED(hr)) {
        hr = list.DefineProperty(&idx, WIA_IPA_ACCESS_RIGHTS, const_cast<LPWSTR>(WIA_IPA_ACCESS_RIGHTS_STR),
                                 WIA_PROP_READ, WIA_PROP_FLAG);
    }
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, WIA_ITEM_READ, WIA_ITEM_READ,
                                 WIA_ITEM_READ | WIA_ITEM_WRITE | WIA_ITEM_CAN_BE_DELETED);
    }
    // Ehrlich: Flachbett + Film-TPA (Etappe 8c). Kein Feeder/Duplex/
    // Storage. FILM_TPA_READY folgt der Geraetepruefung des Backends;
    // ob die TPU im INQUIRY-HCFG (Bit 0x20) tatsaechlich vorhanden
    // ist, prueft die Engine erst beim Scan selbst.
    if (SUCCEEDED(hr)) {
        std::string detail;
        const bool present = backend().devicePresent(detail);
        defineLongNone(list, WIA_DPS_DOCUMENT_HANDLING_CAPABILITIES,
                       WIA_DPS_DOCUMENT_HANDLING_CAPABILITIES_STR, WIA_PROP_READ,
                       static_cast<LONG>(FLAT | FILM_TPA));
        defineLongNone(list, WIA_DPS_DOCUMENT_HANDLING_STATUS,
                       WIA_DPS_DOCUMENT_HANDLING_STATUS_STR, WIA_PROP_READ,
                       present ? (FLAT_READY | FILM_TPA_READY) : 0);
        // Transparenz-Adapter (WiaDef.h, DPS 3106/3107): statischer
        // Rahmen (der 2480-Halter hat ein festes Filmfenster; die
        // Auswahl erfolgt ueber das Scanrechteck am Film-Item).
        defineLongNone(list, WIA_DPS_TRANSPARENCY_CAPABILITIES,
                       WIA_DPS_TRANSPARENCY_CAPABILITIES_STR, WIA_PROP_READ,
                       static_cast<LONG>(TRANSPARENCY_STATIC_FRAME_SUPPORT));
        defineLongNone(list, WIA_DPS_TRANSPARENCY_STATUS,
                       WIA_DPS_TRANSPARENCY_STATUS_STR, WIA_PROP_READ,
                       present ? LIGHT_SOURCE_READY : 0);
    }
    if (SUCCEEDED(hr)) {
        // Papierquellen-Kapazität/-Seiten (Live-Verdacht .34, WFS):
        // WFS bricht bei der Quellen-Initialisierung nach den
        // Flatbed-Reads ab, ohne je CAPABILITIES/SELECT zu lesen.
        // Flachbett: ehrlich je eine Seite (kein Einzug).
        defineLongNone(list, WIA_DPS_DOCUMENT_HANDLING_CAPACITY,
                       WIA_DPS_DOCUMENT_HANDLING_CAPACITY_STR, WIA_PROP_READ, 1);
        defineLongNone(list, WIA_DPS_PAGES, WIA_DPS_PAGES_STR, WIA_PROP_READ, 1);
    }
    if (SUCCEEDED(hr)) {
        // WIA_DPS_SHOW_PREVIEW_CONTROL (3103) auch an der Wurzel
        // definieren (Live-Befund .33, WFS-Test D): WFS liest 3103
        // als eine der ersten Properties; war die Property nur am
        // Flatbed-Item (WIA_IPS_SHOW_PREVIEW_CONTROL, gleiche PID)
        // definiert, schlaegt ein Wurzel-Read im Dienst fehl.
        defineLongNone(list, WIA_DPS_SHOW_PREVIEW_CONTROL,
                       WIA_DPS_SHOW_PREVIEW_CONTROL_STR, WIA_PROP_READ,
                       static_cast<LONG>(WIA_SHOW_PREVIEW_CONTROL));
    }
    if (SUCCEEDED(hr)) {
        hr = list.DefineProperty(&idx, WIA_DPS_DOCUMENT_HANDLING_SELECT,
                                 const_cast<LPWSTR>(WIA_DPS_DOCUMENT_HANDLING_SELECT_STR), WIA_PROP_RW, WIA_PROP_FLAG);
    }
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, FLATBED, FLATBED, FLATBED);
    }
    if (SUCCEEDED(hr)) {
        BSTR version = SysAllocString(SNAPSCAN_PRODUCT_VERSION_W);
        if (version == nullptr) {
            return E_OUTOFMEMORY;
        }
        hr = list.DefineProperty(&idx, WIA_DPA_FIRMWARE_VERSION, const_cast<LPWSTR>(WIA_DPA_FIRMWARE_VERSION_STR),
                                 WIA_PROP_READ, WIA_PROP_NONE);
        if (SUCCEEDED(hr)) {
            hr = list.SetCurrentValue(idx, version);
        }
        SysFreeString(version);
    }
    if (FAILED(hr)) {
        char buffer[128];
        std::snprintf(buffer, sizeof(buffer), "Root-Property-Definition fehlgeschlagen, hr=0x%08lx",
                      static_cast<unsigned long>(hr));
        logError("InitRootProperties", buffer);
        return hr;
    }
    hr = list.SendToWia(pWiasContext);
    if (FAILED(hr)) {
        char buffer[128];
        std::snprintf(buffer, sizeof(buffer), "Root-SendToWia fehlgeschlagen, hr=0x%08lx",
                      static_cast<unsigned long>(hr));
        logError("InitRootProperties", buffer);
    } else {
        logInfo("InitRootProperties", "Root-Properties initialisiert");
    }
    return hr;
}

HRESULT CSnapScanWiaDriver::initFlatbedProperties(BYTE* pWiasContext) {
    return initScanItemProperties(pWiasContext, WIA_CATEGORY_FLATBED, kMaxScanWidthMm,
                                  kMaxScanHeightMm, false);
}

HRESULT CSnapScanWiaDriver::initFilmProperties(BYTE* pWiasContext) {
    return initScanItemProperties(pWiasContext, WIA_CATEGORY_FILM, kMaxTransparencyWidthMm,
                                  kMaxTransparencyHeightMm, true);
}

HRESULT CSnapScanWiaDriver::initScanItemProperties(BYTE* pWiasContext, const GUID& category,
                                                   double maxWidthMm, double maxHeightMm,
                                                   bool filmItem) {
    // Physische Maxima in 1/1000 Zoll fuer MAX_*_SIZE/PAGE_*; die
    // Scanrechteck-Properties (XPOS/XEXTENT/...) sind Pixel bei der
    // Default-Aufloesung 300 dpi (Live-Befund 2026-12-13, Test D).
    // Etappe 8c: Maxima je Item (Flatbed 216x297, Film 55x125 mm).
    const LONG maxX = static_cast<LONG>(maxExtent1000thInch(maxWidthMm));
    const LONG maxY = static_cast<LONG>(maxExtent1000thInch(maxHeightMm));
    const LONG maxXPixels = static_cast<LONG>(maxExtentPixels(maxWidthMm, 300));
    const LONG maxYPixels = static_cast<LONG>(maxExtentPixels(maxHeightMm, 300));
    const std::vector<std::uint32_t>& resolutions = supportedResolutionsDpi();

    WiaScanSettings defaults;
    defaults.xExtent = maxXPixels;
    defaults.yExtent = maxYPixels;
    defaults.curIntent = kIntentColour;
    defaults.depth = 24;
    const DerivedDimensions derived = deriveDimensions(defaults);

    SnapPropertyList list;
    HRESULT hr = list.Init(40);
    if (FAILED(hr)) {
        return hr;
    }
    int idx = -1;
    const auto define = [&](PROPID id, const wchar_t* name, ULONG access, ULONG subtype) {
        if (SUCCEEDED(hr)) {
            hr = list.DefineProperty(&idx, id, const_cast<LPWSTR>(name), access, subtype);
        }
        return idx;
    };

    // Kategorie/ Zugriffsrechte.
    GUID itemCategory = category;
    define(WIA_IPA_ITEM_CATEGORY, WIA_IPA_ITEM_CATEGORY_STR, WIA_PROP_READ, WIA_PROP_NONE);
    if (SUCCEEDED(hr)) hr = list.SetCurrentValue(idx, &itemCategory);
    define(WIA_IPA_ACCESS_RIGHTS, WIA_IPA_ACCESS_RIGHTS_STR, WIA_PROP_READ, WIA_PROP_FLAG);
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, WIA_ITEM_READ, WIA_ITEM_READ,
                                 WIA_ITEM_READ | WIA_ITEM_WRITE | WIA_ITEM_CAN_BE_DELETED);
    }

    // Optische Aufloesung (nur Anzeige; waehlbar ist die Liste unten).
    defineLongNone(list, WIA_IPS_OPTICAL_XRES, WIA_IPS_OPTICAL_XRES_STR, WIA_PROP_READ,
                   static_cast<LONG>(kOpticalResolutionDpi));
    defineLongNone(list, WIA_IPS_OPTICAL_YRES, WIA_IPS_OPTICAL_YRES_STR, WIA_PROP_READ,
                   static_cast<LONG>(kOpticalResolutionDpi));

    // Vorschau-Schalter (Engine scannt auch die "Vorschau" mit denselben
    // Parametern; der Unterschied ist ein WIA-Phasenkennzeichen).
    define(WIA_IPS_PREVIEW, WIA_IPS_PREVIEW_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG values[] = {WIA_FINAL_SCAN, WIA_PREVIEW_SCAN};
        hr = list.SetValidValues(idx, WIA_FINAL_SCAN, WIA_FINAL_SCAN, 2, values);
    }
    defineLongNone(list, WIA_IPS_SHOW_PREVIEW_CONTROL, WIA_IPS_SHOW_PREVIEW_CONTROL_STR,
                   WIA_PROP_READ, WIA_SHOW_PREVIEW_CONTROL);

    // Aufloesungen: Liste aus der Capability-Tabelle (Etappe 6, inkl. 2400).
    std::vector<LONG> dpiValues;
    for (std::uint32_t dpi : resolutions) {
        dpiValues.push_back(static_cast<LONG>(dpi));
    }
    define(WIA_IPS_XRES, WIA_IPS_XRES_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, 300, 300, static_cast<INT>(dpiValues.size()), dpiValues.data());
    }
    define(WIA_IPS_YRES, WIA_IPS_YRES_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, 300, 300, static_cast<INT>(dpiValues.size()), dpiValues.data());
    }

    // Scanrechteck in Pixeln @300 dpi (Default); wiasUpdateScanRect
    // rechnet Ranges und aktuelle Werte bei Aufloesungsaenderungen
    // auf die neue Aufloesung um (MS-Sample-Muster).
    define(WIA_IPS_XPOS, WIA_IPS_XPOS_STR, WIA_PROP_RW, WIA_PROP_RANGE);
    if (SUCCEEDED(hr)) hr = list.SetValidValues(idx, LONG(0), LONG(0), LONG(0), maxXPixels, LONG(1));
    define(WIA_IPS_YPOS, WIA_IPS_YPOS_STR, WIA_PROP_RW, WIA_PROP_RANGE);
    if (SUCCEEDED(hr)) hr = list.SetValidValues(idx, LONG(0), LONG(0), LONG(0), maxYPixels, LONG(1));
    define(WIA_IPS_XEXTENT, WIA_IPS_XEXTENT_STR, WIA_PROP_RW, WIA_PROP_RANGE);
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, maxXPixels, maxXPixels, LONG(1), maxXPixels, LONG(1));
    }
    define(WIA_IPS_YEXTENT, WIA_IPS_YEXTENT_STR, WIA_PROP_RW, WIA_PROP_RANGE);
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, maxYPixels, maxYPixels, LONG(1), maxYPixels, LONG(1));
    }
    defineLongNone(list, WIA_IPS_MAX_HORIZONTAL_SIZE, WIA_IPS_MAX_HORIZONTAL_SIZE_STR,
                   WIA_PROP_READ, maxX);
    defineLongNone(list, WIA_IPS_MAX_VERTICAL_SIZE, WIA_IPS_MAX_VERTICAL_SIZE_STR,
                   WIA_PROP_READ, maxY);
    // Mindestgroessen wie das MS-Sample am Flatbed-Item (Live-Befund
    // 2026-12-13, Test D): Range-Minimum der Extent-Properties.
    defineLongNone(list, WIA_IPS_MIN_HORIZONTAL_SIZE, WIA_IPS_MIN_HORIZONTAL_SIZE_STR,
                   WIA_PROP_READ, LONG(1));
    defineLongNone(list, WIA_IPS_MIN_VERTICAL_SIZE, WIA_IPS_MIN_VERTICAL_SIZE_STR,
                   WIA_PROP_READ, LONG(1));
    // Segmentation/Child-Creation wie das MS-Sample am Flatbed-Item
    // (Live-Befund 2026-12-13, Test D): Windows-Apps lesen diese
    // Properties bei der Papierquellen-/Dialog-Initialisierung.
    defineLongNone(list, WIA_IPS_SEGMENTATION, WIA_IPS_SEGMENTATION_STR,
                   WIA_PROP_READ, WIA_USE_SEGMENTATION_FILTER);
    defineLongNone(list, WIA_IPS_SUPPORTS_CHILD_ITEM_CREATION,
                   WIA_IPS_SUPPORTS_CHILD_ITEM_CREATION_STR, WIA_PROP_READ, TRUE);
    // Papiergroesse/Orientierung wie bei echten Flatbed-Treibern
    // (Live-Befund 2026-12-13, Test D): Windows Faxen und Scannen
    // bricht die Dialog-Initialisierung ohne diese Properties ab.
    // PAGE_SIZE ist nur lesend "Custom" (die Flaeche stellen Apps
    // ueber XEXTENT/YEXTENT ein); ORIENTATION bietet nur Portrait.
    define(WIA_IPS_PAGE_SIZE, WIA_IPS_PAGE_SIZE_STR, WIA_PROP_READ, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG pageSizes[] = {WIA_PAGE_CUSTOM};
        hr = list.SetValidValues(idx, WIA_PAGE_CUSTOM, WIA_PAGE_CUSTOM, 1, pageSizes);
    }
    defineLongNone(list, WIA_IPS_PAGE_WIDTH, WIA_IPS_PAGE_WIDTH_STR,
                   WIA_PROP_READ, maxX);
    defineLongNone(list, WIA_IPS_PAGE_HEIGHT, WIA_IPS_PAGE_HEIGHT_STR,
                   WIA_PROP_READ, maxY);
    define(WIA_IPS_ORIENTATION, WIA_IPS_ORIENTATION_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG orientations[] = {PORTRAIT};
        hr = list.SetValidValues(idx, PORTRAIT, PORTRAIT, 1, orientations);
    }
    // Rotation/Seiten wie im MS-Sample (Live-Verdacht .35, WFS):
    // WFS bricht nach DATATYPE-Read ab, ohne weitere Treiber-Calls;
    // fehlende Store-Properties laesst der Dienst ohne drvRead
    // fehlschlagen. Ehrlich: nur 0 Grad (Engine liefert aufrecht),
    // genau eine Seite je Flachbett-Scan.
    define(WIA_IPS_ROTATION, WIA_IPS_ROTATION_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG rotations[] = {0};
        hr = list.SetValidValues(idx, 0, 0, 1, rotations);
    }
    define(WIA_IPS_PAGES, WIA_IPS_PAGES_STR, WIA_PROP_RW, WIA_PROP_RANGE);
    if (SUCCEEDED(hr)) hr = list.SetValidValues(idx, LONG(1), LONG(1), LONG(1), LONG(1), LONG(1));
    // Papierquellen-Wahl auch am Flatbed-Item (3088), wie bei
    // OEM-Treibern; die Wurzel-Property (DPS) bleibt massgeblich.
    // Etappe 8c: Am Film-Item keine DOCUMENT_HANDLING_SELECT mit
    // FLATBED-Semantik; die Quelle ist die Item-Kategorie selbst.
    // Stattdessen WIA_IPS_FILM_SCAN_MODE (WiaDef.h: 0=Slide,
    // 1=Farbnegativ, 2=S/W-Negativ); Semantik/Prufung in
    // translateSettings (Farbnegativ nur mit Farb-Intent).
    if (!filmItem) {
        define(WIA_IPS_DOCUMENT_HANDLING_SELECT, WIA_IPS_DOCUMENT_HANDLING_SELECT_STR,
               WIA_PROP_RW, WIA_PROP_FLAG);
        if (SUCCEEDED(hr)) {
            hr = list.SetValidValues(idx, FLATBED, FLATBED, FLATBED);
        }
    } else {
        define(WIA_IPS_FILM_SCAN_MODE, WIA_IPS_FILM_SCAN_MODE_STR, WIA_PROP_RW, WIA_PROP_LIST);
        if (SUCCEEDED(hr)) {
            LONG filmModes[] = {WIA_FILM_COLOR_SLIDE, WIA_FILM_COLOR_NEGATIVE,
                                WIA_FILM_BW_NEGATIVE};
            hr = list.SetValidValues(idx, WIA_FILM_COLOR_SLIDE, WIA_FILM_COLOR_SLIDE, 3,
                                     filmModes);
        }
    }

    // Intent (Farbe/Grau; Text wird in der Validierung abgelehnt).
    define(WIA_IPS_CUR_INTENT, WIA_IPS_CUR_INTENT_STR, WIA_PROP_RW, WIA_PROP_FLAG);
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, WIA_INTENT_IMAGE_TYPE_COLOR, WIA_INTENT_IMAGE_TYPE_COLOR,
                                 WIA_INTENT_IMAGE_TYPE_MASK | WIA_INTENT_SIZE_MASK);
    }

    // Helligkeit/Kontrast: exakt die Engine-Grenzen (Gamma-Tabellen).
    define(WIA_IPS_BRIGHTNESS, WIA_IPS_BRIGHTNESS_STR, WIA_PROP_RW, WIA_PROP_RANGE);
    if (SUCCEEDED(hr)) hr = list.SetValidValues(idx, LONG(0), LONG(0), LONG(kMinBrightness), LONG(kMaxBrightness), LONG(1));
    define(WIA_IPS_CONTRAST, WIA_IPS_CONTRAST_STR, WIA_PROP_RW, WIA_PROP_RANGE);
    if (SUCCEEDED(hr)) hr = list.SetValidValues(idx, LONG(0), LONG(0), LONG(kMinContrast), LONG(kMaxContrast), LONG(1));

    // Datentyp/Tiefe/Kanaele (vom Intent abgeleitet, s. refreshDerived).
    // Live-Befund 2026-12-13 (WFS, .37): Windows Faxen und Scannen liest
    // WIA_IPA_DATATYPE (4103) ueber GetPropertyAttributes und akzeptiert
    // nur LIST/RANGE-Properties; unser frueheres READ/NONE liess die
    // Papierquellen-Initialisierung ohne weiteren Treiber-Call mit
    // E_INVALIDARG abbrechen. Ehrlich wie im MS-Sample: nur COLOR und
    // GRAYSCALE (kein Threshold/Dither/Raw; die Engine liefert 8 Bit je
    // Kanal). Ein expliziter Bildtyp-Intent hat Vorrang (s. Validate);
    // ohne ihn fuehrt ein DATATYPE-Write Intent/Tiefe nach.
    define(WIA_IPA_DATATYPE, WIA_IPA_DATATYPE_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG dataTypes[] = {WIA_DATA_COLOR, WIA_DATA_GRAYSCALE};
        hr = list.SetValidValues(idx, WIA_DATA_COLOR, WIA_DATA_COLOR, 2, dataTypes);
    }
    // Kompression: Die Engine liefert unkomprimierte BMP-Daten; WFS
    // schreibt bei der Formatwahl unbedingt 4107 (z. B. NONE bei BMP).
    // Ehrlich nur WIA_COMPRESSION_NONE (MS-Sample-Muster).
    define(WIA_IPA_COMPRESSION, WIA_IPA_COMPRESSION_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG compressions[] = {WIA_COMPRESSION_NONE};
        hr = list.SetValidValues(idx, WIA_COMPRESSION_NONE, WIA_COMPRESSION_NONE, 1, compressions);
    }
    define(WIA_IPA_DEPTH, WIA_IPA_DEPTH_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG depths[] = {24, 8};
        hr = list.SetValidValues(idx, 24, 24, 2, depths);
    }
    defineLongNone(list, WIA_IPA_CHANNELS_PER_PIXEL, WIA_IPA_CHANNELS_PER_PIXEL_STR,
                   WIA_PROP_READ, 3);
    defineLongNone(list, WIA_IPA_BITS_PER_CHANNEL, WIA_IPA_BITS_PER_CHANNEL_STR,
                   WIA_PROP_READ, 8);
    defineLongNone(list, WIA_IPS_PHOTOMETRIC_INTERP, WIA_IPS_PHOTOMETRIC_INTERP_STR,
                   WIA_PROP_READ, WIA_PHOTO_WHITE_0);

    // Bevorzugtes Format + Pufferdimension (Live-Befund 2026-12-13:
    // IWiaTransfer::Download endete mit E_INVALIDARG, ohne dass der
    // Dienst den Treiber erreichte; das MS-Sample definiert beide
    // Properties am Flatbed-Item, der Dienst liest sie in der
    // Transfer-Vorpruefung).
    GUID preferredFormat = WiaImgFmt_BMP;
    define(WIA_IPA_PREFERRED_FORMAT, WIA_IPA_PREFERRED_FORMAT_STR, WIA_PROP_READ,
           WIA_PROP_NONE);
    if (SUCCEEDED(hr)) {
        hr = list.SetCurrentValue(idx, &preferredFormat);
    }
    defineLongNone(list, WIA_IPA_BUFFER_SIZE, WIA_IPA_BUFFER_SIZE_STR, WIA_PROP_READ,
                   128 * 1024);

    // Format/TYMED (Live-Befund 2026-12-13): Der Dienst stellt in der
    // IWiaTransfer-Download-Vorpruefung FORMAT=MEMORYBMP +
    // TYMED_CALLBACK (128) am Item ein und validiert dieses Paar ueber
    // wiasUpdateValidFormat gegen drvGetWiaFormatInfo. Damit das Paar
    // (und BMP/TYMED_FILE fuer die App) gueltig ist, muessen beide
    // Formate und beide TYMED-Werte in den Listen stehen.
    GUID fmtBmp = WiaImgFmt_BMP;
    GUID fmtMem = WiaImgFmt_MEMORYBMP;
    GUID* fmtValues[] = {&fmtBmp, &fmtMem};
    define(WIA_IPA_FORMAT, WIA_IPA_FORMAT_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        hr = list.SetValidValues(idx, &fmtBmp, &fmtBmp, 2, fmtValues);
    }
    define(WIA_IPA_TYMED, WIA_IPA_TYMED_STR, WIA_PROP_RW, WIA_PROP_LIST);
    if (SUCCEEDED(hr)) {
        LONG tymeds[] = {TYMED_FILE, TYMED_CALLBACK};
        hr = list.SetValidValues(idx, TYMED_FILE, TYMED_FILE, 2, tymeds);
    }
    BSTR extension = SysAllocString(L"BMP");
    if (extension != nullptr) {
        define(WIA_IPA_FILENAME_EXTENSION, WIA_IPA_FILENAME_EXTENSION_STR, WIA_PROP_RW,
               WIA_PROP_NONE);
        if (SUCCEEDED(hr)) {
            hr = list.SetCurrentValue(idx, extension);
        }
        SysFreeString(extension);
    } else if (SUCCEEDED(hr)) {
        hr = E_OUTOFMEMORY;
    }

    // Abgeleitete Bildmasse (nur lesend, werden bei Reads neu berechnet).
    defineLongNone(list, WIA_IPA_PIXELS_PER_LINE, WIA_IPA_PIXELS_PER_LINE_STR, WIA_PROP_READ,
                   static_cast<LONG>(derived.pixelsPerLine));
    defineLongNone(list, WIA_IPA_NUMBER_OF_LINES, WIA_IPA_NUMBER_OF_LINES_STR, WIA_PROP_READ,
                   static_cast<LONG>(derived.numberOfLines));
    defineLongNone(list, WIA_IPA_BYTES_PER_LINE, WIA_IPA_BYTES_PER_LINE_STR, WIA_PROP_READ,
                   static_cast<LONG>(derived.bytesPerLine));
    defineLongNone(list, WIA_IPA_ITEM_SIZE, WIA_IPA_ITEM_SIZE_STR, WIA_PROP_READ,
                   static_cast<LONG>(derived.itemSize));

    if (FAILED(hr)) {
        logError("InitFlatbedProperties", "Property-Definition fehlgeschlagen");
        return hr;
    }
    hr = list.SendToWia(pWiasContext);
    if (FAILED(hr)) {
        logError("InitFlatbedProperties", "SendToWia fehlgeschlagen");
    } else {
        logInfo("InitFlatbedProperties", "Flatbed-Properties initialisiert");
    }
    return hr;
}

// ------------------------------------------------------------------
// IWiaMiniDrv: Lebenszyklus und Sperren
// ------------------------------------------------------------------

STDMETHODIMP CSnapScanWiaDriver::drvInitializeWia(BYTE* pWiasContext, LONG lFlags,
                                                  BSTR bstrDeviceID, BSTR bstrRootFullItemName,
                                                  IUnknown* pStiDevice, IUnknown* pIUnknownOuter,
                                                  IWiaDrvItem** ppIDrvItemRoot,
                                                  IUnknown** ppIUnknownInner, LONG* plDevErrVal) {
    (void)lFlags;
    (void)pIUnknownOuter;
    return guarded("drvInitializeWia", plDevErrVal, [&] {
        if (pWiasContext == nullptr || ppIDrvItemRoot == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        *plDevErrVal = 0;
        *ppIDrvItemRoot = nullptr;
        if (ppIUnknownInner != nullptr) {
            *ppIUnknownInner = nullptr;
        }
        // Zustands-Diagnose (Live-Befund 2026-12-13, Test D): Seit der
        // Paint-Sitzung vom 11:48 brach der Dienst jeden neuen
        // CreateDevice-Versuch direkt nach erfolgreichem
        // drvInitializeWia ab (0x80004003 beim Client), ohne
        // drvInitItemProperties aufzurufen. Diese Zeilen machen
        // Client-Zaehler, Baum-Wiederverwendung und IStiDevice-Quelle
        // pro Initialize sichtbar.
        long clientsBefore = 0;
        bool treePresentBefore = false;
        bool stiRefreshed = false;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            clientsBefore = clientsConnected_;
            treePresentBefore = rootItem_ != nullptr;
            if (deviceId_ == nullptr && bstrDeviceID != nullptr) {
                deviceId_ = SysAllocString(bstrDeviceID);
            }
            if (rootFullItemName_ == nullptr && bstrRootFullItemName != nullptr) {
                rootFullItemName_ = SysAllocString(bstrRootFullItemName);
            }
            if (rootFullItemName_ == nullptr) {
                return E_INVALIDARG;
            }
            // STI-Geraeteobjekt des aktuellen Clients uebernehmen.
            // Bis .28 wurde es nur beim allerersten Initialize gesetzt
            // und fuer immer behalten; drvLock/UnLock liefen dann ueber
            // ein moeglicherweise veraltetes Geraeteobjekt, waehrend der
            // Dienst das aktuelle sperrt/entsperrt. Jetzt pro Client
            // aktualisieren (QI-AddRef wird bei Gleichheit sofort
            // zurueckgegeben, sonst uebernimmt unsere Freigabe die neue
            // Referenz und die alte wird freigegeben).
            if (pStiDevice != nullptr) {
                void* stiDevicePtr = nullptr;
                if (SUCCEEDED(pStiDevice->QueryInterface(IID_IStiDevice, &stiDevicePtr))) {
                    auto* fresh = static_cast<IStiDevice*>(stiDevicePtr);
                    if (fresh != stiDevice_) {
                        if (stiDevice_ != nullptr) {
                            stiDevice_->Release();
                        }
                        stiDevice_ = fresh;
                        stiRefreshed = true;
                    } else {
                        fresh->Release(); // gleiche Instanz: QI-Ref ausgleichen
                    }
                }
            }
        }
        const HRESULT hr = buildItemTree(rootFullItemName_);
        if (FAILED(hr)) {
            *plDevErrVal = WIA_ERROR_GENERAL_ERROR;
            return hr;
        }
        // Wie im Microsoft-Sample: Die Erzeugungs-Referenz des
        // Wurzel-Items geht an den Dienst (kein zusaetzliches AddRef);
        // unser Zeiger ist geborgt, bis drvUnInitializeWia den Baum
        // zerlegt (UnlinkItemTree + Release).
        *ppIDrvItemRoot = rootItem_;
        long clientsAfter = 0;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            clientsAfter = ++clientsConnected_;
        }
        {
            char buffer[384];
            std::snprintf(buffer, sizeof(buffer),
                          "Geraet: %s clients=%ld->%ld tree=%s stiDevice=%s rootItem=%p stiDevicePtr=%p",
                          narrow(bstrDeviceID).c_str(), clientsBefore, clientsAfter,
                          treePresentBefore ? "wiederverwendet" : "neu aufgebaut",
                          stiRefreshed ? "aktualisiert" : "unveraendert",
                          static_cast<void*>(rootItem_),
                          static_cast<void*>(stiDevice_));
            logInfo("drvInitializeWia", buffer);
        }
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvUnInitializeWia(BYTE* pWiasContext) {
    (void)pWiasContext;
    return guarded("drvUnInitializeWia", nullptr, [&] {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (clientsConnected_ > 0) {
            --clientsConnected_;
        }
        const long clients = clientsConnected_;
        // Baum nur zerlegen, wenn der letzte Client getrennt ist
        // (Microsoft-Doku "How the Application Releases the WIA
        // Device" und ProdScan-Sample: Ressourcen erst bei
        // Client-Zaehler==0 freigeben; UnlinkItemTree invalidiert
        // den Baum beim Dienst, WiaItemTypeDisconnected markiert
        // das Geraet als disconnected). Das fruehere Zerlegen bei
        // jedem UnInitialize (.30) loeste zwar einen Wedge nach
        // geleaktem Testclient-Zaehler, invalidierte aber den Baum,
        // solange Paint noch eine eigene Verbindung haelt
        // (clients>0) - Paint zeigte dann beim X-Schliessen des
        // Scanfensters ohne Scan einen Uebertragungsfehler, ohne
        // dass ein weiterer Treiber-Call folgte (Live-Befund
        // 2026-12-14, .38). Bleibt clients>0, bleibt der Baum
        // bestehen und wird vom naechsten Initialize wieder
        // ausgegeben (ProdScan-Muster, ohne AddRef wie .29).
        // DeviceId/RootName bleiben wie im Sample bis zum
        // Destruktor erhalten.
        bool treeDestroyed = false;
        HRESULT unlinkHr = S_OK;
        if (clients == 0 && rootItem_ != nullptr) {
            unlinkHr = rootItem_->UnlinkItemTree(WiaItemTypeDisconnected);
            rootItem_->Release();
            rootItem_ = nullptr;
            treeDestroyed = true;
        }
        // stiDevice_ bewusst NICHT freigeben (Microsoft-Sample ebenso):
        // Der Dienst ruft unmittelbar nach drvUnInitializeWia noch
        // drvUnLockWiaDevice auf; liefe die Weiterleitung ins Leere
        // (ptr=0, Live-Befund 2026-12-13), bliebe das Geraet aus
        // Dienst-Sicht gesperrt und Paint meldete beim blossen
        // Schliessen des Scanfensters einen Uebertragungsfehler.
        // Freigabe erfolgt bei Aktualisierung in drvInitializeWia und
        // im Destruktor.
        {
            char buffer[192];
            std::snprintf(buffer, sizeof(buffer),
                          "Client getrennt, clients=%ld tree=%s stiDevice=behalten unlinkHr=0x%08lx stiPtr=%p",
                          clients,
                          treeDestroyed ? "zerlegt" : (clients > 0 ? "behalten(clients>0)" : "war-leer"),
                          static_cast<unsigned long>(unlinkHr),
                          static_cast<void*>(stiDevice_));
            logInfo("drvUnInitializeWia", buffer);
        }
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvLockWiaDevice(BYTE* pWiasContext, LONG lFlags,
                                                   LONG* plDevErrVal) {
    (void)pWiasContext;
    (void)lFlags;
    return guarded("drvLockWiaDevice", plDevErrVal, [&] {
        if (plDevErrVal == nullptr) {
            return E_POINTER;
        }
        *plDevErrVal = 0;
        // Wie im Microsoft-Sample: Die Ausnahme-Sperre des Geraets
        // verwaltet der STI-Dienst ueber das STI-Geraeteobjekt
        // (IStiDevice::LockDevice mit Timeout). Ein eigenes
        // Lock-Flag im Treiber kollidierte mit der STI-Sperre des
        // oeffnenden Clients (DEVICE_LOCKED bei CreateDevice,
        // hardware-live beobachtet 2026-12-13).
        HRESULT hr = S_OK;
        void* stiPtr = nullptr;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            stiPtr = static_cast<void*>(stiDevice_);
            if (stiDevice_ != nullptr) {
                hr = stiDevice_->LockDevice(1000);
            }
        }
        char buffer[128];
        std::snprintf(buffer, sizeof(buffer),
                      "an IStiDevice weitergeleitet, hr=0x%08lx ptr=%p",
                      static_cast<unsigned long>(hr), stiPtr);
        logInfo("drvLockWiaDevice", buffer);
        return hr;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvUnLockWiaDevice(BYTE* pWiasContext, LONG lFlags,
                                                     LONG* plDevErrVal) {
    (void)pWiasContext;
    (void)lFlags;
    return guarded("drvUnLockWiaDevice", plDevErrVal, [&] {
        if (plDevErrVal == nullptr) {
            return E_POINTER;
        }
        *plDevErrVal = 0;
        HRESULT hr = S_OK;
        void* stiPtr = nullptr;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            stiPtr = static_cast<void*>(stiDevice_);
            if (stiDevice_ != nullptr) {
                hr = stiDevice_->UnLockDevice();
            }
        }
        char buffer[128];
        std::snprintf(buffer, sizeof(buffer),
                      "an IStiDevice weitergeleitet, hr=0x%08lx ptr=%p",
                      static_cast<unsigned long>(hr), stiPtr);
        logInfo("drvUnLockWiaDevice", buffer);
        return hr;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvAnalyzeItem(BYTE* pWiasContext, LONG lFlags,
                                                 LONG* plDevErrVal) {
    (void)pWiasContext;
    (void)lFlags;
    return guarded("drvAnalyzeItem", plDevErrVal, [&] {
        if (plDevErrVal == nullptr) {
            return E_POINTER;
        }
        std::string detail;
        const bool present = backend().devicePresent(detail);
        if (present) {
            *plDevErrVal = 0;
            lastErrorKind_ = WiaErrorKind::None;
            logInfo("drvAnalyzeItem", "Geraet vorhanden (S_OK)");
            return S_OK;
        }
        *plDevErrVal = WIA_ERROR_OFFLINE;
        lastErrorKind_ = WiaErrorKind::Offline;
        lastError_ = static_cast<DWORD>(*plDevErrVal);
        lastErrorText_ = detail;
        logWarn("drvAnalyzeItem", detail);
        return WIA_ERROR_OFFLINE;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvNotifyPnpEvent(const GUID* pEventGUID, BSTR bstrDeviceID,
                                                    ULONG ulReserved) {
    (void)ulReserved;
    logInfo("drvNotifyPnpEvent", "Ereignis " +
                                      (pEventGUID != nullptr ? guidToString(*pEventGUID)
                                                             : std::string("<null>")) +
                                      " Geraet " + narrow(bstrDeviceID));
    return S_OK;
}

// ------------------------------------------------------------------
// IWiaMiniDrv: Properties
// ------------------------------------------------------------------

STDMETHODIMP CSnapScanWiaDriver::drvInitItemProperties(BYTE* pWiasContext, LONG lFlags,
                                                       LONG* plDevErrVal) {
    (void)lFlags;
    return guarded("drvInitItemProperties", plDevErrVal, [&] {
        if (pWiasContext == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        *plDevErrVal = 0;
        LONG itemFlags = 0;
        HRESULT hr = wiasReadPropLong(pWiasContext, WIA_IPA_ITEM_FLAGS, &itemFlags, nullptr, TRUE);
        if (FAILED(hr)) {
            *plDevErrVal = WIA_ERROR_GENERAL_ERROR;
            return hr;
        }
        logInfo("drvInitItemProperties", "Eintrag itemFlags=0x" +
                                             [&] {
                                                 char b[16];
                                                 std::snprintf(b, sizeof(b), "%lx",
                                                               static_cast<unsigned long>(itemFlags));
                                                 return std::string(b);
                                             }());
        if ((itemFlags & WiaItemTypeRoot) != 0) {
            hr = initRootProperties(pWiasContext);
        } else {
            GUID category = kNullGuid;
            hr = readItemCategory(pWiasContext, category);
            if (FAILED(hr)) {
                *plDevErrVal = WIA_ERROR_GENERAL_ERROR;
                return hr;
            }
            if (category == WIA_CATEGORY_FLATBED || category == WIA_CATEGORY_FILM) {
                // Keine anwendungs-erzeugten Ordner unter Scan-Items.
                if ((itemFlags & WiaItemTypeGenerated) != 0 &&
                    (itemFlags & WiaItemTypeFolder) != 0) {
                    *plDevErrVal = WIA_ERROR_INVALID_COMMAND;
                    return E_INVALIDARG;
                }
                hr = (category == WIA_CATEGORY_FILM)
                         ? initFilmProperties(pWiasContext)
                         : initFlatbedProperties(pWiasContext);
            } else {
                // Unbekannte Kategorie: keine Properties (App-Items).
                hr = S_OK;
            }
        }
        if (FAILED(hr)) {
            *plDevErrVal = (hr == E_INVALIDARG) ? WIA_ERROR_INVALID_COMMAND
                                                : WIA_ERROR_GENERAL_ERROR;
        }
        {
            char buffer[192];
            std::snprintf(buffer, sizeof(buffer),
                          "Ergebnis hr=0x%08lx plDevErrVal=0x%lx itemFlags=0x%lx",
                          static_cast<unsigned long>(hr), static_cast<unsigned long>(*plDevErrVal),
                          static_cast<unsigned long>(itemFlags));
            logInfo("drvInitItemProperties", buffer);
        }
        return hr;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvValidateItemProperties(BYTE* pWiasContext, LONG lFlags,
                                                           ULONG nPropSpec,
                                                           const PROPSPEC* pPropSpec,
                                                           LONG* plDevErrVal) {
    (void)lFlags;
    return guarded("drvValidateItemProperties", plDevErrVal, [&] {
        if (pWiasContext == nullptr || pPropSpec == nullptr || plDevErrVal == nullptr ||
            nPropSpec == 0) {
            return E_INVALIDARG;
        }
        *plDevErrVal = 0;
        LONG itemFlags = 0;
        HRESULT hr = wiasReadPropLong(pWiasContext, WIA_IPA_ITEM_FLAGS, &itemFlags, nullptr, TRUE);
        if (FAILED(hr)) {
            *plDevErrVal = WIA_ERROR_GENERAL_ERROR;
            return hr;
        }
        // Diagnose (Live-Debug 2026-12-13): Prop-IDs im Log sichtbar
        // machen, damit eine Ablehnung in der Transfer-Vorpruefung
        // des Dienstes einer Property zugeordnet werden kann.
        {
            std::string detail = "Eintrag nPropSpec=" + std::to_string(nPropSpec) + " pids=[";
            for (ULONG i = 0; i < nPropSpec; ++i) {
                char pid[16];
                std::snprintf(pid, sizeof(pid), "%s%lu", i == 0 ? "" : ",",
                              static_cast<unsigned long>(pPropSpec[i].propid));
                detail += pid;
            }
            detail += "]";
            logInfo("drvValidateItemProperties", detail);
        }
        if ((itemFlags & WiaItemTypeRoot) != 0) {
            return S_OK; // Wurzel: keine abhaengige Semantik zu pruefen
        }

        WIA_PROPERTY_CONTEXT propContext{};
        hr = wiasCreatePropContext(nPropSpec, const_cast<PROPSPEC*>(pPropSpec), 0, nullptr,
                                   &propContext);
        if (FAILED(hr)) {
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer),
                          "wiasCreatePropContext fehlgeschlagen, hr=0x%08lx",
                          static_cast<unsigned long>(hr));
            logWarn("drvValidateItemProperties", buffer);
            *plDevErrVal = WIA_ERROR_INVALID_COMMAND;
            return hr;
        }

        // Etappe 8c: Maxima je Item-Kategorie (Film 55x125 mm).
        GUID itemCategory = kNullGuid;
        const bool isFilmItem =
            SUCCEEDED(readItemCategory(pWiasContext, itemCategory)) &&
            itemCategory == WIA_CATEGORY_FILM;
        const LONG maxX = static_cast<LONG>(
            maxExtent1000thInch(isFilmItem ? kMaxTransparencyWidthMm : kMaxScanWidthMm));
        const LONG maxY = static_cast<LONG>(
            maxExtent1000thInch(isFilmItem ? kMaxTransparencyHeightMm : kMaxScanHeightMm));

        // Einstiegs-Diagnose (Live-Befund 2026-12-13, Test D): je
        // Batch-Property HRESULT/BChanged/Current der Changed-Abfrage
        // plus die Long-Werte mit beiden Read-Varianten loggen, bevor
        // wiasUpdateValidFormat/wiasUpdateScanRect den Kontext veraendern.
        // Damit laesst sich die Ablehnung durch die Dienst-
        // Attributpruefung (wiasValidateItemProperties) einem konkreten
        // vorgeschlagenen Wert zuordnen.
        {
            std::string detail = "entryDiag:";
            for (ULONG i = 0; i < nPropSpec && i < 16; ++i) {
                const PROPID id = pPropSpec[i].propid;
                WIAS_CHANGED_VALUE_INFO chg{};
                const HRESULT hrChg =
                    wiasGetChangedValueLong(pWiasContext, &propContext, FALSE, id, &chg);
                LONG readTrue = -1, readFalse = -1;
                const HRESULT hrT = wiasReadPropLong(pWiasContext, id, &readTrue, nullptr, TRUE);
                const HRESULT hrF = wiasReadPropLong(pWiasContext, id, &readFalse, nullptr, FALSE);
                char part[160];
                std::snprintf(part, sizeof(part),
                              " pid=%lu hrChg=0x%08lx chg=%d cur=%ld rdT=%ld(0x%08lx) rdF=%ld(0x%08lx)",
                              static_cast<unsigned long>(id),
                              static_cast<unsigned long>(hrChg), chg.bChanged ? 1 : 0,
                              static_cast<long>(chg.Current.lVal),
                              static_cast<long>(readTrue),
                              static_cast<unsigned long>(hrT),
                              static_cast<long>(readFalse),
                              static_cast<unsigned long>(hrF));
                detail += part;
            }
            logInfo("drvValidateItemProperties", detail);
        }

        // Diagnose (Live-Debug 2026-12-13): aktuelle und vorgeschlagene
        // FORMAT/TYMED-Werte, wenn der Batch sie enthaelt.
        {
            bool hasFormat = false;
            bool hasTymed = false;
            bool hasExtent = false;
            for (ULONG i = 0; i < nPropSpec; ++i) {
                if (pPropSpec[i].propid == WIA_IPA_FORMAT) hasFormat = true;
                if (pPropSpec[i].propid == WIA_IPA_TYMED) hasTymed = true;
                if (pPropSpec[i].propid == WIA_IPS_XEXTENT ||
                    pPropSpec[i].propid == WIA_IPS_YEXTENT ||
                    pPropSpec[i].propid == WIA_IPS_XPOS ||
                    pPropSpec[i].propid == WIA_IPS_YPOS) {
                    hasExtent = true;
                }
            }
            if (hasFormat || hasTymed || hasExtent) {
                GUID curFormat{};
                LONG curTymed = -1;
                const HRESULT hrCurFmt = wiasReadPropGuid(pWiasContext, WIA_IPA_FORMAT,
                                                          &curFormat, nullptr, FALSE);
                const HRESULT hrCurTym =
                    wiasReadPropLong(pWiasContext, WIA_IPA_TYMED, &curTymed, nullptr, FALSE);
                std::string detail = "Diag curFmt=";
                detail += SUCCEEDED(hrCurFmt) ? guidToString(curFormat) : "?";
                detail += " curTymed=" +
                          std::to_string(SUCCEEDED(hrCurTym) ? curTymed : -1);
                WIAS_CHANGED_VALUE_INFO chgFmt{};
                if (SUCCEEDED(wiasGetChangedValueGuid(pWiasContext, &propContext, FALSE,
                                                      WIA_IPA_FORMAT, &chgFmt)) &&
                    chgFmt.bChanged) {
                    detail += " chgFmt=" + guidToString(chgFmt.Current.guidVal);
                }
                WIAS_CHANGED_VALUE_INFO chgTym{};
                if (SUCCEEDED(wiasGetChangedValueLong(pWiasContext, &propContext, FALSE,
                                                      WIA_IPA_TYMED, &chgTym)) &&
                    chgTym.bChanged) {
                    detail += " chgTymed=" + std::to_string(chgTym.Current.lVal);
                }
                LONG xPos = -1, xExt = -1;
                wiasReadPropLong(pWiasContext, WIA_IPS_XPOS, &xPos, nullptr, FALSE);
                wiasReadPropLong(pWiasContext, WIA_IPS_XEXTENT, &xExt, nullptr, FALSE);
                detail += " xPos=" + std::to_string(xPos) + " xExt=" + std::to_string(xExt) +
                          " maxX=" + std::to_string(maxX) + " maxY=" + std::to_string(maxY);
                // Vorgeschlagene Rechteck-Werte (A4-Diagnose 2026-12-13).
                const auto appendChanged = [&](PROPID id, const char* label) {
                    WIAS_CHANGED_VALUE_INFO chg{};
                    if (SUCCEEDED(wiasGetChangedValueLong(pWiasContext, &propContext, FALSE,
                                                          id, &chg)) &&
                        chg.bChanged) {
                        detail += label;
                        detail += std::to_string(chg.Current.lVal);
                    }
                };
                appendChanged(WIA_IPS_XPOS, " chgXPos=");
                appendChanged(WIA_IPS_YPOS, " chgYPos=");
                appendChanged(WIA_IPS_XEXTENT, " chgXExt=");
                appendChanged(WIA_IPS_YEXTENT, " chgYExt=");
                logInfo("drvValidateItemProperties", detail);
            }
        }

        // MS-Sample-Muster: wiasUpdateValidFormat und danach immer
        // wiasUpdateScanRect mit den physischen Maxima in 1/1000 Zoll.
        // Die Funktion haelt die Pixel-Ranges/-Werte von
        // XPOS/XEXTENT/... bei Aufloesungsaenderungen konsistent.
        // Die Provisorien .25/.26 (Gating) waren eine Fehldeutung:
        // Ursache der Paint-Ablehnungen war die falsche Einheit
        // (Extents als 1/1000 Zoll statt Pixel, Live-Befund 2026-12-13).
        hr = wiasUpdateValidFormat(pWiasContext, &propContext, static_cast<IWiaMiniDrv*>(this));
        if (FAILED(hr)) {
            char buffer[160];
            std::snprintf(buffer, sizeof(buffer),
                          "Stufe wiasUpdateValidFormat fehlgeschlagen, hr=0x%08lx",
                          static_cast<unsigned long>(hr));
            logWarn("drvValidateItemProperties", buffer);
        }
        if (SUCCEEDED(hr)) {
            // +kExtentTolerance1000th: Die aus dem abgerundeten
            // MAX_*_SIZE (8503) abgeleitete Pixel-Range waere bei
            // 300 dpi nur 2550, obwohl 216 mm direkt 2551 px sind und
            // Paint gerundet 2551 vorschlaegt (Live-Befund 2026-12-13:
            // Restore-/Scan-Batch scheiterte an genau diesem Pixel).
            // Die +2/1000 Zoll erzeugen die Range 2551x3508 @300 dpi;
            // translateSettings klemmt die mm-Grenze weiterhin strikt.
            hr = wiasUpdateScanRect(
                pWiasContext, &propContext,
                static_cast<LONG>(maxX + kExtentTolerance1000th),
                static_cast<LONG>(maxY + kExtentTolerance1000th));
            if (FAILED(hr)) {
                char buffer[160];
                std::snprintf(buffer, sizeof(buffer),
                              "Stufe wiasUpdateScanRect fehlgeschlagen, hr=0x%08lx",
                              static_cast<unsigned long>(hr));
                logWarn("drvValidateItemProperties", buffer);
            }
        }

        // Semantische Pruefung der vorgeschlagenen Kombination: aktuelle
        // Werte plus die in diesem Batch geaenderten Long-Properties.
        bool semanticOk = true;
        std::string semanticError;
        if (SUCCEEDED(hr)) {
            WiaScanSettings settings;
            if (SUCCEEDED(readSettings(pWiasContext, settings))) {
                bool intentChanged = false;
                bool dataTypeChanged = false;
                LONG dataTypeValue = WIA_DATA_COLOR;
                bool depthChanged = false;
                bool xResChanged = false;
                bool yResChanged = false;
                for (ULONG i = 0; i < nPropSpec; ++i) {
                    const PROPID id = pPropSpec[i].propid;
                    WIAS_CHANGED_VALUE_INFO info{};
                    if (FAILED(wiasGetChangedValueLong(pWiasContext, &propContext, FALSE, id, &info)) ||
                        !info.bChanged) {
                        continue;
                    }
                    const LONG v = info.Current.lVal;
                    switch (id) {
                        case WIA_IPS_XRES: settings.xRes = v; xResChanged = true; break;
                        case WIA_IPS_YRES: settings.yRes = v; yResChanged = true; break;
                        case WIA_IPS_XPOS: settings.xPos = v; break;
                        case WIA_IPS_YPOS: settings.yPos = v; break;
                        case WIA_IPS_XEXTENT: settings.xExtent = v; break;
                        case WIA_IPS_YEXTENT: settings.yExtent = v; break;
                        case WIA_IPS_CUR_INTENT: settings.curIntent = v; intentChanged = true; break;
                        case WIA_IPS_PREVIEW: settings.preview = v; break;
                        case WIA_IPS_BRIGHTNESS: settings.brightness = v; break;
                        case WIA_IPS_CONTRAST: settings.contrast = v; break;
                        case WIA_IPA_DEPTH: settings.depth = v; depthChanged = true; break;
                        case WIA_IPA_DATATYPE: dataTypeValue = v; dataTypeChanged = true; break;
                        case WIA_IPS_FILM_SCAN_MODE: settings.filmScanMode = v; break;
                        default: break;
                    }
                }
                // Apps stellen Intent und Tiefe oft in getrennten Batches ein;
                // bei Intentwechsel korrigiert drvWriteItemProperties die Tiefe.
                if (intentChanged) {
                    const bool colour = intentIsColour(settings.curIntent);
                    settings.depth = colour ? 24 : 8;
                }
                // DATATYPE (4103) wie im ProdScan-Sample mit dem Intent
                // abstimmen (Live-Befund .37, WFS): Ein expliziter
                // Bildtyp-Intent im selben Batch hat Vorrang; sonst fuehrt
                // ein DATATYPE-Write Intent/Tiefe nach (nur COLOR/GRAYSCALE
                // sind definierbar). Die Synchronisation wird erst nach
                // erfolgreicher Uebersetzung in den Store geschrieben,
                // damit drvWriteItemProperties einen konsistenten Zustand
                // sieht und refreshDerivedProperties den DATATYPE nicht
                // gegen einen noch alten Intent zuruecksetzt.
                bool dataTypeSync = false;
                std::int32_t syncIntent = settings.curIntent;
                std::int32_t syncDepth = settings.depth;
                const bool explicitImageIntentChanged =
                    intentChanged && (settings.curIntent & WIA_INTENT_IMAGE_TYPE_MASK) != 0;
                if (dataTypeChanged && !explicitImageIntentChanged) {
                    if (dataTypeValue != WIA_DATA_COLOR && dataTypeValue != WIA_DATA_GRAYSCALE) {
                        semanticOk = false;
                        semanticError = "WIA_IPA_DATATYPE wird nicht unterstuetzt (nur COLOR/GRAYSCALE)";
                    } else {
                        const bool datatypeColour = dataTypeValue == WIA_DATA_COLOR;
                        const std::int32_t expectedDepth = datatypeColour ? 24 : 8;
                        if (depthChanged && settings.depth != expectedDepth) {
                            semanticOk = false;
                            semanticError =
                                "WIA_IPA_DATATYPE und WIA_IPA_DEPTH widersprechen sich";
                        } else {
                            const std::int32_t datatypeIntent =
                                datatypeColour ? kIntentColour : kIntentGreyscale;
                            settings.curIntent =
                                static_cast<std::int32_t>(
                                    (settings.curIntent & ~WIA_INTENT_IMAGE_TYPE_MASK) |
                                    datatypeIntent);
                            settings.depth = expectedDepth;
                            dataTypeSync = true;
                            syncIntent = settings.curIntent;
                            syncDepth = expectedDepth;
                        }
                    }
                }
                // Apps stellen XRES/YRES ebenfalls oft in getrennten
                // Batches ein (Live-Befund 2026-12-13, Test D: Paint-
                // Vorschau schrieb nur XRES und wurde mit
                // "xRes != yRes" abgelehnt). Fuer die Validierung die
                // andere Achse auf den neuen Wert spiegeln; dabei die
                // Pixelwerte der unveraenderten Achse auf die neue
                // Aufloesung umrechnen (gleiche physische Groesse),
                // weil XEXTENT/YPOS Pixel- und keine Zollmasse sind.
                // drvWriteItemProperties korrigiert den echten Wert.
                if (xResChanged != yResChanged) {
                    const auto scalePixels = [](std::int32_t pixels, std::int32_t oldDpi,
                                                std::int32_t newDpi) {
                        if (oldDpi <= 0 || newDpi <= 0) return pixels;
                        const std::int64_t scaled =
                            static_cast<std::int64_t>(pixels) * newDpi / oldDpi;
                        return static_cast<std::int32_t>(scaled);
                    };
                    if (xResChanged) {
                        const std::int32_t oldYRes = settings.yRes;
                        settings.yPos = scalePixels(settings.yPos, oldYRes, settings.xRes);
                        settings.yExtent = scalePixels(settings.yExtent, oldYRes, settings.xRes);
                        settings.yRes = settings.xRes;
                    } else {
                        const std::int32_t oldXRes = settings.xRes;
                        settings.xPos = scalePixels(settings.xPos, oldXRes, settings.yRes);
                        settings.xExtent = scalePixels(settings.xExtent, oldXRes, settings.yRes);
                        settings.xRes = settings.yRes;
                    }
                }
                if (xResChanged || yResChanged) {
                    char buffer[224];
                    std::snprintf(buffer, sizeof(buffer),
                                  "resDiag xRes=%ld yRes=%ld xChanged=%d yChanged=%d xExt=%ld yExt=%ld xPos=%ld yPos=%ld",
                                  static_cast<long>(settings.xRes),
                                  static_cast<long>(settings.yRes),
                                  xResChanged ? 1 : 0, yResChanged ? 1 : 0,
                                  static_cast<long>(settings.xExtent),
                                  static_cast<long>(settings.yExtent),
                                  static_cast<long>(settings.xPos),
                                  static_cast<long>(settings.yPos));
                    logInfo("drvValidateItemProperties", buffer);
                }
                // Diagnose (Live-Befund 2026-12-13, Test D): Windows-Apps
                // schrieben CUR_INTENT in eigenen Batches und wurden
                // abgelehnt; der vorgeschlagene Wert fehlte im Log.
                {
                    bool intentInBatch = false;
                    for (ULONG i = 0; i < nPropSpec; ++i) {
                        if (pPropSpec[i].propid == WIA_IPS_CUR_INTENT) intentInBatch = true;
                    }
                    if (intentInBatch) {
                        char buffer[160];
                        std::snprintf(buffer, sizeof(buffer),
                                      "intentDiag curIntent=0x%lx depth=%ld changed=%d",
                                      static_cast<unsigned long>(settings.curIntent),
                                      static_cast<long>(settings.depth),
                                      intentChanged ? 1 : 0);
                        logInfo("drvValidateItemProperties", buffer);
                    }
                }
                const TranslationResult translated = translateSettings(settings);
                if (!translated.ok) {
                    semanticOk = false;
                    semanticError = translated.error;
                } else if (dataTypeSync) {
                    wiasWritePropLong(pWiasContext, WIA_IPS_CUR_INTENT, static_cast<LONG>(syncIntent));
                    wiasWritePropLong(pWiasContext, WIA_IPA_DEPTH, static_cast<LONG>(syncDepth));
                    wiasSetPropChanged(WIA_IPS_CUR_INTENT, &propContext, TRUE);
                    wiasSetPropChanged(WIA_IPA_DEPTH, &propContext, TRUE);
                    char buffer[128];
                    std::snprintf(buffer, sizeof(buffer),
                                  "DATATYPE-Write synchronisiert: CUR_INTENT=0x%lx DEPTH=%ld",
                                  static_cast<unsigned long>(syncIntent),
                                  static_cast<long>(syncDepth));
                    logInfo("drvValidateItemProperties", buffer);
                }
            }
        }
        // Batch-Diagnose vor dem Freigeben sichern (Test D): die
        // spaetere Ablehnung der Dienst-Attributpruefung zeigt sonst
        // keine vorgeschlagenen Werte mehr.
        std::string batchDiag = "batch:";
        for (ULONG i = 0; i < nPropSpec && i < 16; ++i) {
            const PROPID id = pPropSpec[i].propid;
            WIAS_CHANGED_VALUE_INFO chg{};
            batchDiag += " pid=" + std::to_string(id);
            if (SUCCEEDED(wiasGetChangedValueLong(pWiasContext, &propContext, FALSE, id, &chg))) {
                batchDiag += chg.bChanged ? " chg=" : " same=";
                batchDiag += std::to_string(chg.Current.lVal);
            } else {
                batchDiag += " <keinLong>";
            }
        }
        wiasFreePropContext(&propContext);

        if (FAILED(hr)) {
            char buffer[192];
            std::snprintf(buffer, sizeof(buffer),
                          "wiasUpdateValidFormat/wiasUpdateScanRect fehlgeschlagen, hr=0x%08lx",
                          static_cast<unsigned long>(hr));
            logWarn("drvValidateItemProperties", buffer);
            *plDevErrVal = WIA_ERROR_INVALID_COMMAND;
            return hr;
        }
        if (!semanticOk) {
            logWarn("drvValidateItemProperties", "Abgelehnt: " + semanticError);
            *plDevErrVal = WIA_ERROR_INVALID_COMMAND;
            return E_INVALIDARG;
        }
        hr = wiasValidateItemProperties(pWiasContext, nPropSpec, pPropSpec);
        if (FAILED(hr)) {
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer),
                          "wiasValidateItemProperties fehlgeschlagen, hr=0x%08lx",
                          static_cast<unsigned long>(hr));
            logWarn("drvValidateItemProperties", buffer);
            logWarn("drvValidateItemProperties", "validateDiag " + batchDiag);
            *plDevErrVal = WIA_ERROR_INVALID_COMMAND;
        }
        return hr;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvWriteItemProperties(BYTE* pWiasContext, LONG lFlags,
                                                        PMINIDRV_TRANSFER_CONTEXT pmdtc,
                                                        LONG* plDevErrVal) {
    (void)lFlags;
    (void)pmdtc;
    return guarded("drvWriteItemProperties", plDevErrVal, [&] {
        if (pWiasContext == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        logInfo("drvWriteItemProperties", "Eintrag");
        *plDevErrVal = 0;
        LONG itemFlags = 0;
        if (FAILED(wiasReadPropLong(pWiasContext, WIA_IPA_ITEM_FLAGS, &itemFlags, nullptr, TRUE)) ||
            (itemFlags & WiaItemTypeRoot) != 0) {
            return S_OK;
        }
        WiaScanSettings settings;
        if (FAILED(readSettings(pWiasContext, settings))) {
            return S_OK; // unbekanntes Item (App): nichts zu tun
        }
        const bool colour = intentIsColour(settings.curIntent);
        const LONG expectedDepth = colour ? 24 : 8;
        if (settings.depth != expectedDepth) {
            // Intent-gefuehrte Tiefenkorrektur (dokumentiert in wia_properties.md).
            wiasWritePropLong(pWiasContext, WIA_IPA_DEPTH, expectedDepth);
            settings.depth = expectedDepth;
        }
        // Der 2480 scannt nur mit einem gemeinsamen dpi-Wert: Apps
        // stellen XRES/YRES oft in getrennten Batches ein (Live-Befund
        // 2026-12-13, Test D). XRES ist die Referenzachse; YRES wird
        // angeglichen, damit der Item-Zustand immer konsistent ist.
        // Die Y-Pixelwerte werden dabei auf die XRES-Aufloesung
        // umgerechnet (gleiche physische Groesse), sonst stimmten
        // YEXTENT und YRES hinterher nicht mehr zusammen.
        if (settings.xRes != settings.yRes && settings.xRes > 0 && settings.yRes > 0) {
            const auto scaled = [&](std::int32_t pixels) {
                return static_cast<LONG>(static_cast<std::int64_t>(pixels) *
                                         settings.xRes / settings.yRes);
            };
            settings.yPos = static_cast<std::int32_t>(scaled(settings.yPos));
            settings.yExtent = static_cast<std::int32_t>(scaled(settings.yExtent));
            wiasWritePropLong(pWiasContext, WIA_IPS_YPOS, static_cast<LONG>(settings.yPos));
            wiasWritePropLong(pWiasContext, WIA_IPS_YEXTENT, static_cast<LONG>(settings.yExtent));
            wiasWritePropLong(pWiasContext, WIA_IPS_YRES, settings.xRes);
            settings.yRes = settings.xRes;
        }
        const HRESULT hr = refreshDerivedProperties(pWiasContext);
        char summary[256];
        std::snprintf(summary, sizeof(summary),
                      "dpi=%ld intent=0x%lx depth=%ld extent=%ldx%ld brightness=%ld contrast=%ld preview=%ld",
                      settings.xRes, static_cast<unsigned long>(settings.curIntent),
                      settings.depth, settings.xExtent, settings.yExtent, settings.brightness,
                      settings.contrast, settings.preview);
        logInfo("drvWriteItemProperties", summary);
        return SUCCEEDED(hr) ? S_OK : hr;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvReadItemProperties(BYTE* pWiasContext, LONG lFlags,
                                                       ULONG nPropSpec, const PROPSPEC* pPropSpec,
                                                       LONG* plDevErrVal) {
    (void)lFlags;
    return guarded("drvReadItemProperties", plDevErrVal, [&] {
        if (pWiasContext == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        // Diagnose (Live-Befund 2026-12-13, Test D): angefragte
        // Property-IDs protokollieren, um zu sehen, welche Properties
        // Windows-Apps (Faxen und Scannen/Paint) vor dem Scan lesen -
        // der Abbruch ("Papierquelle initialisieren") erfolgte bisher
        // ohne jede Schreib-/Validierungs-Spur im Log.
        {
            std::string detail = "Eintrag nPropSpec=" + std::to_string(nPropSpec) + " pids=[";
            if (pPropSpec != nullptr) {
                for (ULONG i = 0; i < nPropSpec && i < 24; ++i) {
                    if (i > 0) detail += ",";
                    detail += std::to_string(pPropSpec[i].propid);
                }
            }
            detail += "]";
            logInfo("drvReadItemProperties", detail);
        }
        *plDevErrVal = 0;
        LONG itemFlags = 0;
        const HRESULT flagsHr = wiasReadPropLong(pWiasContext, WIA_IPA_ITEM_FLAGS, &itemFlags, nullptr, TRUE);
        HRESULT hr = S_OK;
        if (FAILED(flagsHr) || (itemFlags & WiaItemTypeRoot) != 0) {
            hr = S_OK;
        } else {
            hr = refreshDerivedProperties(pWiasContext);
            if (FAILED(hr)) {
                *plDevErrVal = WIA_ERROR_GENERAL_ERROR;
            }
        }
        // Diagnose (.34, WFS-Test D): Item-Kontext, Ergebnis und je
        // angefragter PID der tatsaechliche Store-Wert (bzw. Fehler),
        // um die WFS-Abruchursache ("Papierquelle initialisieren")
        // in der Read-Phase zu pinpointen. GUID-/String-PIDs
        // (4125/4106/4098/4099) liefern hier erwartbar Fehler.
        {
            std::string detail = "Kontext itemFlags=0x" + std::to_string(itemFlags) +
                                 " flagsHr=0x" + std::to_string(static_cast<unsigned long>(flagsHr)) +
                                 " refreshHr=0x" + std::to_string(static_cast<unsigned long>(hr)) + " werte:";
            if (pPropSpec != nullptr) {
                char pidBuf[64];
                for (ULONG i = 0; i < nPropSpec && i < 24; ++i) {
                    LONG v = 0;
                    const HRESULT phr = wiasReadPropLong(pWiasContext, static_cast<PROPID>(pPropSpec[i].propid),
                                                         &v, nullptr, FALSE);
                    std::snprintf(pidBuf, sizeof(pidBuf), " %lu=0x%08lx/%ld", pPropSpec[i].propid,
                                  static_cast<unsigned long>(phr), v);
                    detail += pidBuf;
                }
            }
            logInfo("drvReadItemProperties", detail);
        }
        return hr;
    });
}

// ------------------------------------------------------------------
// IWiaMiniDrv: Formate, Kommandos, Fehlertexte
// ------------------------------------------------------------------

STDMETHODIMP CSnapScanWiaDriver::drvGetWiaFormatInfo(BYTE* pWiasContext, LONG lFlags, LONG* pcelt,
                                                     WIA_FORMAT_INFO** ppwfi, LONG* plDevErrVal) {
    (void)pWiasContext;
    (void)lFlags;
    return guarded("drvGetWiaFormatInfo", plDevErrVal, [&] {
        if (pcelt == nullptr || ppwfi == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        logInfo("drvGetWiaFormatInfo", "Eintrag");
        *pcelt = 0;
        *ppwfi = nullptr;
        *plDevErrVal = 0;
        WIA_FORMAT_INFO* formats = static_cast<WIA_FORMAT_INFO*>(
            CoTaskMemAlloc(sizeof(WIA_FORMAT_INFO) * 3));
        if (formats == nullptr) {
            *plDevErrVal = WIA_ERROR_GENERAL_ERROR;
            return E_OUTOFMEMORY;
        }
        // BMP/TYMED_FILE fuer Apps; MEMORYBMP+TYMED_CALLBACK und
        // BMP+TYMED_CALLBACK fuer die dienstinterne Umstellung in der
        // IWiaTransfer-Vorpruefung (Live-Befund 2026-12-13, s.
        // initFlatbedProperties).
        formats[0].guidFormatID = WiaImgFmt_BMP;
        formats[0].lTymed = TYMED_FILE;
        formats[1].guidFormatID = WiaImgFmt_MEMORYBMP;
        formats[1].lTymed = TYMED_CALLBACK;
        formats[2].guidFormatID = WiaImgFmt_BMP;
        formats[2].lTymed = TYMED_CALLBACK;
        *pcelt = 3;
        *ppwfi = formats;
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvGetDeviceErrorStr(LONG lFlags, LONG lDevErrVal,
                                                      LPOLESTR* ppDevErrStr, LONG* plDevErrVal) {
    (void)lFlags;
    return guarded("drvGetDeviceErrorStr", plDevErrVal, [&] {
        if (ppDevErrStr == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        *plDevErrVal = 0;
        const wchar_t* text = userMessageForKind(lastErrorKind_);
        if (lastErrorKind_ == WiaErrorKind::None) {
            // Aus dem uebergebenen Code ableiten.
            if (lDevErrVal == WIA_ERROR_BUSY) text = userMessageForKind(WiaErrorKind::Busy);
            else if (lDevErrVal == WIA_ERROR_DEVICE_LOCKED) text = userMessageForKind(WiaErrorKind::DeviceLocked);
            else if (lDevErrVal == WIA_ERROR_OFFLINE) text = userMessageForKind(WiaErrorKind::Offline);
            else if (lDevErrVal == WIA_ERROR_DEVICE_COMMUNICATION) text = userMessageForKind(WiaErrorKind::Communication);
            else if (lDevErrVal == WIA_ERROR_USER_INTERVENTION) text = userMessageForKind(WiaErrorKind::Cancelled);
            else if (lDevErrVal == WIA_ERROR_INVALID_COMMAND) text = userMessageForKind(WiaErrorKind::InvalidSettings);
            else if (lDevErrVal != 0) text = userMessageForKind(WiaErrorKind::General);
        }
        *ppDevErrStr = SysAllocString(text);
        if (*ppDevErrStr == nullptr) {
            return E_OUTOFMEMORY;
        }
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvDeviceCommand(BYTE* pWiasContext, LONG lFlags,
                                                  const GUID* pCmdGUID, IWiaDrvItem** ppIDrvItem,
                                                  LONG* plDevErrVal) {
    (void)pWiasContext;
    (void)lFlags;
    (void)ppIDrvItem;
    return guarded("drvDeviceCommand", plDevErrVal, [&] {
        if (pCmdGUID == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        *plDevErrVal = 0;
        if (*pCmdGUID == WIA_CMD_SYNCHRONIZE) {
            // Keine Scanner-Taste/kein Vorschau-Sync; bewusst No-Op.
            logInfo("drvDeviceCommand", "WIA_CMD_SYNCHRONIZE (No-Op)");
            return S_OK;
        }
        logWarn("drvDeviceCommand", "Nicht unterstuetztes Kommando " + guidToString(*pCmdGUID));
        *plDevErrVal = WIA_ERROR_INVALID_COMMAND;
        return E_INVALIDARG;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvGetCapabilities(BYTE* pWiasContext, LONG lFlags,
                                                    LONG* plDevErrVal, WIA_DEV_CAP_DRV** ppWiaCap,
                                                    LONG* plDevErrVal2) {
    (void)pWiasContext;
    (void)lFlags;
    return guarded("drvGetCapabilities", plDevErrVal2, [&] {
        if (plDevErrVal == nullptr || ppWiaCap == nullptr || plDevErrVal2 == nullptr) {
            return E_INVALIDARG;
        }
        logInfo("drvGetCapabilities", "Eintrag (keine zusaetzlichen Faehigkeiten)");
        *plDevErrVal = 0;  // Anzahl der Zusatz-Faehigkeiten
        *plDevErrVal2 = 0;
        *ppWiaCap = nullptr;
        return S_OK; // keine Geraete-Kommandos/Ereignisse beworben
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvDeleteItem(BYTE* pWiasContext, LONG lFlags, LONG* plDevErrVal) {
    (void)lFlags;
    return guarded("drvDeleteItem", plDevErrVal, [&] {
        if (pWiasContext == nullptr || plDevErrVal == nullptr) {
            return E_INVALIDARG;
        }
        *plDevErrVal = 0;
        LONG itemFlags = 0;
        const HRESULT hr = wiasReadPropLong(pWiasContext, WIA_IPA_ITEM_FLAGS, &itemFlags, nullptr,
                                            TRUE);
        // Live-Befund 2026-12-13 (.32, Test D): Paint meldete beim
        // blossen Schliessen des Scanfensters (ohne Vorschau/Scan)
        // "es konnte kein Bild vom Geraet uebertragen werden", ohne
        // dass irgendein Transfer im Log auftauchte. Verdacht:
        // Paint/Dienst ruft beim Abbrechen DeleteItemTree auf und
        // damit drvDeleteItem auch fuer Root/Flatbed; unser frueheres
        // E_INVALIDARG fuer nicht-generierte Items (und fehlende
        // Log-Zeile) wuerde der Dienst als Fehler an Paint melden.
        // Das Microsoft-Sample liefert fuer alle Items ohne
        // Speicherabbild S_OK - ebenso hier; nur Eintrags-Diagnose
        // bleibt als Nachweis, ob/welches Item geloescht wird.
        {
            char buffer[160];
            std::snprintf(buffer, sizeof(buffer),
                          "Eintrag itemFlags=0x%lx readHr=0x%08lx (-> S_OK wie MS-Sample)",
                          static_cast<unsigned long>(itemFlags),
                          static_cast<unsigned long>(hr));
            logInfo("drvDeleteItem", buffer);
        }
        if (FAILED(hr)) {
            *plDevErrVal = WIA_ERROR_GENERAL_ERROR;
            return hr;
        }
        return S_OK;
    });
}

STDMETHODIMP CSnapScanWiaDriver::drvFreeDrvItemContext(LONG lFlags, BYTE* pSpecContext,
                                                       LONG* plDevErrVal) {
    (void)lFlags;
    (void)pSpecContext; // unser Kontext enthaelt nur eine GUID (kein Heap)
    logInfo("drvFreeDrvItemContext", "Eintrag (kein Heap-Kontext freizugeben)");
    if (plDevErrVal != nullptr) {
        *plDevErrVal = 0;
    }
    return S_OK;
}

// ------------------------------------------------------------------
// IWiaMiniDrv: Transfer (drvAcquireItemData)
// ------------------------------------------------------------------

HRESULT CSnapScanWiaDriver::transferScan(BYTE* pWiasContext, LONG lFlags,
                                         PMINIDRV_TRANSFER_CONTEXT pmdtc, LONG* plDevErrVal) {
    (void)lFlags;
    if (pmdtc == nullptr || plDevErrVal == nullptr) {
        return E_INVALIDARG;
    }
    *plDevErrVal = 0;
    logInfo("drvAcquireItemData",
            "Eintrag lFlags=" + std::to_string(lFlags) +
                " format=" + guidToString(pmdtc->guidFormatID) +
                " tymed=" + std::to_string(pmdtc->tymed) +
                " width=" + std::to_string(pmdtc->lWidthInPixels) +
                " lines=" + std::to_string(pmdtc->lLines) +
                " depth=" + std::to_string(pmdtc->lDepth) +
                " buf=" + std::to_string(pmdtc->lBufferSize) +
                " itemSize=" + std::to_string(pmdtc->lItemSize));

    const auto failWith = [&](WiaErrorKind kind, const std::string& message) {
        const LONG code = hrFromKind(kind);
        *plDevErrVal = code;
        lastErrorKind_ = kind;
        lastError_ = static_cast<DWORD>(code);
        lastErrorText_ = message;
        if (kind == WiaErrorKind::Cancelled) {
            logWarn("drvAcquireItemData", message);
        } else {
            logError("drvAcquireItemData", message);
        }
        return code;
    };

    // Transfers nur auf Flatbed-/Film-Item (Etappe 8c); sonst ablehnen.
    // Die Quelle folgt aus der Kategorie via readSettings/translateSettings.
    GUID category = kNullGuid;
    if (FAILED(readItemCategory(pWiasContext, category)) ||
        (category != WIA_CATEGORY_FLATBED && category != WIA_CATEGORY_FILM)) {
        return failWith(WiaErrorKind::InvalidSettings,
                        "Transfer nur auf dem Flatbed- oder Film-Item erlaubt");
    }

    // Exklusiv: nie zwei Scans gleichzeitig (auch keine Firmware-Uploads parallel).
    if (scanActive_.exchange(true)) {
        return failWith(WiaErrorKind::Busy, "Ein anderer Scan laeuft bereits");
    }
    struct ScanActiveReset {
        std::atomic<bool>& flag;
        ~ScanActiveReset() { flag.store(false); }
    } reset{scanActive_};

    cancelRequested_.store(false);

    WiaScanSettings settings;
    if (FAILED(readSettings(pWiasContext, settings))) {
        return failWith(WiaErrorKind::InvalidSettings,
                        "Scan-Einstellungen konnten nicht gelesen werden");
    }
    const TranslationResult translated = translateSettings(settings);
    if (!translated.ok) {
        return failWith(WiaErrorKind::InvalidSettings, translated.error);
    }
    const ScanParameters& parameters = translated.parameters;

    // Format: BMP (Datei) oder MEMORYBMP (DIB). kNullGuid wird als BMP
    // behandelt (Dienstaeltere Clients), alles andere abgelehnt.
    // MEMORYBMP in Verbindung mit TYMED_CALLBACK ist die dienstinterne
    // Umstellung einer Datei-Anfrage (s. initFlatbedProperties): dann
    // wird die BMP-Datei inkl. Header in den Callback-Strom geschrieben.
    // Echtes DIB nur fuer MEMORYBMP/TYMED_HGLOBAL.
    bool dibOnly = false;
    if (pmdtc->guidFormatID == WiaImgFmt_MEMORYBMP) {
        dibOnly = (pmdtc->tymed == TYMED_HGLOBAL);
    } else if (!(pmdtc->guidFormatID == WiaImgFmt_BMP) && !(pmdtc->guidFormatID == kNullGuid)) {
        return failWith(WiaErrorKind::UnsupportedFormat,
                        "Nicht unterstuetztes Transferformat (nur BMP/MEMORYBMP)");
    }

    if (pmdtc->pIWiaMiniDrvCallBack == nullptr) {
        return failWith(WiaErrorKind::General, "Kein Transfer-Callback im Kontext");
    }
    IWiaMiniDrvTransferCallback* transferCallback = nullptr;
    HRESULT hr = pmdtc->pIWiaMiniDrvCallBack->QueryInterface(
        IID_IWiaMiniDrvTransferCallback, reinterpret_cast<void**>(&transferCallback));
    if (FAILED(hr) || transferCallback == nullptr) {
        // Diagnose + Fallback (Live-Befund 2026-12-13): Der Dienst gibt
        // bei IWiaTransfer-Downloads ein Callback-Objekt, dessen QI die
        // IID_IWiaMiniDrvTransferCallback mit E_NOINTERFACE ablehnt
        // (S_OK fuer IUnknown und IID_IWiaMiniDrvCallBack). Wir
        // protokollieren die angebotenen Schnittstellen und fallen,
        // falls vorhanden, auf IID_IWiaTransferCallback zurueck: Die
        // Methoden GetNextStream/TransferCallback haben dieselben
        // Signaturen und VTable-Slots wie die MiniDrv-Variante
        // (GetNextStream/SendMessage), der Zeiger ist daher als
        // IWiaMiniDrvTransferCallback verwendbar.
        void* probeWiaTransfer = nullptr;
        const HRESULT hrWiaTransfer = pmdtc->pIWiaMiniDrvCallBack->QueryInterface(
            IID_IWiaTransferCallback, &probeWiaTransfer);
        char buffer[384];
        std::snprintf(buffer, sizeof(buffer),
                      "QI(Transfer)=0x%08lx (%s) QI(IWiaTransferCallback)=0x%08lx ptr=%p",
                      static_cast<unsigned long>(hr),
                      guidToString(IID_IWiaMiniDrvTransferCallback).c_str(),
                      static_cast<unsigned long>(hrWiaTransfer),
                      static_cast<void*>(pmdtc->pIWiaMiniDrvCallBack));
        if (SUCCEEDED(hrWiaTransfer) && probeWiaTransfer != nullptr) {
            logInfo("drvAcquireItemData", std::string("Fallback: ") + buffer);
            transferCallback =
                reinterpret_cast<IWiaMiniDrvTransferCallback*>(probeWiaTransfer);
            hr = S_OK;
        } else {
            if (probeWiaTransfer != nullptr) {
                reinterpret_cast<IUnknown*>(probeWiaTransfer)->Release();
            }
            return failWith(WiaErrorKind::General,
                            std::string("Transfer-Callback nicht verfuegbar: ") + buffer);
        }
    }
    struct CallbackRelease {
        IWiaMiniDrvTransferCallback* p;
        ~CallbackRelease() { if (p) p->Release(); }
    } callbackRelease{transferCallback};

    BSTR itemName = nullptr;
    BSTR fullItemName = nullptr;
    wiasReadPropStr(pWiasContext, WIA_IPA_ITEM_NAME, &itemName, nullptr, FALSE);
    wiasReadPropStr(pWiasContext, WIA_IPA_FULL_ITEM_NAME, &fullItemName, nullptr, FALSE);
    struct BstrRelease {
        BSTR& value;
        ~BstrRelease() { if (value) SysFreeString(value); }
    } itemNameRelease{itemName}, fullNameRelease{fullItemName};
    if (itemName == nullptr) {
        itemName = SysAllocString(L"Flatbed");
    }
    if (fullItemName == nullptr && rootFullItemName_ != nullptr) {
        std::wstring full = std::wstring(rootFullItemName_) + L"\\Flatbed";
        fullItemName = SysAllocString(full.c_str());
    }

    IStream* stream = nullptr;
    hr = transferCallback->GetNextStream(0, itemName, fullItemName, &stream);
    if (hr == S_FALSE) {
        return failWith(WiaErrorKind::Cancelled, "Transfer durch Dienst abgebrochen");
    }
    if (FAILED(hr) || stream == nullptr) {
        return failWith(WiaErrorKind::General, "Zielstream vom Dienst nicht erhalten");
    }
    struct StreamRelease {
        IStream* p;
        ~StreamRelease() { if (p) p->Release(); }
    } streamRelease{stream};

    std::uint64_t transferred = 0;
    const auto sendMessage = [&](LONG message, LONG percent, HRESULT status) {
        WiaTransferParams params{};
        params.lMessage = message;
        params.lPercentComplete = percent;
        params.ulTransferredBytes = transferred;
        params.hrErrorStatus = status;
        const HRESULT sendHr = transferCallback->SendMessage(0, &params);
        if (sendHr == S_FALSE || FAILED(sendHr)) {
            // S_FALSE = Abbruch durch Anwendung/Dienst (Sample-Semantik).
            cancelRequested_.store(true);
            return sendHr;
        }
        return sendHr;
    };
    sendMessage(WIA_TRANSFER_MSG_DEVICE_STATUS, 0, WIA_STATUS_WARMING_UP);

    ImageBuffer collected;
    collected.channels = parameters.channels();
    bool lineError = false;
    std::uint32_t lineWidth = 0;
    long lastPercent = -1;

    ScanCallbacks callbacks;
    callbacks.onStateChanged = [&](ScanState state, const std::string&) {
        if (state == ScanState::WarmingUp) {
            sendMessage(WIA_TRANSFER_MSG_DEVICE_STATUS, 0, WIA_STATUS_WARMING_UP);
        } else if (state == ScanState::Calibrating) {
            sendMessage(WIA_TRANSFER_MSG_DEVICE_STATUS, 0, WIA_STATUS_CALIBRATING);
        }
    };
    callbacks.onImageLine = [&](std::span<const std::uint8_t> line, std::uint64_t firstLine,
                                std::uint32_t channels) {
        (void)firstLine;
        const std::uint32_t width =
            channels == 0 ? 0 : static_cast<std::uint32_t>(line.size() / channels);
        if (lineWidth == 0) {
            lineWidth = width;
            collected.width = width;
        } else if (width != lineWidth || channels != collected.channels || width == 0) {
            lineError = true;
            return;
        }
        collected.pixels.insert(collected.pixels.end(), line.begin(), line.end());
        collected.height += 1;
        transferred += line.size();
    };
    callbacks.onProgress = [&](const ScanProgress& progress) {
        long percent = static_cast<long>(progress.fraction * 100.0);
        if (percent < 0) percent = 0;
        if (percent > 100) percent = 100;
        if (percent != lastPercent) {
            lastPercent = percent;
            sendMessage(WIA_TRANSFER_MSG_STATUS, percent, S_OK);
        }
    };

    logInfo("drvAcquireItemData", std::string("Scan startet (Backend: ") + backend().name() +
                                      (backend().simulated() ? ", SIMULIERT" : "") + ")");
    const BackendScanOutcome outcome = backend().scan(parameters, callbacks, &cancelRequested_);

    if (cancelRequested_.load() && !outcome.ok) {
        return failWith(WiaErrorKind::Cancelled, "Scan abgebrochen: " + outcome.message);
    }
    if (!outcome.ok) {
        return failWith(outcome.errorKind, outcome.message);
    }
    if (lineError || collected.width == 0 || collected.height == 0 ||
        collected.pixels.size() != collected.expectedBytes()) {
        return failWith(WiaErrorKind::Communication,
                        "Unvollstaendiges oder inkonsistentes Scanbild");
    }
    // Tatsaechliche Masse der Engine haben Vorrang vor der Vorhersage.
    if (outcome.width != 0 && outcome.height != 0) {
        collected.width = outcome.width;
        collected.height = outcome.height;
        if (collected.pixels.size() != collected.expectedBytes()) {
            return failWith(WiaErrorKind::Communication,
                            "Scanbildgroesse passt nicht zur Engine-Geometrie");
        }
    }
    // Auf die angekündigte Zielgroesse (XEXTENT/YEXTENT in Pixeln)
    // bringen (Live-Befund 2026-12-13, Test D): Die Engine rundet das
    // Fenster in Geraeteeinheiten (z. B. 2552x3506 statt 2550x3507 bei
    // Vollformat @300 dpi, 424x583 statt 425x584 bei der Vorschau).
    // WIA_IPA_PIXELS_PER_LINE/NUMBER_OF_LINES/ITEM_SIZE wurden aber aus
    // den Settings abgeleitet; mehr Bytes als ITEM_SIZE auszuliefern
    // ist ungueltig. Rechte und untere Kante auf die Zielgroesse
    // zuschneiden bzw. mit Schwarz auffuellen (0 = Schwarz bei
    // Grau und RGB gleichermassen).
    {
        const DerivedDimensions derived = deriveDimensions(settings);
        if (derived.pixelsPerLine > 0 && derived.numberOfLines > 0 &&
            derived.pixelsPerLine <= 0xffff && derived.numberOfLines <= 0xffff &&
            (collected.width != static_cast<std::uint32_t>(derived.pixelsPerLine) ||
             collected.height != static_cast<std::uint32_t>(derived.numberOfLines))) {
            ImageBuffer adjusted;
            adjusted.channels = collected.channels;
            adjusted.width = static_cast<std::uint32_t>(derived.pixelsPerLine);
            adjusted.height = static_cast<std::uint32_t>(derived.numberOfLines);
            adjusted.pixels.assign(static_cast<std::size_t>(adjusted.expectedBytes()),
                                   std::uint8_t{0});
            const std::uint32_t copyWidth = std::min(collected.width, adjusted.width);
            const std::uint32_t copyHeight = std::min(collected.height, adjusted.height);
            const std::size_t srcStride =
                static_cast<std::size_t>(collected.width) * collected.channels;
            const std::size_t dstStride =
                static_cast<std::size_t>(adjusted.width) * adjusted.channels;
            const std::size_t rowBytes =
                static_cast<std::size_t>(copyWidth) * collected.channels;
            for (std::uint32_t y = 0; y < copyHeight; ++y) {
                std::memcpy(adjusted.pixels.data() + static_cast<std::size_t>(y) * dstStride,
                            collected.pixels.data() + static_cast<std::size_t>(y) * srcStride,
                            rowBytes);
            }
            logInfo("drvAcquireItemData",
                    "Zielgroesse: Engine lieferte " + std::to_string(collected.width) + "x" +
                        std::to_string(collected.height) + ", angepasst auf " +
                        std::to_string(adjusted.width) + "x" + std::to_string(adjusted.height) +
                        " (Crop/Pad)");
            collected = std::move(adjusted);
        }
    }

    transferred = 0;
    const auto writer = [&](std::span<const std::uint8_t> data) {
        ULONG written = 0;
        const HRESULT writeHr = stream->Write(data.data(),
                                              static_cast<ULONG>(data.size()), &written);
        if (FAILED(writeHr) || written != data.size()) {
            return false;
        }
        transferred += written;
        return true;
    };
    std::string bmpError;
    if (!writeImageAsBmp(collected, parameters.horizontalDpi, parameters.verticalDpi, writer,
                         bmpError, !dibOnly)) {
        // Client/Dienst hat waehrend der Uebertragung getrennt (z. B.
        // Paint nach der Vorschau geschlossen): als Abbruch melden
        // statt als Kommunikationsfehler.
        if (cancelRequested_.load()) {
            return failWith(WiaErrorKind::Cancelled, "Transfer abgebrochen (Client getrennt)");
        }
        return failWith(WiaErrorKind::Communication, bmpError);
    }
    sendMessage(WIA_TRANSFER_MSG_STATUS, 100, S_OK);

    {
        char done[256];
        std::snprintf(done, sizeof(done), "Scan fertig: %lux%lu px, %llu Byte",
                      static_cast<unsigned long>(collected.width),
                      static_cast<unsigned long>(collected.height),
                      static_cast<unsigned long long>(transferred));
        logInfo("drvAcquireItemData", done);
    }
    lastErrorKind_ = WiaErrorKind::None;
    lastError_ = 0;
    lastErrorText_.clear();
    return S_OK;
}

STDMETHODIMP CSnapScanWiaDriver::drvAcquireItemData(BYTE* pWiasContext, LONG lFlags,
                                                    PMINIDRV_TRANSFER_CONTEXT pmdtc,
                                                    LONG* plDevErrVal) {
    return guarded("drvAcquireItemData", plDevErrVal, [&] {
        return transferScan(pWiasContext, lFlags, pmdtc, plDevErrVal);
    });
}

// ------------------------------------------------------------------
// Klassenfabrik + DLL-Exporte
// ------------------------------------------------------------------

namespace {

class CClassFactory final : public IClassFactory {
public:
    CClassFactory() {
        InterlockedIncrement(&g_objects);
        logger().info("Factory.ctor", "Klassenfabrik erzeugt");
    }
    ~CClassFactory() { InterlockedDecrement(&g_objects); }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObject) override {
        if (ppvObject == nullptr) {
            return E_POINTER;
        }
        *ppvObject = nullptr;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppvObject = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override {
        return static_cast<ULONG>((refCount_.fetch_add(1) + 1));
    }
    STDMETHODIMP_(ULONG) Release() override {
        const long remaining = (refCount_.fetch_sub(1) - 1);
        if (remaining == 0) {
            delete this;
        }
        return static_cast<ULONG>(remaining < 0 ? 0 : remaining);
    }
    STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObject) override {
        return guarded("ClassFactory.CreateInstance", nullptr, [&] {
            if (ppvObject == nullptr) {
                return E_POINTER;
            }
            *ppvObject = nullptr;
            logger().info("ClassFactory.CreateInstance",
                          pUnkOuter != nullptr ? "aggregiert (Outer gesetzt)" : "nicht aggregiert");
            // COM-Vertrag (wie im Sample): Aggregiert darf nur
            // IID_IUnknown verlangt werden (innere Identity).
            if (pUnkOuter != nullptr && riid != IID_IUnknown) {
                return CLASS_E_NOAGGREGATION;
            }
            auto* driver = new CSnapScanWiaDriver(pUnkOuter);
            // Aggregiert: NonDelegating-QI verwenden (COM-Vertrag);
            // nicht aggregiert: delegierendes QI (Outer == nullptr).
            const HRESULT hr = driver->NonDelegatingQueryInterface(riid, ppvObject);
            driver->NonDelegatingRelease(); // QI hat (bei Erfolg) AddRef gemacht
            return hr;
        });
    }
    STDMETHODIMP LockServer(BOOL fLock) override {
        if (fLock) {
            InterlockedIncrement(&g_serverLocks);
        } else {
            InterlockedDecrement(&g_serverLocks);
        }
        return S_OK;
    }

private:
    std::atomic<long> refCount_{1};
};

HRESULT writeRegistrationKeys(HKEY root, BOOL /*registerOnly*/) {
    const wchar_t* clsid = kSnapScanWiaClsidString;
    wchar_t modulePath[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(g_hModule, modulePath, MAX_PATH);
    if (length == 0) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    wchar_t subkey[256];
    swprintf_s(subkey, L"CLSID\\%s", clsid);
    HKEY key = nullptr;
    LSTATUS status = RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(status);
    }
    RegSetValueExW(key, nullptr, 0, REG_SZ,
                   reinterpret_cast<const BYTE*>(L"SnapScan-Windows WIA Minidriver (Epson Perfection 2480)"),
                   static_cast<DWORD>(std::wcslen(L"SnapScan-Windows WIA Minidriver (Epson Perfection 2480)") * sizeof(wchar_t)));
    RegCloseKey(key);

    swprintf_s(subkey, L"CLSID\\%s\\InProcServer32", clsid);
    status = RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(status);
    }
    RegSetValueExW(key, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(modulePath),
                   static_cast<DWORD>(std::wcslen(modulePath) * sizeof(wchar_t)));
    const wchar_t* threading = L"Both";
    RegSetValueExW(key, L"ThreadingModel", 0, REG_SZ, reinterpret_cast<const BYTE*>(threading),
                   static_cast<DWORD>(std::wcslen(threading) * sizeof(wchar_t)));
    RegCloseKey(key);
    return S_OK;
}

std::wstring clsidSubkey(const wchar_t* suffix) {
    std::wstring out = L"CLSID\\";
    out += kSnapScanWiaClsidString;
    if (suffix != nullptr) {
        out += L"\\";
        out += suffix;
    }
    return out;
}

} // namespace

} // namespace snapscan::wia

extern "C" HRESULT STDMETHODCALLTYPE DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv) {
    using namespace snapscan::wia;
    return guarded("DllGetClassObject", nullptr, [&] {
        if (ppv == nullptr) {
            return E_POINTER;
        }
        *ppv = nullptr;
        logger().info("DllGetClassObject", "CLSID=" + guidToString(rclsid) +
                                               " match=" + (rclsid == CLSID_SnapScanWia ? "1" : "0") +
                                               " IID=" + guidToString(riid));
        if (rclsid != CLSID_SnapScanWia) {
            return CLASS_E_CLASSNOTAVAILABLE;
        }
        if (riid != IID_IClassFactory && riid != IID_IUnknown) {
            return E_NOINTERFACE;
        }
        auto* factory = new CClassFactory();
        const HRESULT hr = factory->QueryInterface(riid, ppv);
        factory->Release();
        return hr;
    });
}

extern "C" HRESULT STDMETHODCALLTYPE DllCanUnloadNow() {
    return (snapscan::wia::g_objects == 0 && snapscan::wia::g_serverLocks == 0) ? S_OK : S_FALSE;
}

extern "C" HRESULT STDMETHODCALLTYPE DllRegisterServer() {
    using namespace snapscan::wia;
    return guarded("DllRegisterServer", nullptr, [&] {
        const HRESULT hr = writeRegistrationKeys(HKEY_CLASSES_ROOT, TRUE);
        if (SUCCEEDED(hr)) {
            logger().info("DllRegisterServer", "CLSID registriert (HKCR)");
        }
        return hr;
    });
}

extern "C" HRESULT STDMETHODCALLTYPE DllUnregisterServer() {
    using namespace snapscan::wia;
    return guarded("DllUnregisterServer", nullptr, [&] {
        const std::wstring key = clsidSubkey(nullptr);
        const LSTATUS status = RegDeleteTreeW(HKEY_CLASSES_ROOT, key.c_str());
        return status == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(status);
    });
}

BOOL APIENTRY DllMain(HINSTANCE hInstance, DWORD reason, LPVOID reserved) {
    (void)reserved;
    using namespace snapscan::wia;
    if (reason == DLL_PROCESS_ATTACH) {
        g_hModule = hInstance;
        DisableThreadLibraryCalls(hInstance);
        logger().info("DllMain", "SnapScanWIA.dll geladen");
    } else if (reason == DLL_PROCESS_DETACH) {
        logger().info("DllMain", "SnapScanWIA.dll entladen");
    }
    return TRUE;
}


