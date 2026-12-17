#include "snapscan/image.h"

#include <algorithm>
#include <cstring>

namespace snapscan {
namespace {

bool validateGeometry(const std::vector<std::uint8_t>& rawPlanar,
                      const PlanarGeometry& geometry, std::string& message) {
    if (geometry.bitDepth != 1 && geometry.bitDepth != 8 && geometry.bitDepth != 16) {
        message = "Nur 1/8/16 Bit je Kanal werden verarbeitet (gemeldet: " +
                  std::to_string(geometry.bitDepth) + ")";
        return false;
    }
    if (geometry.channels != 1 && geometry.channels != 3) {
        message = "Ununterstuetzte Kanalzahl: " + std::to_string(geometry.channels);
        return false;
    }
    if (geometry.pixelsPerLine == 0 || geometry.bytesPerLine == 0 || geometry.lines == 0) {
        message = "Leere oder unvollstaendige Planar-Geometrie";
        return false;
    }
    if (geometry.bitDepth == 1) {
        if (geometry.channels != 1) {
            message = "1-Bit-Bilder sind einkanaelig (Lineart)";
            return false;
        }
        const std::uint32_t packedBytes = (geometry.pixelsPerLine + 7) / 8;
        if (geometry.bytesPerLine < packedBytes) {
            message = "bytesPerLine kleiner als gepackte 1-Bit-Zeile (" +
                      std::to_string(geometry.bytesPerLine) + " < " +
                      std::to_string(packedBytes) + ")";
            return false;
        }
    } else {
        const std::uint32_t bytesPerSample = geometry.bitDepth / 8;
        const std::uint32_t channelBytes = geometry.bytesPerLine / geometry.channels;
        if (geometry.bytesPerLine % geometry.channels != 0 ||
            channelBytes < geometry.pixelsPerLine * bytesPerSample) {
            message = "Bytes je Zeile passen nicht zu Pixel je Zeile/Kanaelen (bytesPerLine=" +
                      std::to_string(geometry.bytesPerLine) + ", pixelsPerLine=" +
                      std::to_string(geometry.pixelsPerLine) + ")";
            return false;
        }
    }
    const std::uint64_t expected = geometry.rawBytesTotal();
    if (rawPlanar.size() != expected) {
        message = "Rohdatenlaenge " + std::to_string(rawPlanar.size()) +
                  " != erwartet " + std::to_string(expected);
        return false;
    }
    return true;
}

std::size_t outputRowBytes(const PlanarGeometry& geometry) {
    if (geometry.bitDepth == 1) {
        return (static_cast<std::size_t>(geometry.pixelsPerLine) + 7) / 8;
    }
    return static_cast<std::size_t>(geometry.pixelsPerLine) * geometry.channels *
           (geometry.bitDepth / 8);
}

} // namespace

bool processPlanarRows(const std::vector<std::uint8_t>& rawPlanar,
                       const PlanarGeometry& geometry,
                       const std::function<void(std::uint32_t y, std::span<const std::uint8_t> row)>& sink,
                       std::string& message) {
    if (!sink) {
        message = "Zeilen-Sink fehlt";
        return false;
    }
    if (!validateGeometry(rawPlanar, geometry, message)) {
        return false;
    }
    const std::size_t width = geometry.pixelsPerLine;
    const std::size_t outRow = outputRowBytes(geometry);
    std::vector<std::uint8_t> row(outRow, 0);

    if (geometry.bitDepth == 1) {
        // Geraetedaten sind gepackt (MSB zuerst). SANE-Expander
        // liest bit7 zuerst; der Inverter (Standard) kehrt danach
        // jedes Byte um. Padding-Bits der letzten Zeilenbytes
        // werden auf 0 zurueckgesetzt, damit sie nicht als weisse
        // Pixel erscheinen.
        const std::uint32_t offset = geometry.chromaOffset[1];
        const std::size_t packedBytes = (width + 7) / 8;
        for (std::uint32_t y = 0; y < geometry.lines; ++y) {
            const std::uint8_t* src =
                rawPlanar.data() + static_cast<std::size_t>(y + offset) * geometry.bytesPerLine;
            std::copy(src, src + packedBytes, row.begin());
            if (geometry.lineartInvert) {
                for (std::size_t i = 0; i < packedBytes; ++i) {
                    row[i] = static_cast<std::uint8_t>(row[i] ^ 0xff);
                }
            }
            const std::uint32_t validBits = static_cast<std::uint32_t>(width % 8);
            if (validBits != 0 && packedBytes > 0) {
                const std::uint8_t mask = static_cast<std::uint8_t>(0xffu << (8 - validBits));
                row[packedBytes - 1] = static_cast<std::uint8_t>(row[packedBytes - 1] & mask);
            }
            sink(y, std::span<const std::uint8_t>(row.data(), packedBytes));
        }
        return true;
    }

    const std::uint32_t bytesPerSample = geometry.bitDepth / 8;
    const std::size_t channelBytes = geometry.bytesPerLine / geometry.channels;
    if (geometry.channels == 3) {
        for (std::uint32_t y = 0; y < geometry.lines; ++y) {
            std::uint8_t* outRowPtr = row.data();
            for (std::size_t x = 0; x < width; ++x) {
                for (std::uint32_t ch = 0; ch < 3; ++ch) {
                    const std::uint32_t srcLine = y + geometry.chromaOffset[ch];
                    const std::uint8_t* src =
                        rawPlanar.data() +
                        static_cast<std::size_t>(srcLine) * geometry.bytesPerLine +
                        static_cast<std::size_t>(ch) * channelBytes + x * bytesPerSample;
                    std::memcpy(outRowPtr, src, bytesPerSample);
                    outRowPtr += bytesPerSample;
                }
            }
            sink(y, std::span<const std::uint8_t>(row.data(), outRow));
        }
    } else {
        // Graustufen: Gruen-Sensor definiert die Zeilenlage (G-Offset).
        const std::uint32_t offset = geometry.chromaOffset[1];
        for (std::uint32_t y = 0; y < geometry.lines; ++y) {
            const std::uint8_t* src =
                rawPlanar.data() +
                static_cast<std::size_t>(y + offset) * geometry.bytesPerLine;
            std::memcpy(row.data(), src, width * bytesPerSample);
            sink(y, std::span<const std::uint8_t>(row.data(), outRow));
        }
    }
    return true;
}

ImageProcessResult processPlanarToInterleaved(
    const std::vector<std::uint8_t>& rawPlanar, const PlanarGeometry& geometry) {
    ImageProcessResult result;
    std::string message;
    ImageBuffer image;
    image.width = geometry.pixelsPerLine;
    image.height = geometry.lines;
    image.channels = geometry.channels;
    image.bitDepth = geometry.bitDepth;
    const std::size_t expected = image.expectedBytes();
    if (expected == static_cast<std::size_t>(-1)) {
        result.message = "Bild zu gross fuer einen zusammenhaengenden Puffer";
        return result;
    }
    try {
        image.pixels.assign(expected, 0);
    } catch (const std::exception& e) {
        result.message = std::string("Bildpuffer zu gross: ") + e.what();
        return result;
    }
    const std::size_t rowBytes = image.rowBytes();
    const bool ok = processPlanarRows(
        rawPlanar, geometry,
        [&image, rowBytes](std::uint32_t y, std::span<const std::uint8_t> row) {
            std::memcpy(image.pixels.data() + static_cast<std::size_t>(y) * rowBytes,
                        row.data(), row.size());
        },
        message);
    if (!ok) {
        result.message = message;
        return result;
    }
    result.image = std::move(image);
    result.ok = true;
    return result;
}

bool applyDeinterlacer(ImageBuffer& image, std::uint32_t offset) {
    if (image.bitDepth != 8 && image.bitDepth != 16) {
        return false; // 1-Bit: SANE wendet ihn fuer den 2480 nicht an
    }
    if (image.channels != 1 && image.channels != 3) {
        return false;
    }
    if (image.width < 2 || image.height == 0) {
        return false;
    }
    const std::size_t bytesPerSample = image.bitDepth / 8;
    const std::size_t bytesPerPixel = static_cast<std::size_t>(image.channels) * bytesPerSample;
    const std::size_t rowBytes = image.rowBytes();
    if (image.pixels.size() != image.expectedBytes()) {
        return false;
    }
    // Ausgabe[y][gerade x] = Eingang[y-offset][gerade x] fuer y>=offset.
    // Rueckwaerts iterieren: die Quelle (y-offset) ist dann noch
    // unveraendert. Ungerade Spalten bleiben. Erste offset Zeilen:
    // SANE-Fudge - gerade Spalte vom horizontalen Nachbarn duplizieren
    // (x==0: x+1, sonst x-1; Deinterlacer_get in snapscan-sources.c).
    for (std::int64_t yUnc = static_cast<std::int64_t>(image.height) - 1; yUnc >= 0; --yUnc) {
        const std::size_t y = static_cast<std::size_t>(yUnc);
        std::uint8_t* dstRow = image.pixels.data() + y * rowBytes;
        if (y >= offset) {
            const std::uint8_t* srcRow = image.pixels.data() + (y - offset) * rowBytes;
            for (std::uint32_t x = 0; x < image.width; x += 2) {
                std::memcpy(dstRow + static_cast<std::size_t>(x) * bytesPerPixel,
                            srcRow + static_cast<std::size_t>(x) * bytesPerPixel,
                            bytesPerPixel);
            }
        } else {
            for (std::uint32_t x = 0; x < image.width; x += 2) {
                const std::uint32_t srcX = x == 0 ? 1 : x - 1;
                std::memcpy(dstRow + static_cast<std::size_t>(x) * bytesPerPixel,
                            dstRow + static_cast<std::size_t>(srcX) * bytesPerPixel,
                            bytesPerPixel);
            }
        }
    }
    return true;
}

} // namespace snapscan
