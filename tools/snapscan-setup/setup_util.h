// Gemeinsame Hilfsfunktionen des nativen SnapScan-Setup-Assistenten.
#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace setup {

struct WindowsInfo {
    unsigned long major = 0;
    unsigned long minor = 0;
    unsigned long build = 0;
    bool is64BitOs = false;
    bool isArm64 = false;
    bool elevated = false;
    bool adminGroup = false;
    std::wstring productName;
    std::wstring displayVersion;
    std::wstring label;
    bool supported = false;
};

struct ScannerInfo {
    bool found = false;
    bool statusOk = false;
    std::wstring instanceId;
    std::wstring description;
    std::wstring friendlyName;
    std::wstring provider;
    std::wstring driverVersion;
    std::wstring driverDesc;
    std::wstring infPath;
    std::wstring service;
    std::wstring statusText;
    bool snapscanBound = false;
};

struct ExistingDrivers {
    std::vector<std::wstring> snapscanOems;
    std::vector<std::wstring> hamrickOems;
    bool hamrickPresent = false;
    bool snapscanPresent = false;
};

struct FirmwareCheck {
    bool exists = false;
    bool valid = false;
    ULONGLONG size = 0;
    std::wstring sha256;
    std::wstring message;
};

struct ComponentResult {
    std::wstring name;
    std::wstring status;
    std::wstring detail;
};

struct InstallResults {
    std::wstring overallStatus;
    std::wstring overallDetail;
    std::vector<ComponentResult> components;
    bool parsed = false;
};

std::wstring exePath();
std::wstring exeDirectory();
std::wstring getEnv(const wchar_t* name, const wchar_t* fallback);
std::wstring getSystemRoot();
std::wstring getProgramData();
std::wstring getProgramFiles();
std::wstring getTempDirectory();
std::wstring joinPath(const std::wstring& a, const std::wstring& b);
std::wstring fileNameOf(const std::wstring& path);
std::wstring trimRightNewlines(const std::wstring& value);
bool fileExists(const std::wstring& path);
bool dirExists(const std::wstring& path);
ULONGLONG fileSize(const std::wstring& path);
bool ensureDirectory(const std::wstring& path);
bool copyFileSimple(const std::wstring& source, const std::wstring& dest);
bool removeDirectoryRecursive(const std::wstring& path);

std::string wideToUtf8(const std::wstring& text);
std::wstring utf8ToWide(const std::string& text);
std::wstring ansiToWide(const std::string& text);
bool readTextFile(const std::wstring& path, std::wstring& out);
bool writeTextFileUtf8Bom(const std::wstring& path, const std::wstring& text);
std::wstring readFileVersionString(const std::wstring& path, const wchar_t* key);
bool sha256File(const std::wstring& path, std::wstring& hexLower);

WindowsInfo getWindowsInfo();
std::wstring windowsLabel(const WindowsInfo& info);
bool processElevated();
ScannerInfo findScanner();
ExistingDrivers findExistingDrivers();
std::wstring findHamrickInf();
FirmwareCheck checkFirmwareFile(const std::wstring& path);
std::wstring searchKnownFirmwareDirs(const std::wstring& exeDir, const std::wstring& payloadDir);

// Eingebettete Nutzlast (an die Setup-EXE angehaengtes ZIP) auspacken.
// Liefert true, wenn eine angehaengte Nutzlast gefunden und extrahiert wurde.
bool extractAppendedPayload(const std::wstring& setupExe, std::wstring& payloadDir,
                            std::wstring& errorText);
bool findPayloadDirectory(const std::wstring& explicitPayload, const std::wstring& exeDir,
                          bool appendedExpected, std::wstring& payloadDir, std::wstring& errorText);
bool validatePayload(const std::wstring& payloadDir, std::wstring& report, int& missingCount);

// Prozess-Helfer.
std::wstring quoteArg(const std::wstring& arg);
std::wstring powershellPath();
bool runProcessAndWait(const std::wstring& application, const std::wstring& arguments,
                       const std::wstring& workingDir, DWORD& exitCode, bool hidden);
bool runElevatedAndWait(const std::wstring& file, const std::wstring& arguments, DWORD& exitCode,
                        DWORD& lastError);
bool runSystemCheck(const std::wstring& payloadDir, const std::wstring& reportPath,
                    std::wstring& reportText, DWORD& exitCode);

std::wstring buildInstallScriptArgs(const std::wstring& payloadDir, const std::wstring& logPath,
                                    const std::wstring& resultPath, bool installWia,
                                    bool bindUsb, bool installTwain32, bool installTwain64,
                                    bool installTools, bool installDocs, bool installFirmware,
                                    const std::wstring& firmwareSource);
InstallResults parseInstallResults(const std::wstring& resultPath);

std::wstring timestampForFile();

} // namespace setup
