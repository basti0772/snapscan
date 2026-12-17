#include "snapscan/image.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace snapscan {
namespace {

void putLe16(std::uint8_t* p, std::uint16_t value) {
    p[0] = static_cast<std::uint8_t>(value & 0xff);
    p[1] = static_cast<std::uint8_t>((value >> 8) & 0xff);
}

void putLe32(std::uint8_t* p, std::uint32_t value) {
    p[0] = static_cast<std::uint8_t>(value & 0xff);
    p[1] = static_cast<std::uint8_t>((value >> 8) & 0xff);
    p[2] = static_cast<std::uint8_t>((value >> 16) & 0xff);
    p[3] = static_cast<std::uint8_t>((value >> 24) & 0xff);
}

std::int32_t dpiToPelsPerMeter(std::uint32_t dpi) {
    if (dpi == 0) {
        return 0;
    }
    return static_cast<std::int32_t>(static_cast<double>(dpi) / 0.0254 + 0.5);
}

bool writeAll(std::ofstream& stream, const std::uint8_t* data, std::size_t size) {
    if (size == 0) {
        return true;
    }
    stream.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    return static_cast<bool>(stream);
}

void removeQuietly(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

enum class BmpKind { Bmp24, Bmp48, Bmp1 };

ImageWriteResult writeBmpGeneric(const std::string& path, const ImageBuffer& image,
                                 std::uint32_t dpiX, std::uint32_t dpiY, BmpKind kind) {
    ImageWriteResult result;
    if (path.empty()) {
        result.message = "Leerer Ausgabepfad";
        return result;
    }
    const std::uint32_t bitsPerPixel =
        kind == BmpKind::Bmp24 ? 24 : (kind == BmpKind::Bmp48 ? 48 : 1);
    if (image.width == 0 || image.height == 0 ||
        (image.channels != 1 && image.channels != 3)) {
        result.message = "Ungueltiges Bild fuer BMP (Breite/Hoehe/Kanaele)";
        return result;
    }
    if (kind == BmpKind::Bmp24 && image.bitDepth != 8) {
        result.message = "24-Bit-BMP braucht 8-Bit-Bild (gemeldet: " +
                         std::to_string(image.bitDepth) + ")";
        return result;
    }
    if (kind == BmpKind::Bmp48 && image.bitDepth != 16) {
        result.message = "48-Bit-BMP braucht 16-Bit-Bild (gemeldet: " +
                         std::to_string(image.bitDepth) + ")";
        return result;
    }
    if (kind == BmpKind::Bmp1 && image.bitDepth != 1) {
        result.message = "1-Bit-BMP braucht 1-Bit-Bild (gemeldet: " +
                         std::to_string(image.bitDepth) + ")";
        return result;
    }
    if (image.pixels.size() != image.expectedBytes()) {
        result.message = "Bildpuffer unvollstaendig: " +
                         std::to_string(image.pixels.size()) + " != erwartet " +
                         std::to_string(image.expectedBytes());
        return result;
    }

    const std::uint64_t rowStride64 =
        ((static_cast<std::uint64_t>(image.width) * bitsPerPixel + 31) / 32) * 4;
    const std::uint64_t imageSize64 = rowStride64 * image.height;
    const std::uint32_t headerSize = kind == BmpKind::Bmp1 ? 62 : 54;
    if (imageSize64 > 0xffffffffULL - headerSize) {
        result.message = "Bild zu gross fuer BMP (32-Bit-Dateigroesse)";
        return result;
    }
    const std::uint32_t rowStride = static_cast<std::uint32_t>(rowStride64);
    const std::uint32_t imageSize = static_cast<std::uint32_t>(imageSize64);
    const std::uint32_t fileSize = headerSize + imageSize;

    std::uint8_t header[62] = {};
    header[0] = 'B';
    header[1] = 'M';
    putLe32(header + 2, fileSize);
    putLe32(header + 10, headerSize); // Offset der Pixeldaten
    putLe32(header + 14, 40);         // BITMAPINFOHEADER
    putLe32(header + 18, image.width);
    putLe32(header + 22, image.height); // positiv = Bottom-up
    putLe16(header + 26, 1);
    putLe16(header + 28, static_cast<std::uint16_t>(bitsPerPixel));
    putLe32(header + 34, imageSize);
    putLe32(header + 38, static_cast<std::uint32_t>(dpiToPelsPerMeter(dpiX)));
    putLe32(header + 42, static_cast<std::uint32_t>(dpiToPelsPerMeter(dpiY)));
    if (kind == BmpKind::Bmp1) {
        // Palette: 0 = schwarz, 1 = weiss (B,G,R,reserviert).
        header[54] = 0; header[55] = 0; header[56] = 0; header[57] = 0;
        header[58] = 255; header[59] = 255; header[60] = 255; header[61] = 0;
        putLe32(header + 46, 2); // Farben in Palette
    }

    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        result.message = "Ausgabedatei konnte nicht geoeffnet werden: " + path;
        return result;
    }
    std::size_t written = 0;
    auto fail = [&](const char* what) {
        stream.close();
        removeQuietly(path);
        result.bytesWritten = 0;
        result.message = std::string("BMP schreiben fehlgeschlagen (") + what + "): " + path;
        return result;
    };
    if (!writeAll(stream, header, headerSize)) {
        return fail("Dateikopf");
    }
    written += headerSize;

    std::vector<std::uint8_t> row(rowStride, 0);
    const std::uint8_t* pixels = image.pixels.data();
    const std::size_t srcRowBytes = image.rowBytes();
    for (std::int64_t yUncorrected = static_cast<std::int64_t>(image.height) - 1;
         yUncorrected >= 0; --yUncorrected) {
        const std::size_t y = static_cast<std::size_t>(yUncorrected);
        std::fill(row.begin(), row.end(), std::uint8_t{0});
        const std::uint8_t* srcRow = pixels + y * srcRowBytes;
        if (kind == BmpKind::Bmp24) {
            for (std::uint32_t x = 0; x < image.width; ++x) {
                std::uint8_t* dst = row.data() + static_cast<std::size_t>(x) * 3;
                if (image.channels == 3) {
                    const std::uint8_t* src = srcRow + static_cast<std::size_t>(x) * 3;
                    dst[0] = src[2];
                    dst[1] = src[1];
                    dst[2] = src[0];
                } else {
                    const std::uint8_t gray = srcRow[x];
                    dst[0] = gray;
                    dst[1] = gray;
                    dst[2] = gray;
                }
            }
        } else if (kind == BmpKind::Bmp48) {
            for (std::uint32_t x = 0; x < image.width; ++x) {
                std::uint8_t* dst = row.data() + static_cast<std::size_t>(x) * 6;
                if (image.channels == 3) {
                    const std::uint8_t* src = srcRow + static_cast<std::size_t>(x) * 6;
                    dst[0] = src[4]; dst[1] = src[5]; // B low,high
                    dst[2] = src[2]; dst[3] = src[3]; // G
                    dst[4] = src[0]; dst[5] = src[1]; // R
                } else {
                    const std::uint8_t lo = srcRow[static_cast<std::size_t>(x) * 2];
                    const std::uint8_t hi = srcRow[static_cast<std::size_t>(x) * 2 + 1];
                    dst[0] = lo; dst[1] = hi;
                    dst[2] = lo; dst[3] = hi;
                    dst[4] = lo; dst[5] = hi;
                }
            }
        } else {
            // 1-Bit-Bild ist bereits gepackt (MSB zuerst); die
            // BMP-Zeile ist dieselbe Packung plus Nullauffuellung.
            std::copy(srcRow, srcRow + srcRowBytes, row.begin());
        }
        if (!writeAll(stream, row.data(), row.size())) {
            return fail("Pixeldaten");
        }
        written += row.size();
    }

    stream.flush();
    if (!stream) {
        return fail("Flush");
    }
    stream.close();
    if (!stream) {
        return fail("Schliessen");
    }
    result.ok = true;
    result.bytesWritten = written;
    return result;
}

} // namespace

ImageWriteResult writeBmp24(const std::string& path, const ImageBuffer& image,
                            std::uint32_t dpiX, std::uint32_t dpiY) {
    return writeBmpGeneric(path, image, dpiX, dpiY, BmpKind::Bmp24);
}

ImageWriteResult writeBmp48(const std::string& path, const ImageBuffer& image,
                            std::uint32_t dpiX, std::uint32_t dpiY) {
    return writeBmpGeneric(path, image, dpiX, dpiY, BmpKind::Bmp48);
}

ImageWriteResult writeBmp(const std::string& path, const ImageBuffer& image,
                          std::uint32_t dpiX, std::uint32_t dpiY) {
    if (image.bitDepth == 8) {
        return writeBmpGeneric(path, image, dpiX, dpiY, BmpKind::Bmp24);
    }
    if (image.bitDepth == 16) {
        return writeBmpGeneric(path, image, dpiX, dpiY, BmpKind::Bmp48);
    }
    if (image.bitDepth == 1) {
        return writeBmpGeneric(path, image, dpiX, dpiY, BmpKind::Bmp1);
    }
    ImageWriteResult result;
    result.message = "Ununterstuetzte Bildtiefe fuer BMP: " + std::to_string(image.bitDepth);
    return result;
}

} // namespace snapscan
