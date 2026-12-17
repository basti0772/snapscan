#include "BmpTransfer.h"

#include <algorithm>

namespace snapscan::wia {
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

} // namespace

BmpLayout computeBmpLayout(std::uint32_t width, std::uint32_t height, std::uint32_t channels) {
    BmpLayout layout;
    layout.width = width;
    layout.height = height;
    layout.channels = channels;
    if (width == 0 || height == 0 || (channels != 1 && channels != 3)) {
        layout.error = "BMP-Layout: Breite/Hoehe/Kanaele ungueltig";
        return layout;
    }
    layout.rowBytesPadded = ((static_cast<std::uint64_t>(width) * 3 + 3) / 4) * 4;
    layout.imageBytes = layout.rowBytesPadded * height;
    layout.fileBytes = kBmpHeaderBytes + layout.imageBytes;
    if (layout.fileBytes > 0xffffffffULL) {
        layout.error = "BMP-Layout: Bild zu gross fuer BMP";
        return layout;
    }
    layout.valid = true;
    return layout;
}

std::array<std::uint8_t, kBmpHeaderBytes> buildBmpHeader(const BmpLayout& layout,
                                                          std::uint32_t dpiX,
                                                          std::uint32_t dpiY) {
    std::array<std::uint8_t, kBmpHeaderBytes> header{};
    header[0] = 'B';
    header[1] = 'M';
    putLe32(header.data() + 2, static_cast<std::uint32_t>(layout.fileBytes));
    putLe32(header.data() + 10, static_cast<std::uint32_t>(kBmpHeaderBytes));
    putLe32(header.data() + 14, 40); // BITMAPINFOHEADER
    putLe32(header.data() + 18, layout.width);
    putLe32(header.data() + 22, layout.height); // positiv = Bottom-up
    putLe16(header.data() + 26, 1);
    putLe16(header.data() + 28, 24);
    putLe32(header.data() + 34, static_cast<std::uint32_t>(layout.imageBytes));
    putLe32(header.data() + 38, static_cast<std::uint32_t>(dpiToPelsPerMeter(dpiX)));
    putLe32(header.data() + 42, static_cast<std::uint32_t>(dpiToPelsPerMeter(dpiY)));
    return header;
}

bool writeImageAsBmp(const ImageBuffer& image, std::uint32_t dpiX, std::uint32_t dpiY,
                     const std::function<bool(std::span<const std::uint8_t>)>& writer,
                     std::string& error, bool includeFileHeader) {
    error.clear();
    if (!writer) {
        error = "BMP schreiben: kein Writer";
        return false;
    }
    if (image.width == 0 || image.height == 0 || image.bitDepth != 8 ||
        (image.channels != 1 && image.channels != 3)) {
        error = "BMP schreiben: Bild ungueltig (Breite/Hoehe/Kanaele/Tiefe)";
        return false;
    }
    if (image.pixels.size() != image.expectedBytes()) {
        error = "BMP schreiben: Bildpuffer unvollstaendig";
        return false;
    }
    const BmpLayout layout = computeBmpLayout(image.width, image.height, image.channels);
    if (!layout.valid) {
        error = layout.error;
        return false;
    }
    const auto header = buildBmpHeader(layout, dpiX, dpiY);
    const std::span<const std::uint8_t> headerSpan(
        header.data() + (includeFileHeader ? 0 : 14),
        header.size() - (includeFileHeader ? 0 : 14));
    if (!writer(headerSpan)) {
        error = "BMP schreiben: Writer/Kopf fehlgeschlagen";
        return false;
    }

    std::vector<std::uint8_t> row(static_cast<std::size_t>(layout.rowBytesPadded), 0);
    const std::uint8_t* pixels = image.pixels.data();
    for (std::int64_t y = static_cast<std::int64_t>(image.height) - 1; y >= 0; --y) {
        std::fill(row.begin(), row.end(), std::uint8_t{0});
        const std::size_t rowIndex = static_cast<std::size_t>(y);
        for (std::uint32_t x = 0; x < image.width; ++x) {
            std::uint8_t* dst = row.data() + static_cast<std::size_t>(x) * 3;
            if (image.channels == 3) {
                const std::uint8_t* src =
                    pixels + (rowIndex * image.width + x) * 3;
                dst[0] = src[2];
                dst[1] = src[1];
                dst[2] = src[0];
            } else {
                const std::uint8_t gray = pixels[rowIndex * image.width + x];
                dst[0] = gray;
                dst[1] = gray;
                dst[2] = gray;
            }
        }
        if (!writer(std::span<const std::uint8_t>(row.data(), row.size()))) {
            error = "BMP schreiben: Writer/Pixelzeile fehlgeschlagen";
            return false;
        }
    }
    return true;
}

} // namespace snapscan::wia
