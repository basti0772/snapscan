// snapscan-system-check.exe - reine, lesende Systempruefung fuer SnapScan-Windows.
// Dieses Werkzeug veraendert keine Windows-Einstellungen, Treiber, Dateien
// oder Registrierungswerte. Es liest Systemzustand und exportiert optional
// einen Textbericht.

#include "snapscan/version.h"

#include <windows.h>
#include <aclapi.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <devguid.h>
#include <winver.h>
#include <bcrypt.h>
#include <sddl.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kProductName[] = L"SnapScan-Windows";
constexpr wchar_t kHwidPrefix[] = L"USB\\VID_04B8&PID_0121\\";
constexpr wchar_t kFirmwareExpectedSha256[] =
    L"983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01";
constexpr ULONGLONG kFirmwareExpectedSize = 64000;

struct Options {
    bool help = false;
    bool version = false;
    std::wstring reportPath;
};

struct Output {
    std::vector<std::wstring> lines;

    void line(const std::wstring& text) {
        lines.push_back(text);
    }

    void section(const std::wstring& title) {
        if (!lines.empty()) {
            lines.push_back(L"");
        }
        lines.push_back(L"== " + title + L" ==");
    }

    void item(const wchar_t* status, const std::wstring& name, const std::wstring& detail = L"") {
        std::wstring lineText = std::wstring(L"  [") + status + L"] " + name;
        if (!detail.empty()) {
            lineText += L": " + detail;
        }
        lines.push_back(lineText);
    }
};

std::wstring trimNumber(const std::wstring& value) {
    size_t end = value.find_last_not_of(L"\r\n\t ");
    if (end == std::wstring::npos) {
        return L"";
    }
    return value.substr(0, end + 1);
}

std::wstring formatHex(unsigned long value) {
    wchar_t buffer[32] = {};
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"0x%08lX", value);
    return buffer;
}

std::wstring getEnv(const wchar_t* name, const wchar_t* fallback) {
    wchar_t buffer[1024] = {};
    const DWORD len = ::GetEnvironmentVariableW(name, buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])));
    if (len == 0 || len >= sizeof(buffer) / sizeof(buffer[0])) {
        return fallback;
    }
    return buffer;
}

bool fileExists(const std::wstring& path) {
    const DWORD attrs = ::GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool dirExists(const std::wstring& path) {
    const DWORD attrs = ::GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

ULONGLONG fileSize(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!::GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        return 0;
    }
    ULARGE_INTEGER size{};
    size.HighPart = data.nFileSizeHigh;
    size.LowPart = data.nFileSizeLow;
    return size.QuadPart;
}

std::wstring toHexLower(const unsigned char* bytes, size_t count) {
    static const wchar_t digits[] = L"0123456789abcdef";
    std::wstring out;
    out.resize(count * 2);
    for (size_t i = 0; i < count; ++i) {
        out[i * 2] = digits[(bytes[i] >> 4) & 0x0F];
        out[i * 2 + 1] = digits[bytes[i] & 0x0F];
    }
    return out;
}

bool sha256File(const std::wstring& path, std::wstring& hexLower) {
    hexLower.clear();
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<unsigned char> hashObject;
    bool ok = false;

    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
        return false;
    }
    DWORD objectLength = 0;
    DWORD resultLength = 0;
    DWORD hashLength = 0;
    if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength),
                          &resultLength, 0) == 0 &&
        BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLength), sizeof(hashLength),
                          &resultLength, 0) == 0) {
        hashObject.resize(objectLength);
        std::vector<unsigned char> hashValue(hashLength);
        HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            if (BCryptCreateHash(alg, &hash, hashObject.data(), objectLength, nullptr, 0, 0) == 0) {
                std::vector<unsigned char> buffer(64 * 1024);
                DWORD readBytes = 0;
                bool readOk = true;
                while (::ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &readBytes, nullptr)) {
                    if (readBytes == 0) {
                        break;
                    }
                    if (BCryptHashData(hash, buffer.data(), readBytes, 0) != 0) {
                        readOk = false;
                        break;
                    }
                }
                if (readOk && BCryptFinishHash(hash, hashValue.data(), hashLength, 0) == 0) {
                    hexLower = toHexLower(hashValue.data(), hashLength);
                    ok = true;
                }
                BCryptDestroyHash(hash);
            }
            ::CloseHandle(file);
        }
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

std::wstring readFileVersionString(const std::wstring& path, const wchar_t* key) {
    DWORD handle = 0;
    const DWORD size = ::GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (size == 0) {
        return L"";
    }
    std::vector<unsigned char> data(size);
    if (!::GetFileVersionInfoW(path.c_str(), 0, size, data.data())) {
        return L"";
    }
    struct LangAndCodePage {
        WORD language;
        WORD codePage;
    };
    LangAndCodePage* translation = nullptr;
    UINT translationLength = 0;
    if (!::VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<LPVOID*>(&translation),
                          &translationLength) ||
        translationLength < sizeof(LangAndCodePage) || translation == nullptr) {
        return L"";
    }
    wchar_t block[128] = {};
    std::swprintf(block, sizeof(block) / sizeof(block[0]), L"\\StringFileInfo\\%04x%04x\\%ls",
                  translation[0].language, translation[0].codePage, key);
    wchar_t* value = nullptr;
    UINT valueLength = 0;
    if (!::VerQueryValueW(data.data(), block, reinterpret_cast<LPVOID*>(&value), &valueLength) || value == nullptr) {
        return L"";
    }
    return std::wstring(value);
}

std::wstring regString(HKEY root, const std::wstring& subKey, const wchar_t* valueName) {
    HKEY key = nullptr;
    if (::RegOpenKeyExW(root, subKey.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return L"";
    }
    DWORD type = 0;
    DWORD size = 0;
    if (::RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || size < sizeof(wchar_t)) {
        ::RegCloseKey(key);
        return L"";
    }
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
    if (::RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer.data()), &size) !=
        ERROR_SUCCESS) {
        ::RegCloseKey(key);
        return L"";
    }
    ::RegCloseKey(key);
    return trimNumber(buffer.data());
}

std::wstring regStringFromHKey(HKEY key, const wchar_t* valueName) {
    DWORD type = 0;
    DWORD size = 0;
    if (::RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || size < sizeof(wchar_t)) {
        return L"";
    }
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
    if (::RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer.data()), &size) !=
        ERROR_SUCCESS) {
        return L"";
    }
    return trimNumber(buffer.data());
}

struct WindowsInfo {
    unsigned long major = 0;
    unsigned long minor = 0;
    unsigned long build = 0;
    bool is64BitOs = false;
    bool isArm64 = false;
    std::wstring productName;
    std::wstring displayVersion;
    std::wstring ubr;
};

WindowsInfo getWindowsInfo() {
    WindowsInfo info;
    struct OsVersionInfo {
        ULONG dwOSVersionInfoSize;
        ULONG dwMajorVersion;
        ULONG dwMinorVersion;
        ULONG dwBuildNumber;
        ULONG dwPlatformId;
        WCHAR szCSDVersion[128];
    };
    using RtlGetVersionFn = LONG(WINAPI*)(OsVersionInfo*);
    OsVersionInfo os{};
    os.dwOSVersionInfoSize = sizeof(os);
    HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
    if (ntdll != nullptr) {
        auto fn = reinterpret_cast<RtlGetVersionFn>(::GetProcAddress(ntdll, "RtlGetVersion"));
        if (fn != nullptr) {
            fn(&os);
        }
    }
    info.major = os.dwMajorVersion;
    info.minor = os.dwMinorVersion;
    info.build = os.dwBuildNumber;

    SYSTEM_INFO sysInfo{};
    ::GetNativeSystemInfo(&sysInfo);
    info.is64BitOs = sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ||
                     sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64;
    info.isArm64 = sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64;

    const std::wstring cv = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    info.productName = regString(HKEY_LOCAL_MACHINE, cv, L"ProductName");
    info.displayVersion = regString(HKEY_LOCAL_MACHINE, cv, L"DisplayVersion");
    info.ubr = regString(HKEY_LOCAL_MACHINE, cv, L"UBR");
    return info;
}

std::wstring windowsBuildLabel(const WindowsInfo& info) {
    std::wstring label;
    if (info.major == 10 && info.build >= 22000) {
        label = L"Windows 11";
    } else if (info.major == 10 && info.build >= 10240) {
        label = L"Windows 10";
    } else if (info.major == 6 && info.minor == 3) {
        label = L"Windows 8.1";
    } else if (info.major == 6 && info.minor == 2) {
        label = L"Windows 8";
    } else if (info.major == 6 && info.minor == 1) {
        label = L"Windows 7";
    } else {
        label = L"Windows (unbekannt)";
    }
    wchar_t buffer[128] = {};
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%ls %lu.%lu.%lu", label.c_str(), info.major,
                  info.minor, info.build);
    return buffer;
}

bool isProcessElevated(bool& isAdminGroup) {
    isAdminGroup = false;
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID adminGroup = nullptr;
    if (::AllocateAndInitializeSid(&authority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0,
                                   0, 0, &adminGroup)) {
        BOOL member = FALSE;
        if (::CheckTokenMembership(nullptr, adminGroup, &member)) {
            isAdminGroup = member != FALSE;
        }
        ::FreeSid(adminGroup);
    }

    HANDLE token = nullptr;
    bool elevated = false;
    if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) {
        TOKEN_ELEVATION elevation{};
        DWORD returned = 0;
        if (::GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &returned)) {
            elevated = elevation.TokenIsElevated != 0;
        }
        ::CloseHandle(token);
    }
    return elevated;
}

bool canWriteDirectory(const std::wstring& path) {
    if (!dirExists(path)) {
        return false;
    }
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (::GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nullptr,
                                nullptr, &sd) != ERROR_SUCCESS) {
        return false;
    }
    HANDLE token = nullptr;
    HANDLE dupToken = nullptr;
    bool allowed = false;
    if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &token)) {
        if (::DuplicateToken(token, SecurityImpersonation, &dupToken)) {
            GENERIC_MAPPING mapping{};
            mapping.GenericRead = FILE_GENERIC_READ;
            mapping.GenericWrite = FILE_GENERIC_WRITE;
            mapping.GenericExecute = FILE_GENERIC_EXECUTE;
            mapping.GenericAll = FILE_ALL_ACCESS;
            DWORD granted = 0;
            DWORD access = FILE_GENERIC_WRITE;
            ::MapGenericMask(&access, &mapping);
            PRIVILEGE_SET privileges{};
            DWORD privilegesLength = sizeof(privileges);
            BOOL accessStatus = FALSE;
            if (::AccessCheck(sd, dupToken, access, &mapping, &privileges, &privilegesLength, &granted,
                              &accessStatus)) {
                allowed = accessStatus != FALSE;
            }
        }
    }
    if (dupToken != nullptr) {
        ::CloseHandle(dupToken);
    }
    if (token != nullptr) {
        ::CloseHandle(token);
    }
    ::LocalFree(sd);
    return allowed;
}

std::wstring getDevicePropertyString(HDEVINFO devInfo, SP_DEVINFO_DATA& devData, DWORD property) {
    DWORD type = 0;
    DWORD size = 0;
    if (!::SetupDiGetDeviceRegistryPropertyW(devInfo, &devData, property, &type, nullptr, 0, &size) &&
        ::GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
        return L"";
    }
    if (size == 0) {
        return L"";
    }
    std::vector<BYTE> buffer(size + sizeof(wchar_t), 0);
    if (!::SetupDiGetDeviceRegistryPropertyW(devInfo, &devData, property, &type, buffer.data(), size, &size)) {
        return L"";
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ) {
        return L"";
    }
    return trimNumber(reinterpret_cast<const wchar_t*>(buffer.data()));
}

struct ScannerBinding {
    bool found = false;
    std::wstring instanceId;
    std::wstring deviceDesc;
    std::wstring friendlyName;
    std::wstring statusText;
    bool statusOk = false;
    std::wstring driverKey;
    std::wstring infPath;
    std::wstring service;
    std::wstring driverDesc;
    std::wstring provider;
    std::wstring driverVersion;
};

ScannerBinding findScanner() {
    ScannerBinding result;
    HDEVINFO devInfo = ::SetupDiGetClassDevsW(nullptr, L"USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES);
    if (devInfo == INVALID_HANDLE_VALUE) {
        return result;
    }
    SP_DEVINFO_DATA devData{};
    devData.cbSize = sizeof(devData);
    for (DWORD index = 0; ::SetupDiEnumDeviceInfo(devInfo, index, &devData); ++index) {
        wchar_t instance[1024] = {};
        if (!::SetupDiGetDeviceInstanceIdW(devInfo, &devData, instance,
                                            static_cast<DWORD>(sizeof(instance) / sizeof(instance[0])), nullptr)) {
            continue;
        }
        std::wstring instanceId = instance;
        if (_wcsnicmp(instanceId.c_str(), kHwidPrefix, wcslen(kHwidPrefix)) != 0) {
            continue;
        }
        result.found = true;
        result.instanceId = instanceId;
        result.deviceDesc = getDevicePropertyString(devInfo, devData, SPDRP_DEVICEDESC);
        result.friendlyName = getDevicePropertyString(devInfo, devData, SPDRP_FRIENDLYNAME);
        result.service = getDevicePropertyString(devInfo, devData, SPDRP_SERVICE);
        result.driverKey = getDevicePropertyString(devInfo, devData, SPDRP_DRIVER);

        DEVINST devInst = 0;
        if (::CM_Locate_DevNodeW(&devInst, const_cast<DEVINSTID_W>(instanceId.c_str()), CM_LOCATE_DEVNODE_NORMAL) ==
            CR_SUCCESS) {
            ULONG status = 0;
            ULONG problem = 0;
            if (::CM_Get_DevNode_Status(&status, &problem, devInst, 0) == CR_SUCCESS) {
                result.statusOk = problem == 0;
                wchar_t buffer[128] = {};
                std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"Status=0x%08lX Problem=0x%08lX",
                              status, problem);
                result.statusText = buffer;
            }
        }

        if (!result.driverKey.empty()) {
            const std::wstring classSubKey = L"SYSTEM\\CurrentControlSet\\Control\\Class\\" + result.driverKey;
            HKEY classKey = nullptr;
            if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, classSubKey.c_str(), 0, KEY_READ, &classKey) == ERROR_SUCCESS) {
                result.driverDesc = regStringFromHKey(classKey, L"DriverDesc");
                result.provider = regStringFromHKey(classKey, L"ProviderName");
                result.driverVersion = regStringFromHKey(classKey, L"DriverVersion");
                result.infPath = regStringFromHKey(classKey, L"InfPath");
                ::RegCloseKey(classKey);
            }
        }
        break;
    }
    ::SetupDiDestroyDeviceInfoList(devInfo);
    return result;
}

struct DriverStoreEntry {
    std::wstring directoryName;
    std::wstring directoryPath;
    bool hasInf = false;
    bool hasDll = false;
    bool hasCat = false;
    std::wstring dllProductVersion;
};

std::vector<DriverStoreEntry> findWiaDriverStoreEntries(Output& out) {
    std::vector<DriverStoreEntry> entries;
    const std::wstring root = getEnv(L"SystemRoot", L"C:\\Windows") +
                              L"\\System32\\DriverStore\\FileRepository";
    WIN32_FIND_DATAW data{};
    HANDLE find = ::FindFirstFileW((root + L"\\snapscanwia.inf_*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return entries;
    }
    do {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            continue;
        }
        DriverStoreEntry entry;
        entry.directoryName = data.cFileName;
        entry.directoryPath = root + L"\\" + data.cFileName;
        entry.hasInf = fileExists(entry.directoryPath + L"\\SnapScanWIA.inf");
        entry.hasDll = fileExists(entry.directoryPath + L"\\SnapScanWIA.dll");
        entry.hasCat = fileExists(entry.directoryPath + L"\\SnapScanWIA.cat");
        if (entry.hasDll) {
            entry.dllProductVersion = readFileVersionString(entry.directoryPath + L"\\SnapScanWIA.dll", L"ProductVersion");
        }
        entries.push_back(entry);
    } while (::FindNextFileW(find, &data));
    ::FindClose(find);
    (void)out;
    return entries;
}

void checkHardware(Output& out, const WindowsInfo& win, bool elevated, bool adminGroup) {
    out.section(L"System und Rechte");
    out.item(L"OK", L"Betriebssystem", windowsBuildLabel(win) + (win.displayVersion.empty() ? L"" : L" (" + win.displayVersion + L")"));
    out.item(win.is64BitOs ? L"OK" : L"WARN", L"Systemarchitektur",
             win.isArm64 ? L"ARM64 (nicht getestet)" : (win.is64BitOs ? L"x64" : L"32-Bit (nicht unterstuetzt)"));
    const bool supportedBuild = (win.major == 10 && win.build >= 17763) || (win.major == 10 && win.build >= 22000);
    out.item((win.major == 10 && win.build >= 22000) ? L"OK" : L"WARN", L"Windows-Unterstuetzung",
             (win.major == 10 && win.build >= 22000)
                 ? L"Windows 11 erkannt"
                 : (supportedBuild ? L"Windows 10 1809+ erkannt (WIA-INF NTAMD64.10.0...16299; Win11 ist Zielplattform)"
                                   : L"Windows 10 1809+/Windows 11 x64 erwartet"));
    out.item(L"INFO", L"Prozessarchitektur",
             (sizeof(void*) == 8) ? L"64-Bit-Prozess" : L"32-Bit-Prozess (WOW64)");
    out.item(elevated ? L"OK" : L"INFO", L"Erhoehte Rechte",
             elevated ? L"ja (Administrator-Token)" : L"nein - fuer Installation erforderlich, fuer Scannen nicht erforderlich");
    out.item(L"INFO", L"Administratorgruppe", adminGroup ? L"ja" : L"nein");

    const std::wstring programData = getEnv(L"ProgramData", L"C:\\ProgramData");
    const std::wstring firmwareDir = programData + L"\\SnapScan-Windows\\Firmware";
    if (dirExists(firmwareDir)) {
        out.item(canWriteDirectory(firmwareDir) ? L"OK" : L"WARN", L"Schreibrecht Firmware-Ordner",
                 canWriteDirectory(firmwareDir) ? L"ja (" + firmwareDir + L")" : L"nein (" + firmwareDir + L")");
    } else {
        out.item(L"INFO", L"Schreibrecht Firmware-Ordner", L"Ordner existiert noch nicht: " + firmwareDir);
    }
}

void checkScannerAndWia(Output& out) {
    out.section(L"Scanner und USB-Treiberbindung");
    const ScannerBinding scanner = findScanner();
    if (!scanner.found) {
        out.item(L"WARN", L"Scanner", L"kein Geraet USB\\VID_04B8&PID_0121 gefunden (ausgeschaltet? USB getrennt?)");
    } else {
        out.item(scanner.statusOk ? L"OK" : L"WARN", L"Scanner gefunden", scanner.instanceId);
        out.item(L"INFO", L"Geraetename",
                 !scanner.friendlyName.empty() ? scanner.friendlyName : scanner.deviceDesc);
        out.item(scanner.statusOk ? L"OK" : L"WARN", L"PnP-Status", scanner.statusText.empty() ? L"unbekannt" : scanner.statusText);
        out.item(L"INFO", L"Gebundener Treiber",
                 (scanner.driverDesc.empty() ? L"(unbekannt)" : scanner.driverDesc) + L" | Anbieter=" +
                     (scanner.provider.empty() ? L"(unbekannt)" : scanner.provider) + L" | Version=" +
                     (scanner.driverVersion.empty() ? L"(unbekannt)" : scanner.driverVersion));
        out.item(L"INFO", L"Gebundene INF", scanner.infPath.empty() ? L"(unbekannt)" : scanner.infPath);
        out.item(L"INFO", L"Dienst", scanner.service.empty() ? L"(unbekannt)" : scanner.service);
        const bool snapscanBound = scanner.provider == L"SnapScan-Windows" ||
                                   scanner.driverDesc.find(L"SnapScan") != std::wstring::npos ||
                                   scanner.infPath.find(L"SnapScanWIA.inf") != std::wstring::npos;
        out.item(snapscanBound ? L"OK" : L"INFO", L"SnapScan-WIA-Bindung",
                 snapscanBound ? L"aktiv (Anbieter SnapScan-Windows, Version " + scanner.driverVersion + L")"
                               : L"nicht aktiv; aktuell ist eine andere Bindung (z. B. Hamrick/VueScan/usbscan) aktiv");
    }

    const std::vector<DriverStoreEntry> entries = findWiaDriverStoreEntries(out);
    if (entries.empty()) {
        out.item(L"INFO", L"WIA-Paket im Treiberstore", L"kein SnapScanWIA.inf_*-Paket gefunden");
    } else {
        for (const auto& entry : entries) {
            out.item(L"INFO", L"WIA-Paket im Treiberstore",
                     entry.directoryName + L" (INF=" + (entry.hasInf ? L"ja" : L"nein") + L", DLL=" +
                         (entry.hasDll ? L"ja" : L"nein") + L", CAT=" + (entry.hasCat ? L"ja" : L"nein") +
                         (entry.dllProductVersion.empty() ? L"" : L", DLL-Version=" + entry.dllProductVersion) + L")");
        }
    }
    const std::wstring stisvc = L"SYSTEM\\CurrentControlSet\\Services\\stisvc";
    HKEY key = nullptr;
    const bool hasStisvc = ::RegOpenKeyExW(HKEY_LOCAL_MACHINE, stisvc.c_str(), 0, KEY_READ, &key) == ERROR_SUCCESS;
    if (hasStisvc) {
        ::RegCloseKey(key);
    }
    out.item(hasStisvc ? L"OK" : L"WARN", L"WIA-Dienst (stisvc)", hasStisvc ? L"vorhanden" : L"nicht gefunden");
}

void checkTwain(Output& out) {
    out.section(L"TWAIN");
    const std::wstring win = getEnv(L"SystemRoot", L"C:\\Windows");
    struct Entry {
        const wchar_t* label;
        std::wstring dsPath;
        std::wstring dsmPath;
    };
    const Entry entries[] = {
        {L"TWAIN 32", win + L"\\twain_32\\SnapScan\\SnapScanTWAIN32.ds", win + L"\\twain_32.dll"},
        {L"TWAIN 64", win + L"\\twain_64\\SnapScan\\SnapScanTWAIN64.ds", win + L"\\System32\\twain_64.dll"},
    };
    for (const auto& entry : entries) {
        if (fileExists(entry.dsPath)) {
            const std::wstring version = readFileVersionString(entry.dsPath, L"ProductVersion");
            out.item(L"OK", entry.label, L"Datenquelle installiert: " + entry.dsPath +
                                      (version.empty() ? L"" : L" (Version " + version + L")"));
        } else {
            out.item(L"WARN", entry.label, L"Datenquelle fehlt: " + entry.dsPath);
        }
        if (fileExists(entry.dsmPath)) {
            const std::wstring version = readFileVersionString(entry.dsmPath, L"FileVersion");
            out.item(L"OK", std::wstring(entry.label) + L"-DSM",
                     entry.dsmPath + (version.empty() ? L"" : L" (Version " + version + L")"));
        } else {
            out.item(L"WARN", std::wstring(entry.label) + L"-DSM",
                     L"nicht gefunden: " + entry.dsmPath + L" (fuer 64-Bit-TWAIN ggf. separat erforderlich)");
        }
    }
}

void checkFirmware(Output& out) {
    out.section(L"Firmware");
    const std::wstring firmwareDir = getEnv(L"ProgramData", L"C:\\ProgramData") + L"\\SnapScan-Windows\\Firmware";
    const std::wstring firmwarePath = firmwareDir + L"\\esfw41.bin";
    if (!fileExists(firmwarePath)) {
        out.item(L"WARN", L"Firmware", L"nicht vorhanden: " + firmwarePath +
                                  L" (Scannen kann ohne Firmware fehlschlagen; Datei nicht im Paket enthalten)");
        return;
    }
    const ULONGLONG size = fileSize(firmwarePath);
    std::wstring sha;
    const bool hashOk = sha256File(firmwarePath, sha);
    const bool sizeOk = size == kFirmwareExpectedSize;
    const bool shaOk = hashOk && (sha == kFirmwareExpectedSha256 || sha == L"fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9");
    out.item((sizeOk && shaOk) ? L"OK" : L"FAIL", L"Firmware-Datei", firmwarePath);
    wchar_t sizeText[128] = {};
    std::swprintf(sizeText, sizeof(sizeText) / sizeof(sizeText[0]), L"%llu Byte (erwartet %llu)",
                  static_cast<unsigned long long>(size), static_cast<unsigned long long>(kFirmwareExpectedSize));
    out.item(sizeOk ? L"OK" : L"FAIL", L"Firmware-Groesse", sizeText);
    out.item(shaOk ? L"OK" : (hashOk ? L"FAIL" : L"WARN"), L"Firmware-SHA-256",
             hashOk ? sha + (shaOk ? L" (Referenz stimmt)" : L" (Referenz stimmt NICHT)")
                    : L"Hash konnte nicht berechnet werden");
}

void checkRuntimeAndTools(Output& out) {
    out.section(L"Laufzeitbibliotheken und Werkzeuge");
    const std::wstring win = getEnv(L"SystemRoot", L"C:\\Windows");
    out.item(L"INFO", L"Projekt-Release-Laufzeit",
             L"statisch gelinkte MSVC-Laufzeit (/MT); keine VC++-Redistributable fuer Projektbinaries noetig");
    struct RuntimeEntry {
        const wchar_t* name;
        std::wstring path;
    };
    const RuntimeEntry runtime[] = {
        {L"VCRUNTIME140.dll", win + L"\\System32\\vcruntime140.dll"},
        {L"MSVCP140.dll", win + L"\\System32\\msvcp140.dll"},
        {L"UCRTBASE.dll", win + L"\\System32\\ucrtbase.dll"},
    };
    for (const auto& entry : runtime) {
        const bool exists = fileExists(entry.path);
        std::wstring version;
        if (exists) {
            version = readFileVersionString(entry.path, L"FileVersion");
        }
        out.item(L"INFO", std::wstring(L"Systembibliothek ") + entry.name,
                 exists ? (L"vorhanden" + (version.empty() ? L"" : L" (Version " + version + L")"))
                        : L"nicht vorhanden (fuer Projekt-Release nicht erforderlich)");
    }
    const std::wstring installDir = getEnv(L"ProgramFiles", L"C:\\Program Files") + L"\\SnapScan-Windows";
    const std::wstring toolsDir = installDir + L"\\Tools";
    if (dirExists(installDir)) {
        out.item(L"INFO", L"Installationsordner", installDir);
    } else {
        out.item(L"INFO", L"Installationsordner", L"nicht vorhanden: " + installDir);
    }
    const wchar_t* tools[] = {L"snapscan-diag.exe", L"snapscan-system-check.exe", L"snapscan-wia-test.exe",
                              L"snapscan-twain-test32.exe", L"snapscan-twain-test64.exe"};
    for (const wchar_t* tool : tools) {
        const std::wstring path = toolsDir + L"\\" + tool;
        if (fileExists(path)) {
            const std::wstring version = readFileVersionString(path, L"ProductVersion");
            out.item(L"OK", std::wstring(L"Werkzeug ") + tool,
                     path + (version.empty() ? L"" : L" (Version " + version + L")"));
        } else {
            out.item(L"INFO", std::wstring(L"Werkzeug ") + tool, L"nicht installiert unter " + toolsDir);
        }
    }
}

void checkKnownIssues(Output& out, const WindowsInfo& win, bool elevated) {
    (void)win;
    (void)elevated;
    out.section(L"Bekannte Einschraenkungen und Hinweise");
    out.item(L"INFO", L"Signierung",
             L"Alpha-Version: keine Produktionssignierung (O-006). Unsigniertes WIA-Paket wird von unveraendertem Windows 11 abgelehnt.");
    out.item(L"INFO", L"Sicherheit",
             L"Dieses Werkzeug und der Installer aendern keine Secure-Boot-/Testmodus-/BitLocker-/Code-Integrity-/Zertifikatseinstellungen.");
    out.item(L"INFO", L"Firmware",
             L"Epson-Firmware (esfw41.bin) ist nicht im Release enthalten und muss rechtmaessig lokal beschafft werden.");
    out.item(L"INFO", L"Hardware-Filmscans",
             L"Tests B-H (Dia/Negativ/TPU-Vergleich) sind ohne Halter/Film ausstehend; Mock-/Simulationsnachweise sind keine Hardwarenachweise.");
    out.item(L"INFO", L"TWAIN 64",
             L"64-Bit-TWAIN-Anwendungen benoetigen einen passenden 64-Bit-DSM (twain_64.dll); dieser ist nicht Teil des Projekts.");
    out.item(L"INFO", L"Nativer USB-Pfad",
             L"TWAIN kann ohne WIA-Bindung ueber die vorhandene usbscan.sys-Bindung genutzt werden; WIA-Aenderungen nur mit Zustimmung.");
}

void printHelp(Output& out) {
    out.line(L"snapscan-system-check " + std::wstring(SNAPSCAN_PRODUCT_VERSION_W));
    out.line(L"Reine, lesende Systempruefung fuer SnapScan-Windows (aendert nichts).");
    out.line(L"");
    out.line(L"Aufruf:");
    out.line(L"  snapscan-system-check [--report <datei.txt>]");
    out.line(L"  snapscan-system-check --version");
    out.line(L"  snapscan-system-check --help");
    out.line(L"");
    out.line(L"Prueft: Windows-Version/Architektur, Rechte, Scanner/HWID, USB-");
    out.line(L"Treiberbindung, WIA-Paket, TWAIN 32/64, Firmware, Laufzeit-");
    out.line(L"bibliotheken, installierte Werkzeuge und bekannte Einschraenkungen.");
    out.line(L"Mit --report wird der Bericht zusaetzlich als UTF-8-Textdatei gespeichert.");
}

std::string wideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                             nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), needed, nullptr,
                          nullptr);
    return result;
}

bool writeConsole(const std::string& utf8) {
    ::SetConsoleOutputCP(CP_UTF8);
    HANDLE out = ::GetStdHandle(STD_OUTPUT_HANDLE);
    if (out == nullptr || out == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    return ::WriteFile(out, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr) != 0;
}

bool writeReportFile(const std::wstring& path, const std::wstring& text) {
    const std::string utf8 = wideToUtf8(text);
    std::ofstream file(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    const unsigned char bom[] = {0xEF, 0xBB, 0xBF};
    file.write(reinterpret_cast<const char*>(bom), sizeof(bom));
    file.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    return file.good();
}

bool parseArgs(int argc, wchar_t** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--help" || arg == L"-h" || arg == L"/?") {
            options.help = true;
        } else if (arg == L"--version" || arg == L"-V") {
            options.version = true;
        } else if (arg == L"--report") {
            if (i + 1 >= argc) {
                return false;
            }
            options.reportPath = argv[++i];
        } else if (!arg.empty() && arg[0] == L'-') {
            return false;
        } else {
            return false;
        }
    }
    return true;
}

std::wstring timestampString() {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t buffer[64] = {};
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth,
                  st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buffer;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    Options options;
    if (!parseArgs(argc, argv, options)) {
        Output out;
        out.line(L"Ungueltige Argumente. Hilfe: snapscan-system-check --help");
        const std::string text = wideToUtf8(out.lines[0] + L"\r\n");
        writeConsole(text);
        return 2;
    }

    Output out;
    if (options.help) {
        printHelp(out);
        std::wstring text;
        for (const auto& line : out.lines) {
            text += line + L"\r\n";
        }
        writeConsole(wideToUtf8(text));
        return 0;
    }
    if (options.version) {
        const std::wstring text = L"snapscan-system-check " + std::wstring(SNAPSCAN_PRODUCT_VERSION_W) + L"\r\n";
        writeConsole(wideToUtf8(text));
        return 0;
    }

    out.line(L"SnapScan-Windows System-Check " + std::wstring(SNAPSCAN_PRODUCT_VERSION_W));
    out.line(L"Zeitpunkt (lokal): " + timestampString());
    out.line(L"Reine Pruefung: es werden keine Windows-Einstellungen, Treiber, Dateien oder Registrierungswerte geaendert.");

    const WindowsInfo win = getWindowsInfo();
    bool adminGroup = false;
    const bool elevated = isProcessElevated(adminGroup);
    checkHardware(out, win, elevated, adminGroup);
    checkScannerAndWia(out);
    checkTwain(out);
    checkFirmware(out);
    checkRuntimeAndTools(out);
    checkKnownIssues(out, win, elevated);

    out.section(L"Ergebnis");
    out.item(L"INFO", L"Bericht",
             L"Pruefung abgeschlossen; Aenderungen wurden nicht vorgenommen. Details siehe Abschnitte oben.");

    std::wstring reportText;
    for (const auto& line : out.lines) {
        reportText += line + L"\r\n";
    }
    if (!writeConsole(wideToUtf8(reportText))) {
        // Ausgabeumleitung kann fehlschlagen; Bericht unten trotzdem optional schreiben.
    }
    if (!options.reportPath.empty()) {
        if (writeReportFile(options.reportPath, reportText)) {
            const std::wstring note = L"\r\nBericht gespeichert: " + options.reportPath + L"\r\n";
            writeConsole(wideToUtf8(note));
        } else {
            const std::wstring note = L"\r\nFEHLER: Bericht konnte nicht geschrieben werden: " +
                                      options.reportPath + L"\r\n";
            writeConsole(wideToUtf8(note));
            return 1;
        }
    }
    return 0;
}
