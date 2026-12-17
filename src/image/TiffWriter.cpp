#include "snapscan/image.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>

namespace snapscan {
namespace {

bool writeU16(std::ofstream& out, std::uint16_t value) {
    const std::uint8_t bytes[2] = {static_cast<std::uint8_t>(value & 0xff),
                                   static_cast<std::uint8_t>((value >> 8) & 0xff)};
    out.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
    return static_cast<bool>(out);
}

bool writeU32(std::ofstream& out, std::uint32_t value) {
    const std::uint8_t bytes[4] = {static_cast<std::uint8_t>(value & 0xff),
                                   static_cast<std::uint8_t>((value >> 8) & 0xff),
                                   static_cast<std::uint8_t>((value >> 16) & 0xff),
                                   static_cast<std::uint8_t>((value >> 24) & 0xff)};
    out.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
    return static_cast<bool>(out);
}

struct TagEntry {
    std::uint16_t tag = 0;
    std::uint16_t type = 0; // 3 = SHORT, 4 = LONG, 5 = RATIONAL
    std::uint32_t count = 0;
    std::uint32_t valueOrOffset = 0;
};

} // namespace

ImageWriteResult writeTiff(const std::string& path, const ImageBuffer& image,
                           std::uint32_t dpiX, std::uint32_t dpiY) {
    ImageWriteResult result;
    auto fail = [&](std::string message) {
        result.message = std::move(message);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        return result;
    };
    if (image.width == 0 || image.height == 0 || image.channels == 0) {
        return fail("Leeres Bild fuer TIFF");
    }
    if (image.channels != 1 && image.channels != 3) {
        return fail("Ununterstuetzte Kanalzahl fuer TIFF: " +
                    std::to_string(image.channels));
    }
    if (image.bitDepth != 1 && image.bitDepth != 8 && image.bitDepth != 16) {
        return fail("TIFF nur fuer 1/8/16 Bit je Kanal");
    }
    if (image.bitDepth == 1 && image.channels != 1) {
        return fail("TIFF-1-Bit ist einkanaelig");
    }
    if (image.pixels.size() != image.expectedBytes()) {
        return fail("Bildpuffer passt nicht zu Masse/Tiefe");
    }
    const std::uint16_t samples = static_cast<std::uint16_t>(image.channels);
    const std::uint16_t photometric =
        image.bitDepth == 1 ? 0 /*WhiteIsZero: Bit 1 = weiss im Puffer*/
        : image.channels == 3 ? 2 /*RGB*/
                              : 1 /*BlackIsZero*/;
    const bool hasSampleFormat = image.bitDepth == 16;
    const std::uint32_t entryCount = hasSampleFormat ? 14U : 13U;

    // Layout: Header(8) | IFD(2 + 12*N + 4) | externe Werte | Strip.
    const std::uint32_t ifdBytes = 2 + 12 * entryCount + 4;
    std::uint32_t externalOffset = 8 + ifdBytes;

    std::vector<std::uint16_t> bitsValues(samples,
                                          static_cast<std::uint16_t>(image.bitDepth));
    std::vector<std::uint16_t> formatValues;
    if (hasSampleFormat) {
        formatValues.assign(samples, 1); // unsigned
    }
    const auto externalBytes = [](std::uint32_t count, std::uint16_t type) -> std::uint32_t {
        const std::uint32_t unit = type == 3 ? 2U : (type == 5 ? 8U : 4U);
        return count * unit;
    };
    const auto fieldForShorts = [&](const std::vector<std::uint16_t>& values,
                                    std::uint32_t& nextExternal) -> std::uint32_t {
        const std::uint32_t bytes = externalBytes(static_cast<std::uint32_t>(values.size()), 3);
        if (bytes <= 4) {
            std::uint32_t field = 0;
            for (std::size_t i = 0; i < values.size(); ++i) {
                field |= static_cast<std::uint32_t>(values[i]) << (16 * i);
            }
            return field;
        }
        const std::uint32_t offset = nextExternal;
        nextExternal += bytes;
        return offset;
    };

    std::uint32_t cursor = externalOffset;
    (void)cursor;
    std::uint32_t probe = externalOffset;
    const std::uint32_t bitsField = fieldForShorts(bitsValues, probe);
    const std::uint32_t xResOffset = probe;
    probe += 8;
    const std::uint32_t yResOffset = probe;
    probe += 8;
    std::uint32_t formatField = 0;
    if (hasSampleFormat) {
        formatField = fieldForShorts(formatValues, probe);
    }
    const std::uint32_t stripOffset = probe;

    const std::uint64_t stripBytes = image.pixels.size();
    const std::uint64_t totalBytes = static_cast<std::uint64_t>(stripOffset) + stripBytes;
    if (totalBytes > 0xffffffffULL) {
        return fail("Bild zu gross fuer klassisches TIFF (> 4 GiB, kein BigTIFF)");
    }
    const std::uint32_t resX = dpiX == 0 ? 72U : dpiX;
    const std::uint32_t resY = dpiY == 0 ? 72U : dpiY;

    std::vector<TagEntry> tags;
    tags.reserve(entryCount);
    tags.push_back({256, 4, 1, image.width});
    tags.push_back({257, 4, 1, image.height});
    tags.push_back({258, 3, samples, bitsField});
    tags.push_back({259, 3, 1, 1}); // unkomprimiert
    tags.push_back({262, 3, 1, photometric});
    tags.push_back({273, 4, 1, stripOffset});
    tags.push_back({277, 3, 1, samples});
    tags.push_back({278, 4, 1, image.height}); // RowsPerStrip
    tags.push_back({279, 4, 1, static_cast<std::uint32_t>(stripBytes)});
    tags.push_back({282, 5, 1, xResOffset});
    tags.push_back({283, 5, 1, yResOffset});
    tags.push_back({284, 3, 1, 1}); // chunky
    tags.push_back({296, 3, 1, 2}); // inch
    if (hasSampleFormat) {
        tags.push_back({339, 3, samples, formatField});
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return fail("TIFF konnte nicht angelegt werden: " + path);
    }
    bool ok = true;
    out.write("II", 2);
    ok = ok && writeU16(out, 42);
    ok = ok && writeU32(out, 8); // IFD direkt nach dem Header
    ok = ok && writeU16(out, static_cast<std::uint16_t>(tags.size()));
    for (const TagEntry& tag : tags) {
        ok = ok && writeU16(out, tag.tag) && writeU16(out, tag.type) &&
             writeU32(out, tag.count) && writeU32(out, tag.valueOrOffset);
    }
    ok = ok && writeU32(out, 0); // kein weiteres IFD
    // Externe Werte in derselben Reihenfolge wie berechnet.
    if (externalBytes(samples, 3) > 4) {
        for (std::uint16_t v : bitsValues) ok = ok && writeU16(out, v);
    }
    ok = ok && writeU32(out, resX) && writeU32(out, 1);
    ok = ok && writeU32(out, resY) && writeU32(out, 1);
    if (hasSampleFormat && externalBytes(samples, 3) > 4) {
        for (std::uint16_t v : formatValues) ok = ok && writeU16(out, v);
    }
    // Pixel in Haepfen schreiben (ein Strip = alle Zeilen hintereinander,
    // exakt die interleaved/gepackte Pufferfolge des Bildes).
    constexpr std::size_t kChunk = 1024 * 1024;
    for (std::size_t pos = 0; ok && pos < image.pixels.size(); pos += kChunk) {
        const std::size_t n = std::min(kChunk, image.pixels.size() - pos);
        out.write(reinterpret_cast<const char*>(image.pixels.data() + pos),
                  static_cast<std::streamsize>(n));
        ok = static_cast<bool>(out);
    }
    out.close();
    if (!ok || !out) {
        return fail("TIFF schreiben fehlgeschlagen: " + path);
    }
    result.ok = true;
    result.bytesWritten = static_cast<std::size_t>(totalBytes);
    result.message = "TIFF geschrieben";
    return result;
}

} // namespace snapscan
