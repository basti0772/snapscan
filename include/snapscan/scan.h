#pragma once

#include "snapscan/image.h"
#include "snapscan/protocol.h"
#include "snapscan/transport.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace snapscan {

class Logger;

// Zaehlerstand der Scan-Engine (Etappe 4). Die Engine ist unabhaengig
// von WIA/TWAIN/Console/GUI und fragt Daten blockweise ueber Callbacks
// an den Aufrufer weiter (WIA-Vorbereitung, siehe
// docs/wia_integration_plan.md). Zusaetzlich zum Initialisierungs-
// Zustand (Ready) des ScannerInitializer fuehrt die Engine ihre
// eigenen Scan-Phasen.
enum class ScanState {
    Idle,
    ConfiguringScan,
    WarmingUp,
    Calibrating,
    ScanStarting,
    Scanning,
    ReceivingImage,
    ProcessingImage,
    ScanFinishing,
    Completed,
    Cancelling,
    Error
};

[[nodiscard]] std::string scanStateName(ScanState state);

// Scanmodi nach SANE snapscan (PERFECTION2480-Zweig, names_all):
// Colour (composition 0x05), Greyscale (0x02), Lineart (0x00, 1 Bit,
// Threshold ueber SET WINDOW) sowie die Halftone-Varianten
// (0x03/0x04 bzw. 0x01), die SANE nur mit heruntergeladenen
// Dither-Matrizen unterstuetzt und diese Engine ehrlich ablehnt
// (Capability-Tabelle in capabilities.h).
enum class ScanMode { Colour, Greyscale, Lineart, HalftoneColour, HalftoneGreyscale };

// Hardware-Scanquellen. Flatbed seit Etappe 4; Transparency
// (Durchlichteinheit) seit Etappe 8a (SET-WINDOW-Bit 0x08 + zweiter
// Schwarzpegel-Kalibrierpass nach SANE); ADF wird ehrlich abgelehnt
// (kein ADF am 2480 vorgesehen, HCFG_ADF-Bedingung bleibt dokumentiert).
enum class ScanSource { Flatbed, Transparency, ADF };

// Filmtypen (Etappe 8): Software-Interpretation der Transparency-
// Rohdaten, keine eigenen Hardware-Modi. PositiveFilm = Rohdaten
// unveraendert; ColourNegative/BWNegative invertiert die Engine
// hostseitig (Etappe 8b, docs/film_processing.md) - das Geraet
// erhaelt unveraendert dasselbe Transparency-Kommando wie fuer
// PositiveFilm.
enum class FilmType { PositiveFilm, ColourNegative, BWNegative };

enum class ScanErrorCode {
    None,
    InvalidParameters,
    UnsupportedParameter,
    ScannerNotReady,
    CalibrationFailed,
    WarmupTimeout,
    ProtocolError,
    TransportDisconnected,
    IncompleteImage,
    WrongLineLength,
    CorruptImageData,
    Cancelled
};

struct ScanErrorInfo {
    ScanErrorCode code = ScanErrorCode::None;
    std::string message;
    ProtocolError protocol;
    [[nodiscard]] bool ok() const { return code == ScanErrorCode::None; }
};

[[nodiscard]] std::string scanErrorCodeName(ScanErrorCode code);

// Zentrale Scan-Parameter. Geometrie in Millimetern (SANE transformiert
// intern in Geraeteeinheiten mit pos_factor 1200/2400, siehe
// set_window() in snapscan-scsi.c).
struct ScanParameters {
    std::uint32_t horizontalDpi = 300;
    std::uint32_t verticalDpi = 300;
    ScanMode mode = ScanMode::Colour;
    // Bit je Kanal: Colour/Greyscale 8 oder 16 (SANE OPT_BIT_DEPTH
    // des 2480), Lineart fest 1. Gesamt-Bits je Pixel siehe
    // bitsPerPixel() in capabilities.h (48 Bit wird nie still auf
    // 24 Bit reduziert).
    std::uint32_t bitDepth = 8;
    ScanSource source = ScanSource::Flatbed;
    // Nur fuer source == Transparency relevant (Etappe 8). Flatbed
    // verlangt PositiveFilm (Validierung lehnt Filmtypen auf Flatbed ab).
    FilmType filmType = FilmType::PositiveFilm;
    // Etappe 8b: Filmverarbeitung (Invertierung/Maskenkorrektur).
    // false = Rohdaten-Passthrough auch fuer Negativtypen (das
    // Ergebnis-BMP zeigt dann das unbearbeitete Negativbild; die
    // planaren Rohdaten liefert zusaetzlich ScanOptions::keepRawPlanar).
    bool filmProcessing = true;
    // alreadyInverted: die Eingabedaten gelten upstream als bereits
    // invertiert -> die Engine invertiert nicht ein zweites Mal.
    bool filmAlreadyInverted = false;
    // Masken-/Basiskorrektur: AutomaticEdge = Median des Bildrandes
    // (unbelichtete Kante), Manual = filmBase je Kanal in Sample-
    // Einheiten der gewaehlten Tiefe, None = reine Invertierung.
    FilmBaseMode filmBaseMode = FilmBaseMode::AutomaticEdge;
    std::uint32_t filmBase[3] = {0, 0, 0};
    bool hasFilmBase = false;
    double xMm = 0.0;
    double yMm = 0.0;
    double widthMm = 210.0;
    double heightMm = 297.0;
    // Wie SANE: Helligkeit/Kontrast (-400..400 bzw. -100..400 Prozent)
    // und Gamma (0..4, Standard 1.8) wirken ueber die heruntergeladenen
    // Gamma-Tabellen, NICHT ueber die SET-WINDOW-Bytes (dort konstant 128).
    int brightness = 0;
    int contrast = 0;
    double gamma = 1.8;
    // Optionale Gammawerte je Kanal (<0 = gamma verwenden). Wirken
    // wie gamma ueber eigene (R/G/B-)Gamma-Tabellen ans Geraet
    // (SANE gamma_r/g/b bzw. Vektor-Tabellen); bei Greyscale/Lineart
    // wird nur gamma verwendet.
    double gammaR = -1.0;
    double gammaG = -1.0;
    double gammaB = -1.0;
    // Schwelle fuer Lineart in Prozent (0..100, SANE-Default 50).
    // Das SET-WINDOW-Byte wird wie in SANE immer gesendet
    // (255*Prozent/100), wirkt aber nur im Lineart-Modus.
    int threshold = 50;
    // Lineart-Polaritaet: SANE invertiert die Geraetedaten per
    // Standard (negative=false -> Inverter im Source-Chain), weil
    // der Scanner negativ liefert. true = SANE-Standardverhalten
    // (weiss = Licht). Nur fuer ScanMode::Lineart relevant.
    bool lineartInvert = true;
    // SANE-Standardwerte:
    bool qualityCalibration = true;  // OPT_QUALITY_CAL (Epson: calibrate_epson)
    bool preview = false;            // OPT_PREVIEW
    bool highQuality = false;        // OPT_HIGHQUALITY (SET-WINDOW-OpMode-Bit 0x80)
    bool measureTransferRate = true; // SANE measure_transfer_rate() vor SCAN

    [[nodiscard]] std::uint32_t channels() const {
        return (mode == ScanMode::Colour || mode == ScanMode::HalftoneColour) ? 3U : 1U;
    }
};

// Ist-Werte eines konkreten Scans aus der 139-Byte-INQUIRY nach
// SET WINDOW (SANE inquiry()). Die statische Faehigkeitsliste
// (Aufloesungen/Modi/Tiefen) steht zentral in
// capabilityTable2480() (capabilities.h); resolutionsDpi wird von
// capabilitiesFromInquiry aus dieser Tabelle gesetzt.
struct ScannerCapabilities {
    bool firmwareLoaded = false;
    std::uint16_t opticalResolution = 0;
    std::uint32_t pixelsPerLine = 0;
    std::uint32_t bytesPerLine = 0;
    std::uint32_t lines = 0;             // bereits um Chroma bereinigt
    std::uint8_t chromaOffset[3] = {0, 0, 0};
    std::uint8_t chromaLines = 0;
    std::uint8_t hardwareConfig = 0;     // INQUIRY-Byte 37 (HCFG)
    std::uint8_t epsonHardwareConfig = 0;// INQUIRY-Byte 138
    double millisecondsPerLine = 0.0;
    std::vector<std::uint32_t> resolutionsDpi{50, 75, 100, 150, 200, 300,
                                              400, 600, 1200, 2400};
    double maxWidthMm = 216.0;           // x_range_fb (snapscan-options.c)
    double maxHeightMm = 297.0;          // y_range_fb
    // Etappe 8a: aus INQUIRY-HCFG (Byte 37) bzw. Epson-HCFG (Byte 138)
    // abgeleitete Ist-Anwesenheit der Durchlichteinheit (SANE HCFG_TPO).
    // transparencyMax* gilt nur bei transparencyPresent (2480: 55x125 mm,
    // bei Byte-138-Bit 0x20: 2580-Bereich 55x80 mm).
    bool transparencyPresent = false;
    bool adfPresent = false;
    double transparencyMaxWidthMm = 0.0;
    double transparencyMaxHeightMm = 0.0;

    // Gesamte zu erwartende Rohdatenmenge (inkl. Chroma-Zusatzzeilen),
    // wie SANE bytes_remaining = bytes_per_line * (lines + chroma).
    [[nodiscard]] std::uint64_t rawBytesTotal() const {
        return static_cast<std::uint64_t>(bytesPerLine) *
               (static_cast<std::uint64_t>(lines) + chromaLines);
    }

    // Gueltige Max-Flaeche je Quelle aus den Ist-Werten (0 = unbekannt).
    [[nodiscard]] double sourceMaxWidthMm(ScanSource source) const {
        return source == ScanSource::Transparency ? transparencyMaxWidthMm : maxWidthMm;
    }
    [[nodiscard]] double sourceMaxHeightMm(ScanSource source) const {
        return source == ScanSource::Transparency ? transparencyMaxHeightMm : maxHeightMm;
    }
};

[[nodiscard]] ScannerCapabilities capabilitiesFromInquiry(const InquiryData& inquiry);

// Reine Validierung ohne Hardwarezugriff gegen die zentrale
// Capability-Tabelle (Etappe 6). Rueckgabe: ScanErrorCode::None,
// sonst Code + Meldungsfeld. Abgelehnt werden u. a.: nicht
// gelistete Aufloesungen (800/1600/4800 fuer den 2480),
// horizontale != vertikale Aufloesung (SANE nutzt einen res-Wert;
// ein asymmetrisches X/Y ist protokollseitig nicht belegt),
// Modi/Tiefen-Kombinationen ausserhalb der Tabelle, Halftone
// (keine Dither-Matrizen), ADF, Filmtypen auf Flatbed,
// ColourNegative ohne Farbmodus sowie ungueltige manuelle
// Filmbasis, Scanflaechen ausserhalb der
// Quellen-Maximalflaeche (Flatbed 216x297 mm, Transparency 55x125 mm),
// ungueltige Helligkeit/Kontrast/Gamma/Threshold. Ob die TPU am
// konkreten Geraet erkannt wurde, prueft erst die Engine gegen die
// INQUIRY-Vorprobe (validateScanParameters ist geraetefrei).
struct ParameterValidation {
    ScanErrorCode code = ScanErrorCode::None;
    std::string message;
    [[nodiscard]] bool ok() const { return code == ScanErrorCode::None; }
};
[[nodiscard]] ParameterValidation validateScanParameters(const ScanParameters& parameters);

// Baut eine 8-Bit-Gamma-Tabelle exakt wie SANE gamma_n()
// (snapscan.c, GAMMA_8BIT-Zweig): length = 1<<bpp Eintraege.
[[nodiscard]] std::vector<std::uint8_t> buildGammaTable8(
    double gamma, int brightness, int contrast, std::uint32_t bpp);

// 16-Bit-Gamma-Tabelle wie SANE gamma_n() GAMMA_16BIT-Zweig:
// (1<<bpp) Eintraege zu je 16 Bit, Bytefolge low,high (LE) wie beim
// SANE-SEND. Rueckgabe ist die serialisierte Bytefolge (2*Eintraege).
[[nodiscard]] std::vector<std::uint8_t> buildGammaTable16Bytes(
    double gamma, int brightness, int contrast, std::uint32_t bpp);

struct ScanProgress {
    ScanState phase = ScanState::Idle;
    double fraction = 0.0;              // 0..1 (phasenbezogen)
    std::uint64_t linesReceived = 0;
    std::uint64_t linesTotal = 0;       // Rohzeilen inkl. Chroma
    std::uint64_t bytesReceived = 0;
    std::uint64_t bytesExpected = 0;
    double elapsedMilliseconds = 0.0;
};

// Blockweise Bildauslieferung an den Aufrufer (WIA-Vorbereitung):
// wird nach der Verarbeitung je Zeile aufgerufen. Optional: Die
// Engine haelt das Bild zusaetzlich im Ergebnis.
struct ScanCallbacks {
    std::function<void(ScanState state, const std::string& reason)> onStateChanged;
    std::function<void(const ScanProgress& progress)> onProgress;
    std::function<void(std::span<const std::uint8_t> interleavedPixels,
                       std::uint64_t firstLine, std::uint32_t channels)> onImageLine;
    std::function<void(const ScanErrorInfo& error)> onError;
};

struct ScanOptions {
    std::uint32_t warmupTimeoutMilliseconds = 60000;
    std::uint32_t finishTimeoutMilliseconds = 30000;
    // 0 = automatisch (groesseres Zeilenvielfaches <= 64512, SANE phys_buf_sz)
    std::size_t readChunkBytes = 0;
    bool keepRawPlanar = false;        // Rohauszug fuer Diagnose (--raw-output)
    std::atomic<bool>* cancelFlag = nullptr;
    // Etappe 6: Obergrenze fuer die geplante Rohdatenmenge. Scans,
    // deren INQUIRY-Rohmenge diese Grenze ueberschreitet, werden vor
    // der Allokation mit UnsupportedParameter abgelehnt (kein
    // bad_alloc). 0 = Standardgrenze (768 MiB).
    std::uint64_t maxRawBytes = 0;
    // Etappe 6: false = Ergebnisbild nur als Callback-Zeilenstream
    // (onImageLine) liefern, ScanResult::image behaelt dann nur die
    // Masse ohne Pixelpuffer (speichersparend). Standard true
    // (bisheriges Verhalten fuer WIA/Diag). Etappe 8b: aktive
    // Filmverarbeitung (Negativtyp ohne Passthrough) materialisiert
    // das Bild intern immer, weil die Auto-Basis den ganzen Rand
    // braucht; die Callback-Zeilen werden danach trotzdem geliefert.
    bool keepImageInResult = true;
};

struct ScanResult {
    bool ok = false;
    bool cancelled = false;
    ScanErrorInfo error;
    ScanState state = ScanState::Idle;
    ScanParameters requested;
    ScannerCapabilities capabilities;
    ImageBuffer image;
    // Etappe 8b: was die Filmverarbeitung getan hat (Basiswerte,
    // Quelle "auto-edge"/"manual", Passthrough-Grund). Bei
    // Flatbed/PositiveFilm bleibt applied=false.
    FilmProcessingReport filmReport;
    std::vector<std::uint8_t> rawPlanar;      // nur bei keepRawPlanar
    std::uint64_t rawBytesReceived = 0;
    std::uint64_t rawBytesExpected = 0;
    // Phasendauern (ms):
    double warmupMilliseconds = 0.0;
    double configurationMilliseconds = 0.0;
    double gammaMilliseconds = 0.0;
    double calibrationMilliseconds = 0.0;
    double transferRateMilliseconds = 0.0;
    double scanStartMilliseconds = 0.0;
    double receiveMilliseconds = 0.0;
    double processMilliseconds = 0.0;
    double finishingMilliseconds = 0.0;
    double totalMilliseconds = 0.0;
    double receiveBytesPerSecond = 0.0;
    std::string message;
};

// Wiederverwendbare Scan-Engine. Voraussetzung: Transport geoeffnet
// und Firmware geladen (via ScannerInitializer::initialize). Die
// Engine prueft das per INQUIRY (120 Byte) vor jedem Scan und sendet
// ohne geladene Firmware keine zustandsaendernden Kommandos.
class ScanEngine {
public:
    ScanEngine(IScannerTransport& transport, SnapScanProtocol& protocol,
               Logger* logger = nullptr);

    [[nodiscard]] ScanState state() const { return state_; }
    bool transitionTo(ScanState next, const std::string& reason = "");

    [[nodiscard]] ScanResult scan(const ScanParameters& parameters,
                                  const ScanOptions& options = {},
                                  const ScanCallbacks& callbacks = {});

private:
    [[nodiscard]] bool cancelled(const ScanOptions& options) const;
    void setState(ScanState next, const std::string& reason,
                  const ScanCallbacks& callbacks);
    void reportProgress(const ScanCallbacks& callbacks, const ScanProgress& progress) const;
    [[nodiscard]] ScanResult fail(ScanResult& result, const ScanCallbacks& callbacks,
                                  ScanErrorCode code, std::string message,
                                  const ProtocolError& protocolError = {});
    // RELEASE UNIT + Bereitschafts-Warten (begrenzt, best effort).
    void finishDeviceInteraction(bool& unitReserved, std::uint32_t waitTimeoutMs);
    [[nodiscard]] ScanErrorInfo calibrateEpson(
        const ScanParameters& parameters, const ScannerCapabilities& capabilities,
        const ScanOptions& options, const ScanCallbacks& callbacks, double& elapsedMs,
        double totalStartMilliseconds);
    [[nodiscard]] ScanErrorInfo measureTransferRate(
        const ScannerCapabilities& capabilities, const ScanCallbacks& callbacks);
    [[nodiscard]] ScanErrorInfo downloadGammaTables(
        const ScanParameters& parameters, const ScanCallbacks& callbacks);

    IScannerTransport& transport_;
    SnapScanProtocol& protocol_;
    Logger* logger_ = nullptr;
    ScanState state_ = ScanState::Idle;
};

} // namespace snapscan
