#include "setup_util.h"

#include <bcrypt.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <winver.h>

#include <algorithm>
#include <cwchar>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace setup {

namespace {

constexpr wchar_t kFirmwareSha256[] =
    L"983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01";

bool iequals(const std::wstring& a, const std::wstring& b) {
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

std::wstring lowerCopy(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](wchar_t ch) { return static_cast<wchar_t>(towlower(ch)); });
    return value;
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
    if (::RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer.data()),
                           &size) != ERROR_SUCCESS) {
        ::RegCloseKey(key);
        return L"";
    }
    ::RegCloseKey(key);
    return trimRightNewlines(buffer.data());
}

std::wstring regStringFromHKey(HKEY key, const wchar_t* valueName) {
    DWORD type = 0;
    DWORD size = 0;
    if (::RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || size < sizeof(wchar_t)) {
        return L"";
    }
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
    if (::RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer.data()),
                           &size) != ERROR_SUCCESS) {
        return L"";
    }
    return trimRightNewlines(buffer.data());
}

std::wstring getDevicePropertyString(HDEVINFO devInfo, SP_DEVINFO_DATA& devData, DWORD property) {
    DWORD type = 0;
    DWORD size = 0;
    if (!::SetupDiGetDeviceRegistryPropertyW(devInfo, &devData, property, &type, nullptr, 0,
                                             &size) &&
        ::GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
        return L"";
    }
    if (size == 0) {
        return L"";
    }
    std::vector<BYTE> buffer(size + sizeof(wchar_t), 0);
    if (!::SetupDiGetDeviceRegistryPropertyW(devInfo, &devData, property, &type, buffer.data(),
                                             size, &size)) {
        return L"";
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ) {
        return L"";
    }
    return trimRightNewlines(reinterpret_cast<const wchar_t*>(buffer.data()));
}

} // namespace

std::wstring exePath() {
    std::vector<wchar_t> buffer(32768, L'\0');
    const DWORD len = ::GetModuleFileNameW(nullptr, buffer.data(),
                                           static_cast<DWORD>(buffer.size()));
    if (len == 0) {
        return L"";
    }
    return std::wstring(buffer.data(), len);
}

std::wstring exeDirectory() {
    const std::wstring path = exePath();
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : path.substr(0, pos);
}

std::wstring getEnv(const wchar_t* name, const wchar_t* fallback) {
    std::vector<wchar_t> buffer(32768, L'\0');
    const DWORD len = ::GetEnvironmentVariableW(name, buffer.data(),
                                                static_cast<DWORD>(buffer.size()));
    if (len == 0 || len >= buffer.size()) {
        return fallback;
    }
    return std::wstring(buffer.data(), len);
}

std::wstring getSystemRoot() {
    return getEnv(L"SystemRoot", L"C:\\Windows");
}

std::wstring getProgramData() {
    return getEnv(L"ProgramData", L"C:\\ProgramData");
}

std::wstring getProgramFiles() {
    return getEnv(L"ProgramFiles", L"C:\\Program Files");
}

std::wstring getTempDirectory() {
    std::vector<wchar_t> buffer(32768, L'\0');
    const DWORD len = ::GetTempPathW(static_cast<DWORD>(buffer.size()), buffer.data());
    if (len == 0) {
        return L".";
    }
    return trimRightNewlines(std::wstring(buffer.data(), len));
}

std::wstring joinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    const wchar_t last = a.back();
    if (last == L'\\' || last == L'/') {
        return a + b;
    }
    return a + L"\\" + b;
}

std::wstring fileNameOf(const std::wstring& path) {
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

std::wstring trimRightNewlines(const std::wstring& value) {
    size_t end = value.find_last_not_of(L"\r\n\t \0");
    if (end == std::wstring::npos) {
        return L"";
    }
    return value.substr(0, end + 1);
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

bool ensureDirectory(const std::wstring& path) {
    if (path.empty() || dirExists(path)) {
        return true;
    }
    const size_t sep = path.find_last_of(L"\\/");
    if (sep != std::wstring::npos && sep > 0) {
        std::wstring parent = path.substr(0, sep);
        if (parent.size() == 2 && parent[1] == L':') {
            parent += L"\\";
        }
        if (!dirExists(parent)) {
            if (!ensureDirectory(parent)) {
                return false;
            }
        }
    }
    if (::CreateDirectoryW(path.c_str(), nullptr)) {
        return true;
    }
    return ::GetLastError() == ERROR_ALREADY_EXISTS && dirExists(path);
}

bool copyFileSimple(const std::wstring& source, const std::wstring& dest) {
    return ::CopyFileW(source.c_str(), dest.c_str(), FALSE) != 0;
}

bool removeDirectoryRecursive(const std::wstring& path) {
    if (!dirExists(path)) {
        return true;
    }
    WIN32_FIND_DATAW data{};
    const std::wstring pattern = joinPath(path, L"*");
    HANDLE find = ::FindFirstFileW(pattern.c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) {
                continue;
            }
            const std::wstring child = joinPath(path, data.cFileName);
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                removeDirectoryRecursive(child);
            } else {
                ::SetFileAttributesW(child.c_str(), FILE_ATTRIBUTE_NORMAL);
                ::DeleteFileW(child.c_str());
            }
        } while (::FindNextFileW(find, &data));
        ::FindClose(find);
    }
    return ::RemoveDirectoryW(path.c_str()) != 0;
}

std::string wideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                             nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(),
                          needed, nullptr, nullptr);
    return result;
}

std::wstring utf8ToWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                             static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return ansiToWide(text);
    }
    std::wstring result(static_cast<size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                          static_cast<int>(text.size()), result.data(), needed);
    return result;
}

std::wstring ansiToWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()),
                                             nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), result.data(),
                          needed);
    return result;
}

bool readTextFile(const std::wstring& path, std::wstring& out) {
    out.clear();
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
        static_cast<unsigned char>(bytes[1]) == 0xFE) {
        const size_t count = (bytes.size() - 2) / 2;
        std::wstring text(count, L'\0');
        for (size_t i = 0; i < count; ++i) {
            const unsigned char lo = static_cast<unsigned char>(bytes[2 + i * 2]);
            const unsigned char hi = static_cast<unsigned char>(bytes[3 + i * 2]);
            text[i] = static_cast<wchar_t>(lo | (hi << 8));
        }
        out = text;
        return true;
    }
    size_t start = 0;
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        start = 3;
    }
    out = utf8ToWide(bytes.substr(start));
    return true;
}

bool writeTextFileUtf8Bom(const std::wstring& path, const std::wstring& text) {
    const std::wstring parent = path.substr(0, path.find_last_of(L"\\/"));
    if (!parent.empty() && !dirExists(parent)) {
        ensureDirectory(parent);
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    const unsigned char bom[] = {0xEF, 0xBB, 0xBF};
    file.write(reinterpret_cast<const char*>(bom), sizeof(bom));
    const std::string utf8 = wideToUtf8(text);
    file.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    return file.good();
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
    if (!::VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation",
                          reinterpret_cast<LPVOID*>(&translation), &translationLength) ||
        translationLength < sizeof(LangAndCodePage) || translation == nullptr) {
        return L"";
    }
    wchar_t block[128] = {};
    std::swprintf(block, sizeof(block) / sizeof(block[0]),
                  L"\\StringFileInfo\\%04x%04x\\%ls", translation[0].language,
                  translation[0].codePage, key);
    wchar_t* value = nullptr;
    UINT valueLength = 0;
    if (!::VerQueryValueW(data.data(), block, reinterpret_cast<LPVOID*>(&value), &valueLength) ||
        value == nullptr) {
        return L"";
    }
    return std::wstring(value);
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
    if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objectLength),
                          sizeof(objectLength), &resultLength, 0) == 0 &&
        BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLength),
                          sizeof(hashLength), &resultLength, 0) == 0) {
        hashObject.resize(objectLength);
        std::vector<unsigned char> hashValue(hashLength);
        HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            if (BCryptCreateHash(alg, &hash, hashObject.data(), objectLength, nullptr, 0, 0) == 0) {
                std::vector<unsigned char> buffer(64 * 1024);
                DWORD readBytes = 0;
                bool readOk = true;
                while (::ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()),
                                  &readBytes, nullptr)) {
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
    info.label = windowsLabel(info);
    info.supported = info.major == 10 && info.build >= 17763 && info.is64BitOs && !info.isArm64;
    info.elevated = processElevated();
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID adminGroup = nullptr;
    if (::AllocateAndInitializeSid(&authority, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                   DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
        BOOL member = FALSE;
        if (::CheckTokenMembership(nullptr, adminGroup, &member)) {
            info.adminGroup = member != FALSE;
        }
        ::FreeSid(adminGroup);
    }
    return info;
}

std::wstring windowsLabel(const WindowsInfo& info) {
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
    wchar_t buffer[160] = {};
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%ls %lu.%lu.%lu", label.c_str(),
                  info.major, info.minor, info.build);
    return buffer;
}

bool processElevated() {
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

ScannerInfo findScanner() {
    ScannerInfo result;
    const wchar_t prefix[] = L"USB\\VID_04B8&PID_0121\\";
    HDEVINFO devInfo = ::SetupDiGetClassDevsW(nullptr, L"USB", nullptr,
                                              DIGCF_PRESENT | DIGCF_ALLCLASSES);
    if (devInfo == INVALID_HANDLE_VALUE) {
        return result;
    }
    SP_DEVINFO_DATA devData{};
    devData.cbSize = sizeof(devData);
    for (DWORD index = 0; ::SetupDiEnumDeviceInfo(devInfo, index, &devData); ++index) {
        wchar_t instance[1024] = {};
        if (!::SetupDiGetDeviceInstanceIdW(
                devInfo, &devData, instance,
                static_cast<DWORD>(sizeof(instance) / sizeof(instance[0])), nullptr)) {
            continue;
        }
        const std::wstring instanceId = instance;
        if (_wcsnicmp(instanceId.c_str(), prefix, wcslen(prefix)) != 0) {
            continue;
        }
        result.found = true;
        result.instanceId = instanceId;
        result.description = getDevicePropertyString(devInfo, devData, SPDRP_DEVICEDESC);
        result.friendlyName = getDevicePropertyString(devInfo, devData, SPDRP_FRIENDLYNAME);
        result.service = getDevicePropertyString(devInfo, devData, SPDRP_SERVICE);
        const std::wstring driverKey =
            getDevicePropertyString(devInfo, devData, SPDRP_DRIVER);
        DEVINST devInst = 0;
        if (::CM_Locate_DevNodeW(&devInst, const_cast<DEVINSTID_W>(instanceId.c_str()),
                                 CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) {
            ULONG status = 0;
            ULONG problem = 0;
            if (::CM_Get_DevNode_Status(&status, &problem, devInst, 0) == CR_SUCCESS) {
                result.statusOk = problem == 0;
                wchar_t buffer[128] = {};
                std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]),
                              L"Status=0x%08lX Problem=0x%08lX", status, problem);
                result.statusText = buffer;
            }
        }
        if (!driverKey.empty()) {
            const std::wstring classSubKey = L"SYSTEM\\CurrentControlSet\\Control\\Class\\" + driverKey;
            HKEY classKey = nullptr;
            if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, classSubKey.c_str(), 0, KEY_READ, &classKey) ==
                ERROR_SUCCESS) {
                result.driverDesc = regStringFromHKey(classKey, L"DriverDesc");
                result.provider = regStringFromHKey(classKey, L"ProviderName");
                result.driverVersion = regStringFromHKey(classKey, L"DriverVersion");
                result.infPath = regStringFromHKey(classKey, L"InfPath");
                ::RegCloseKey(classKey);
            }
        }
        result.snapscanBound = result.provider == L"SnapScan-Windows" ||
                               result.driverDesc.find(L"SnapScan") != std::wstring::npos ||
                               result.infPath.find(L"SnapScanWIA.inf") != std::wstring::npos;
        break;
    }
    ::SetupDiDestroyDeviceInfoList(devInfo);
    return result;
}

ExistingDrivers findExistingDrivers() {
    ExistingDrivers result;
    const std::wstring infDir = joinPath(getSystemRoot(), L"INF");
    WIN32_FIND_DATAW data{};
    HANDLE find = ::FindFirstFileW(joinPath(infDir, L"oem*.inf").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return result;
    }
    do {
        const std::wstring path = joinPath(infDir, data.cFileName);
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            continue;
        }
        std::string raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        std::wstring text = ansiToWide(raw);
        const std::wstring lower = lowerCopy(text);
        if (lower.find(L"vid_04b8&pid_0121") == std::wstring::npos) {
            continue;
        }
        const std::wstring name = data.cFileName;
        if (lower.find(L"snapscan-windows") != std::wstring::npos) {
            result.snapscanOems.push_back(name);
        }
        if (lower.find(L"hamrick") != std::wstring::npos) {
            result.hamrickOems.push_back(name);
            result.hamrickPresent = true;
        }
    } while (::FindNextFileW(find, &data));
    ::FindClose(find);
    result.snapscanPresent = !result.snapscanOems.empty();
    return result;
}

std::wstring findHamrickInf() {
    const ExistingDrivers drivers = findExistingDrivers();
    if (drivers.hamrickOems.empty()) {
        return L"";
    }
    return joinPath(joinPath(getSystemRoot(), L"INF"), drivers.hamrickOems.front());
}

FirmwareCheck checkFirmwareFile(const std::wstring& path) {
    FirmwareCheck result;
    if (path.empty() || !fileExists(path)) {
        result.exists = false;
        result.message = L"Datei nicht gefunden.";
        return result;
    }
    result.exists = true;
    result.size = fileSize(path);
    const std::wstring name = fileNameOf(path);
    if (_wcsicmp(name.c_str(), L"esfw41.bin") != 0) {
        result.message = L"Dateiname muss esfw41.bin sein (gefunden: " + name + L").";
        return result;
    }
    if (result.size != 64000) {
        wchar_t buffer[160] = {};
        std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]),
                      L"Falsche Groesse: %llu Byte (erwartet 64000 Byte).",
                      static_cast<unsigned long long>(result.size));
        result.message = buffer;
        return result;
    }
    std::wstring sha;
    if (!sha256File(path, sha)) {
        result.message = L"SHA-256 konnte nicht berechnet werden.";
        return result;
    }
    result.sha256 = sha;
    if (sha != kFirmwareSha256 && sha != L"fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9") {
        result.message = L"SHA-256 stimmt nicht mit der Referenz fuer den Perfection 2480 Photo ueberein.";
        return result;
    }
    result.valid = true;
    result.message = L"Gueltig: esfw41.bin, 64000 Byte, SHA-256 stimmt (Modell Epson Perfection 2480 Photo).";
    return result;
}

std::wstring searchKnownFirmwareDirs(const std::wstring& exeDir, const std::wstring& payloadDir) {
    std::vector<std::wstring> candidates;
    const std::wstring cwd = [&]() {
        std::vector<wchar_t> buffer(32768, L'\0');
        const DWORD len = ::GetCurrentDirectoryW(static_cast<DWORD>(buffer.size()), buffer.data());
        return len == 0 ? std::wstring(L".") : std::wstring(buffer.data(), len);
    }();
    candidates.push_back(exeDir);
    candidates.push_back(joinPath(exeDir, L"firmware"));
    candidates.push_back(payloadDir);
    candidates.push_back(joinPath(payloadDir, L"firmware"));
    candidates.push_back(cwd);
    candidates.push_back(joinPath(cwd, L"firmware"));
    candidates.push_back(joinPath(joinPath(cwd, L".."), L"firmware"));
    candidates.push_back(joinPath(getProgramData(), L"SnapScan-Windows\\Firmware"));
    const std::wstring profile = getEnv(L"USERPROFILE", L"");
    if (!profile.empty()) {
        candidates.push_back(joinPath(profile, L"Downloads"));
        candidates.push_back(joinPath(profile, L"Documents"));
        candidates.push_back(joinPath(profile, L"Desktop"));
    }
    std::vector<std::wstring> seen;
    for (const auto& dir : candidates) {
        if (dir.empty()) {
            continue;
        }
        bool duplicate = false;
        for (const auto& existing : seen) {
            if (iequals(existing, dir)) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            continue;
        }
        seen.push_back(dir);
        const std::wstring candidate = joinPath(dir, L"esfw41.bin");
        if (fileExists(candidate) && checkFirmwareFile(candidate).valid) {
            return candidate;
        }
    }
    return L"";
}

std::wstring timestampForFile() {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t buffer[64] = {};
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%04u%02u%02u-%02u%02u%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buffer;
}

} // namespace setup
