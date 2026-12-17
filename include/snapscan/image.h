#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace snapscan {

// Interleaved Bildpuffer (hostseitig, nach der Verarbeitung):
// Farbwerte aufeinanderfolgender Pixel liegen direkt nebeneinander
// (RGBRGB... bei Farbe, ein Wert je Pixel bei Graustufen), Zeilen von
// oben nach unten in Scanreihenfolge.
//   - 8 Bit je Kanal: 1 Byte je Kanalwert.
//   - 16 Bit je Kanal: 2 Byte je Kanalwert, Bytefolge low,high
//     (little-endian, wie der SANE-16-Bit-Datenstrom des 2480;
//     siehe docs/color_modes.md). Keine Reduktion auf 8 Bit.
//   - 1 Bit (Lineart): gepackt, MSB zuerst je Byte (wie SANE-
//     Expander), Bit 1 = weiss nach der Polaritaetsumkehr.
// Die Engine prueft Groessen vor der Allokation 64-bittig
// (planScanSize in capabilities.h); expectedBytes kappt bei
// Ueberlauf auf SIZE_MAX statt zu wrappen.
struct ImageBuffer {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t channels = 0;   // 3 = RGB, 1 = Graustufen/Lineart
    std::uint32_t bitDepth = 8;   // Bit je Kanal; Lineart: 1
    std::vector<std::uint8_t> pixels;

    [[nodiscard]] bool empty() const { return pixels.empty(); }
    [[nodiscard]] std::size_t rowBytes() const {
        if (bitDepth == 1) {
            return (static_cast<std::size_t>(width) + 7) / 8 * channels;
        }
        return static_cast<std::size_t>(width) * channels * (bitDepth / 8);
    }
    [[nodiscard]] std::size_t expectedBytes() const {
        const std::size_t row = rowBytes();
        if (row != 0 && height > static_cast<std::size_t>(-1) / row) {
            return static_cast<std::size_t>(-1);
        }
        return row * height;
    }
};

// Geometrie der planaren Rohdaten direkt vom Scanner (nach SET WINDOW
// per INQUIRY gemeldet). Rohdaten sind kanalweise organisiert: je
// Zeile erst alle R-Werte, dann G, dann B (SANE snapscan-sources.c,
// RGBRouter). Die Kanäle sind um chromaOffset[] Zeilen gegeneinander
// versetzt (physischer Sensorversatz, INQUIRY Bytes 54/55).
struct PlanarGeometry {
    std::uint32_t pixelsPerLine = 0;  // nutzbare Pixel je Kanal/Zeile
    std::uint32_t bytesPerLine = 0;   // Rohbytes je Zeile (alle Kanäle)
    std::uint32_t lines = 0;          // Ausgabezeilen (INQUIRY-Zeilen minus Chroma)
    std::uint32_t channels = 3;
    std::uint32_t bitDepth = 8;       // Bit je Kanal; Lineart: 1 (gepackt)
    bool lineartInvert = true;        // nur 1 Bit: SANE-Inverter-Standard
    std::uint8_t chromaOffset[3] = {0, 0, 0}; // R, G, B; Graustufen: G-Offset
    std::uint8_t chromaLines = 0;

    [[nodiscard]] std::uint64_t rawBytesTotal() const {
        return static_cast<std::uint64_t>(bytesPerLine) *
               (static_cast<std::uint64_t>(lines) + chromaLines);
    }
};

struct ImageProcessResult {
    bool ok = false;
    ImageBuffer image;
    std::string message;
};

// Wandelt planare Rohdaten in interleaved RGB/Graustufen um:
// Kanalentflechtung + Chroma-Zeilenversatz (8/16 Bit) bzw.
// Bit-Entpacken + optionale Polaritaetsumkehr (1 Bit, SANE-
// Expander/Inverter). Keine Spiegelung/Kippung, wie im SANE-
// RGBRouter (Ausgabereihenfolge = Scanreihenfolge). Der
// 2400-dpi-Deinterlacer ist ein separater Schritt
// (applyDeinterlacer), damit Zeilenverarbeitung ohne ihn moeglich
// bleibt.
[[nodiscard]] ImageProcessResult processPlanarToInterleaved(
    const std::vector<std::uint8_t>& rawPlanar, const PlanarGeometry& geometry);

// Zeilenweise Variante (Etappe 6, speichersparend): ruft sink(y, zeile)
// je Ausgabezeile mit der interleaved/gepackten Zeile auf, ohne ein
// zweites Vollbild zu bauen. Die Rohdaten liegen weiterhin als
// Puffer vor (Engine-Empfang); sink darf die Zeile nur konsumieren,
// nicht behalten. Liefert false mit Meldung bei ungueltiger
// Geometrie/Laenge (keine Teilausgabe danach).
[[nodiscard]] bool processPlanarRows(
    const std::vector<std::uint8_t>& rawPlanar, const PlanarGeometry& geometry,
    const std::function<void(std::uint32_t y, std::span<const std::uint8_t> row)>& sink,
    std::string& message);

// 2480-Deinterlacer fuer 2400 dpi (SANE Deinterlacer, sources.c):
// gerade Spalten (x gerade) werden um offset Zeilen nach unten
// geschoben (Ausgabe[y][gerade] = Eingang[y-offset][gerade]); die
// ersten offset Zeilen duplizieren horizontal den Nachbarwert
// (SANE-Naeherung, dokumentiert). Nur fuer 8/16-Bit-Interleaved;
// bei 1 Bit gibt SANE fuer den 2480 keinen Deinterlacer an, daher
// false. Liefert false bei ungeeignetem Bild (unveraendert).
[[nodiscard]] bool applyDeinterlacer(ImageBuffer& image, std::uint32_t offset = 4);

// --- Etappe 8b: Filmverarbeitung (Software, reine Bildfunktion) ----------
//
// Die Transparency-Hardware liefert Negativ-Rohdaten; die Umwandlung
// in ein Positiv ist eine hostseitige Software-Interpretation
// (docs/film_processing.md). Sie aendert die Tiefe nie: 8 Bit bleibt
// 8 Bit, 16 Bit bleibt 16 Bit (keine stille 48->24-Reduktion).
// Es wird keine Farbtreue versprochen: vor der Invertierung hat die
// Engine bereits die Geraete-Gamma-Tabellen angewendet (SANE-
// Verhalten), die Verarbeitung arbeitet also auf anzeigeorientierten
// Werten, nicht auf einer Dichtekurve des Films.
enum class NegativeKind { None, ColourNegative, BWNegative };

enum class FilmBaseMode {
    AutomaticEdge, // Basis = Median des Bildrandes (unbelichtete Kante)
    Manual,        // Basis je Kanal vom Aufrufer (z. B. Kantenmessung)
    None           // keine Maskenkorrektur: reine Invertierung
};

struct FilmProcessingOptions {
    NegativeKind kind = NegativeKind::None;
    bool enabled = true;           // false = Roh-Passthrough (immer moeglich)
    bool alreadyInverted = false;  // Eingabe upstream schon invertiert:
                                   // keine zweite Invertierung (8b)
    FilmBaseMode baseMode = FilmBaseMode::AutomaticEdge;
    std::uint32_t manualBase[3] = {0, 0, 0}; // Sample-Einheiten der Tiefe
    bool hasManualBase = false;
};

struct FilmProcessingReport {
    bool applied = false;          // Werte wurden veraendert
    bool inverted = false;         // Negativ -> Positiv angewendet
    bool maskCorrected = false;    // Basis-Normalisierung angewendet
    bool hasBase = false;          // gueltige Basiswerte vorhanden
    std::uint32_t base[3] = {0, 0, 0}; // Sample-Einheiten je Kanal
    std::string baseSource;        // "auto-edge" / "manual" / ""
    std::string message;
};

// Schaetzt die unbelichtete Filmbasis aus dem Bildrand (Median,
// robust gegen einzelne Ausreisser) oder uebernimmt die manuellen
// Werte. Liefert false bei unbrauchbarer Basis (z. B. Median 0).
[[nodiscard]] bool estimateFilmBase(const ImageBuffer& image, NegativeKind kind,
                                    FilmBaseMode mode,
                                    const std::uint32_t manualBase[3], bool hasManualBase,
                                    FilmProcessingReport& report);

// Wendet die Filmverarbeitung auf ein interleaved Bild in-place an.
// ColourNegative: je Kanal out = (base - in) * max / base (ohne Basis:
// out = max - in). BWNegative analog am/alle Kanäle. Bei
// alreadyInverted oder enabled=false bleibt das Bild unveraendert
// (Rohdaten sind immer ausgebbar). 1 Bit: nur BW-Invertierung der
// gepackten Bits; ColourNegative an 1-Bit/Grau wird abgelehnt.
[[nodiscard]] bool applyFilmProcessing(ImageBuffer& image,
                                       const FilmProcessingOptions& options,
                                       FilmProcessingReport& report);

// Manueller Rahmen (Filmfenster) auf Bild: kopiert das Rechteck in
// ein neues Bild (8/16 Bit). Die Scanflaeche selbst ist die primaere
// manuelle Auswahl der Engine; diese Funktion schneidet zusaetzlich
// einen Rahmen aus einem groesseren Scan. Keine automatische
// Rahmen-Erkennung in 8b (optional spaeter; blockiert nie manuell).
struct ImageRect {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};
[[nodiscard]] bool cropImage(const ImageBuffer& image, const ImageRect& rect,
                             ImageBuffer& out, std::string& message);

struct ImageWriteResult {
    bool ok = false;
    std::size_t bytesWritten = 0;
    std::string message;
};

// Abhängigkeitsfreier BMP-Schreiber (Bottom-up, Zeilen auf 4 Byte
// aufgefüllt, Auflösung in dpi als PelsPerMeter). writeBmp24:
// 24 Bit (RGB->BGR; Grau als R=G=B). writeBmp48: 48 Bit (16 Bit je
// Kanal, low,high je Kanalwert in BGR-Reihenfolge; Grau16 als
// R=G=B je 16 Bit) - keine stillschweigende 48->24-Reduktion.
// Bei jedem Fehler wird eine teilweise geschriebene Datei entfernt,
// damit ein unvollständiges Bild nie wie ein Erfolg aussieht.
[[nodiscard]] ImageWriteResult writeBmp24(const std::string& path,
                                          const ImageBuffer& image,
                                          std::uint32_t dpiX, std::uint32_t dpiY);
[[nodiscard]] ImageWriteResult writeBmp48(const std::string& path,
                                          const ImageBuffer& image,
                                          std::uint32_t dpiX, std::uint32_t dpiY);

// Formatdispatch nach dem Bild: 8 Bit -> 24-Bit-BMP, 16 Bit ->
// 48-Bit-BMP, 1 Bit -> 1-Bit-BMP mit Palette (Index 0 = schwarz,
// 1 = weiss; Bit 1 im Bild = weiss). BMP-Grenze: Dateigroesse muss
// in 32 Bit passen; groessere Bilder werden abgelehnt (kein BigTIFF,
// keine Bibliothek vorhanden - docs/memory_management.md).
[[nodiscard]] ImageWriteResult writeBmp(const std::string& path,
                                        const ImageBuffer& image,
                                        std::uint32_t dpiX, std::uint32_t dpiY);

// Unkomprimiertes klassisches TIFF (Etappe 8b, ein Strip, little-
// endian): 8/16 Bit je Kanal (48 Bit bei RGB16, Werte bleiben
// 16 Bit) sowie 1 Bit gepackt. Klassisches TIFF ist auf 4 GiB
// Dateigroesse begrenzt (kein BigTIFF): groessere Bilder werden
// mit Meldung abgelehnt statt abgeschnitten. Bei Fehlern wird eine
// teilweise geschriebene Datei entfernt (wie beim BMP-Schreiber).
[[nodiscard]] ImageWriteResult writeTiff(const std::string& path,
                                         const ImageBuffer& image,
                                         std::uint32_t dpiX, std::uint32_t dpiY);

} // namespace snapscan
