#include "setup_util.h"

#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace setup {

namespace {

constexpr char kPayloadMagic[8] = {'S', 'N', 'P', 'Z', 'I', 'P', '0', '1'};
constexpr unsigned long long kPayloadFooterSize = 16;

struct PayloadFooter {
    unsigned long long payloadSize;
    char magic[8];
};
static_assert(sizeof(PayloadFooter) == kPayloadFooterSize, "footer layout");

std::wstring quoteSingleForPowerShell(const std::wstring& value) {
    std::wstring out;
    for (wchar_t ch : value) {
        if (ch == L'\'') {
            out += L"''";
        } else {
            out += ch;
        }
    }
    return out;
}

std::vector<std::wstring> splitLines(const std::wstring& text) {
    std::vector<std::wstring> lines;
    std::wstring current;
    for (wchar_t ch : text) {
        if (ch == L'\r') {
            continue;
        }
        if (ch == L'\n') {
            lines.push_back(current);
            current.clear();
        } else {
            current += ch;
        }
    }
    if (!current.empty()) {
        lines.push_back(current);
    }
    return lines;
}

std::wstring joinRest(const std::vector<std::wstring>& fields, size_t start) {
    std::wstring out;
    for (size_t i = start; i < fields.size(); ++i) {
        if (i > start) {
            out += L" | ";
        }
        out += fields[i];
    }
    return out;
}

std::vector<std::wstring> splitDelimited(const std::wstring& line, size_t maxParts) {
    std::vector<std::wstring> fields;
    size_t start = 0;
    while (fields.size() + 1 < maxParts) {
        const size_t pos = line.find(L'|', start);
        if (pos == std::wstring::npos) {
            break;
        }
        fields.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    fields.push_back(line.substr(start));
    return fields;
}

} // namespace

bool extractAppendedPayload(const std::wstring& setupExe, std::wstring& payloadDir,
                            std::wstring& errorText) {
    payloadDir.clear();
    errorText.clear();
    HANDLE source = ::CreateFileW(setupExe.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (source == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER fileSize{};
    if (!::GetFileSizeEx(source, &fileSize) ||
        static_cast<unsigned long long>(fileSize.QuadPart) < kPayloadFooterSize) {
        ::CloseHandle(source);
        return false;
    }
    const unsigned long long totalSize = static_cast<unsigned long long>(fileSize.QuadPart);
    LARGE_INTEGER footerPos{};
    footerPos.QuadPart = static_cast<LONGLONG>(totalSize - kPayloadFooterSize);
    if (!::SetFilePointerEx(source, footerPos, nullptr, FILE_BEGIN)) {
        ::CloseHandle(source);
        return false;
    }
    PayloadFooter footer{};
    DWORD readBytes = 0;
    if (!::ReadFile(source, &footer, sizeof(footer), &readBytes, nullptr) ||
        readBytes != sizeof(footer)) {
        ::CloseHandle(source);
        return false;
    }
    if (memcmp(footer.magic, kPayloadMagic, sizeof(kPayloadMagic)) != 0) {
        ::CloseHandle(source);
        return false;
    }
    if (footer.payloadSize == 0 || footer.payloadSize > totalSize - kPayloadFooterSize) {
        ::CloseHandle(source);
        errorText = L"Ungueltige Nutzlastgroesse in der Setup-EXE.";
        return false;
    }
    const unsigned long long zipOffset = totalSize - kPayloadFooterSize - footer.payloadSize;
    LARGE_INTEGER zipPos{};
    zipPos.QuadPart = static_cast<LONGLONG>(zipOffset);
    if (!::SetFilePointerEx(source, zipPos, nullptr, FILE_BEGIN)) {
        ::CloseHandle(source);
        errorText = L"Nutzlast konnte nicht gelesen werden.";
        return false;
    }
    unsigned char signature[4] = {};
    if (!::ReadFile(source, signature, 4, &readBytes, nullptr) || readBytes != 4 ||
        signature[0] != 'P' || signature[1] != 'K') {
        ::CloseHandle(source);
        errorText = L"Angehaengte Nutzlast ist kein ZIP-Archiv.";
        return false;
    }
    // Nach der Signaturpruefung wieder an den ZIP-Anfang setzen, damit die
    // ersten vier Bytes ("PK..") nicht beim Kopieren fehlen.
    if (!::SetFilePointerEx(source, zipPos, nullptr, FILE_BEGIN)) {
        ::CloseHandle(source);
        errorText = L"Nutzlast konnte nicht gelesen werden.";
        return false;
    }

    const std::wstring tempDir =
        joinPath(getTempDirectory(), L"SnapScanSetup-" + std::to_wstring(::GetCurrentProcessId()) +
                                          L"-" + std::to_wstring(::GetTickCount64()));
    if (!ensureDirectory(tempDir)) {
        ::CloseHandle(source);
        errorText = L"Temporaeres Verzeichnis konnte nicht erstellt werden: " + tempDir;
        return false;
    }
    const std::wstring zipPath = joinPath(tempDir, L"payload.zip");
    HANDLE zip = ::CreateFileW(zipPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (zip == INVALID_HANDLE_VALUE) {
        ::CloseHandle(source);
        removeDirectoryRecursive(tempDir);
        errorText = L"Temporaeres ZIP konnte nicht geschrieben werden.";
        return false;
    }
    bool copyOk = true;
    unsigned long long remaining = footer.payloadSize;
    std::vector<unsigned char> buffer(256 * 1024);
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(std::min<unsigned long long>(remaining, buffer.size()));
        DWORD got = 0;
        if (!::ReadFile(source, buffer.data(), chunk, &got, nullptr) || got == 0) {
            copyOk = false;
            break;
        }
        DWORD written = 0;
        if (!::WriteFile(zip, buffer.data(), got, &written, nullptr) || written != got) {
            copyOk = false;
            break;
        }
        remaining -= got;
    }
    ::CloseHandle(zip);
    ::CloseHandle(source);
    if (!copyOk) {
        removeDirectoryRecursive(tempDir);
        errorText = L"Nutzlast konnte nicht in die temporaere Datei kopiert werden.";
        return false;
    }

    const std::wstring command =
        L"-NoProfile -ExecutionPolicy Bypass -Command \"Expand-Archive -LiteralPath '" +
        quoteSingleForPowerShell(zipPath) + L"' -DestinationPath '" +
        quoteSingleForPowerShell(tempDir) + L"' -Force\"";
    DWORD exitCode = 1;
    const bool ran = runProcessAndWait(powershellPath(), command, tempDir, exitCode, true);
    ::DeleteFileW(zipPath.c_str());
    if (!ran || exitCode != 0 || !fileExists(joinPath(tempDir, L"scripts\\install-snapscan.ps1"))) {
        removeDirectoryRecursive(tempDir);
        errorText = L"Die angehaengte Nutzlast konnte nicht entpackt werden.";
        return false;
    }
    payloadDir = tempDir;
    return true;
}

bool findPayloadDirectory(const std::wstring& explicitPayload, const std::wstring& exeDir,
                          bool appendedExpected, std::wstring& payloadDir, std::wstring& errorText) {
    (void)appendedExpected;
    if (!explicitPayload.empty()) {
        if (fileExists(joinPath(explicitPayload, L"scripts\\install-snapscan.ps1"))) {
            payloadDir = explicitPayload;
            return true;
        }
        errorText = L"Im angegebenen Nutzlast-Verzeichnis fehlt scripts\\install-snapscan.ps1: " +
                    explicitPayload;
        return false;
    }
    const std::vector<std::wstring> candidates = {exeDir, joinPath(exeDir, L"payload")};
    for (const auto& candidate : candidates) {
        if (fileExists(joinPath(candidate, L"scripts\\install-snapscan.ps1"))) {
            payloadDir = candidate;
            return true;
        }
    }
    errorText = L"Keine Nutzlast gefunden. Setup-EXE mit angehaengter Nutzlast verwenden oder "
                L"--payload <Verzeichnis> angeben.";
    return false;
}

bool validatePayload(const std::wstring& payloadDir, std::wstring& report, int& missingCount) {
    missingCount = 0;
    report.clear();
    const std::vector<std::wstring> required = {
        L"scripts\\install-snapscan.ps1",
        L"scripts\\uninstall-snapscan.ps1",
        L"scripts\\update-snapscan.ps1",
        L"scripts\\status-snapscan.ps1",
        L"scripts\\diagnose-snapscan.ps1",
        L"scripts\\recover-driver.ps1",
        L"driver\\restore-driver.ps1",
        L"driver\\uninstall-driver.ps1",
        L"driver\\package\\SnapScanWIA.inf",
        L"driver\\package\\SnapScanWIA.dll",
        L"driver\\package\\SnapScanWIA.cat",
        L"output\\twain\\Release\\SnapScanTWAIN32.ds",
        L"output\\twain\\Release\\SnapScanTWAIN64.ds",
        L"tools\\snapscan-system-check.exe",
        L"tools\\snapscan-diag.exe",
        L"tools\\snapscan-wia-test.exe",
        L"tools\\snapscan-twain-test32.exe",
        L"tools\\snapscan-twain-test64.exe",
        L"LICENSE",
        L"THIRD_PARTY_NOTICES.md",
        L"docs\\licenses.md"
    };
    for (const auto& rel : required) {
        const std::wstring path = joinPath(payloadDir, rel);
        if (fileExists(path)) {
            report += L"[OK]      " + rel + L"\r\n";
        } else {
            report += L"[MISSING] " + rel + L"\r\n";
            ++missingCount;
        }
    }
    return missingCount == 0;
}

std::wstring quoteArg(const std::wstring& arg) {
    if (arg.empty()) {
        return L"\"\"";
    }
    bool needsQuotes = false;
    for (wchar_t ch : arg) {
        if (ch == L' ' || ch == L'\t' || ch == L'"') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return arg;
    }
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out += L'"';
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            backslashes = 0;
            out += ch;
        }
    }
    out.append(backslashes * 2, L'\\');
    out += L'"';
    return out;
}

std::wstring powershellPath() {
    const std::wstring candidate =
        getSystemRoot() + L"\\System32\\WindowsPowerShell\\v1.0\\powershell.exe";
    if (fileExists(candidate)) {
        return candidate;
    }
    return L"powershell.exe";
}

bool runProcessAndWait(const std::wstring& application, const std::wstring& arguments,
                       const std::wstring& workingDir, DWORD& exitCode, bool hidden) {
    exitCode = 1;
    std::wstring commandLine = quoteArg(application) + L" " + arguments;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    DWORD flags = hidden ? CREATE_NO_WINDOW : 0;
    const BOOL created = ::CreateProcessW(application.c_str(), commandLine.data(), nullptr, nullptr,
                                          FALSE, flags, nullptr,
                                          workingDir.empty() ? nullptr : workingDir.c_str(),
                                          &startup, &process);
    if (!created) {
        return false;
    }
    ::WaitForSingleObject(process.hProcess, INFINITE);
    ::GetExitCodeProcess(process.hProcess, &exitCode);
    ::CloseHandle(process.hThread);
    ::CloseHandle(process.hProcess);
    return true;
}

bool runElevatedAndWait(const std::wstring& file, const std::wstring& arguments, DWORD& exitCode,
                        DWORD& lastError) {
    exitCode = 1;
    lastError = 0;
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = file.c_str();
    info.lpParameters = arguments.c_str();
    info.nShow = SW_HIDE;
    if (!::ShellExecuteExW(&info)) {
        lastError = ::GetLastError();
        return false;
    }
    if (info.hProcess != nullptr) {
        ::WaitForSingleObject(info.hProcess, INFINITE);
        ::GetExitCodeProcess(info.hProcess, &exitCode);
        ::CloseHandle(info.hProcess);
    }
    return true;
}

bool runSystemCheck(const std::wstring& payloadDir, const std::wstring& reportPath,
                    std::wstring& reportText, DWORD& exitCode) {
    reportText.clear();
    exitCode = 1;
    const std::wstring tool = joinPath(payloadDir, L"tools\\snapscan-system-check.exe");
    if (!fileExists(tool)) {
        return false;
    }
    ::DeleteFileW(reportPath.c_str());
    const std::wstring args = L"--report " + quoteArg(reportPath);
    const bool ran = runProcessAndWait(tool, args, payloadDir, exitCode, true);
    if (!ran) {
        return false;
    }
    if (fileExists(reportPath)) {
        readTextFile(reportPath, reportText);
    }
    return true;
}

std::wstring buildInstallScriptArgs(const std::wstring& payloadDir, const std::wstring& logPath,
                                    const std::wstring& resultPath, bool installWia,
                                    bool bindUsb, bool installTwain32, bool installTwain64,
                                    bool installTools, bool installDocs, bool installFirmware,
                                    const std::wstring& firmwareSource) {
    const std::wstring script = joinPath(payloadDir, L"scripts\\install-snapscan.ps1");
    const std::wstring installDir = joinPath(getProgramFiles(), L"SnapScan-Windows");
    std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -File " + quoteArg(script) +
                        L" -ConfirmInstall -PayloadRoot " + quoteArg(payloadDir) + L" -LogPath " +
                        quoteArg(logPath) + L" -ResultPath " + quoteArg(resultPath) +
                        L" -InstallDir " + quoteArg(installDir);
    if (installWia) {
        args += L" -InstallWia";
    }
    if (bindUsb) {
        args += L" -BindUsbDriver -ConfirmUsbBinding";
    }
    if (installTwain32) {
        args += L" -InstallTwain32";
    }
    if (installTwain64) {
        args += L" -InstallTwain64";
    }
    if (installTools) {
        args += L" -InstallDiagTools";
    }
    if (installDocs) {
        args += L" -InstallDocs";
    }
    if (installFirmware) {
        args += L" -InstallFirmwareManagement";
    }
    if (installFirmware && !firmwareSource.empty()) {
        args += L" -FirmwareSource " + quoteArg(firmwareSource);
    }
    return args;
}

InstallResults parseInstallResults(const std::wstring& resultPath) {
    InstallResults results;
    std::wstring text;
    if (!readTextFile(resultPath, text)) {
        return results;
    }
    for (const auto& line : splitLines(text)) {
        if (line.empty()) {
            continue;
        }
        if (line.rfind(L"OVERALL|", 0) == 0) {
            const auto fields = splitDelimited(line, 3);
            if (fields.size() >= 2) {
                results.overallStatus = fields[1];
                results.overallDetail = fields.size() >= 3 ? fields[2] : L"";
                results.parsed = true;
            }
        } else if (line.rfind(L"COMPONENT|", 0) == 0) {
            const auto fields = splitDelimited(line, 4);
            if (fields.size() >= 4) {
                ComponentResult entry;
                entry.name = fields[1];
                entry.status = fields[2];
                entry.detail = fields[3];
                results.components.push_back(entry);
                results.parsed = true;
            }
        }
    }
    return results;
}

} // namespace setup
