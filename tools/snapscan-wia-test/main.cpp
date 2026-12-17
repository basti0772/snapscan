// snapscan-wia-test.exe (Etappe 5): reines WIA-2.0-Testprogramm.
// Nutzt ausschliesslich oeffentliche WIA-APIs (IWiaDevMgr2,
// IWiaItem2/IWiaPropertyStorage, IWiaDataTransfer). Es greift niemals
// direkt auf Transport/Engine/Firmware zu; die Scanmechanik laeuft
// vollstaendig im installierten Minidriver (SnapScanWIA.dll).
//
// Modi:
//   --list                         WIA-Geraete auflisten
//   --info                         Geraeteinfos + Item-Baum + Formate
//   --properties                   Flatbed-Properties anzeigen
//   --scan --output <bmp>          Scannen (BMP-Datei via TYMED_FILE)
//   --device <text>                Geraet nach Device-ID/Beschreibung waehlen
//   --dpi <n> --grey               optionale Scanparameter
//   --simulate-cancel-ms <n>       Transfer nach n ms abbrechen (Test)
//
// Rueckgabe 0 = ok, 1 = Fehler, 2 = Verwendungsfehler.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <objidl.h>
#include <propidl.h>
#include <shlwapi.h>
#include <wia_lh.h>
#include <WiaDef.h>

#include <atomic>
#include <chrono>
#include <cwctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

std::atomic<bool> g_cancelRequested{false};

// Optional: Diagnose nur mit gesetzter Umgebungsvariable (stderr).
void trace(const char* message) {
    if (GetEnvironmentVariableA("SNAPSCAN_WIA_TEST_TRACE", nullptr, 0) > 0) {
        std::fprintf(stderr, "[trace] %s\n", message);
        std::fflush(stderr);
    }
}

BOOL WINAPI consoleHandler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT) {
        g_cancelRequested.store(true);
        return TRUE;
    }
    return FALSE;
}

template <typename T>
struct ComRelease {
    void operator()(T* p) const {
        if (p != nullptr) p->Release();
    }
};
template <typename T>
using ComPtr = std::unique_ptr<T, ComRelease<T>>;

std::wstring hrText(HRESULT hr) {
    wchar_t buffer[64];
    swprintf_s(buffer, L"0x%08lX", static_cast<unsigned long>(hr));
    return buffer;
}

std::string narrow(const wchar_t* text) {
    if (text == nullptr) return "<null>";
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return "<unlesbar>";
    std::string out(static_cast<std::size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring guidText(const GUID& guid) {
    wchar_t buffer[64] = {};
    StringFromGUID2(guid, buffer, static_cast<int>(std::size(buffer)));
    return buffer;
}

PROPSPEC propSpec(PROPID id) {
    PROPSPEC spec{};
    spec.ulKind = PRSPEC_PROPID;
    spec.propid = id;
    return spec;
}

std::wstring formatVariant(const PROPVARIANT& var) {
    switch (var.vt) {
        case VT_I4: return std::to_wstring(var.lVal);
        case VT_UI4: return std::to_wstring(var.ulVal);
        case VT_BOOL: return var.boolVal ? L"TRUE" : L"FALSE";
        case VT_BSTR: return var.bstrVal != nullptr ? var.bstrVal : L"<null>";
        case VT_LPWSTR: return var.pwszVal != nullptr ? var.pwszVal : L"<null>";
        case VT_CLSID: return var.puuid != nullptr ? guidText(*var.puuid) : L"<null>";
        case VT_I4 | VT_VECTOR: {
            if (var.parray == nullptr) return L"<leer>";
            long lower = 0, upper = 0;
            if (FAILED(SafeArrayGetLBound(var.parray, 1, &lower)) ||
                FAILED(SafeArrayGetUBound(var.parray, 1, &upper))) return L"<fehler>";
            std::wstring out = L"[";
            for (long i = lower; i <= upper; ++i) {
                LONG value = 0;
                SafeArrayGetElement(var.parray, &i, &value);
                if (i > lower) out += L", ";
                out += std::to_wstring(value);
            }
            return out + L"]";
        }
        case VT_CLSID | VT_VECTOR: {
            if (var.parray == nullptr) return L"<leer>";
            long lower = 0, upper = 0;
            if (FAILED(SafeArrayGetLBound(var.parray, 1, &lower)) ||
                FAILED(SafeArrayGetUBound(var.parray, 1, &upper))) return L"<fehler>";
            std::wstring out = L"[";
            for (long i = lower; i <= upper; ++i) {
                GUID value{};
                SafeArrayGetElement(var.parray, &i, &value);
                if (i > lower) out += L", ";
                out += guidText(value);
            }
            return out + L"]";
        }
        case VT_ERROR: return L"<Fehler " + hrText(var.scode) + L">";
        default: {
            wchar_t buffer[64];
            swprintf_s(buffer, L"<vt=0x%04x>", var.vt);
            return buffer;
        }
    }
}

// Liest eine Property; Rueckgabe false, wenn nicht verfuegbar. Der
// Aufrufer muss PropVariantClear auf das Ergebnis anwenden.
bool readProperty(IWiaPropertyStorage* storage, PROPID id, PROPVARIANT& value) {
    PropVariantInit(&value);
    PROPSPEC spec = propSpec(id);
    const HRESULT hr = storage->ReadMultiple(1, &spec, &value);
    // VT_EMPTY/VT_ERROR bedeuten, dass der Dienst die PID nicht im
    // Item-Store fuehrt; sie als vorhanden zu werten wuerde fehlende
    // Properties der Store-Probe verbergen.
    return SUCCEEDED(hr) && value.vt != VT_EMPTY && value.vt != VT_ERROR;
}

std::wstring readStringProperty(IWiaPropertyStorage* storage, PROPID id) {
    PROPVARIANT value;
    if (!readProperty(storage, id, value)) return L"<nicht verfuegbar>";
    std::wstring out;
    if (value.vt == VT_BSTR && value.bstrVal != nullptr) out = value.bstrVal;
    else if (value.vt == VT_LPWSTR && value.pwszVal != nullptr) out = value.pwszVal;
    else out = formatVariant(value);
    PropVariantClear(&value);
    return out;
}

struct DeviceEntry {
    BSTR deviceId = nullptr;
    std::wstring idText;
    std::wstring vendor;
    std::wstring description;
    std::wstring name;
    std::wstring port;
    std::wstring pnpId;
    LONG type = 0;
};

struct DeviceEntryDeleter {
    void operator()(DeviceEntry* p) const {
        if (p != nullptr) {
            if (p->deviceId != nullptr) SysFreeString(p->deviceId);
            delete p;
        }
    }
};

std::vector<std::unique_ptr<DeviceEntry, DeviceEntryDeleter>> enumerateDevices(IWiaDevMgr2* manager) {
    std::vector<std::unique_ptr<DeviceEntry, DeviceEntryDeleter>> result;
    trace("enumerateDevices: EnumDeviceInfo");
    IEnumWIA_DEV_INFO* rawEnum = nullptr;
    HRESULT hr = manager->EnumDeviceInfo(WIA_DEVINFO_ENUM_LOCAL, &rawEnum);
    trace("enumerateDevices: EnumDeviceInfo zurueck");
    if (FAILED(hr) || rawEnum == nullptr) {
        std::wcerr << L"EnumDeviceInfo fehlgeschlagen: " << hrText(hr) << L"\n";
        return result;
    }
    ComPtr<IEnumWIA_DEV_INFO> enumPtr(rawEnum);
    ULONG fetched = 0;
    while (true) {
        IWiaPropertyStorage* storage = nullptr;
        trace("enumerateDevices: Next");
        hr = enumPtr->Next(1, &storage, &fetched);
        trace("enumerateDevices: Next zurueck");
        if (FAILED(hr) || fetched == 0 || storage == nullptr) break;
        ComPtr<IWiaPropertyStorage> storagePtr(storage);
        auto entry = std::unique_ptr<DeviceEntry, DeviceEntryDeleter>(new DeviceEntry());
        PROPVARIANT idVar;
        if (readProperty(storagePtr.get(), WIA_DIP_DEV_ID, idVar) &&
            idVar.vt == VT_BSTR && idVar.bstrVal != nullptr) {
            entry->deviceId = SysAllocString(idVar.bstrVal);
            entry->idText = idVar.bstrVal;
        }
        PropVariantClear(&idVar);
        entry->vendor = readStringProperty(storagePtr.get(), WIA_DIP_VEND_DESC);
        entry->description = readStringProperty(storagePtr.get(), WIA_DIP_DEV_DESC);
        entry->name = readStringProperty(storagePtr.get(), WIA_DIP_DEV_NAME);
        entry->port = readStringProperty(storagePtr.get(), WIA_DIP_PORT_NAME);
        entry->pnpId = readStringProperty(storagePtr.get(), WIA_DIP_PNP_ID);
        PROPVARIANT typeVar;
        if (readProperty(storagePtr.get(), WIA_DIP_DEV_TYPE, typeVar) && typeVar.vt == VT_I4) {
            entry->type = typeVar.lVal;
        }
        PropVariantClear(&typeVar);
        result.push_back(std::move(entry));
    }
    return result;
}

bool containsInsensitive(const std::wstring& haystack, const std::wstring& needle) {
    if (needle.empty()) return true;
    if (haystack.size() < needle.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (std::towlower(haystack[i + j]) != std::towlower(needle[j])) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

DeviceEntry* selectDevice(std::vector<std::unique_ptr<DeviceEntry, DeviceEntryDeleter>>& devices,
                          const std::wstring& filter) {
    if (devices.empty()) return nullptr;
    if (!filter.empty()) {
        for (auto& d : devices) {
            if (containsInsensitive(d->idText, filter) || containsInsensitive(d->description, filter) ||
                containsInsensitive(d->name, filter)) return d.get();
        }
        return nullptr;
    }
    for (auto& d : devices) {
        if (containsInsensitive(d->description, L"SnapScan") ||
            containsInsensitive(d->name, L"SnapScan") ||
            containsInsensitive(d->description, L"2480")) return d.get();
    }
    return devices.front().get();
}

ComPtr<IWiaItem2> createRoot(IWiaDevMgr2* manager, const DeviceEntry& device) {
    IWiaItem2* root = nullptr;
    const HRESULT hr = manager->CreateDevice(0, device.deviceId, &root);
    if (FAILED(hr) || root == nullptr) {
        std::wcerr << L"CreateDevice fehlgeschlagen: " << hrText(hr) << L"\n";
        return nullptr;
    }
    return ComPtr<IWiaItem2>(root);
}

ComPtr<IWiaPropertyStorage> itemStorage(IWiaItem2* item) {
    IWiaPropertyStorage* storage = nullptr;
    if (FAILED(item->QueryInterface(IID_IWiaPropertyStorage,
                                    reinterpret_cast<void**>(&storage))) || storage == nullptr) {
        return nullptr;
    }
    return ComPtr<IWiaPropertyStorage>(storage);
}

std::wstring itemFullName(IWiaItem2* item) {
    auto storage = itemStorage(item);
    if (!storage) return L"<unbekannt>";
    return readStringProperty(storage.get(), WIA_IPA_FULL_ITEM_NAME);
}

ComPtr<IWiaItem2> findFlatbed(IWiaItem2* root) {
    IEnumWiaItem2* rawEnum = nullptr;
    HRESULT hr = root->EnumChildItems(&WIA_CATEGORY_FLATBED, &rawEnum);
    if (SUCCEEDED(hr) && rawEnum != nullptr) {
        ComPtr<IEnumWiaItem2> enumPtr(rawEnum);
        IWiaItem2* child = nullptr;
        ULONG fetched = 0;
        if (SUCCEEDED(enumPtr->Next(1, &child, &fetched)) && fetched == 1 && child != nullptr) {
            return ComPtr<IWiaItem2>(child);
        }
    }
    // Fallback: alle Kinder durchsuchen.
    rawEnum = nullptr;
    hr = root->EnumChildItems(nullptr, &rawEnum);
    if (FAILED(hr) || rawEnum == nullptr) return nullptr;
    ComPtr<IEnumWiaItem2> enumPtr(rawEnum);
    while (true) {
        IWiaItem2* child = nullptr;
        ULONG fetched = 0;
        if (FAILED(enumPtr->Next(1, &child, &fetched)) || fetched == 0 || child == nullptr) break;
        ComPtr<IWiaItem2> childPtr(child);
        GUID category = GUID_NULL;
        if (SUCCEEDED(childPtr->GetItemCategory(&category)) && category == WIA_CATEGORY_FLATBED) {
            return childPtr;
        }
        if (containsInsensitive(itemFullName(childPtr.get()), L"Flatbed")) return childPtr;
    }
    return nullptr;
}

struct PropertyDisplay {
    PROPID id;
    const wchar_t* name;
};

void printProperties(IWiaPropertyStorage* storage, const std::vector<PropertyDisplay>& props) {
    for (const PropertyDisplay& p : props) {
        PROPVARIANT value;
        const bool ok = readProperty(storage, p.id, value);
        std::wcout << L"  " << p.name << L" (" << p.id << L"): ";
        if (ok) std::wcout << formatVariant(value) << L"\n";
        else std::wcout << L"<nicht verfuegbar>\n";
        PropVariantClear(&value);
    }
}

const std::vector<PropertyDisplay>& rootProperties() {
    static const std::vector<PropertyDisplay> props = {
        {WIA_IPA_ITEM_NAME, L"Item Name"}, {WIA_IPA_FULL_ITEM_NAME, L"Full Item Name"},
        {WIA_IPA_ITEM_CATEGORY, L"Item Category"}, {WIA_IPA_ACCESS_RIGHTS, L"Access Rights"},
        {WIA_DPS_DOCUMENT_HANDLING_CAPABILITIES, L"Document Handling Capabilities"},
        {WIA_DPS_DOCUMENT_HANDLING_STATUS, L"Document Handling Status"},
        {WIA_DPS_DOCUMENT_HANDLING_SELECT, L"Document Handling Select"},
        {WIA_DPA_FIRMWARE_VERSION, L"Firmware Version"},
    };
    return props;
}

const std::vector<PropertyDisplay>& flatbedProperties() {
    static const std::vector<PropertyDisplay> props = {
        {WIA_IPA_ITEM_NAME, L"Item Name"}, {WIA_IPA_FULL_ITEM_NAME, L"Full Item Name"},
        {WIA_IPA_ITEM_CATEGORY, L"Item Category"}, {WIA_IPA_ACCESS_RIGHTS, L"Access Rights"},
        {WIA_IPA_DATATYPE, L"Data Type"}, {WIA_IPA_DEPTH, L"Bits Per Pixel"},
        {WIA_IPA_FORMAT, L"Format"}, {WIA_IPA_TYMED, L"Media Type"},
        {WIA_IPA_CHANNELS_PER_PIXEL, L"Channels Per Pixel"}, {WIA_IPA_BITS_PER_CHANNEL, L"Bits Per Channel"},
        {WIA_IPA_PIXELS_PER_LINE, L"Pixels Per Line"}, {WIA_IPA_BYTES_PER_LINE, L"Bytes Per Line"},
        {WIA_IPA_NUMBER_OF_LINES, L"Number Of Lines"}, {WIA_IPA_ITEM_SIZE, L"Item Size"},
        {WIA_IPA_FILENAME_EXTENSION, L"Filename Extension"},
        {WIA_IPS_XRES, L"Horizontal Resolution"}, {WIA_IPS_YRES, L"Vertical Resolution"},
        {WIA_IPS_OPTICAL_XRES, L"Optical X Resolution"}, {WIA_IPS_OPTICAL_YRES, L"Optical Y Resolution"},
        {WIA_IPS_XPOS, L"Horizontal Start"}, {WIA_IPS_YPOS, L"Vertical Start"},
        {WIA_IPS_XEXTENT, L"Horizontal Extent"}, {WIA_IPS_YEXTENT, L"Vertical Extent"},
        {WIA_IPS_MAX_HORIZONTAL_SIZE, L"Max Horizontal Size"}, {WIA_IPS_MAX_VERTICAL_SIZE, L"Max Vertical Size"},
        {WIA_IPS_CUR_INTENT, L"Current Intent"}, {WIA_IPS_PREVIEW, L"Preview"},
        {WIA_IPS_BRIGHTNESS, L"Brightness"}, {WIA_IPS_CONTRAST, L"Contrast"},
        {WIA_IPS_PHOTOMETRIC_INTERP, L"Photometric Interpretation"},
    };
    return props;
}

void printItemInfo(IWiaItem2* item, const wchar_t* label) {
    GUID category = GUID_NULL;
    LONG type = 0;
    item->GetItemCategory(&category);
    item->GetItemType(&type);
    std::wcout << label << L": full=" << itemFullName(item)
               << L" category=" << guidText(category) << L" type=0x" << std::hex << type
               << std::dec << L"\n";
    auto storage = itemStorage(item);
    if (storage) {
        const bool isRoot = (category == WIA_CATEGORY_ROOT);
        printProperties(storage.get(), isRoot ? rootProperties() : flatbedProperties());
    }
}

// Diagnose (Live-Befund 2026-12-13, Test D): liest Kandidaten-
// Properties einzeln und zeigt das HRESULT je Property, um fehlende
// Definitionen zu finden, an denen Windows-Apps (Faxen und Scannen)
// beim Initialisieren der Papierquelle scheitern koennen.
void probeItem(IWiaItem2* item, const wchar_t* label,
               const std::vector<PropertyDisplay>& props) {
    std::wcout << label << L" Probe:\n";
    auto storage = itemStorage(item);
    if (!storage) {
        std::wcout << L"  <kein PropertyStorage>\n";
        return;
    }
    for (const PropertyDisplay& p : props) {
        PROPSPEC spec = propSpec(p.id);
        PROPVARIANT value;
        PropVariantInit(&value);
        const HRESULT hr = storage->ReadMultiple(1, &spec, &value);
        std::wcout << L"  " << p.id << L" " << p.name << L": hr=" << hrText(hr);
        if (SUCCEEDED(hr) && value.vt != VT_ERROR) {
            std::wcout << L" value=" << formatVariant(value);
        }
        PropVariantClear(&value);
        // Attribut-Abfrage wie Windows-Apps (gueltige Werte/Zugriff);
        // Fehler hier koennen den Dialog-Abbruch ausloesen (Test D).
        // Defensive Variantenauswertung: nur Skalare sicher lesen,
        // Vektor-Varianten nicht anfassen (Absturz sonst moeglich).
        ULONG flags = 0;
        PROPVARIANT attr;
        PropVariantInit(&attr);
        const HRESULT hrAttr = storage->GetPropertyAttributes(1, &spec, &flags, &attr);
        std::wcout << L" | attr hr=" << hrText(hrAttr) << L" flags=0x" << std::hex << flags
                   << std::dec << L" attrVt=0x" << std::hex << attr.vt << std::dec;
        if (SUCCEEDED(hrAttr)) {
            switch (attr.vt) {
                case VT_I4: std::wcout << L" valid=" << attr.lVal; break;
                case VT_UI4: std::wcout << L" valid=" << attr.ulVal; break;
                case VT_BOOL: std::wcout << L" valid=" << (attr.boolVal ? L"TRUE" : L"FALSE"); break;
                case VT_CLSID:
                    if (attr.puuid != nullptr) std::wcout << L" valid=" << guidText(*attr.puuid);
                    break;
                case VT_LPWSTR:
                    if (attr.pwszVal != nullptr) std::wcout << L" valid=" << attr.pwszVal;
                    break;
                case VT_BSTR:
                    if (attr.bstrVal != nullptr) std::wcout << L" valid=" << attr.bstrVal;
                    break;
                case VT_I4 | VT_VECTOR:
                    // Vektorinhalte nicht auswerten: Die vom Dienst
                    // gelieferte SAFEARRAY ist in diesem Prozess nicht
                    // gefahrlos lesbar (Absturz 0xC0000005, 2026-12-13).
                    break;
                default: break;
            }
        }
        std::wcout << L"\n" << std::flush;
        if ((attr.vt & VT_VECTOR) == 0) {
            PropVariantClear(&attr);
        }
    }
}

void printFormats(IWiaItem2* item) {
    // Diagnose (Live-Befund 2026-12-13): Eine IWiaItem2-Instanz exponiert
    // fuer WIA 2.0 primaer IWiaTransfer, nicht notwendigerweise die
    // Legacy-Schnittstelle IWiaDataTransfer. Beide QI-Ergebnisse sichtbar
    // machen, statt nur das Legacy-Ergebnis zu melden.
    IWiaTransfer* transfer2 = nullptr;
    const HRESULT hrTransfer =
        item->QueryInterface(IID_IWiaTransfer, reinterpret_cast<void**>(&transfer2));
    std::wcout << L"  IWiaTransfer-QI: " << hrText(hrTransfer) << L"\n";
    if (transfer2 != nullptr) {
        // Welche Formate haelt der Dienst fuer dieses Item fuer gueltig?
        // (Abgleich mit drvGetWiaFormatInfo des Treibers; Live-Diagnose
        // 2026-12-13, weil Download() mit E_INVALIDARG endete.)
        IEnumWIA_FORMAT_INFO* rawEnum2 = nullptr;
        const HRESULT hrEnum = transfer2->EnumWIA_FORMAT_INFO(&rawEnum2);
        std::wcout << L"  EnumWIA_FORMAT_INFO: " << hrText(hrEnum) << L"\n";
        if (SUCCEEDED(hrEnum) && rawEnum2 != nullptr) {
            ComPtr<IEnumWIA_FORMAT_INFO> enum2Ptr(rawEnum2);
            ULONG count = 0;
            while (true) {
                WIA_FORMAT_INFO info{};
                ULONG fetched = 0;
                if (FAILED(enum2Ptr->Next(1, &info, &fetched)) || fetched == 0) break;
                ++count;
                std::wcout << L"    Format: " << guidText(info.guidFormatID)
                           << L" tymed=" << info.lTymed << L"\n";
            }
            std::wcout << L"  Dienst-Formate gesamt: " << count << L"\n";
        }
        transfer2->Release();
    }
    IWiaDataTransfer* transfer = nullptr;
    const HRESULT hrData =
        item->QueryInterface(IID_IWiaDataTransfer, reinterpret_cast<void**>(&transfer));
    std::wcout << L"  IWiaDataTransfer-QI: " << hrText(hrData) << L"\n";
    if (FAILED(hrData) || transfer == nullptr) {
        std::wcout << L"  (kein IWiaDataTransfer)\n";
        return;
    }
    ComPtr<IWiaDataTransfer> transferPtr(transfer);
    IEnumWIA_FORMAT_INFO* rawEnum = nullptr;
    if (FAILED(transferPtr->idtEnumWIA_FORMAT_INFO(&rawEnum)) || rawEnum == nullptr) {
        std::wcout << L"  (keine Formatliste)\n";
        return;
    }
    ComPtr<IEnumWIA_FORMAT_INFO> enumPtr(rawEnum);
    std::wcout << L"  Formate:\n";
    while (true) {
        WIA_FORMAT_INFO info{};
        ULONG fetched = 0;
        if (FAILED(enumPtr->Next(1, &info, &fetched)) || fetched == 0) break;
        std::wcout << L"    " << guidText(info.guidFormatID) << L" tymed=" << info.lTymed << L"\n";
    }
}

class ProgressCallback final : public IWiaDataCallback {
public:
    explicit ProgressCallback(long cancelAfterMs) : cancelAfterMs_(cancelAfterMs) {}
    ~ProgressCallback() = default;

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (ppv == nullptr) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IWiaDataCallback) {
            *ppv = static_cast<IWiaDataCallback*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override {
        return static_cast<ULONG>(ref_.fetch_add(1) + 1);
    }
    STDMETHODIMP_(ULONG) Release() override {
        const long remaining = ref_.fetch_sub(1) - 1;
        if (remaining == 0) delete this;
        return static_cast<ULONG>(remaining < 0 ? 0 : remaining);
    }
    STDMETHODIMP BandedDataCallback(LONG message, LONG status, LONG percent, LONG offset,
                                    LONG length, LONG reserved, LONG resultLength,
                                    BYTE* buffer) override {
        (void)offset; (void)reserved; (void)resultLength; (void)buffer;
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - start_).count();
        if (cancelAfterMs_ > 0 && elapsed >= cancelAfterMs_) {
            std::wcerr << L"\n[Cancel] Test-Abbruch nach " << elapsed << L" ms\n";
            return WIA_ERROR_USER_INTERVENTION;
        }
        if (g_cancelRequested.load()) {
            return WIA_ERROR_USER_INTERVENTION;
        }
        if (message == IT_MSG_DATA) {
            bytes_ += length > 0 ? static_cast<unsigned long long>(length) : 0;
        }
        if (percent != lastPercent_) {
            lastPercent_ = percent;
            std::wcerr << L"\rFortschritt: " << percent << L"% (" << bytes_ << L" Byte)   ";
        }
        if (message == IT_MSG_TERMINATION) {
            std::wcerr << L"\n[Transferende] Status=0x" << std::hex << status << std::dec
                       << L" Ergebnis=" << resultLength << L"\n";
        }
        return S_OK;
    }
    [[nodiscard]] unsigned long long bytes() const { return bytes_; }

private:
    std::atomic<long> ref_{1};
    long cancelAfterMs_ = 0;
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    long lastPercent_ = -1;
    unsigned long long bytes_ = 0;
};

// WIA-2.0-Callback fuer IWiaTransfer::Download: Der Dienst fragt den
// Zielstrom per GetNextStream ab; TransferCallback liefert Fortschritt
// und Abbruch wie der Legacy-ProgressCallback oben. Annahmen des
// Testclients: genau ein zu uebertragendes Item (Flatbed) - ein
// wiederholter GetNextStream-Aufruf liefert denselben Strom zurueck-
// gespult zurueck.
class DownloadCallback final : public IWiaTransferCallback {
public:
    DownloadCallback(std::wstring outputPath, long cancelAfterMs)
        : outputPath_(std::move(outputPath)), cancelAfterMs_(cancelAfterMs) {}
    ~DownloadCallback() = default;

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (ppv == nullptr) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IWiaTransferCallback) {
            *ppv = static_cast<IWiaTransferCallback*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override {
        return static_cast<ULONG>(ref_.fetch_add(1) + 1);
    }
    STDMETHODIMP_(ULONG) Release() override {
        const long remaining = ref_.fetch_sub(1) - 1;
        if (remaining == 0) delete this;
        return static_cast<ULONG>(remaining < 0 ? 0 : remaining);
    }
    STDMETHODIMP TransferCallback(LONG lFlags, WiaTransferParams* params) override {
        (void)lFlags;
        if (params == nullptr) return E_INVALIDARG;
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - start_).count();
        if (cancelAfterMs_ > 0 && elapsed >= cancelAfterMs_) {
            std::wcerr << L"\n[Cancel] Test-Abbruch nach " << elapsed << L" ms\n";
            return WIA_ERROR_USER_INTERVENTION;
        }
        if (g_cancelRequested.load()) {
            return WIA_ERROR_USER_INTERVENTION;
        }
        std::wcerr << L"\n[TransferCallback] flags=" << lFlags
                   << L" msg=" << params->lMessage
                   << L" percent=" << params->lPercentComplete
                   << L" bytes=" << params->ulTransferredBytes
                   << L" hr=" << hrText(params->hrErrorStatus) << L"\n";
        if (params->lMessage == WIA_TRANSFER_MSG_STATUS &&
            params->lPercentComplete != lastPercent_) {
            lastPercent_ = params->lPercentComplete;
            std::wcerr << L"\rFortschritt: " << params->lPercentComplete << L"% ("
                       << params->ulTransferredBytes << L" Byte)   ";
        }
        if (params->lMessage == WIA_TRANSFER_MSG_END_OF_TRANSFER) {
            std::wcerr << L"\n[Transferende] Status=" << hrText(params->hrErrorStatus) << L"\n";
        }
        return S_OK;
    }
    STDMETHODIMP GetNextStream(LONG lFlags, BSTR itemName, BSTR fullItemName,
                               IStream** ppDestination) override {
        (void)lFlags;
        (void)itemName;
        (void)fullItemName;
        if (ppDestination == nullptr) return E_POINTER;
        *ppDestination = nullptr;
        std::wcerr << L"\n[GetNextStream] item=" << (itemName ? itemName : L"(null)")
                   << L" full=" << (fullItemName ? fullItemName : L"(null)") << L"\n";
        if (!stream_) {
            IStream* raw = nullptr;
            const HRESULT hr = SHCreateStreamOnFileW(outputPath_.c_str(),
                                                     STGM_CREATE | STGM_READWRITE, &raw);
            if (FAILED(hr) || raw == nullptr) {
                std::wcerr << L"GetNextStream: Zieldatei kann nicht erstellt werden: "
                           << hrText(hr) << L"\n";
                return FAILED(hr) ? hr : E_FAIL;
            }
            stream_.reset(raw);
        } else {
            LARGE_INTEGER zero{};
            stream_->Seek(zero, STREAM_SEEK_SET, nullptr);
        }
        stream_->AddRef(); // Referenz fuer den Aufrufer (Dienst gibt sie frei)
        *ppDestination = stream_.get();
        return S_OK;
    }

private:
    std::atomic<long> ref_{1};
    std::wstring outputPath_;
    long cancelAfterMs_ = 0;
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    long lastPercent_ = -1;
    ComPtr<IStream> stream_;
};

bool writeLongProperties(IWiaPropertyStorage* storage,
                         const std::vector<std::pair<PROPID, LONG>>& values) {
    std::vector<PROPSPEC> specs;
    std::vector<PROPVARIANT> vars;
    specs.reserve(values.size());
    vars.reserve(values.size());
    for (const auto& [id, value] : values) {
        specs.push_back(propSpec(id));
        PROPVARIANT var{};
        PropVariantInit(&var);
        var.vt = VT_I4;
        var.lVal = value;
        vars.push_back(var);
    }
    const HRESULT hr = storage->WriteMultiple(static_cast<ULONG>(specs.size()), specs.data(),
                                              vars.data(), 0);
    std::vector<PROPVARIANT>::iterator it = vars.begin();
    for (; it != vars.end(); ++it) PropVariantClear(&*it);
    if (FAILED(hr)) {
        std::wcerr << L"WriteMultiple fehlgeschlagen: " << hrText(hr) << L"\n";
        return false;
    }
    return true;
}

void probeWrite(IWiaItem2* item, const wchar_t* label, PROPID id, LONG value) {
    auto storage = itemStorage(item);
    if (!storage) return;
    std::wcout << label << L" Write-Probe id=" << id << L" value=" << value << L": ";
    const bool ok = writeLongProperties(storage.get(), {{id, value}});
    std::wcout << (ok ? L"ok" : L"FEHLER") << L"\n";
    PROPVARIANT back;
    if (readProperty(storage.get(), id, back)) {
        std::wcout << L"  Rueckgelesen: " << formatVariant(back) << L"\n";
        PropVariantClear(&back);
    }
}

bool writeGuidProperty(IWiaPropertyStorage* storage, PROPID id, const GUID& guid) {
    PROPSPEC spec = propSpec(id);
    PROPVARIANT var{};
    PropVariantInit(&var);
    var.vt = VT_CLSID;
    // Eigentum: puuid muss mit CoTaskMemAlloc alloziert sein -
    // PropVariantClear gibt ihn sonst als Heap-Zeiger frei (die
    // globale GUID-Konstante als Zeiger loest eine Heap-Korruption
    // aus; hardware-live beobachtet 2026-12-13).
    var.puuid = static_cast<GUID*>(CoTaskMemAlloc(sizeof(GUID)));
    if (var.puuid == nullptr) {
        std::wcerr << L"WriteMultiple (GUID): kein Speicher\n";
        return false;
    }
    *var.puuid = guid;
    const HRESULT hr = storage->WriteMultiple(1, &spec, &var, 0);
    PropVariantClear(&var);
    if (FAILED(hr)) {
        std::wcerr << L"WriteMultiple (GUID) fehlgeschlagen: " << hrText(hr) << L"\n";
        return false;
    }
    return true;
}

// XPOS/XEXTENT sind WIA-Pixel bei der gewaehlten Aufloesung (nicht
// 1/1000 Zoll). Abrunden, damit Vollformat-Werte nie ueber dem
// beworbenen Pixelmaximum (216 mm @300 dpi = 2550 px) landen.
LONG mmToPixels(double mm, LONG dpi) {
    if (dpi <= 0) return 0;
    return static_cast<LONG>(std::floor(mm * static_cast<double>(dpi) / 25.4));
}

void printHelp() {
    std::wcout << L"snapscan-wia-test.exe - WIA-Testclient (Etappe 5)\n"
                  L"  --list\n"
                  L"  --info [--device <text>]\n"
                  L"  --properties [--device <text>]\n"
                  L"  --probe [--device <text>]  Kandidaten-Properties einzeln lesen (Diagnose)\n"
                  L"  --scan --output <bmp> [--device <text>] [--dpi <n>] [--grey]\n"
                  L"       [--x-mm <n>] [--y-mm <n>] [--width-mm <n>] [--height-mm <n>]\n"
                  L"       [--simulate-cancel-ms <n>]\n";
}

struct Options {
    enum class Mode { List, Info, Properties, Scan, Probe, StoreProbe, Help } mode = Mode::List;
    std::wstring deviceFilter;
    std::wstring output;
    long dpi = 300;
    bool grey = false;
    double xMm = -1.0, yMm = -1.0, widthMm = -1.0, heightMm = -1.0;
    long cancelAfterMs = 0;
};

bool parseOptions(int argc, wchar_t** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        const auto needValue = [&](const wchar_t* name) -> std::wstring {
            if (i + 1 >= argc) throw std::wstring(name);
            return argv[++i];
        };
        try {
            if (arg == L"--list") options.mode = Options::Mode::List;
            else if (arg == L"--info") options.mode = Options::Mode::Info;
            else if (arg == L"--properties") options.mode = Options::Mode::Properties;
            else if (arg == L"--scan") options.mode = Options::Mode::Scan;
            else if (arg == L"--probe") options.mode = Options::Mode::Probe;
            else if (arg == L"--store-probe") options.mode = Options::Mode::StoreProbe;
            else if (arg == L"--help" || arg == L"-h") options.mode = Options::Mode::Help;
            else if (arg == L"--device") options.deviceFilter = needValue(L"--device");
            else if (arg == L"--output") options.output = needValue(L"--output");
            else if (arg == L"--dpi") options.dpi = std::stol(needValue(L"--dpi"));
            else if (arg == L"--grey") options.grey = true;
            else if (arg == L"--x-mm") options.xMm = std::stod(needValue(L"--x-mm"));
            else if (arg == L"--y-mm") options.yMm = std::stod(needValue(L"--y-mm"));
            else if (arg == L"--width-mm") options.widthMm = std::stod(needValue(L"--width-mm"));
            else if (arg == L"--height-mm") options.heightMm = std::stod(needValue(L"--height-mm"));
            else if (arg == L"--simulate-cancel-ms") options.cancelAfterMs = std::stol(needValue(L"--simulate-cancel-ms"));
            else {
                std::wcerr << L"Unbekannte Option: " << arg << L"\n";
                return false;
            }
        } catch (const std::wstring&) {
            std::wcerr << L"Fehlender Wert fuer Option.\n";
            return false;
        } catch (...) {
            std::wcerr << L"Ungueltiger Zahlenwert.\n";
            return false;
        }
    }
    if (options.mode == Options::Mode::Scan && options.output.empty()) {
        std::wcerr << L"--scan erfordert --output <bmp>\n";
        return false;
    }
    return true;
}

// Store-Probe (WFS-Eingrenzung, 2026-12-13): Fragt wie eine
// WIA-App per IWiaPropertyStorage::ReadMultiple alle PID-Bereiche
// ab und meldet je PID Erfolg/Wert oder "FEHLT". Eine vom Dienst
// nicht im Item-Store gefuehrte PID schlaegt hier fehl, ohne dass
// der Minidriver je aufgerufen wird (drvReadItemProperties wird
// nur fuer gefuehrte PIDs gerufen) — genau das WFS-Abbruchmuster
// nach dem 4103-Read. Trefferliste eingrenzen, welche Property
// WFS als Naechstes anfordert und die wir ehrlich nicht fuehren.
void storeProbeRange(IWiaPropertyStorage* storage, const wchar_t* itemName, PROPID first, PROPID last) {
    int okCount = 0;
    int missingCount = 0;
    for (PROPID pid = first; pid <= last; ++pid) {
        PROPVARIANT value;
        const bool ok = readProperty(storage, pid, value);
        std::wcout << (ok ? L"OK    " : L"FEHLT ") << itemName << L" pid=" << pid;
        if (ok) {
            std::wcout << L" wert=" << formatVariant(value);
            ++okCount;
        } else {
            ++missingCount;
        }
        std::wcout << L"\n" << std::flush;
        PropVariantClear(&value);
    }
    std::wcout << L" Bereich " << first << L"-" << last << L" (" << itemName
               << L"): OK=" << okCount << L" FEHLT=" << missingCount << L"\n";
}

} // namespace

// Baut die WIA-Objekte in einem eigenen Rahmen auf und gibt sie
// beim Verlassen wieder frei, BEVOR wmain CoUninitialize aufruft
// (COM-Zeiger nach CoUninitialize freizugeben waere ein Fehler).
int runWiaTest(const Options& options) {
    trace("runWiaTest: CoCreateInstance(WiaDevMgr2)");
    IWiaDevMgr2* manager = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WiaDevMgr2, nullptr, CLSCTX_LOCAL_SERVER,
                                  IID_IWiaDevMgr2, reinterpret_cast<void**>(&manager));
    trace("runWiaTest: CoCreateInstance zurueck");
    if (FAILED(hr) || manager == nullptr) {
        std::wcerr << L"WIA-Manager nicht verfuegbar (WIA-Dienst/Installation pruefen): "
                   << hrText(hr) << L"\n";
        return 1;
    }
    ComPtr<IWiaDevMgr2> managerPtr(manager);

    auto devices = enumerateDevices(managerPtr.get());
    trace("runWiaTest: enumerateDevices zurueck");
    std::wcout << L"WIA-Geraete: " << devices.size() << L"\n" << std::flush;
    for (std::size_t i = 0; i < devices.size(); ++i) {
        const DeviceEntry& d = *devices[i];
        std::wcout << L"  [" << i << L"] " << d.idText << L"\n"
                   << L"      Hersteller: " << d.vendor << L"\n"
                   << L"      Beschreibung: " << d.description << L"\n"
                   << L"      Name: " << d.name << L"  Typ: " << d.type << L"\n"
                   << L"      Port: " << d.port << L"  PnP: " << d.pnpId << L"\n";
    }
    if (options.mode == Options::Mode::List) {
        return devices.empty() ? 1 : 0;
    }
    if (devices.empty()) {
        std::wcerr << L"Kein WIA-Geraet gefunden (Treiber installiert? Scanner eingeschaltet?)\n";
        return 1;
    }

    DeviceEntry* selected = selectDevice(devices, options.deviceFilter);
    if (selected == nullptr) {
        std::wcerr << L"Kein Geraet fuer Filter '" << options.deviceFilter << L"'\n";
        return 1;
    }
    std::wcout << L"Gewaehltes Geraet: " << selected->idText << L"\n";

    ComPtr<IWiaItem2> root = createRoot(managerPtr.get(), *selected);
    if (!root) {
        std::wcerr << L"Wurzel-Item konnte nicht erstellt werden (Geraet belegt/offline?).\n";
        return 1;
    }
    const bool needFullInfo = options.mode != Options::Mode::Properties &&
                              options.mode != Options::Mode::Probe &&
                              options.mode != Options::Mode::StoreProbe;
    if (needFullInfo) {
        printItemInfo(root.get(), L"Wurzel");
    }
    ComPtr<IWiaItem2> flatbed = findFlatbed(root.get());
    if (!flatbed) {
        std::wcerr << L"Kein Flatbed-Item gefunden.\n";
        return 1;
    }
    if (options.mode == Options::Mode::Info) {
        printItemInfo(flatbed.get(), L"Flatbed");
        printFormats(flatbed.get());
        return 0;
    }
    if (options.mode == Options::Mode::Properties) {
        printItemInfo(flatbed.get(), L"Flatbed");
        return 0;
    }
    if (options.mode == Options::Mode::StoreProbe) {
        // Zuerst exakt die WFS-Sequenz (.36-Log) als Kontrolle,
        // dann die vollen PID-Bereiche je Item.
        const PROPID wfsSequence[] = {4125, 3103, 6165, 6166, 6147, 6148, 6147,
                                      6154, 6154, 6155, 6155, 6164, 4103};
        ComPtr<IWiaPropertyStorage> flatStorage = itemStorage(flatbed.get());
        if (flatStorage) {
            std::wcout << L"--- WFS-Sequenz (Flatbed) ---\n";
            for (PROPID pid : wfsSequence) {
                PROPVARIANT value;
                const bool ok = readProperty(flatStorage.get(), pid, value);
                std::wcout << (ok ? L"OK    " : L"FEHLT ") << L"Flatbed pid=" << pid;
                if (ok) std::wcout << L" wert=" << formatVariant(value);
                std::wcout << L"\n" << std::flush;
                PropVariantClear(&value);
            }
        }
        ComPtr<IWiaPropertyStorage> rootStorage = itemStorage(root.get());
        if (rootStorage) {
            storeProbeRange(rootStorage.get(), L"Wurzel", 3072, 3110);
        }
        if (flatStorage) {
            storeProbeRange(flatStorage.get(), L"Flatbed", 3072, 3110);
            storeProbeRange(flatStorage.get(), L"Flatbed", 4096, 4135);
            storeProbeRange(flatStorage.get(), L"Flatbed", 6144, 6185);
        }
        return 0;
    }
    if (options.mode == Options::Mode::Probe) {
        std::vector<PropertyDisplay> rootCandidates = rootProperties();
        rootCandidates.push_back({WIA_DPS_DOCUMENT_HANDLING_CAPACITY, L"Handling Capacity"});
        rootCandidates.push_back({WIA_IPS_DOCUMENT_HANDLING_SELECT, L"IPS Handling Select"});
        probeItem(root.get(), L"Wurzel", rootCandidates);
        std::vector<PropertyDisplay> flatCandidates = flatbedProperties();
        flatCandidates.push_back({WIA_IPS_MIN_HORIZONTAL_SIZE, L"Min Horizontal Size"});
        flatCandidates.push_back({WIA_IPS_MIN_VERTICAL_SIZE, L"Min Vertical Size"});
        flatCandidates.push_back({WIA_IPS_SEGMENTATION, L"Segmentation"});
        flatCandidates.push_back({WIA_IPS_SUPPORTS_CHILD_ITEM_CREATION, L"Supports Child Item Creation"});
        flatCandidates.push_back({WIA_IPS_PAGE_SIZE, L"Page Size"});
        flatCandidates.push_back({WIA_IPS_PAGE_WIDTH, L"Page Width"});
        flatCandidates.push_back({WIA_IPS_PAGE_HEIGHT, L"Page Height"});
        flatCandidates.push_back({WIA_IPS_ORIENTATION, L"Orientation"});
        flatCandidates.push_back({WIA_IPS_ROTATION, L"Rotation"});
        flatCandidates.push_back({WIA_IPS_DESKEW_X, L"Deskew X"});
        flatCandidates.push_back({WIA_IPS_DESKEW_Y, L"Deskew Y"});
        flatCandidates.push_back({WIA_IPS_DOCUMENT_HANDLING_SELECT, L"Handling Select (IPS)"});
        flatCandidates.push_back({WIA_IPS_PAGES, L"Pages"});
        flatCandidates.push_back({WIA_IPS_SHEET_FEEDER_REGISTRATION, L"Sheet Feeder Registration"});
        flatCandidates.push_back({WIA_IPA_PREFERRED_FORMAT, L"Preferred Format"});
        flatCandidates.push_back({WIA_IPA_BUFFER_SIZE, L"Buffer Size"});
        probeItem(flatbed.get(), L"Flatbed", flatCandidates);
        // Schreibproben wie die Windows-Apps (Test D): Root-SELECT und
        // Flatbed-Intent NONE in eigenen Batches.
        probeWrite(root.get(), L"Wurzel", WIA_DPS_DOCUMENT_HANDLING_SELECT, FLATBED);
        probeWrite(flatbed.get(), L"Flatbed", WIA_IPS_CUR_INTENT, 0);
        // Reproduktion Paint (Live-Befund 2026-12-13, Test D):
        // XEXTENT/YEXTENT sind Pixel. Vorschau @50 dpi = 425x584,
        // Vollformat @300 dpi = 2550x3507.
        auto flatStorage = itemStorage(flatbed.get());
        if (flatStorage) {
            const auto readBack = [&]() {
                const PROPID ids[] = {WIA_IPS_XRES, WIA_IPS_YRES,
                                      WIA_IPS_XEXTENT, WIA_IPS_YEXTENT};
                std::wcout << L"  store:";
                for (PROPID id : ids) {
                    PROPVARIANT v;
                    if (readProperty(flatStorage.get(), id, v)) {
                        std::wcout << L" " << id << L"=" << formatVariant(v);
                        PropVariantClear(&v);
                    } else {
                        std::wcout << L" " << id << L"=<fehler>";
                    }
                }
                std::wcout << L"\n" << std::flush;
            };
            const auto batch = [&](const wchar_t* label,
                                   const std::vector<std::pair<PROPID, LONG>>& values) {
                const bool ok = writeLongProperties(flatStorage.get(), values);
                std::wcout << label << L": " << (ok ? L"ok" : L"FEHLER") << L"\n";
                readBack();
                std::wcout << std::flush;
            };
            // Paint-Sequenz in Pixel-Semantik (Fix .27): Vorschau
            // @50 dpi, dann Restore @300 dpi mit Vollformat-Pixeln.
            batch(L"Single XRES=50 (Paint-Vorschau Schritt 1)", {{WIA_IPS_XRES, 50}});
            batch(L"Single YRES=50 (Paint-Vorschau Schritt 2)", {{WIA_IPS_YRES, 50}});
            batch(L"Single XEXTENT=425", {{WIA_IPS_XEXTENT, 425}});
            batch(L"Single XEXTENT=2000 (ausserhalb @50dpi)", {{WIA_IPS_XEXTENT, 2000}});
            batch(L"Multi Vorschau [50,50,425,584]",
                  {{WIA_IPS_XRES, 50}, {WIA_IPS_YRES, 50},
                   {WIA_IPS_XEXTENT, 425}, {WIA_IPS_YEXTENT, 584}});
            batch(L"Multi Restore [300,300,2550,3507]",
                  {{WIA_IPS_XRES, 300}, {WIA_IPS_YRES, 300},
                   {WIA_IPS_XEXTENT, 2550}, {WIA_IPS_YEXTENT, 3507}});
            batch(L"Multi Restore gerundet [300,300,2551,3508] (Paint)",
                  {{WIA_IPS_XRES, 300}, {WIA_IPS_YRES, 300},
                   {WIA_IPS_XEXTENT, 2551}, {WIA_IPS_YEXTENT, 3508}});
            batch(L"Single XEXTENT=425", {{WIA_IPS_XEXTENT, 425}});
            batch(L"Single XEXTENT=2550 (Vollformat px)", {{WIA_IPS_XEXTENT, 2550}});
        }
        return 0;
    }

    // --scan
    auto storage = itemStorage(flatbed.get());
    if (!storage) {
        std::wcerr << L"Kein IWiaPropertyStorage am Flatbed-Item.\n";
        return 1;
    }
    const LONG intent = options.grey ? WIA_INTENT_IMAGE_TYPE_GRAYSCALE : WIA_INTENT_IMAGE_TYPE_COLOR;
    std::vector<std::pair<PROPID, LONG>> writes = {
        {WIA_IPS_XRES, static_cast<LONG>(options.dpi)},
        {WIA_IPS_YRES, static_cast<LONG>(options.dpi)},
        {WIA_IPS_CUR_INTENT, intent},
        {WIA_IPA_DEPTH, options.grey ? 8 : 24},
    };
    if (options.xMm >= 0) writes.push_back({WIA_IPS_XPOS, mmToPixels(options.xMm, static_cast<LONG>(options.dpi))});
    if (options.yMm >= 0) writes.push_back({WIA_IPS_YPOS, mmToPixels(options.yMm, static_cast<LONG>(options.dpi))});
    if (options.widthMm > 0) writes.push_back({WIA_IPS_XEXTENT, mmToPixels(options.widthMm, static_cast<LONG>(options.dpi))});
    if (options.heightMm > 0) writes.push_back({WIA_IPS_YEXTENT, mmToPixels(options.heightMm, static_cast<LONG>(options.dpi))});
    trace("scan: WriteMultiple LONGs");
    if (!writeLongProperties(storage.get(), writes)) {
        return 1;
    }
    trace("scan: LONGs geschrieben, FORMAT-GUID");
    if (!writeGuidProperty(storage.get(), WIA_IPA_FORMAT, WiaImgFmt_BMP)) {
        return 1;
    }
    trace("scan: FORMAT geschrieben, TYMED");
    // Diagnose-Probe (Live-Debug 2026-12-13): SNAPSCAN_WIA_SKIP_TYMED=1
    // laesst das TYMED-Schreiben aus (Sample setzt vor Download nur FORMAT).
    if (GetEnvironmentVariableW(L"SNAPSCAN_WIA_SKIP_TYMED", nullptr, 0) == 0 &&
        !writeLongProperties(storage.get(), {{WIA_IPA_TYMED, TYMED_FILE}})) {
        return 1;
    }
    trace("scan: TYMED geschrieben, Transfer-Schnittstelle");

    // Diagnose: tatsaechlicher FORMAT/TYMED-Stand am Item vor dem Transfer
    // (Live-Befund 2026-12-13: Download endete mit E_INVALIDARG, ohne dass
    // der Dienst GetNextStream oder den Treiber aufgerufen haette).
    {
        PROPSPEC specs[2] = {propSpec(WIA_IPA_FORMAT), propSpec(WIA_IPA_TYMED)};
        PROPVARIANT vars[2]{};
        PropVariantInit(&vars[0]);
        PropVariantInit(&vars[1]);
        const HRESULT hrRead = storage->ReadMultiple(2, specs, vars);
        std::wcerr << L"[Readback] hr=" << hrText(hrRead) << L" FORMAT="
                   << ((hrRead == S_OK && vars[0].vt == VT_CLSID && vars[0].puuid != nullptr)
                           ? guidText(*vars[0].puuid)
                           : std::wstring(L"<fehlt>"))
                   << L" TYMED=" << vars[1].lVal << L"\n";
        PropVariantClear(&vars[0]);
        PropVariantClear(&vars[1]);
    }

    IWiaTransfer* transfer2 = nullptr;
    hr = flatbed->QueryInterface(IID_IWiaTransfer, reinterpret_cast<void**>(&transfer2));
    trace("scan: IWiaTransfer-QI zurueck");
    if (SUCCEEDED(hr) && transfer2 != nullptr) {
        // WIA-2.0-Weg (Live-Befund 2026-12-13): IWiaItem2 exponiert
        // IWiaTransfer, nicht die Legacy-Schnittstelle IWiaDataTransfer
        // (QI auf diese lieferte E_NOINTERFACE). Der Dienst fragt den
        // Zielstrom ueber IWiaTransferCallback::GetNextStream ab.
        ComPtr<IWiaTransfer> transfer2Ptr(transfer2);
        auto* callback = new DownloadCallback(options.output, options.cancelAfterMs);
        // Sample-Reihenfolge (MS DataTransfer): Folder-Items zuerst mit
        // WIA_TRANSFER_ACQUIRE_CHILDREN, dann das Item selbst mit Flag 0.
        LONG flatbedType = 0;
        flatbed->GetItemType(&flatbedType);
        // Diagnose-Probe: SNAPSCAN_WIA_FORCE_CHILDREN=1 erzwingt den
        // Kinder-Download auch ohne sichtbares Folder-Bit im Item-Typ.
        if ((flatbedType & WiaItemTypeFolder) != 0 ||
            GetEnvironmentVariableW(L"SNAPSCAN_WIA_FORCE_CHILDREN", nullptr, 0) > 0) {
            trace("scan: IWiaTransfer::Download (Kinder)");
            const HRESULT hrChildren =
                transfer2Ptr->Download(WIA_TRANSFER_ACQUIRE_CHILDREN, callback);
            std::wcerr << L"\n[Download Kinder] hr=" << hrText(hrChildren) << L"\n";
        }
        trace("scan: IWiaTransfer::Download");
        hr = transfer2Ptr->Download(0, callback);
        trace("scan: Download zurueck");
        callback->Release();
        if (FAILED(hr)) {
            std::wcerr << L"Scan/Transfer fehlgeschlagen: " << hrText(hr) << L"\n";
            std::error_code ec;
            std::filesystem::remove(options.output, ec);
            return 1;
        }
    } else {
        // Legacy-Fallback: Dienste/Geraete, die IWiaDataTransfer anbieten.
        IWiaDataTransfer* transfer = nullptr;
        const HRESULT hrData = flatbed->QueryInterface(
            IID_IWiaDataTransfer, reinterpret_cast<void**>(&transfer));
        trace("scan: IWiaDataTransfer-QI (Fallback) zurueck");
        if (FAILED(hrData) || transfer == nullptr) {
            std::wcerr << L"Kein IWiaTransfer/IWiaDataTransfer: " << hrText(hr) << L" / "
                       << hrText(hrData) << L"\n";
            return 1;
        }
        ComPtr<IWiaDataTransfer> transferPtr(transfer);

        IStream* stream = nullptr;
        hr = SHCreateStreamOnFileW(options.output.c_str(),
                                   STGM_CREATE | STGM_WRITE | STGM_DIRECT, &stream);
        if (FAILED(hr) || stream == nullptr) {
            std::wcerr << L"Zieldatei kann nicht erstellt werden: " << hrText(hr) << L"\n";
            return 1;
        }
        ComPtr<IStream> streamPtr(stream);

        ProgressCallback* callback = new ProgressCallback(options.cancelAfterMs);
        STGMEDIUM medium{};
        medium.tymed = TYMED_FILE;
        medium.pstm = streamPtr.get();
        medium.pUnkForRelease = streamPtr.get();
        streamPtr->AddRef(); // Referenz fuer pUnkForRelease/ReleaseStgMedium
        trace("scan: idtGetData");
        hr = transferPtr->idtGetData(&medium, callback);
        trace("scan: idtGetData zurueck");
        callback->Release();
        // ReleaseStgMedium gibt die von uns vor dem Aufruf zusaetzlich
        // genommene Referenz (AddRef oben) wieder ab; streamPtr haelt
        // weiterhin die urspruengliche Referenz und gibt sie beim
        // Zerstoeren (reset) genau einmal frei.
        trace("scan: ReleaseStgMedium");
        ReleaseStgMedium(&medium);
        trace("scan: ReleaseStgMedium zurueck");

        if (FAILED(hr)) {
            std::wcerr << L"Scan/Transfer fehlgeschlagen: " << hrText(hr) << L"\n";
            streamPtr.reset();
            std::error_code ec;
            std::filesystem::remove(options.output, ec);
            return 1;
        }
        streamPtr.reset();
    }
    std::error_code ec;
    const auto size = std::filesystem::file_size(options.output, ec);
    if (ec || size <= 54) {
        std::wcerr << L"Ausgabedatei fehlt oder sieht vollstaendig aus (Groesse "
                   << (ec ? 0 : size) << L").\n";
        if (!ec) std::filesystem::remove(options.output, ec);
        return 1;
    }
    std::wcout << L"Scan gespeichert: " << options.output << L" (" << size << L" Byte)\n";
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    Options options;
    if (!parseOptions(argc, argv, options)) {
        printHelp();
        return 2;
    }
    if (options.mode == Options::Mode::Help) {
        printHelp();
        return 0;
    }
    SetConsoleCtrlHandler(consoleHandler, TRUE);
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(comHr) && comHr != RPC_E_CHANGED_MODE) {
        std::wcerr << L"CoInitializeEx fehlgeschlagen: " << hrText(comHr) << L"\n";
        return 1;
    }
    const int result = runWiaTest(options);
    CoUninitialize();
    return result;
}
