#include "snapscan/transport.h"

#include "snapscan/log.h"

#include <windows.h>

#include <cfgmgr32.h>
// INITGUID muss vor devpkey.h stehen, damit DEFINE_DEVPROPKEY die
// DEVPKEY_Device_*-Konstanten als SELECTANY definiert (sonst LNK2001).
#define INITGUID
#include <devpkey.h>
#undef INITGUID
#include <setupapi.h>
#include <winioctl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <vector>

namespace snapscan {
namespace {

// Die beiden von Windows für dieses Gerät bekannt gegebenen Schnittstellen.
// Die Image-Klasse (usbscan.sys/STI) wird vor der generischen USB-Klasse
// versucht; die Eignung wird nach CreateFile per Descriptor-IOCTL geprüft.
constexpr GUID kGuidDevInterfaceImage = {
    0x6bdd1fc6, 0x810f, 0x11d0, {0xbe, 0xc7, 0x08, 0x00, 0x2b, 0xe2, 0x09, 0x2f}};
constexpr GUID kGuidDevInterfaceUsbDevice = {
    0xa5dcbf10, 0x6530, 0x11d2, {0x90, 0x1f, 0x00, 0xc0, 0x4f, 0xb9, 0x51, 0xed}};

constexpr std::uint16_t kEpsonVendorId = 0x04b8;
constexpr std::uint16_t kPerfection2480ProductId = 0x0121;

// Minimale, ABI-gleiche Nachbildung der öffentlichen usbscan.h-Strukturen.
// Dadurch wird kein WDK für die User-Mode-Bibliothek benötigt. Die Layouts
// entsprechen dem Microsoft-Header (Packung 8) und den DDI-Dokumenten.
#pragma pack(push, 8)
struct SsIoBlock {
    unsigned uOffset;
    unsigned uLength;
    PUCHAR pbyData;
    unsigned uIndex;
};

struct SsIoBlockEx {
    unsigned uOffset;
    unsigned uLength;
    PUCHAR pbyData;
    unsigned uIndex;
    UCHAR bRequest;
    UCHAR bmRequestType;
    UCHAR fTransferDirectionIn;
    UCHAR reserved;
};

struct SsDeviceDescriptor {
    USHORT usVendorId;
    USHORT usProductId;
    USHORT usBcdDevice;
    USHORT usLanguageId;
};

struct SsGetDescriptor {
    UCHAR DescriptorType;
    UCHAR Index;
    USHORT LanguageId;
};

enum SsRawPipeType : std::uint32_t {
    SsPipeControl = 0,
    SsPipeIsochronous = 1,
    SsPipeBulk = 2,
    SsPipeInterrupt = 3,
};

struct SsPipeInformation {
    USHORT MaximumPacketSize;
    UCHAR EndpointAddress;
    UCHAR Interval;
    SsRawPipeType PipeType;
};

struct SsPipeConfiguration {
    ULONG NumberOfPipes;
    SsPipeInformation PipeInfo[8];
};

struct SsTimeout {
    ULONG TimeoutRead;
    ULONG TimeoutWrite;
    ULONG TimeoutEvent;
};
#pragma pack(pop)

constexpr DWORD kFileDeviceUsbScan = 0x8000;
constexpr DWORD kIoctlIndex = 0x0800;
constexpr DWORD kIoctlGetDeviceDescriptor =
    CTL_CODE(kFileDeviceUsbScan, kIoctlIndex + 6, METHOD_BUFFERED, FILE_ANY_ACCESS);
constexpr DWORD kIoctlGetUsbDescriptor =
    CTL_CODE(kFileDeviceUsbScan, kIoctlIndex + 8, METHOD_BUFFERED, FILE_ANY_ACCESS);
constexpr DWORD kIoctlSendUsbRequest =
    CTL_CODE(kFileDeviceUsbScan, kIoctlIndex + 9, METHOD_BUFFERED, FILE_ANY_ACCESS);
constexpr DWORD kIoctlGetPipeConfiguration =
    CTL_CODE(kFileDeviceUsbScan, kIoctlIndex + 10, METHOD_BUFFERED, FILE_ANY_ACCESS);
constexpr DWORD kIoctlSetTimeout =
    CTL_CODE(kFileDeviceUsbScan, kIoctlIndex + 11, METHOD_BUFFERED, FILE_ANY_ACCESS);

std::string wideToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), size,
                        nullptr, nullptr);
    return out;
}

std::wstring multiSzToWide(const std::vector<wchar_t>& buffer) {
    std::wstring out;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= buffer.size(); ++i) {
        if (i == buffer.size() || buffer[i] == L'\0') {
            if (i > start) {
                if (!out.empty()) {
                    out += L';';
                }
                out.append(buffer.data() + start, i - start);
            }
            start = i + 1;
            if (i == buffer.size()) {
                break;
            }
        }
    }
    return out;
}

std::vector<std::wstring> registryMultiSz(HDEVINFO devices, SP_DEVINFO_DATA* data, DWORD property) {
    std::vector<wchar_t> buffer(1024, L'\0');
    DWORD type = 0;
    DWORD required = 0;
    const BOOL ok = SetupDiGetDeviceRegistryPropertyW(devices, data, property, &type,
                                                      reinterpret_cast<PBYTE>(buffer.data()),
                                                      static_cast<DWORD>(buffer.size() * sizeof(wchar_t)),
                                                      &required);
    if (!ok && GetLastError() == ERROR_INSUFFICIENT_BUFFER && required > 0) {
        buffer.assign((required / sizeof(wchar_t)) + 1, L'\0');
        if (!SetupDiGetDeviceRegistryPropertyW(devices, data, property, &type,
                                               reinterpret_cast<PBYTE>(buffer.data()), required, &required)) {
            return {};
        }
    } else if (!ok) {
        return {};
    }
    std::vector<std::wstring> values;
    std::size_t start = 0;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        if (buffer[i] == L'\0') {
            if (i > start) {
                values.emplace_back(buffer.data() + start, i - start);
            }
            start = i + 1;
            if (i + 1 < buffer.size() && buffer[i + 1] == L'\0') {
                break;
            }
        }
    }
    return values;
}

std::string registryString(HDEVINFO devices, SP_DEVINFO_DATA* data, DWORD property) {
    std::vector<wchar_t> buffer(1024, L'\0');
    DWORD type = 0;
    DWORD required = 0;
    const BOOL ok = SetupDiGetDeviceRegistryPropertyW(devices, data, property, &type,
                                                      reinterpret_cast<PBYTE>(buffer.data()),
                                                      static_cast<DWORD>(buffer.size() * sizeof(wchar_t)),
                                                      &required);
    if (!ok && GetLastError() == ERROR_INSUFFICIENT_BUFFER && required > 0) {
        buffer.assign((required / sizeof(wchar_t)) + 1, L'\0');
        if (!SetupDiGetDeviceRegistryPropertyW(devices, data, property, &type,
                                               reinterpret_cast<PBYTE>(buffer.data()), required, &required)) {
            return {};
        }
    } else if (!ok) {
        return {};
    }
    std::size_t length = 0;
    while (length < buffer.size() && buffer[length] != L'\0') {
        ++length;
    }
    return wideToUtf8(std::wstring(buffer.data(), length));
}

std::string devNodeString(DEVINST devInst, const DEVPROPKEY& key) {
    std::vector<BYTE> buffer(2048, 0);
    DEVPROPTYPE type = 0;
    ULONG required = 0;
    CONFIGRET result = CM_Get_DevNode_PropertyW(devInst, &key, &type, buffer.data(),
                                                reinterpret_cast<PULONG>(&required), 0);
    if (result == CR_BUFFER_SMALL && required > 0) {
        buffer.assign(required, 0);
        result = CM_Get_DevNode_PropertyW(devInst, &key, &type, buffer.data(), &required, 0);
    }
    if (result != CR_SUCCESS) {
        return {};
    }
    if (type == DEVPROP_TYPE_STRING) {
        const auto* text = reinterpret_cast<const wchar_t*>(buffer.data());
        std::size_t length = 0;
        while (length * sizeof(wchar_t) < buffer.size() && text[length] != L'\0') {
            ++length;
        }
        return wideToUtf8(std::wstring(text, length));
    }
    if (type == DEVPROP_TYPE_STRING_LIST) {
        std::vector<wchar_t> wide(buffer.size() / sizeof(wchar_t));
        std::memcpy(wide.data(), buffer.data(), wide.size() * sizeof(wchar_t));
        return wideToUtf8(multiSzToWide(wide));
    }
    return {};
}

std::string devNodeDriverDate(DEVINST devInst) {
    FILETIME fileTime{};
    DEVPROPTYPE type = 0;
    ULONG required = sizeof(fileTime);
    const CONFIGRET result = CM_Get_DevNode_PropertyW(devInst, &DEVPKEY_Device_DriverDate, &type,
                                                      reinterpret_cast<PBYTE>(&fileTime), &required, 0);
    if (result != CR_SUCCESS) {
        return {};
    }
    SYSTEMTIME systemTime{};
    if (!FileTimeToSystemTime(&fileTime, &systemTime)) {
        return {};
    }
    std::ostringstream stream;
    stream << std::setfill('0') << std::setw(4) << systemTime.wYear << '-'
           << std::setw(2) << systemTime.wMonth << '-' << std::setw(2) << systemTime.wDay;
    return stream.str();
}

bool parseUsbId(const std::wstring& text, std::uint16_t& value) {
    const std::size_t pos = text.find(L"VID_");
    if (pos == std::wstring::npos || pos + 4 + 4 > text.size()) {
        return false;
    }
    try {
        value = static_cast<std::uint16_t>(std::stoul(text.substr(pos + 4, 4), nullptr, 16));
        return true;
    } catch (...) {
        return false;
    }
}

TransportError makeError(TransportStatus status, DWORD win32Error, std::string message) {
    TransportError error;
    error.status = status;
    error.win32Error = win32Error;
    error.message = std::move(message);
    return error;
}

TransportStatus mapWin32Error(DWORD error) {
    switch (error) {
        case ERROR_ACCESS_DENIED:
        case ERROR_SHARING_VIOLATION:
            return TransportStatus::AccessDenied;
        case ERROR_SEM_TIMEOUT:
        case ERROR_IO_PENDING:
        case ERROR_OPERATION_ABORTED:
            return TransportStatus::Timeout;
        case ERROR_DEVICE_NOT_CONNECTED:
        case ERROR_NO_SUCH_DEVICE:
            return TransportStatus::DeviceGone;
        case ERROR_NOT_FOUND:
            return TransportStatus::NotFound;
        case ERROR_INVALID_PARAMETER:
            return TransportStatus::InvalidArgument;
        default:
            return TransportStatus::IoError;
    }
}

void destroyIfValid(HDEVINFO devices) {
    if (devices != nullptr && devices != INVALID_HANDLE_VALUE) {
        SetupDiDestroyDeviceInfoList(devices);
    }
}

} // namespace
namespace {

std::vector<std::string> collectInterfacePaths(DEVINST devInst) {
    std::vector<std::string> paths;
    const GUID guids[] = {kGuidDevInterfaceImage, kGuidDevInterfaceUsbDevice};
    for (const GUID& guid : guids) {
        HDEVINFO set = SetupDiGetClassDevs(&guid, nullptr, nullptr,
                                           DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (set == INVALID_HANDLE_VALUE) {
            continue;
        }
        for (DWORD index = 0;; ++index) {
            SP_DEVICE_INTERFACE_DATA iface{};
            iface.cbSize = sizeof(iface);
            if (!SetupDiEnumDeviceInterfaces(set, nullptr, &guid, index, &iface)) {
                break;
            }
            DWORD required = 0;
            if (!SetupDiGetDeviceInterfaceDetailW(set, &iface, nullptr, 0, &required, nullptr) &&
                GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
                continue;
            }
            std::vector<char> buffer(required);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            SP_DEVINFO_DATA devInfo{};
            devInfo.cbSize = sizeof(devInfo);
            if (SetupDiGetDeviceInterfaceDetailW(set, &iface, detail, required, &required, &devInfo) &&
                devInfo.DevInst == devInst) {
                paths.emplace_back(wideToUtf8(detail->DevicePath));
            }
        }
        destroyIfValid(set);
    }
    return paths;
}

std::string deviceStatusText(DEVINST devInst) {
    ULONG status = 0;
    ULONG problem = 0;
    if (CM_Get_DevNode_Status(&status, &problem, devInst, 0) != CR_SUCCESS) {
        return "nicht verfügbar (CM_Get_DevNode_Status fehlgeschlagen)";
    }
    std::ostringstream stream;
    stream << "Status=0x" << std::hex << status;
    if (problem != 0) {
        stream << " Problem=0x" << problem;
    }
    if ((status & DN_STARTED) != 0) {
        stream << " gestartet";
    }
    return stream.str();
}

std::string joinWide(const std::vector<std::wstring>& values) {
    std::string out;
    for (const std::wstring& value : values) {
        if (!out.empty()) {
            out += ';';
        }
        out += wideToUtf8(value);
    }
    return out;
}

} // namespace

class UsbscanTransport final : public IScannerTransport {
public:
    UsbscanTransport() = default;
    ~UsbscanTransport() override { close(); }

    std::vector<DeviceCandidate> enumerateDevices() override {
        std::vector<DeviceCandidate> candidates;
        HDEVINFO devices = SetupDiGetClassDevs(nullptr, L"USB", nullptr,
                                               DIGCF_PRESENT | DIGCF_ALLCLASSES);
        if (devices == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            lastError_ = makeError(TransportStatus::IoError, error,
                                   "SetupDiGetClassDevs(USB) fehlgeschlagen");
            if (logger_) {
                logger_->error("Transport", lastError_.message);
            }
            return candidates;
        }

        for (DWORD index = 0;; ++index) {
            SP_DEVINFO_DATA data{};
            data.cbSize = sizeof(data);
            if (!SetupDiEnumDeviceInfo(devices, index, &data)) {
                break;
            }
            DEVINST devInst = data.DevInst;
            const std::vector<std::wstring> hardwareIds =
                registryMultiSz(devices, &data, SPDRP_HARDWAREID);
            std::uint16_t vendorId = 0;
            std::uint16_t productId = 0;
            bool parsed = false;
            for (const std::wstring& id : hardwareIds) {
                if (!parseUsbId(id, vendorId)) {
                    continue;
                }
                // PID steht im selben Hardware-ID-String hinter dem VID-Feld,
                // z. B. USB\\VID_04B8&PID_0121\\5&... Nicht mit VID_ verwechseln.
                const std::size_t pidPos = id.find(L"PID_");
                if (pidPos != std::wstring::npos && pidPos + 8 <= id.size()) {
                    try {
                        productId = static_cast<std::uint16_t>(
                            std::stoul(id.substr(pidPos + 4, 4), nullptr, 16));
                    } catch (...) {
                        productId = 0;
                    }
                }
                parsed = true;
                break;
            }
            if (!parsed || vendorId != kEpsonVendorId) {
                continue; // Nur Epson-Geräte werden als Kandidaten geführt.
            }

            DeviceInfo candidate;
            candidate.vendorId = vendorId;
            candidate.productId = productId;
            candidate.hardwareIds = joinWide(hardwareIds);
            candidate.compatibleIds = joinWide(registryMultiSz(devices, &data, SPDRP_COMPATIBLEIDS));

            wchar_t instanceId[MAX_DEVICE_ID_LEN] = {};
            if (CM_Get_Device_IDW(devInst, instanceId, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS) {
                candidate.deviceInstanceId = wideToUtf8(instanceId);
            }

            candidate.manufacturerName = registryString(devices, &data, SPDRP_MFG);
            std::string friendly = registryString(devices, &data, SPDRP_FRIENDLYNAME);
            if (friendly.empty()) {
                friendly = registryString(devices, &data, SPDRP_DEVICEDESC);
            }
            candidate.productName = friendly;
            candidate.deviceStatus = deviceStatusText(devInst);

            candidate.driver.service = devNodeString(devInst, DEVPKEY_Device_Service);
            candidate.driver.description = devNodeString(devInst, DEVPKEY_Device_DriverDesc);
            candidate.driver.provider = devNodeString(devInst, DEVPKEY_Device_DriverProvider);
            candidate.driver.version = devNodeString(devInst, DEVPKEY_Device_DriverVersion);
            candidate.driver.infPath = devNodeString(devInst, DEVPKEY_Device_DriverInfPath);
            candidate.driver.infSection = devNodeString(devInst, DEVPKEY_Device_DriverInfSection);
            candidate.driver.date = devNodeDriverDate(devInst);
            candidate.driver.available = !candidate.driver.service.empty() ||
                                         !candidate.driver.provider.empty() ||
                                         !candidate.driver.infPath.empty();

            candidate.interfacePaths = collectInterfacePaths(devInst);
            candidate.deviceInterfacePath = candidate.interfacePaths.empty()
                                                ? std::string()
                                                : candidate.interfacePaths.front();
            candidate.recognized2480 = vendorId == kEpsonVendorId &&
                                       productId == kPerfection2480ProductId;
            {
                std::string serviceLower = candidate.driver.service;
                std::transform(serviceLower.begin(), serviceLower.end(), serviceLower.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                candidate.usbscanBound = serviceLower == "usbscan";
            }
            candidate.supportedScanner = candidate.recognized2480 && candidate.usbscanBound;
            if (candidate.supportedScanner) {
                candidate.supportReason =
                    "Unterstützt: Epson Perfection 2480 Photo über usbscan.sys";
            } else if (candidate.recognized2480) {
                candidate.supportReason =
                    "Gerät erkannt, aber der Kernel-Service ist nicht usbscan; "
                    "es werden keine Scannerkommandos über einen anderen Transport gesendet.";
            } else {
                candidate.supportReason =
                    "Nicht unterstütztes Epson-Gerät (VID/PID passt nicht zum Perfection 2480 Photo).";
            }
            candidates.push_back(std::move(candidate));
        }
        destroyIfValid(devices);
        lastError_ = TransportError{};
        if (logger_) {
            logger_->info("Transport", "Geräteaufzählung abgeschlossen: " +
                                       std::to_string(candidates.size()) + " Epson-Kandidat(en)");
        }
        return candidates;
    }

    TransportResult open(const DeviceCandidate& candidate) override;
    void close() override;
    [[nodiscard]] bool isOpen() const override { return handle_ != INVALID_HANDLE_VALUE; }

    TransportResult bulkRead(std::span<std::uint8_t> buffer, std::size_t& bytesRead,
                             std::uint8_t endpointAddress) override;
    TransportResult bulkWrite(std::span<const std::uint8_t> data, std::size_t& bytesWritten,
                              std::uint8_t endpointAddress) override;
    TransportResult controlTransfer(const ControlTransferRequest& request,
                                    std::size_t& bytesTransferred) override;

    [[nodiscard]] DeviceInfo getDeviceInfo() const override { return current_; }
    [[nodiscard]] TransportError getLastError() const override { return lastError_; }

    void setTimeout(std::uint32_t milliseconds) override {
        timeout_ = milliseconds == 0 ? 10000 : milliseconds;
        if (timeout_ > 214000) {
            timeout_ = 214000; // usbscan.sys lässt maximal 214 s zu (DDL-Doku).
        }
        if (isOpen()) {
            SsTimeout values{timeout_, timeout_, timeout_};
            DWORD returned = 0;
            if (!DeviceIoControl(handle_, kIoctlSetTimeout, &values, sizeof(values),
                                 nullptr, 0, &returned, nullptr)) {
                const DWORD error = GetLastError();
                lastError_ = makeError(mapWin32Error(error), error,
                                       "IOCTL_SET_TIMEOUT fehlgeschlagen");
                if (logger_) {
                    logger_->warn("Transport", lastError_.message);
                }
                return;
            }
            lastError_ = TransportError{};
        }
    }

    [[nodiscard]] std::uint32_t getTimeout() const override { return timeout_; }
    [[nodiscard]] std::string transportName() const override {
        return "usbscan.sys (Microsoft USB Scanner Class Driver)";
    }
    void setLogger(Logger* logger) override { logger_ = logger; }

private:
    TransportResult refreshDeviceInfo();
    void logTransfer(std::string_view direction, std::string_view operation,
                     std::optional<int> endpoint, std::span<const std::uint8_t> data,
                     double elapsedMilliseconds, DWORD win32Error) const {
        if (!logger_) {
            return;
        }
        TransferLogContext context;
        context.direction = direction;
        context.operation = operation;
        context.endpoint = endpoint;
        context.elapsedMilliseconds = elapsedMilliseconds;
        context.timeoutMilliseconds = timeout_;
        context.win32Error = win32Error;
        logger_->transfer(context, data);
    }

    HANDLE handle_ = INVALID_HANDLE_VALUE;
    DeviceCandidate current_;
    mutable TransportError lastError_;
    Logger* logger_ = nullptr;
    std::uint32_t timeout_ = 10000;
};
TransportResult UsbscanTransport::open(const DeviceCandidate& candidate) {
    const auto started = std::chrono::steady_clock::now();
    auto elapsed = [&]() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - started)
            .count();
    };

    if (isOpen() && current_.deviceInstanceId == candidate.deviceInstanceId &&
        !candidate.deviceInstanceId.empty()) {
        TransportResult result;
        result.elapsedMilliseconds = static_cast<double>(elapsed());
        lastError_ = TransportError{};
        return result;
    }
    if (isOpen()) {
        close();
    }
    if (!isSupportedEpson2480(candidate)) {
        lastError_ = makeError(TransportStatus::Unsupported, ERROR_NOT_SUPPORTED,
                               candidate.supportReason.empty()
                                   ? "Gerät wird über usbscan.sys nicht unterstützt"
                                   : candidate.supportReason);
        TransportResult result;
        result.error = lastError_;
        result.elapsedMilliseconds = static_cast<double>(elapsed());
        return result;
    }

    std::vector<std::string> paths = candidate.interfacePaths;
    if (!candidate.deviceInterfacePath.empty() &&
        std::find(paths.begin(), paths.end(), candidate.deviceInterfacePath) == paths.end()) {
        paths.insert(paths.begin(), candidate.deviceInterfacePath);
    }
    if (paths.empty()) {
        lastError_ = makeError(TransportStatus::NotFound, ERROR_NOT_FOUND,
                               "Kein Geräte-Schnittstellenpfad für den Kandidaten vorhanden");
        TransportResult result;
        result.error = lastError_;
        return result;
    }

    TransportError firstError;
    bool haveFirstError = false;
    for (const std::string& path : paths) {
        HANDLE handle = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            TransportError mapped = makeError(mapWin32Error(error), error,
                                              "CreateFile für USBSCAN-Schnittstelle fehlgeschlagen");
            if (logger_) {
                logger_->warn("Transport", mapped.message + " (Win32=" + std::to_string(error) + ")");
            }
            if (!haveFirstError) {
                firstError = mapped;
                haveFirstError = true;
            }
            continue;
        }

        handle_ = handle;
        current_ = candidate;
        current_.deviceInterfacePath = path;
        TransportResult refresh = refreshDeviceInfo();
        const double refreshElapsed = static_cast<double>(elapsed());
        if (!refresh.ok()) {
            if (logger_) {
                logger_->warn("Transport", "Schnittstelle ist nicht usbscan-geeignet: " + path);
            }
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
            current_ = DeviceInfo{};
            if (!haveFirstError) {
                firstError = refresh.error;
                haveFirstError = true;
            }
            continue;
        }

        setTimeout(timeout_);
        lastError_ = TransportError{};
        if (logger_) {
            logger_->info("Transport", "Gerät geöffnet über " + path);
        }
        TransportResult result;
        result.elapsedMilliseconds = refreshElapsed;
        return result;
    }

    lastError_ = haveFirstError ? firstError
                                : makeError(TransportStatus::IoError, ERROR_GEN_FAILURE,
                                            "Geräteöffnung fehlgeschlagen");
    TransportResult result;
    result.error = lastError_;
    result.elapsedMilliseconds = static_cast<double>(elapsed());
    return result;
}

void UsbscanTransport::close() {
    if (handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
        if (logger_) {
            logger_->info("Transport", "Gerät geschlossen");
        }
    }
    current_ = DeviceInfo{};
}

struct BulkTransferOutcome {
    bool ok = false;
    bool timedOut = false;
    DWORD bytes = 0;
    DWORD win32Error = 0;
};

// Overlapped Bulk-I/O mit echtem Timeout: usbscan.sys ignoriert das
// IOCTL-Timeout bei hängenden Reads (Gerät startet neu / Bootloader
// antwortet nicht), ein synchrones ReadFile hing dann >10 min
// (Hardwaretest 2026-12-12). Hier wird nach timeoutMs mit CancelIoEx
// abgebrochen; das entspricht dem SANE/libusb-Timeoutverhalten.
BulkTransferOutcome overlappedBulkTransfer(HANDLE handle, bool isWrite, void* buffer,
                                           DWORD size, DWORD timeoutMs) {
    BulkTransferOutcome outcome;
    if (timeoutMs == 0) {
        timeoutMs = 10000;
    }
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (event == nullptr) {
        outcome.win32Error = GetLastError();
        return outcome;
    }
    OVERLAPPED overlapped{};
    overlapped.hEvent = event;
    const BOOL started = isWrite ? WriteFile(handle, buffer, size, nullptr, &overlapped)
                                 : ReadFile(handle, buffer, size, nullptr, &overlapped);
    const DWORD startError = started ? 0 : GetLastError();
    if (started || startError == ERROR_IO_PENDING) {
        if (WaitForSingleObject(event, timeoutMs) == WAIT_OBJECT_0) {
            DWORD bytes = 0;
            const BOOL done = GetOverlappedResult(handle, &overlapped, &bytes, TRUE);
            outcome.ok = done != FALSE;
            outcome.bytes = bytes;
            outcome.win32Error = done ? 0 : GetLastError();
        } else {
            outcome.timedOut = true;
            outcome.win32Error = ERROR_TIMEOUT;
            if (CancelIoEx(handle, &overlapped) != FALSE) {
                (void)WaitForSingleObject(event, 2000);
            }
        }
    } else {
        outcome.win32Error = startError;
    }
    CloseHandle(event);
    return outcome;
}

TransportResult UsbscanTransport::bulkRead(std::span<std::uint8_t> buffer,
                                           std::size_t& bytesRead,
                                           std::uint8_t endpointAddress) {
    bytesRead = 0;
    const auto started = std::chrono::steady_clock::now();
    auto elapsedMs = [&]() {
        return static_cast<double>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started)
                .count());
    };
    if (!isOpen()) {
        lastError_ = makeError(TransportStatus::NotOpen, ERROR_INVALID_HANDLE,
                               "BulkRead ohne geöffnetes Gerät");
        return TransportResult{lastError_, 0, 0.0};
    }
    if (buffer.empty()) {
        lastError_ = makeError(TransportStatus::InvalidArgument, ERROR_INVALID_PARAMETER,
                               "BulkRead ohne Zielpuffer");
        return TransportResult{lastError_, 0, 0.0};
    }

    const BulkTransferOutcome outcome =
        overlappedBulkTransfer(handle_, false, buffer.data(),
                               static_cast<DWORD>(buffer.size()), timeout_);
    const double elapsed = elapsedMs();
    bytesRead = outcome.bytes;
    const DWORD win32Error = outcome.win32Error;
    logTransfer("RX", "BulkRead", endpointAddress, buffer.subspan(0, std::min(bytesRead, buffer.size())),
                elapsed, win32Error);
    if (outcome.timedOut) {
        lastError_ = makeError(TransportStatus::Timeout, ERROR_TIMEOUT,
                               "BulkRead Zeitüberschreitung");
        return TransportResult{lastError_, bytesRead, elapsed};
    }
    if (!outcome.ok) {
        lastError_ = makeError(mapWin32Error(win32Error), win32Error, "BulkRead fehlgeschlagen");
        return TransportResult{lastError_, bytesRead, elapsed};
    }
    lastError_ = TransportError{};
    TransportResult result;
    result.bytesTransferred = bytesRead;
    result.elapsedMilliseconds = elapsed;
    return result;
}

TransportResult UsbscanTransport::bulkWrite(std::span<const std::uint8_t> data,
                                            std::size_t& bytesWritten,
                                            std::uint8_t endpointAddress) {
    bytesWritten = 0;
    const auto started = std::chrono::steady_clock::now();
    auto elapsedMs = [&]() {
        return static_cast<double>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started)
                .count());
    };
    if (!isOpen()) {
        lastError_ = makeError(TransportStatus::NotOpen, ERROR_INVALID_HANDLE,
                               "BulkWrite ohne geöffnetes Gerät");
        return TransportResult{lastError_, 0, 0.0};
    }
    if (data.empty() || data.data() == nullptr) {
        lastError_ = makeError(TransportStatus::InvalidArgument, ERROR_INVALID_PARAMETER,
                               "BulkWrite ohne Daten");
        return TransportResult{lastError_, 0, 0.0};
    }

    const BulkTransferOutcome outcome =
        overlappedBulkTransfer(handle_, true, const_cast<std::uint8_t*>(data.data()),
                               static_cast<DWORD>(data.size()), timeout_);
    const double elapsed = elapsedMs();
    bytesWritten = outcome.bytes;
    const DWORD written = outcome.bytes;
    const DWORD win32Error = outcome.win32Error;
    logTransfer("TX", "BulkWrite", endpointAddress, data, elapsed, win32Error);
    if (outcome.timedOut) {
        lastError_ = makeError(TransportStatus::Timeout, ERROR_TIMEOUT,
                               "BulkWrite Zeitüberschreitung");
        return TransportResult{lastError_, bytesWritten, elapsed};
    }
    if (!outcome.ok) {
        lastError_ = makeError(mapWin32Error(win32Error), win32Error, "BulkWrite fehlgeschlagen");
        return TransportResult{lastError_, bytesWritten, elapsed};
    }
    if (written != data.size()) {
        lastError_ = makeError(TransportStatus::ShortTransfer, ERROR_IO_INCOMPLETE,
                               "BulkWrite war unvollständig");
        return TransportResult{lastError_, bytesWritten, elapsed};
    }
    lastError_ = TransportError{};
    TransportResult result;
    result.bytesTransferred = bytesWritten;
    result.elapsedMilliseconds = elapsed;
    return result;
}

TransportResult UsbscanTransport::controlTransfer(const ControlTransferRequest& request,
                                                  std::size_t& bytesTransferred) {
    bytesTransferred = 0;
    const auto started = std::chrono::steady_clock::now();
    auto elapsedMs = [&]() {
        return static_cast<double>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started)
                .count());
    };
    if (!isOpen()) {
        lastError_ = makeError(TransportStatus::NotOpen, ERROR_INVALID_HANDLE,
                               "ControlTransfer ohne geöffnetes Gerät");
        return TransportResult{lastError_, 0, 0.0};
    }
    if (!request.data.empty() && request.data.data() == nullptr) {
        lastError_ = makeError(TransportStatus::InvalidArgument, ERROR_INVALID_PARAMETER,
                               "ControlTransfer ohne Datenpuffer");
        return TransportResult{lastError_, 0, 0.0};
    }

    const bool directionIn = (request.requestType & 0x80) != 0;
    SsIoBlockEx block{};
    block.uOffset = request.value;
    block.uLength = static_cast<unsigned>(request.data.size());
    block.pbyData = const_cast<PUCHAR>(request.data.data());
    block.uIndex = request.index;
    block.bRequest = request.request;
    block.bmRequestType = request.requestType;
    block.fTransferDirectionIn = directionIn ? 1 : 0;

    DWORD returned = 0;
    const BOOL ok = DeviceIoControl(handle_, kIoctlSendUsbRequest, &block, sizeof(block),
                                    request.data.empty() ? nullptr : request.data.data(),
                                    static_cast<DWORD>(request.data.size()), &returned, nullptr);
    const double elapsed = elapsedMs();
    bytesTransferred = ok ? (returned != 0 ? returned : request.data.size()) : 0;
    const DWORD win32Error = ok ? 0 : GetLastError();
    std::string operation = directionIn ? "ControlTransfer RX" : "ControlTransfer TX";
    logTransfer(directionIn ? "RX" : "TX", operation, std::nullopt,
                request.data.subspan(0, std::min(bytesTransferred, request.data.size())),
                elapsed, win32Error);
    if (!ok) {
        lastError_ = makeError(mapWin32Error(win32Error), win32Error,
                               "IOCTL_SEND_USB_REQUEST fehlgeschlagen");
        return TransportResult{lastError_, bytesTransferred, elapsed};
    }
    lastError_ = TransportError{};
    TransportResult result;
    result.bytesTransferred = bytesTransferred;
    result.elapsedMilliseconds = elapsed;
    return result;
}

TransportResult UsbscanTransport::refreshDeviceInfo() {
    auto fail = [&](TransportStatus status, DWORD win32Error, const std::string& message) {
        lastError_ = makeError(status, win32Error, message);
        TransportResult result;
        result.error = lastError_;
        return result;
    };

    SsDeviceDescriptor descriptor{};
    DWORD returned = 0;
    if (!DeviceIoControl(handle_, kIoctlGetDeviceDescriptor, &descriptor, sizeof(descriptor),
                         &descriptor, sizeof(descriptor), &returned, nullptr)) {
        const DWORD error = GetLastError();
        return fail(mapWin32Error(error), error, "IOCTL_GET_DEVICE_DESCRIPTOR fehlgeschlagen");
    }
    // Fallback: usbscan lieferte nach dem hängenden TUR-Versuch und erneutem
    // Einschalten einen komplett geleerten Deskriptor (VID/PID 0x0000,
    // Hardwaretest 2026-12-12), obwohl PnP das Gerät korrekt als
    // VID_04B8&PID_0121 führt und die Bulk-Pipes vorhanden sind. Nur der
    // geleerte Fall faellt auf die (bereits gepruefte) PnP-Identitaet des
    // Kandidaten zurueck; ein abweichender Deskriptor bleibt eine Ablehnung.
    const bool descriptorEmpty = descriptor.usVendorId == 0 && descriptor.usProductId == 0;
    const std::uint16_t candidateVendorId = current_.vendorId;
    const std::uint16_t candidateProductId = current_.productId;
    if (!descriptorEmpty) {
        current_.vendorId = descriptor.usVendorId;
        current_.productId = descriptor.usProductId;
    } else if (logger_) {
        std::ostringstream text;
        text << "usbscan lieferte leeren USB-Deskriptor (VID/PID 0x0000); "
             << "PnP-Identitaet VID=0x" << std::hex << candidateVendorId
             << " PID=0x" << candidateProductId << std::dec
             << " wird verwendet (Pipe-Pruefung folgt)";
        logger_->warn("Transport", text.str());
    }
    if (logger_) {
        std::ostringstream text;
        text << "USB-Deskriptor (usbscan): VID=0x" << std::hex << std::setw(4)
             << std::setfill('0') << descriptor.usVendorId << " PID=0x" << std::setw(4)
             << descriptor.usProductId << " BCD=0x" << std::setw(4) << descriptor.usBcdDevice
             << " Sprache=0x" << std::setw(4) << descriptor.usLanguageId << std::dec
             << " returned=" << returned
             << (descriptorEmpty ? " (leer, PnP-Fallback aktiv)" : "");
        logger_->info("Transport", text.str());
    }
    current_.usbDescriptor.available = true;
    current_.usbDescriptor.bcdDevice = descriptor.usBcdDevice;
    current_.usbDescriptor.languageId = descriptor.usLanguageId;
    current_.usbDescriptor.source = "usbscan IOCTL_GET_DEVICE_DESCRIPTOR / IOCTL_GET_USB_DESCRIPTOR";

    std::array<std::uint8_t, 18> rawDescriptor{};
    SsGetDescriptor getDescriptor{1, 0, 0};
    DWORD rawReturned = 0;
    std::uint8_t indexManufacturer = 0;
    std::uint8_t indexProduct = 0;
    std::uint8_t indexSerial = 0;
    // EP0-Fetches (Rohdeskriptor/Strings) nur im gesunden Zustand ausführen:
    // Im Bootloader (Sprache=0x0000, BCD 0x0110) stallt EP0 teils 120 s, und
    // danach antwortete Bulk-IN nicht mehr (Hardwaretest 2026-12-12, 12:15 vs.
    // 07:44). PnP liefert Namen/IDs ohnehin; Strings sind nur Anzeigeinfo.
    const bool ep0Fetches = !descriptorEmpty && descriptor.usLanguageId != 0;
    if (!ep0Fetches && logger_) {
        logger_->info("Transport",
                      "EP0-Deskriptor/String-Fetches übersprungen (Bootloader/leerer "
                      "Deskriptor); PnP-Informationen werden verwendet");
    }
    if (ep0Fetches &&
        DeviceIoControl(handle_, kIoctlGetUsbDescriptor, &getDescriptor, sizeof(getDescriptor),
                        rawDescriptor.data(), static_cast<DWORD>(rawDescriptor.size()),
                        &rawReturned, nullptr) &&
        rawReturned >= rawDescriptor.size()) {
        current_.usbDescriptor.deviceClass = rawDescriptor[4];
        current_.usbDescriptor.deviceSubClass = rawDescriptor[5];
        current_.usbDescriptor.deviceProtocol = rawDescriptor[6];
        indexManufacturer = rawDescriptor[14];
        indexProduct = rawDescriptor[15];
        indexSerial = rawDescriptor[16];
        current_.usbDescriptor.numConfigurations = rawDescriptor[17];
    }

    const std::uint16_t language = current_.usbDescriptor.languageId != 0
                                       ? current_.usbDescriptor.languageId
                                       : 0x0409;
    auto fetchString = [&](std::uint8_t index) {
        if (index == 0) {
            return std::string();
        }
        std::array<std::uint8_t, 255> buffer{};
        SsGetDescriptor request{3, index, language};
        DWORD bytes = 0;
        if (!DeviceIoControl(handle_, kIoctlGetUsbDescriptor, &request, sizeof(request),
                             buffer.data(), static_cast<DWORD>(buffer.size()), &bytes, nullptr) ||
            bytes < 2) {
            return std::string();
        }
        const std::size_t length = std::min<std::size_t>(buffer[0], bytes);
        if (length < 2 || buffer[1] != 3) {
            return std::string();
        }
        const auto* text = reinterpret_cast<const wchar_t*>(buffer.data() + 2);
        return wideToUtf8(std::wstring(text, (length - 2) / sizeof(wchar_t)));
    };
    const std::string manufacturer = fetchString(indexManufacturer);
    if (!manufacturer.empty()) {
        current_.usbDescriptor.manufacturer = manufacturer;
    }
    const std::string product = fetchString(indexProduct);
    if (!product.empty()) {
        current_.usbDescriptor.product = product;
    }
    const std::string serial = fetchString(indexSerial);
    if (!serial.empty()) {
        current_.usbDescriptor.serialNumber = serial;
        if (current_.serialNumber.empty()) {
            current_.serialNumber = serial;
        }
    }

    if (logger_) {
        logger_->info("Transport", "IOCTL_GET_PIPE_CONFIGURATION startet (Zeitmarke für Stall-Diagnose)");
    }
    SsPipeConfiguration pipeConfig{};
    if (!DeviceIoControl(handle_, kIoctlGetPipeConfiguration, nullptr, 0, &pipeConfig,
                         sizeof(pipeConfig), &returned, nullptr)) {
        const DWORD error = GetLastError();
        return fail(mapWin32Error(error), error, "IOCTL_GET_PIPE_CONFIGURATION fehlgeschlagen");
    }
    current_.endpoints.clear();
    const ULONG count = std::min<ULONG>(pipeConfig.NumberOfPipes, 8);
    for (ULONG i = 0; i < count; ++i) {
        EndpointInfo endpoint;
        endpoint.address = pipeConfig.PipeInfo[i].EndpointAddress;
        endpoint.isInput = (endpoint.address & 0x80) != 0;
        endpoint.maximumPacketSize = pipeConfig.PipeInfo[i].MaximumPacketSize;
        endpoint.interval = pipeConfig.PipeInfo[i].Interval;
        endpoint.available = true;
        endpoint.source = "usbscan IOCTL_GET_PIPE_CONFIGURATION";
        switch (pipeConfig.PipeInfo[i].PipeType) {
            case SsPipeControl: endpoint.type = "control"; break;
            case SsPipeIsochronous: endpoint.type = "isochronous"; break;
            case SsPipeBulk: endpoint.type = "bulk"; break;
            case SsPipeInterrupt: endpoint.type = "interrupt"; break;
            default: endpoint.type = "unknown"; break;
        }
        current_.endpoints.push_back(endpoint);
    }

    if (logger_) {
        std::ostringstream text;
        text << "USB-Pipes (usbscan): Anzahl=" << current_.endpoints.size();
        for (const EndpointInfo& endpoint : current_.endpoints) {
            text << " EP=0x" << std::hex << static_cast<int>(endpoint.address) << std::dec
                 << "(" << endpoint.type << ")";
        }
        logger_->info("Transport", text.str());
    }
    if (descriptorEmpty) {
        bool hasBulkOut = false;
        bool hasBulkIn = false;
        for (const EndpointInfo& endpoint : current_.endpoints) {
            if (endpoint.type == "bulk" && endpoint.address == 0x02) {
                hasBulkOut = true;
            }
            if (endpoint.type == "bulk" && endpoint.address == 0x81) {
                hasBulkIn = true;
            }
        }
        if (!hasBulkOut || !hasBulkIn) {
            return fail(TransportStatus::Unsupported, ERROR_NOT_SUPPORTED,
                        "Leerer usbscan-Deskriptor und erwartete Bulk-Pipes "
                        "(OUT 0x02 / IN 0x81) nicht vorhanden");
        }
        current_.usbDescriptor.source =
            "usbscan-Deskriptor leer; PnP-Identitaet + Bulk-Pipes verifiziert";
    }
    current_.recognized2480 = current_.vendorId == kEpsonVendorId &&
                              current_.productId == kPerfection2480ProductId;
    if (!current_.recognized2480) {
        return fail(TransportStatus::Unsupported, ERROR_NOT_SUPPORTED,
                    "USB-Deskriptor gehört nicht zum unterstützten Epson Perfection 2480 Photo");
    }
    TransportResult result;
    result.bytesTransferred = returned;
    return result;
}

bool isSupportedEpson2480(const DeviceInfo& device) {
    if (!device.recognized2480 || device.vendorId != kEpsonVendorId ||
        device.productId != kPerfection2480ProductId) {
        return false;
    }
    if (device.usbscanBound) {
        return true;
    }
    std::string service = device.driver.service;
    std::transform(service.begin(), service.end(), service.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return service == "usbscan";
}

std::unique_ptr<IScannerTransport> createUsbscanTransport() {
    return std::make_unique<UsbscanTransport>();
}

std::string transportStatusName(TransportStatus status) {
    switch (status) {
        case TransportStatus::Ok: return "Ok";
        case TransportStatus::NotFound: return "NotFound";
        case TransportStatus::AccessDenied: return "AccessDenied";
        case TransportStatus::InvalidArgument: return "InvalidArgument";
        case TransportStatus::NotOpen: return "NotOpen";
        case TransportStatus::Unsupported: return "Unsupported";
        case TransportStatus::Timeout: return "Timeout";
        case TransportStatus::IoError: return "IoError";
        case TransportStatus::ShortTransfer: return "ShortTransfer";
        case TransportStatus::DeviceGone: return "DeviceGone";
        case TransportStatus::InvalidResponse: return "InvalidResponse";
        case TransportStatus::Busy: return "Busy";
    }
    return "Unknown";
}

} // namespace snapscan
