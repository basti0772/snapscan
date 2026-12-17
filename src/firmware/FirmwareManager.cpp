#include "snapscan/firmware.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace snapscan {
namespace {

constexpr std::array<std::uint32_t, 64> kSha256K = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

std::uint32_t rotr(std::uint32_t value, unsigned bits) {
    return (value >> bits) | (value << (32 - bits));
}

std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

std::optional<std::string> envValue(const char* name) {
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, name) != 0 || buffer == nullptr) {
        return std::nullopt;
    }
    std::string value(buffer);
    std::free(buffer);
    return value;
}

bool pathExists(const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
}

std::vector<std::uint8_t> readAll(const std::string& path, bool& ok) {
    ok = false;
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return {};
    }
    stream.seekg(0, std::ios::end);
    const std::streampos end = stream.tellg();
    if (end < 0) {
        return {};
    }
    stream.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(end));
    if (!data.empty() &&
        !stream.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
        return {};
    }
    ok = true;
    return data;
}

FirmwareInfo analyze(const std::string& path, const std::vector<std::uint8_t>& data) {
    FirmwareInfo info;
    info.path = path;
    info.fileSize = data.size();
    info.sha256Hex = FirmwareManager::sha256Hex(data);
    if (data.size() < 0x64 + 2) {
        info.status = FirmwareStatus::TooSmall;
        info.message = "Firmwaredatei ist zu klein (mindestens 102 Byte für den Epson-Info-Block nötig)";
        return info;
    }
    const std::size_t lengthOffset = data.size() - 0x64;
    const std::size_t declared =
        static_cast<std::size_t>(data[lengthOffset]) |
        (static_cast<std::size_t>(data[lengthOffset + 1]) << 8);
    info.payloadLength = declared;
    if (declared == 0) {
        info.status = FirmwareStatus::InvalidLengthField;
        info.message = "Längenfeld im Epson-Info-Block (Offset -0x64) ist 0";
        return info;
    }
    if (declared > data.size()) {
        info.status = FirmwareStatus::LengthExceedsFile;
        info.message = "Payloadlänge aus dem Info-Block übersteigt die Dateigröße";
        return info;
    }
    info.structurallyValid = true;
    info.referenceMatch = info.fileSize == kExpectedFirmwareFileSize &&
                          ((declared == kExpectedFirmwarePayloadLength &&
                            toLower(info.sha256Hex) == kExpectedFirmwareSha256) ||
                           (declared == 56993 && toLower(info.sha256Hex) ==
                            "fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9"));
    info.status = info.referenceMatch ? FirmwareStatus::Ok : FirmwareStatus::ReferenceMismatch;
    info.message = info.referenceMatch
        ? "Struktur gültig und Referenzdatei (esfw41.bin, Perfection 2480) erkannt"
        : "Struktur gültig, aber keine Referenzübereinstimmung (64 000 Byte / "
          "57 024 oder 56 993 Byte Payload / bekannte SHA-256 erwartet)";
    return info;
}

} // namespace

std::string FirmwareManager::sha256Hex(std::span<const std::uint8_t> data) {
    std::array<std::uint32_t, 8> state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    const std::uint64_t bitLength = static_cast<std::uint64_t>(data.size()) * 8;
    std::vector<std::uint8_t> padded(data.begin(), data.end());
    padded.push_back(0x80);
    while (padded.size() % 64 != 56) {
        padded.push_back(0);
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        padded.push_back(static_cast<std::uint8_t>((bitLength >> shift) & 0xff));
    }
    for (std::size_t base = 0; base < padded.size(); base += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            const std::size_t offset = base + i * 4;
            w[i] = (static_cast<std::uint32_t>(padded[offset]) << 24) |
                   (static_cast<std::uint32_t>(padded[offset + 1]) << 16) |
                   (static_cast<std::uint32_t>(padded[offset + 2]) << 8) |
                   static_cast<std::uint32_t>(padded[offset + 3]);
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto [a, b, c, d, e, f, g, h] = state;
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t sum1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t temp1 = h + sum1 + ch + kSha256K[i] + w[i];
            const std::uint32_t sum0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = sum0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state = {state[0] + a, state[1] + b, state[2] + c, state[3] + d,
                 state[4] + e, state[5] + f, state[6] + g, state[7] + h};
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (std::uint32_t word : state) {
        for (int shift = 28; shift >= 0; shift -= 4) {
            out.push_back(kHex[(word >> shift) & 0xf]);
        }
    }
    return out;
}

std::optional<std::string> FirmwareManager::findFirmware(
    const std::optional<std::string>& explicitPath,
    const std::vector<std::string>& searchDirectories) {
    auto candidate = [](const std::filesystem::path& path) -> std::optional<std::string> {
        if (pathExists(path)) {
            return path.string();
        }
        return std::nullopt;
    };
    if (explicitPath.has_value() && !explicitPath->empty()) {
        if (auto found = candidate(*explicitPath)) {
            return found;
        }
        // Explizit angegeben, aber nicht vorhanden: nicht still ersetzen.
        return std::nullopt;
    }
    if (auto env = envValue("SNAPSCAN_FIRMWARE")) {
        if (auto found = candidate(*env)) {
            return found;
        }
    }
    std::vector<std::filesystem::path> directories;
    for (const std::string& dir : searchDirectories) {
        if (!dir.empty()) {
            directories.emplace_back(dir);
        }
    }
    directories.emplace_back("firmware");
    directories.emplace_back(".");
    if (auto programFiles = envValue("ProgramFiles")) {
        directories.push_back(std::filesystem::path(*programFiles) / "Epson");
        directories.push_back(std::filesystem::path(*programFiles) / "VueScan");
    }
    if (auto programFilesX86 = envValue("ProgramFiles(x86)")) {
        directories.push_back(std::filesystem::path(*programFilesX86) / "Epson");
    }
    for (const auto& dir : directories) {
        if (auto found = candidate(dir / kExpectedFirmwareFileName)) {
            return found;
        }
        if (auto found = candidate(dir / "Esfw41.bin")) {
            return found;
        }
    }
    return std::nullopt;
}

FirmwareInfo FirmwareManager::inspect(const std::string& path) {
    bool ok = false;
    std::vector<std::uint8_t> data = readAll(path, ok);
    if (!ok) {
        FirmwareInfo info;
        info.path = path;
        std::error_code error;
        if (!std::filesystem::exists(path, error)) {
            info.status = FirmwareStatus::FileNotFound;
            info.message = "Firmwaredatei nicht gefunden: " + path;
        } else {
            info.status = FirmwareStatus::ReadError;
            info.message = "Firmwaredatei konnte nicht gelesen werden: " + path;
        }
        return info;
    }
    return analyze(path, data);
}

FirmwareImage FirmwareManager::load(const std::string& path, bool requireReferenceMatch) {
    FirmwareImage image;
    bool ok = false;
    std::vector<std::uint8_t> data = readAll(path, ok);
    if (!ok) {
        image.info = inspect(path);
        return image;
    }
    image.info = analyze(path, data);
    if (!image.info.structurallyValid) {
        return image;
    }
    if (requireReferenceMatch && !image.info.referenceMatch) {
        image.info.status = FirmwareStatus::ReferenceMismatch;
        image.info.message =
            "Datei entspricht nicht der bekannten Referenz-firmware für den "
            "Perfection 2480 (Größe/Payload/SHA-256); Upload abgebrochen. " +
            image.info.message;
        return image;
    }
    image.payload.assign(data.begin(),
                         data.begin() + static_cast<std::ptrdiff_t>(image.info.payloadLength));
    return image;
}

std::string FirmwareManager::statusName(FirmwareStatus status) {
    switch (status) {
        case FirmwareStatus::Ok: return "Ok";
        case FirmwareStatus::ReferenceMismatch: return "ReferenceMismatch";
        case FirmwareStatus::FileNotFound: return "FileNotFound";
        case FirmwareStatus::TooSmall: return "TooSmall";
        case FirmwareStatus::InvalidLengthField: return "InvalidLengthField";
        case FirmwareStatus::LengthExceedsFile: return "LengthExceedsFile";
        case FirmwareStatus::ReadError: return "ReadError";
    }
    return "Unknown";
}

} // namespace snapscan
