#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <chrono>

namespace snapscan {

struct TransferLogContext {
    std::string_view direction;                 // "TX" oder "RX"
    std::string_view operation;                 // z. B. "BulkWrite", "INQUIRY"
    std::optional<int> endpoint;                // angeforderter USB-Endpunkt, falls bekannt
    std::optional<double> elapsedMilliseconds;  // Antwortzeit
    std::optional<std::uint32_t> timeoutMilliseconds;
    std::uint32_t win32Error = 0;
    std::optional<int> scannerStatus;           // Scanner-/SCSI-Status, falls verfügbar
};

// Thread-sicherer Datei-/Konsolenlogger für Diagnose und spätere USBPcap-Vergleiche.
// Zeilenformat: lokale Zeit, relative ms seit Loggerstart, Level/Ereignis, Nachricht,
// anschließend Hexdump der übertragenen Bytes (bei Erfolg; Gekürzt-Hinweis bei Erfolg).
class Logger {
public:
    Logger();
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    // Legt eine Logdatei an (Elternverzeichnis wird erstellt). Gibt false zurück,
    // wenn die Datei nicht geöffnet werden kann; Konsolenausgabe bleibt möglich.
    bool configureFile(const std::string& path, bool echoToConsole);
    void setEchoToConsole(bool enabled);
    void setVerbose(bool enabled);

    void info(std::string_view event, std::string_view message);
    void warn(std::string_view event, std::string_view message);
    void error(std::string_view event, std::string_view message);
    void debug(std::string_view event, std::string_view message);

    void transfer(const TransferLogContext& context, std::span<const std::uint8_t> data);

    const std::string& filePath() const { return filePath_; }

private:
    void writeLine(std::string_view level, std::string_view event, std::string_view message);
    std::string timestampPrefix() const;

    mutable std::mutex mutex_;
    std::ofstream file_;
    std::string filePath_;
    bool echoToConsole_ = false;
    bool verbose_ = false;
    std::chrono::steady_clock::time_point startTime_;
};

std::string hexDump(std::span<const std::uint8_t> data, std::size_t maxBytes = 256);

} // namespace snapscan
