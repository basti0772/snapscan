#pragma once

// BMP-Byteerzeugung fuer den WIA-Transfer (Etappe 5). Gleiche
// Byteform wie SnapScanImage::writeBmp24 (54-Byte-Kopf, Bottom-up,
// 24 Bit, RGB -> BGR, Zeilen auf 4 Byte aufgefuellt, Grau als
// R=G=B), aber ueber einen Writer statt Datei, damit der Minidriver
// direkt in den WIA-IStream schreiben kann (keine Temp-Datei).
// Die Engine liefert die Bildzeilen von oben nach unten; BMP
// Bottom-up braucht die unterste Zeile zuerst. Deshalb wird das
// (bereits interleaved im Speicher liegende) Bild einmalig
// zeilenweise rueckwaerts geschrieben - ein Puffer, keine Kopie,
// keine Datei. Die Begruendung steht in docs/wia_transfer.md.

#include "snapscan/image.h"

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>

namespace snapscan::wia {

inline constexpr std::size_t kBmpHeaderBytes = 54;

struct BmpLayout {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t channels = 0; // 3 = RGB, 1 = Grau (wird als 24 Bit geschrieben)
    std::uint64_t rowBytesPadded = 0;
    std::uint64_t imageBytes = 0;
    std::uint64_t fileBytes = 0;
    bool valid = false;
    std::string error;
};

[[nodiscard]] BmpLayout computeBmpLayout(std::uint32_t width, std::uint32_t height,
                                         std::uint32_t channels);
[[nodiscard]] std::array<std::uint8_t, kBmpHeaderBytes> buildBmpHeader(
    const BmpLayout& layout, std::uint32_t dpiX, std::uint32_t dpiY);

// Schreibt Kopf + Pixelzeilen (Bottom-up) ueber den Writer.
// includeFileHeader=true: BMP-Datei (14+40 Byte Kopf, WiaImgFmt_BMP).
// includeFileHeader=false: DIB (nur 40-Byte-Infoheader ohne
// BITMAPFILEHEADER, WiaImgFmt_MEMORYBMP).
// Rueckgabe false, sobald der Writer fehlschlaegt oder das Bild
// unvollstaendig ist; geschrieben wird dann nichts mehr.
[[nodiscard]] bool writeImageAsBmp(
    const ImageBuffer& image, std::uint32_t dpiX, std::uint32_t dpiY,
    const std::function<bool(std::span<const std::uint8_t>)>& writer,
    std::string& error, bool includeFileHeader = true);

} // namespace snapscan::wia
