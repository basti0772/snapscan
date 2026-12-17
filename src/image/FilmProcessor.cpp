#include "snapscan/image.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace snapscan {
namespace {

std::uint32_t maxSample(const ImageBuffer& image) {
    return image.bitDepth == 16 ? 65535U : 255U;
}

std::uint32_t sampleAt(const ImageBuffer& image, std::size_t pixel, std::uint32_t channel) {
    const std::size_t bytesPerSample = image.bitDepth / 8;
    const std::size_t offset =
        pixel * static_cast<std::size_t>(image.channels) * bytesPerSample +
        static_cast<std::size_t>(channel) * bytesPerSample;
    if (bytesPerSample == 1) {
        return image.pixels[offset];
    }
    return static_cast<std::uint32_t>(image.pixels[offset]) |
           (static_cast<std::uint32_t>(image.pixels[offset + 1]) << 8);
}

void setSample(ImageBuffer& image, std::size_t pixel, std::uint32_t channel,
               std::uint32_t value) {
    const std::size_t bytesPerSample = image.bitDepth / 8;
    const std::size_t offset =
        pixel * static_cast<std::size_t>(image.channels) * bytesPerSample +
        static_cast<std::size_t>(channel) * bytesPerSample;
    if (bytesPerSample == 1) {
        image.pixels[offset] = static_cast<std::uint8_t>(value);
        return;
    }
    image.pixels[offset] = static_cast<std::uint8_t>(value & 0xffU);
    image.pixels[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xffU);
}

bool imageUsable(const ImageBuffer& image, std::string& message) {
    if (image.width == 0 || image.height == 0 || image.channels == 0) {
        message = "Leeres Bild fuer Filmverarbeitung";
        return false;
    }
    if (image.channels != 1 && image.channels != 3) {
        message = "Ununterstuetzte Kanalzahl: " + std::to_string(image.channels);
        return false;
    }
    if (image.pixels.size() != image.expectedBytes()) {
        message = "Bildpuffer passt nicht zu Masse/Tiefe";
        return false;
    }
    return true;
}

std::uint32_t medianUpper(std::vector<std::uint32_t>& values) {
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

} // namespace

bool estimateFilmBase(const ImageBuffer& image, NegativeKind kind, FilmBaseMode mode,
                      const std::uint32_t manualBase[3], bool hasManualBase,
                      FilmProcessingReport& report) {
    report.base[0] = report.base[1] = report.base[2] = 0;
    report.hasBase = false;
    report.baseSource.clear();
    std::string message;
    if (!imageUsable(image, message) || (image.bitDepth != 8 && image.bitDepth != 16)) {
        report.message = message.empty() ? "Basis nur fuer 8/16 Bit schaetzbar" : message;
        return false;
    }
    const std::uint32_t maxValue = maxSample(image);
    const std::uint32_t channels = image.channels;
    if (mode == FilmBaseMode::Manual) {
        if (!hasManualBase) {
            report.message = "Manuelle Filmbasis fehlt (--film-base erforderlich)";
            return false;
        }
        for (std::uint32_t ch = 0; ch < channels; ++ch) {
            if (manualBase[ch] == 0 || manualBase[ch] > maxValue) {
                report.message = "Manuelle Filmbasis Kanal " + std::to_string(ch) +
                                 " ausserhalb 1.." + std::to_string(maxValue);
                return false;
            }
            report.base[ch] = manualBase[ch];
        }
        report.hasBase = true;
        report.baseSource = "manual";
        report.message = "Manuelle Filmbasis uebernommen";
        return true;
    }
    if (mode == FilmBaseMode::None) {
        report.message = "Keine Maskenkorrektur (reine Invertierung)";
        return true;
    }
    // AutomaticEdge: Median des Randstreifens. Der Streifen enthaelt
    // die unbelichtete Kante, wenn die Scanflaeche den Filmrand
    // einschliesst; bei eng beschnittener Flaeche ist das Ergebnis
    // nur eine Schaetzung und wird als solche berichtet (docs).
    (void)kind;
    std::uint32_t strip = std::min(image.width, image.height) / 20;
    if (strip == 0) {
        strip = 1;
    }
    const std::uint32_t halfMin = std::max(1U, std::min(image.width, image.height) / 2);
    strip = std::min(strip, halfMin);
    std::vector<std::uint32_t> values[3];
    for (std::uint32_t ch = 0; ch < channels; ++ch) {
        values[ch].reserve(static_cast<std::size_t>(2) * strip *
                           (static_cast<std::size_t>(image.width) + image.height));
    }
    for (std::uint32_t y = 0; y < image.height; ++y) {
        for (std::uint32_t x = 0; x < image.width; ++x) {
            if (x >= strip && y >= strip && x < image.width - strip &&
                y < image.height - strip) {
                continue;
            }
            const std::size_t pixel =
                static_cast<std::size_t>(y) * image.width + x;
            for (std::uint32_t ch = 0; ch < channels; ++ch) {
                values[ch].push_back(sampleAt(image, pixel, ch));
            }
        }
    }
    for (std::uint32_t ch = 0; ch < channels; ++ch) {
        if (values[ch].empty()) {
            report.message = "Kein Randpixel fuer automatische Filmbasis";
            return false;
        }
        const std::uint32_t base = medianUpper(values[ch]);
        if (base == 0) {
            report.message = "Automatische Filmbasis Kanal " + std::to_string(ch) +
                             " ist 0 (Rand schwarz?) - manuelle Basis angeben";
            return false;
        }
        report.base[ch] = base;
    }
    report.hasBase = true;
    report.baseSource = "auto-edge";
    report.message = "Filmbasis aus Bildrand geschaetzt (Median)";
    return true;
}

bool applyFilmProcessing(ImageBuffer& image, const FilmProcessingOptions& options,
                         FilmProcessingReport& report) {
    report = FilmProcessingReport{};
    std::string message;
    if (!imageUsable(image, message)) {
        report.message = message;
        return false;
    }
    if (!options.enabled || options.kind == NegativeKind::None) {
        report.message = "Filmverarbeitung deaktiviert (Rohdaten unveraendert)";
        return true;
    }
    if (options.kind == NegativeKind::ColourNegative && image.channels != 3) {
        report.message =
            "ColourNegative verlangt ein Farbbild (RGB); im Graumodus "
            "BWNegative oder Rohdaten verwenden";
        return false;
    }
    if (options.alreadyInverted) {
        // Firmware/Waehlte Pipeline oben hat bereits invertiert:
        // eine zweite Invertierung wuerde das Bild wieder zum
        // Negativ machen (Etappe-8b-Anforderung).
        report.message =
            "Eingabe gilt als bereits invertiert - keine Doppel-Invertierung";
        return true;
    }
    if (image.bitDepth == 1) {
        if (options.kind != NegativeKind::BWNegative) {
            report.message = "1-Bit-Filmverarbeitung nur als BW-Invertierung";
            return false;
        }
        const std::size_t rowBytes = image.rowBytes();
        const std::uint32_t validBits = image.width % 8;
        for (std::uint32_t y = 0; y < image.height; ++y) {
            std::uint8_t* row = image.pixels.data() + static_cast<std::size_t>(y) * rowBytes;
            for (std::size_t i = 0; i < rowBytes; ++i) {
                row[i] = static_cast<std::uint8_t>(row[i] ^ 0xff);
            }
            if (validBits != 0 && rowBytes > 0) {
                const auto mask = static_cast<std::uint8_t>(0xffu << (8 - validBits));
                row[rowBytes - 1] = static_cast<std::uint8_t>(row[rowBytes - 1] & mask);
            }
        }
        report.applied = true;
        report.inverted = true;
        report.message = "S/W-Negativ invertiert (1 Bit)";
        return true;
    }
    if (image.bitDepth != 8 && image.bitDepth != 16) {
        report.message = "Filmverarbeitung nur fuer 8/16 Bit je Kanal";
        return false;
    }

    FilmProcessingReport baseReport;
    bool hasBase = false;
    std::uint32_t base[3] = {0, 0, 0};
    if (options.baseMode != FilmBaseMode::None) {
        if (!estimateFilmBase(image, options.kind, options.baseMode, options.manualBase,
                              options.hasManualBase, baseReport)) {
            report.message = baseReport.message;
            return false;
        }
        hasBase = baseReport.hasBase;
        for (int ch = 0; ch < 3; ++ch) {
            base[ch] = baseReport.base[ch];
        }
        report.baseSource = baseReport.baseSource;
    }

    const std::uint32_t maxValue = maxSample(image);
    const std::size_t pixelCount =
        static_cast<std::size_t>(image.width) * image.height;
    for (std::size_t pixel = 0; pixel < pixelCount; ++pixel) {
        for (std::uint32_t ch = 0; ch < image.channels; ++ch) {
            const std::uint32_t value = sampleAt(image, pixel, ch);
            std::uint32_t out = 0;
            if (hasBase) {
                const std::uint64_t b = base[ch];
                out = value >= b
                          ? 0U
                          : static_cast<std::uint32_t>(
                                ((b - value) * maxValue + b / 2) / b);
            } else {
                out = maxValue - value;
            }
            setSample(image, pixel, ch, out);
        }
    }
    report.applied = true;
    report.inverted = true;
    report.maskCorrected = hasBase;
    report.hasBase = hasBase;
    for (int ch = 0; ch < 3; ++ch) {
        report.base[ch] = base[ch];
    }
    report.message = hasBase ? "Negativ invertiert mit Basiskorrektur"
                             : "Negativ invertiert (ohne Maskenkorrektur)";
    return true;
}

bool cropImage(const ImageBuffer& image, const ImageRect& rect, ImageBuffer& out,
               std::string& message) {
    out = ImageBuffer{};
    if (rect.width == 0 || rect.height == 0) {
        message = "Leeres Rahmen-Rechteck";
        return false;
    }
    if (static_cast<std::uint64_t>(rect.x) + rect.width > image.width ||
        static_cast<std::uint64_t>(rect.y) + rect.height > image.height) {
        message = "Rahmen ausserhalb des Bildes";
        return false;
    }
    if (image.bitDepth != 8 && image.bitDepth != 16) {
        message = "Rahmen-Ausschnitt nur fuer 8/16 Bit (1 Bit ist gepackt)";
        return false;
    }
    if (image.pixels.size() != image.expectedBytes()) {
        message = "Bildpuffer passt nicht zu Masse/Tiefe";
        return false;
    }
    out.width = rect.width;
    out.height = rect.height;
    out.channels = image.channels;
    out.bitDepth = image.bitDepth;
    const std::size_t segmentBytes =
        static_cast<std::size_t>(rect.width) * image.channels * (image.bitDepth / 8);
    const std::size_t srcRowBytes = image.rowBytes();
    const std::size_t dstRowBytes = out.rowBytes();
    out.pixels.assign(dstRowBytes * rect.height, 0);
    for (std::uint32_t y = 0; y < rect.height; ++y) {
        const std::uint8_t* src =
            image.pixels.data() +
            static_cast<std::size_t>(rect.y + y) * srcRowBytes +
            static_cast<std::size_t>(rect.x) * image.channels * (image.bitDepth / 8);
        std::memcpy(out.pixels.data() + static_cast<std::size_t>(y) * dstRowBytes, src,
                    segmentBytes);
    }
    return true;
}

} // namespace snapscan
