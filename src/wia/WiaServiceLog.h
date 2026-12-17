#pragma once

// Rotierendes Dienst-Log fuer den WIA-Minidriver (Etappe 5).
// Ablage: %ProgramData%\SnapScan-Windows\Logs\wia-<JJJJ-MM-TT>.log
// (keine CWD-/Profilabhaengigkeit; der WIA-Dienst laeuft als
// LocalService). Tagesdatei, Groessenkappe 5 MB mit Rotation auf
// .1/.2 (aelteste wird verworfen). Pro Zeile sofort geflusht, damit
// bei einem Dienstabbruch die letzten Meldungen erhalten bleiben.
// Es werden niemals Bilddaten oder Scaninhalte protokolliert.

#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace snapscan::wia {

enum class ServiceLogLevel { Info, Warn, Error };

class WiaServiceLogger {
public:
    WiaServiceLogger();
    ~WiaServiceLogger();

    WiaServiceLogger(const WiaServiceLogger&) = delete;
    WiaServiceLogger& operator=(const WiaServiceLogger&) = delete;

    // Standardverzeichnis aus %ProgramData% ableiten (ohne SHGetKnownFolderPath-
    // Abhaengigkeit im Header). Leer = Standard.
    bool configure(const std::filesystem::path& logDirectory = {});
    [[nodiscard]] bool configured() const { return configured_; }
    [[nodiscard]] std::filesystem::path currentFile() const;

    void info(std::string_view event, std::string_view message);
    void warn(std::string_view event, std::string_view message);
    void error(std::string_view event, std::string_view message);

    // Nur fuer Tests/Diagnose: aktuelle Dateigroesse der Tagesdatei.
    [[nodiscard]] std::uint64_t currentFileSizeBytes() const;

private:
    void writeLine(ServiceLogLevel level, std::string_view event, std::string_view message);
    void openCurrentLocked();
    void rotateIfNeededLocked();

    mutable std::mutex mutex_;
    std::filesystem::path directory_;
    std::string dateStamp_; // JJJJ-MM-TT der offenen Datei
    std::FILE* file_ = nullptr;
    std::uint64_t bytesWritten_ = 0;
    bool configured_ = false;
};

// Globale Instanz fuer den Diensteinsatz (ein Logger pro Prozess).
WiaServiceLogger& serviceLogger();

// Standard-Logverzeichnis: %ProgramData%\SnapScan-Windows\Logs
// (Fallback: %TEMP%\SnapScan-Windows\Logs, falls ProgramData fehlt).
[[nodiscard]] std::filesystem::path defaultServiceLogDirectory();

// Firmware-Ablage des Dienstes: %ProgramData%\SnapScan-Windows\Firmware
[[nodiscard]] std::filesystem::path defaultFirmwareDirectory();

} // namespace snapscan::wia
