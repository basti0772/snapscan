#include "WiaServiceLog.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace snapscan::wia {
namespace {

constexpr std::uint64_t kMaxFileBytes = 5ULL * 1024 * 1024;
constexpr int kKeptRotations = 2; // .1 und .2 bleiben liegen

std::string todayStamp() {
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    char buffer[16] = {};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
    return buffer;
}

std::string envValue(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr ? value : "";
}

std::string levelName(ServiceLogLevel level) {
    switch (level) {
        case ServiceLogLevel::Info: return "INFO";
        case ServiceLogLevel::Warn: return "WARN";
        case ServiceLogLevel::Error: return "ERROR";
    }
    return "INFO";
}

} // namespace

std::filesystem::path defaultServiceLogDirectory() {
    const std::string programData = envValue("ProgramData");
    if (!programData.empty()) {
        return std::filesystem::path(programData) / "SnapScan-Windows" / "Logs";
    }
    const std::string temp = envValue("TEMP");
    if (!temp.empty()) {
        return std::filesystem::path(temp) / "SnapScan-Windows" / "Logs";
    }
    return std::filesystem::path("SnapScan-Windows") / "Logs";
}

std::filesystem::path defaultFirmwareDirectory() {
    const std::string programData = envValue("ProgramData");
    if (!programData.empty()) {
        return std::filesystem::path(programData) / "SnapScan-Windows" / "Firmware";
    }
    return std::filesystem::path("SnapScan-Windows") / "Firmware";
}

WiaServiceLogger::WiaServiceLogger() = default;

WiaServiceLogger::~WiaServiceLogger() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
}

bool WiaServiceLogger::configure(const std::filesystem::path& logDirectory) {
    std::lock_guard<std::mutex> lock(mutex_);
    directory_ = logDirectory.empty() ? defaultServiceLogDirectory() : logDirectory;
    std::error_code ec;
    std::filesystem::create_directories(directory_, ec);
    configured_ = !ec;
    openCurrentLocked();
    return configured_;
}

void WiaServiceLogger::openCurrentLocked() {
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    dateStamp_ = todayStamp();
    const std::filesystem::path path = currentFile();
    bytesWritten_ = 0;
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        bytesWritten_ = std::filesystem::file_size(path, ec);
        if (ec) {
            bytesWritten_ = 0;
        }
    }
    file_ = std::fopen(path.string().c_str(), "ab");
}

std::filesystem::path WiaServiceLogger::currentFile() const {
    if (directory_.empty()) {
        return defaultServiceLogDirectory() /
               ("wia-" + todayStamp() + ".log");
    }
    return directory_ / ("wia-" + (dateStamp_.empty() ? todayStamp() : dateStamp_) + ".log");
}

std::uint64_t WiaServiceLogger::currentFileSizeBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return bytesWritten_;
}

void WiaServiceLogger::rotateIfNeededLocked() {
    if (bytesWritten_ <= kMaxFileBytes) {
        return;
    }
    const std::filesystem::path path = currentFile();
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    std::error_code ec;
    for (int index = kKeptRotations; index >= 1; --index) {
        const std::filesystem::path from =
            index == 1 ? path : std::filesystem::path(path.string() + "." +
                                                       std::to_string(index - 1));
        const std::filesystem::path to =
            std::filesystem::path(path.string() + "." + std::to_string(index));
        if (index == kKeptRotations) {
            std::filesystem::remove(to, ec);
        }
        std::filesystem::rename(from, to, ec);
        ec.clear();
    }
    openCurrentLocked();
}

void WiaServiceLogger::writeLine(ServiceLogLevel level, std::string_view event,
                                 std::string_view message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!configured_) {
        // Einmalig selbst konfigurieren; Fehler beim Schreiben sind
        // fuer den Dienst unkritisch (niemals werfen/abstuerzen).
        directory_ = defaultServiceLogDirectory();
        std::error_code ec;
        std::filesystem::create_directories(directory_, ec);
        configured_ = !ec;
        openCurrentLocked();
        if (!configured_) {
            return;
        }
    }
    const std::string today = todayStamp();
    if (file_ == nullptr || today != dateStamp_) {
        openCurrentLocked();
    }
    if (file_ == nullptr) {
        return;
    }
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    char stamp[32] = {};
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    const std::string line = std::string(stamp) + " [" + levelName(level) + "] [" +
                             std::string(event) + "] " + std::string(message) + "\n";
    const std::size_t written = std::fwrite(line.data(), 1, line.size(), file_);
    if (written == line.size()) {
        bytesWritten_ += written;
        std::fflush(file_);
    }
    rotateIfNeededLocked();
}

void WiaServiceLogger::info(std::string_view event, std::string_view message) {
    writeLine(ServiceLogLevel::Info, event, message);
}

void WiaServiceLogger::warn(std::string_view event, std::string_view message) {
    writeLine(ServiceLogLevel::Warn, event, message);
}

void WiaServiceLogger::error(std::string_view event, std::string_view message) {
    writeLine(ServiceLogLevel::Error, event, message);
}

WiaServiceLogger& serviceLogger() {
    static WiaServiceLogger logger;
    return logger;
}

} // namespace snapscan::wia
