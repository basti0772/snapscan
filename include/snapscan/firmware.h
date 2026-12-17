#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace snapscan {

// Referenzwerte der lokal beschafften Originalfirmware esfw41.bin
// (Epson, nicht redistribuierbar). Dazuordnung: Perfection 2480 Photo.
// Die Werte dienen der Validierung; eine abweichende Datei wird als
// "Referenzabweichung" markiert und vom Diagnoseprogramm für echte
// Uploads abgelehnt (strukturell gültig ≠ freigegeben).
inline constexpr std::size_t kExpectedFirmwareFileSize = 64000;
inline constexpr std::size_t kExpectedFirmwarePayloadLength = 57024;
inline constexpr const char* kExpectedFirmwareSha256 =
    "983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01";
inline constexpr const char* kExpectedFirmwareFileName = "esfw41.bin";

enum class FirmwareStatus {
    Ok,                 // strukturell gültig (Epson-Info-Block plausibel)
    ReferenceMismatch,  // strukturell gültig, aber nicht die Referenzdatei
    FileNotFound,
    TooSmall,
    InvalidLengthField, // Länge im Info-Block ist 0
    LengthExceedsFile,  // Länge im Info-Block > Dateigröße
    ReadError
};

struct FirmwareInfo {
    std::string path;
    std::size_t fileSize = 0;
    std::size_t payloadLength = 0;   // aus Epson-Info-Block (Offset -0x64 vom Dateiende, LE16)
    std::string sha256Hex;           // SHA-256 über die gesamte Datei (kleingeschrieben)
    bool structurallyValid = false;
    bool referenceMatch = false;     // Größe+Payload+SHA256 == Referenz oben
    FirmwareStatus status = FirmwareStatus::FileNotFound;
    std::string message;
};

struct FirmwareImage {
    FirmwareInfo info;
    std::vector<std::uint8_t> payload; // erste payloadLength Byte der Datei (unverändert)
    [[nodiscard]] bool valid() const { return info.structurallyValid && !payload.empty(); }
    [[nodiscard]] bool ok() const { return valid(); }
};

// FirmwareManager: Auffinden, Inspizieren und Laden der Originalfirmware.
// Die Firmware wird niemals modifiziert und niemals ins Repository
// aufgenommen (nur lokal referenziert, .gitignore schließt *.bin aus).
class FirmwareManager {
public:
    // Sucht esfw41.bin: expliziter Pfad zuerst, dann Umgebung
    // SNAPSCAN_FIRMWARE, dann die angegebenen Suchverzeichnisse,
    // dann bekannte Epson-Programmverzeichnisse.
    [[nodiscard]] static std::optional<std::string> findFirmware(
        const std::optional<std::string>& explicitPath = std::nullopt,
        const std::vector<std::string>& searchDirectories = {});

    // Nur Metadaten lesen (Dateigröße, Info-Block, SHA-256), keine Payload.
    [[nodiscard]] static FirmwareInfo inspect(const std::string& path);

    // Datei laden und Payload extrahieren. Bei requireReferenceMatch muss
    // die Datei exakt der Referenz entsprechen, sonst ReferenceMismatch.
    // Für Mock-Tests synthetischer Dateien: requireReferenceMatch=false.
    [[nodiscard]] static FirmwareImage load(const std::string& path,
                                            bool requireReferenceMatch = false);

    // SHA-256 (eigene Implementierung, keine externe Abhängigkeit).
    [[nodiscard]] static std::string sha256Hex(std::span<const std::uint8_t> data);

    [[nodiscard]] static std::string statusName(FirmwareStatus status);
};

} // namespace snapscan
