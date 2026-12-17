#include "snapscan/log.h"

#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace snapscan {

Logger::Logger() : startTime_(std::chrono::steady_clock::now()) {}

Logger::~Logger() = default;

bool Logger::configureFile(const std::string& path, bool echoToConsole) {
    std::lock_guard lock(mutex_);
    echoToConsole_ = echoToConsole;
    filePath_ = path;

    std::error_code error;
    const std::filesystem::path filePath(path);
    if (filePath.has_parent_path()) {
        std::filesystem::create_directories(filePath.parent_path(), error);
    }
    file_.open(path, std::ios::out | std::ios::app);
    if (!file_) {
        writeLine("WARN", "Logger", "Logdatei konnte nicht geöffnet werden: " + path);
        return false;
    }
    writeLine("INFO", "Logger", "Logdatei geöffnet: " + path);
    return true;
}

void Logger::setEchoToConsole(bool enabled) {
    std::lock_guard lock(mutex_);
    echoToConsole_ = enabled;
}

void Logger::setVerbose(bool enabled) {
    std::lock_guard lock(mutex_);
    verbose_ = enabled;
}

std::string Logger::timestampPrefix() const {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &time);
#else
    localtime_r(&time, &local);
#endif
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime_).count();

    std::ostringstream stream;
    stream << std::put_time(&local, "%Y-%m-%dT%H:%M:%S")
           << " +" << elapsed << "ms";
    return stream.str();
}

void Logger::writeLine(std::string_view level, std::string_view event, std::string_view message) {
    std::ostringstream line;
    line << timestampPrefix() << " [" << level << "] [" << event << "] " << message << "\n";
    const std::string text = line.str();
    if (file_.is_open()) {
        file_ << text;
        file_.flush();
    }
    if (echoToConsole_) {
        fputs(text.c_str(), stdout);
        fflush(stdout);
    }
}

void Logger::info(std::string_view event, std::string_view message) {
    std::lock_guard lock(mutex_);
    writeLine("INFO", event, message);
}

void Logger::warn(std::string_view event, std::string_view message) {
    std::lock_guard lock(mutex_);
    writeLine("WARN", event, message);
}

void Logger::error(std::string_view event, std::string_view message) {
    std::lock_guard lock(mutex_);
    writeLine("ERROR", event, message);
}

void Logger::debug(std::string_view event, std::string_view message) {
    std::lock_guard lock(mutex_);
    if (verbose_) {
        writeLine("DEBUG", event, message);
    }
}

void Logger::transfer(const TransferLogContext& context, std::span<const std::uint8_t> data) {
    std::lock_guard lock(mutex_);
    std::ostringstream summary;
    summary << context.direction << " " << context.operation;
    if (context.endpoint.has_value()) {
        summary << " EP=0x" << std::hex << std::uppercase << *context.endpoint << std::dec << std::nouppercase;
    }
    summary << " bytes=" << data.size();
    if (context.elapsedMilliseconds.has_value()) {
        summary << " elapsed_ms=" << static_cast<long long>(*context.elapsedMilliseconds);
    }
    if (context.timeoutMilliseconds.has_value()) {
        summary << " timeout_ms=" << *context.timeoutMilliseconds;
    }
    if (context.win32Error != 0) {
        summary << " win32=" << context.win32Error;
    }
    if (context.scannerStatus.has_value()) {
        summary << " scanner_status=0x" << std::hex << std::uppercase << *context.scannerStatus
                << std::dec << std::nouppercase;
    }
    writeLine("IO", "Transport", summary.str());
    if (!data.empty()) {
        writeLine("IO", "Transport", hexDump(data));
    }
}

std::string hexDump(std::span<const std::uint8_t> data, std::size_t maxBytes) {
    const std::size_t shown = data.size() < maxBytes ? data.size() : maxBytes;
    std::ostringstream stream;
    stream << std::hex << std::uppercase << std::setfill('0');
    for (std::size_t offset = 0; offset < shown; offset += 16) {
        stream << "  " << std::setw(4) << offset << ":";
        const std::size_t lineEnd = offset + 16 < shown ? offset + 16 : shown;
        for (std::size_t index = offset; index < lineEnd; ++index) {
            stream << " " << std::setw(2) << static_cast<int>(data[index]);
        }
        stream << "  ";
        for (std::size_t index = offset; index < lineEnd; ++index) {
            const std::uint8_t byte = data[index];
            stream << (byte >= 0x20 && byte <= 0x7e ? static_cast<char>(byte) : '.');
        }
        if (lineEnd < shown) {
            stream << "\n";
        }
    }
    if (data.size() > shown) {
        stream << "\n  ... (" << (data.size() - shown) << " weitere Bytes gekürzt)";
    }
    return stream.str();
}

} // namespace snapscan
