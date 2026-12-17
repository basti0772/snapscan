#include "WiaTranslation.h"

#include "snapscan/capabilities.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace snapscan::wia {
namespace {

constexpr double kMmPerInch = 25.4;
// kExtentTolerance1000th steht im Header (WiaTranslation.h), damit
// auch WiaMiniDrv dieselbe Validierungsgrenze nutzen kann.

std::int64_t roundToI64(double value) {
    return static_cast<std::int64_t>(std::llround(value));
}

} // namespace

const std::vector<std::uint32_t>& supportedResolutionsDpi() {
    // Etappe 6: direkt aus der zentralen Capability-Tabelle abgeleitet
    // (engineResolutions()); keine zweite hartcodierte Liste. 2400 dpi
    // ist enthalten, seit Deinterlacer + Hardwaretest vorliegen
    // (kleine Flaeche, docs/resolution_test_matrix.md). 800/1600/4800
    // bleiben nicht gelistet und werden nie angeboten.
    static const std::vector<std::uint32_t> kResolutions = engineResolutions();
    return kResolutions;
}

bool isSupportedResolution(std::int32_t dpi) {
    if (dpi <= 0) {
        return false;
    }
    const auto& resolutions = supportedResolutionsDpi();
    return std::find(resolutions.begin(), resolutions.end(),
                     static_cast<std::uint32_t>(dpi)) != resolutions.end();
}

std::int64_t mmTo1000thInch(double mm) {
    return roundToI64(mm * 1000.0 / kMmPerInch);
}

std::int64_t maxExtent1000thInch(double maxMm) {
    // Abrunden: Der beworbene Maximalwert darf die echte Grenze nie
    // ueberschreiten (297 mm -> 11692, nicht 11693).
    return static_cast<std::int64_t>(std::floor(maxMm * 1000.0 / kMmPerInch));
}

double inch1000thToMm(std::int64_t value) {
    return static_cast<double>(value) * kMmPerInch / 1000.0;
}

std::int64_t maxExtentPixels(double maxMm, std::int32_t dpi) {
    if (dpi <= 0) {
        return 0;
    }
    // Abrunden: Das beworbene Pixelmaximum darf die echte Grenze nie
    // ueberschreiten (216 mm @300 dpi -> 2550, nicht 2551).
    return static_cast<std::int64_t>(std::floor(maxMm * static_cast<double>(dpi) / kMmPerInch));
}

double pixelsToMm(std::int64_t pixels, std::int32_t dpi) {
    if (dpi <= 0) {
        return 0.0;
    }
    return static_cast<double>(pixels) * kMmPerInch / static_cast<double>(dpi);
}

std::int64_t expectedPixels(std::int64_t extent1000thInch, std::int32_t dpi) {
    if (extent1000thInch <= 0 || dpi <= 0) {
        return 0;
    }
    // Pixel = (1000stel Zoll / 1000) * dpi
    return roundToI64(static_cast<double>(extent1000thInch) *
                      static_cast<double>(dpi) / 1000.0);
}

namespace {

TranslationResult fail(std::string message) {
    TranslationResult result;
    result.ok = false;
    result.error = std::move(message);
    return result;
}

} // namespace

bool intentIsColour(std::int32_t intent) {
    // Kein Bildtyp-Bit = WIA_INTENT_NONE: Farb-Default (Live-Befund
    // 2026-12-13, Test D; s. WiaTranslation.h).
    constexpr std::int32_t kImageTypeMask = kIntentColour | kIntentGreyscale | kIntentText;
    if ((intent & kImageTypeMask) == 0) {
        return true;
    }
    return (intent & kIntentColour) != 0 && (intent & kIntentGreyscale) == 0 &&
           (intent & kIntentText) == 0;
}

bool intentIsGreyscale(std::int32_t intent) {
    // Text-Intent wird als Graustufen geliefert (Live-Befund 2026-12-13,
    // Test D): Windows-Apps (Faxen und Scannen/Paint) schreiben fuer
    // ihre Schwarzweiss-Profile den TEXT-Intent; eine Ablehnung liess
    // den Scan dort ohne Fehlermeldung im Treiber abbrechen. Die Engine
    // liefert 8-Bit-Grau statt 1-Bit-Text - fuer die Anzeige/Text-
    // Erkennung in Apps brauchbar und ehrlich (kein Masken-Intent).
    const bool greyBit = (intent & kIntentGreyscale) != 0;
    const bool textBit = (intent & kIntentText) != 0;
    return (greyBit || textBit) && (intent & kIntentColour) == 0;
}

bool filmTypeForMode(std::int32_t filmScanMode, bool colourIntent, FilmType& type) {
    switch (filmScanMode) {
        case kFilmColorSlide:
            type = FilmType::PositiveFilm;
            return true;
        case kFilmColorNegative:
            if (!colourIntent) {
                return false; // Engine: ColourNegative verlangt RGB
            }
            type = FilmType::ColourNegative;
            return true;
        case kFilmBwNegative:
            type = FilmType::BWNegative;
            return true;
        default:
            return false;
    }
}

std::int32_t filmModeForType(FilmType type) {
    switch (type) {
        case FilmType::ColourNegative: return kFilmColorNegative;
        case FilmType::BWNegative: return kFilmBwNegative;
        case FilmType::PositiveFilm: return kFilmColorSlide;
    }
    return kFilmColorSlide;
}

TranslationResult translateSettings(const WiaScanSettings& settings) {
    // Aufloesung: nur waehlbare Werte aus der Capability-Tabelle
    // (inkl. 2400 dpi seit Etappe 6: Deinterlacer implementiert und
    // hardware-getestet; grosse Flaechen bei 2400 dpi begrenzt die
    // Engine-Rohdaten-Obergrenze ehrlich mit eigener Meldung).
    if (!isSupportedResolution(settings.xRes) || !isSupportedResolution(settings.yRes)) {
        std::string list;
        for (std::uint32_t dpi : supportedResolutionsDpi()) {
            if (!list.empty()) list += "/";
            list += std::to_string(dpi);
        }
        return fail("Nicht unterstuetzte Aufloesung (waehlbar: " + list + " dpi).");
    }
    if (settings.xRes != settings.yRes) {
        return fail("Horizontale und vertikale Aufloesung muessen gleich sein "
                    "(der 2480 scannt nur mit einem gemeinsamen dpi-Wert).");
    }

    // Intent/Tiefe: Farbe 24 Bit oder Grau 8 Bit je Pixel (Text-Intent
    // zaehlt als Grau, s. intentIsGreyscale).
    const bool colour = intentIsColour(settings.curIntent);
    const bool greyscale = intentIsGreyscale(settings.curIntent);
    if (!colour && !greyscale) {
        return fail("Nicht unterstuetzter Intent (nur Farbe, Graustufen "
                    "oder Text; gemischte Bildtyp-Bits werden nicht geliefert).");
    }
    const std::int32_t expectedDepth = colour ? 24 : 8;
    if (settings.depth != expectedDepth) {
        return fail("Bits je Pixel passen nicht zum Intent (Farbe: 24, "
                    "Grau: 8; angefragt: " +
                    std::to_string(settings.depth) + ").");
    }

    // Etappe 8c: Filmtyp nur am Film-Item (Transparency-Quelle).
    // Am Flatbed-Item ist FILM_SCAN_MODE nicht definiert; ein
    // Nicht-Slide-Wert wird ehrlich abgelehnt statt ignoriert.
    FilmType filmType = FilmType::PositiveFilm;
    if (settings.transparency) {
        if (!filmTypeForMode(settings.filmScanMode, colour, filmType)) {
            return fail("Nicht unterstuetzter FilmScanMode (0=Slide, "
                        "1=Farbnegativ nur mit Farb-Intent, "
                        "2=S/W-Negativ; angefragt: " +
                        std::to_string(settings.filmScanMode) + ").");
        }
    } else if (settings.filmScanMode != kFilmColorSlide) {
        return fail("FILM_SCAN_MODE ist nur am Film-Item (Durchlicht) "
                    "gueltig, nicht am Flachbett.");
    }
    const double maxAreaWidthMm =
        settings.transparency ? kMaxTransparencyWidthMm : kMaxScanWidthMm;
    const double maxAreaHeightMm =
        settings.transparency ? kMaxTransparencyHeightMm : kMaxScanHeightMm;
    const std::string maxAreaText = std::to_string(static_cast<int>(maxAreaWidthMm)) + " x " +
                                    std::to_string(static_cast<int>(maxAreaHeightMm)) + " mm";

    // Scanflaeche: Position/Erstreckung in Pixeln bei der jeweiligen
    // Aufloesung (WIA_IPS_XPOS/YPOS/XEXTENT/YEXTENT), innerhalb der
    // Glasflaeche 216 x 297 mm liegend.
    const std::int64_t xPos = settings.xPos;
    const std::int64_t yPos = settings.yPos;
    const std::int64_t xExtent = settings.xExtent;
    const std::int64_t yExtent = settings.yExtent;
    if (xPos < 0 || yPos < 0) {
        return fail("Negative Scanposition ist ungueltig.");
    }
    if (xExtent <= 0 || yExtent <= 0) {
        return fail("Scanflaeche muss groesser als 0 sein "
                    "(XEXTENT/YEXTENT in Pixeln).");
    }
    const double xMm = pixelsToMm(xPos, settings.xRes);
    const double yMm = pixelsToMm(yPos, settings.yRes);
    const double widthMm = pixelsToMm(xExtent, settings.xRes);
    const double heightMm = pixelsToMm(yExtent, settings.yRes);
    const double rightMm = xMm + widthMm;
    const double bottomMm = yMm + heightMm;
    // Rundungstoleranz: kExtentTolerance1000th physisch, mindestens
    // aber ein Pixelquant (bei 50 dpi ist ein Pixel 0.508 mm; ein
    // gerundetes Vollformat darf deshalb nicht schon scheitern).
    const double toleranceMm =
        static_cast<double>(kExtentTolerance1000th) * kMmPerInch / 1000.0;
    const double tolX = std::max(toleranceMm, pixelsToMm(1, settings.xRes));
    const double tolY = std::max(toleranceMm, pixelsToMm(1, settings.yRes));
    if (rightMm > maxAreaWidthMm + tolX || bottomMm > maxAreaHeightMm + tolY) {
        return fail("Scanflaeche liegt ausserhalb der nutzbaren Flaeche "
                    "(maximal " +
                    maxAreaText + ").");
    }

    // Helligkeit/Kontrast: 1:1 in die Engine-Grenzen.
    if (settings.brightness < kMinBrightness || settings.brightness > kMaxBrightness) {
        return fail("Helligkeit ausserhalb -400..400.");
    }
    if (settings.contrast < kMinContrast || settings.contrast > kMaxContrast) {
        return fail("Kontrast ausserhalb -100..400.");
    }

    TranslationResult result;
    result.ok = true;
    ScanParameters& p = result.parameters;
    p.horizontalDpi = static_cast<std::uint32_t>(settings.xRes);
    p.verticalDpi = static_cast<std::uint32_t>(settings.yRes);
    p.mode = colour ? ScanMode::Colour : ScanMode::Greyscale;
    p.bitDepth = 8; // je Kanal; WIA-Tiefe 24 = 3 x 8
    p.source = settings.transparency ? ScanSource::Transparency : ScanSource::Flatbed;
    p.filmType = filmType;
    // filmProcessing/filmBaseMode bleiben Engine-Defaults (true /
    // AutomaticEdge): WIA-Apps erwarten ein positives Bild; die
    // Roh-Negativausgabe bleibt Engine/Diag-API vorbehalten.
    p.xMm = xMm;
    p.yMm = yMm;
    p.widthMm = widthMm;
    p.heightMm = heightMm;
    // Rundungs-/Pixelueberstand an der Maximalflaeche auf das Maximum
    // klemmen: Die Toleranz oben hat solche Werte bereits erlaubt; die
    // Engine lehnt >216/>297 mm strikt ab, also hier auf die echte
    // Grenze zurueckfuehren statt abzulehnen.
    if (rightMm > maxAreaWidthMm && rightMm <= maxAreaWidthMm + tolX) {
        p.widthMm = maxAreaWidthMm - p.xMm;
    }
    if (bottomMm > maxAreaHeightMm && bottomMm <= maxAreaHeightMm + tolY) {
        p.heightMm = maxAreaHeightMm - p.yMm;
    }
    if (p.widthMm <= 0.0 || p.heightMm <= 0.0) {
        return fail("Scanflaeche liegt ausserhalb der nutzbaren Flaeche "
                    "(maximal " +
                    maxAreaText + ").");
    }
    p.brightness = settings.brightness;
    p.contrast = settings.contrast;
    p.gamma = 1.8; // WIA bietet hier kein Gamma an; Engine-Standard
    p.preview = settings.preview != 0;
    // qualityCalibration/measureTransferRate bleiben Engine-Standard (true).

    // Die Engine bleibt die letzte Instanz: Ihre Validierung muss
    // ebenfalls bestehen (fängt z. B. mm-Rundungsfaelle an der Grenze).
    const ParameterValidation engine = validateScanParameters(p);
    if (!engine.ok()) {
        return fail("Engine-Validierung: " + engine.message);
    }
    return result;
}

DerivedDimensions deriveDimensions(const WiaScanSettings& settings) {
    DerivedDimensions derived;
    const bool colour = intentIsColour(settings.curIntent);
    const bool greyscale = intentIsGreyscale(settings.curIntent);
    derived.channelsPerPixel = colour ? 3 : (greyscale ? 1 : 0);
    // XEXTENT/YEXTENT sind bereits Pixel bei der aktuellen Aufloesung.
    derived.pixelsPerLine = settings.xExtent > 0 ? settings.xExtent : 0;
    derived.numberOfLines = settings.yExtent > 0 ? settings.yExtent : 0;
    if (derived.pixelsPerLine <= 0 || derived.numberOfLines <= 0 ||
        derived.channelsPerPixel == 0) {
        return DerivedDimensions{};
    }
    // BMP-Zeile: 24 Bit je Pixel, auf 4 Byte aufgefuellt (wie BmpWriter).
    const std::int64_t rowBytes = derived.pixelsPerLine * 3;
    derived.bytesPerLine = ((rowBytes + 3) / 4) * 4;
    derived.itemSize = 54 + derived.bytesPerLine * derived.numberOfLines;
    return derived;
}

std::string wiaErrorKindName(WiaErrorKind kind) {
    switch (kind) {
        case WiaErrorKind::None: return "None";
        case WiaErrorKind::InvalidSettings: return "InvalidSettings";
        case WiaErrorKind::UnsupportedFormat: return "UnsupportedFormat";
        case WiaErrorKind::Busy: return "Busy";
        case WiaErrorKind::DeviceLocked: return "DeviceLocked";
        case WiaErrorKind::Offline: return "Offline";
        case WiaErrorKind::Communication: return "Communication";
        case WiaErrorKind::FirmwareMissing: return "FirmwareMissing";
        case WiaErrorKind::Cancelled: return "Cancelled";
        case WiaErrorKind::General: return "General";
        case WiaErrorKind::Exception: return "Exception";
    }
    return "General";
}

WiaErrorKind mapScanError(ScanErrorCode code) {
    switch (code) {
        case ScanErrorCode::None: return WiaErrorKind::None;
        case ScanErrorCode::InvalidParameters:
        case ScanErrorCode::UnsupportedParameter: return WiaErrorKind::InvalidSettings;
        case ScanErrorCode::ScannerNotReady:
        case ScanErrorCode::WarmupTimeout: return WiaErrorKind::Busy;
        case ScanErrorCode::CalibrationFailed:
        case ScanErrorCode::ProtocolError: return WiaErrorKind::Communication;
        case ScanErrorCode::TransportDisconnected: return WiaErrorKind::Offline;
        case ScanErrorCode::IncompleteImage:
        case ScanErrorCode::WrongLineLength:
        case ScanErrorCode::CorruptImageData: return WiaErrorKind::Communication;
        case ScanErrorCode::Cancelled: return WiaErrorKind::Cancelled;
    }
    return WiaErrorKind::General;
}

WiaErrorKind mapTransportStatus(TransportStatus status) {
    switch (status) {
        case TransportStatus::Ok: return WiaErrorKind::None;
        case TransportStatus::NotFound:
        case TransportStatus::DeviceGone: return WiaErrorKind::Offline;
        case TransportStatus::AccessDenied: return WiaErrorKind::DeviceLocked;
        case TransportStatus::Busy: return WiaErrorKind::Busy;
        case TransportStatus::InvalidArgument:
        case TransportStatus::Unsupported: return WiaErrorKind::InvalidSettings;
        case TransportStatus::Timeout:
        case TransportStatus::IoError:
        case TransportStatus::ShortTransfer:
        case TransportStatus::InvalidResponse: return WiaErrorKind::Communication;
        case TransportStatus::NotOpen: return WiaErrorKind::Offline;
    }
    return WiaErrorKind::General;
}

WiaErrorKind mapFirmwareStatus(FirmwareStatus status) {
    switch (status) {
        case FirmwareStatus::Ok: return WiaErrorKind::None;
        case FirmwareStatus::FileNotFound:
        case FirmwareStatus::TooSmall:
        case FirmwareStatus::InvalidLengthField:
        case FirmwareStatus::LengthExceedsFile:
        case FirmwareStatus::ReadError:
        case FirmwareStatus::ReferenceMismatch: return WiaErrorKind::FirmwareMissing;
    }
    return WiaErrorKind::General;
}

} // namespace snapscan::wia
