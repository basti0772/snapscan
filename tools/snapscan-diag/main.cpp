// snapscan-diag.exe - Diagnoseprogramm für Etappe 2 (SnapScan-Windows).
//
// Sicherheitsregeln dieses Programms:
//  - Scannerkommandos werden ausschließlich an einen eindeutig identifizierten,
//    unterstützten Epson Perfection 2480 Photo (USB 04B8:0121 über usbscan.sys)
//    gesendet. Bei mehreren Kandidaten ist --device erforderlich (Instanz-ID
//    oder Index aus --list); sonst wird abgebrochen, ohne etwas zu öffnen.
//  - Es werden nur die zustandsneutralen Kommandos TEST UNIT READY, INQUIRY
//    (mini/120 Byte) und REQUEST SENSE verwendet. Kein Firmware-Download,
//    kein SEND DIAGNOSTIC, kein SET WINDOW/SCAN/READ (Etappe 3+).
//  - Die vorhandene VueScan-Bindung wird nicht verändert (keine Treiberwechsel).

#include "snapscan/capabilities.h"
#include "snapscan/firmware.h"
#include "snapscan/image.h"
#include "snapscan/initialization.h"
#include "snapscan/log.h"
#include "snapscan/protocol.h"
#include "snapscan/scan.h"
#include "snapscan/transport.h"
#include "snapscan/version.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#define SNAPSCAN_DIAG_VERSION SNAPSCAN_PRODUCT_VERSION

namespace {

struct Options {
    bool list = false;
    bool info = false;
    bool driver = false;
    bool open = false;
    bool inquiry = false;
    bool status = false;
    bool test = false;
    bool firmwareInfo = false;
    bool firmwareStatus = false;
    bool uploadFirmware = false;
    bool initialize = false;
    bool lampStatus = false;
    bool waitReady = false;
    bool selfTest = false;
    bool scan = false;
    // Etappe 6: geraetefreie Capability-Listings + Benchmark (= Einzelscan).
    bool capabilities = false;
    bool listResolutions = false;
    bool listModes = false;
    bool listDepths = false;
    bool listSources = false;        // Etappe 8a (geraetefrei)
    bool transparencyInfo = false;   // Etappe 8a (INQUIRY, kein Scan)
    bool benchmark = false;
    bool scanWidthSet = false;
    bool scanHeightSet = false;
    // Etappe 4/6: Scan-Parameter (Defaults = SANE-Defaults, A4 bei 300 dpi).
    std::uint32_t scanDpi = 300;
    std::optional<std::uint32_t> scanXDpi;
    std::optional<std::uint32_t> scanYDpi;
    std::string scanMode = "colour";
    std::string scanSource = "flatbed";
    std::string scanFilmType = "positive"; // Etappe 8b: Verarbeiter waehlt
    std::string scanNegativeConversion;    // optional: bw|colour|off (Alias)
    bool scanFilmProcessing = true;        // false = Roh-Passthrough (8b)
    bool scanFilmAlreadyInverted = false;  // keine Doppel-Invertierung (8b)
    std::string scanFilmMask = "auto";     // auto|manual|none (8b)
    std::string scanFilmBase;              // "r,g,b" Sample-Einheiten (8b)
    double scanX = 0.0;
    double scanY = 0.0;
    double scanWidth = 210.0;
    double scanHeight = 297.0;
    std::optional<std::string> scanOutput;
    std::string scanFormat = "bmp";
    bool scanPreview = false;
    std::optional<std::string> scanRawOutput;
    bool scanProgress = true;
    int scanBrightness = 0;
    int scanContrast = 0;
    double scanGamma = 1.8;
    double scanGammaR = -1.0;
    double scanGammaG = -1.0;
    double scanGammaB = -1.0;
    int scanThreshold = 50;
    bool scanLineartInvert = true;
    std::uint64_t scanMaxRawMb = 0; // 0 = Engine-Standard (768 MiB)
    std::uint32_t scanBitDepth = 8;
    bool scanBitDepthSet = false;
    bool scanQualityCalibration = true;
    bool scanMeasureTransferRate = true;
    bool verbose = false;
    bool help = false;
    bool version = false;
    std::optional<std::string> logPath;
    std::optional<std::string> deviceSelector;
    std::optional<std::string> firmwarePath;
    std::uint32_t timeoutMs = 30000; // wie SANE DEFAULT_TIMEOUT; 2480-Aufwärmzeit ~16 s
};

std::atomic<bool> g_cancelRequested{false};

BOOL WINAPI consoleCtrlHandler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT) {
        g_cancelRequested.store(true);
        return TRUE;
    }
    return FALSE;
}

constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitUsage = 2;
constexpr int kExitNotFound = 3;
constexpr int kExitAmbiguous = 4;
constexpr int kExitAccessDenied = 5;

bool parseDouble(const std::string& text, double& value) {
    if (text.empty()) {
        return false;
    }
    try {
        std::size_t used = 0;
        const double parsed = std::stod(text, &used);
        if (used != text.size()) {
            return false;
        }
        value = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseInt(const std::string& text, int& value) {
    if (text.empty()) {
        return false;
    }
    try {
        std::size_t used = 0;
        const long parsed = std::stol(text, &used, 10);
        if (used != text.size() || parsed < -100000L || parsed > 100000L) {
            return false;
        }
        value = static_cast<int>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

std::string lowerAscii(std::string text) {
    for (char& ch : text) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

bool parseUint(const std::string& text, std::uint32_t& value) {
    if (text.empty()) {
        return false;
    }
    try {
        std::size_t used = 0;
        const unsigned long parsed = std::stoul(text, &used, 10);
        if (used != text.size() || parsed > 214000UL) {
            return false;
        }
        value = static_cast<std::uint32_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

void printHelp(const char* argv0) {
    std::cout
        << "snapscan-diag " << SNAPSCAN_DIAG_VERSION
        << " - Diagnose für Epson Perfection 2480 Photo (USB 04B8:0121, usbscan.sys)\n\n"
        << "Verwendung: " << argv0 << " [Modi] [Optionen]\n\n"
        << "Modi (mindestens einer erforderlich):\n"
        << "  --list             Geräte anzeigen (nur Aufzählung, kein Öffnen)\n"
        << "  --info             Detailinformationen zum Gerät (PnP, ohne Öffnen)\n"
        << "  --driver           Treiberinformationen (INF, Service, Version)\n"
        << "  --open             Gerät öffnen, USB-Deskriptoren/Pipes anzeigen, schließen\n"
        << "  --status           TEST UNIT READY + INQUIRY, HWST/Firmware-Status melden\n"
        << "  --inquiry          Mini-INQUIRY (36 Byte) und INQUIRY (120 Byte)\n"
        << "  --test             Zustandsneutrale Testfolge: öffnen, bereit prüfen,\n"
        << "                     Mini-INQUIRY, INQUIRY, REQUEST SENSE (kein Scan,\n"
        << "                     kein Firmware-Download)\n"
        << "  --firmware-info    Firmwaredatei suchen/prüfen (Größe, Payloadlänge,\n"
        << "                     SHA-256, Referenzgleichheit) - kein Gerätezugriff\n"
        << "  --firmware-status  INQUIRY: HWST/Firmwarezustand melden (kein Upload)\n"
        << "  --upload-firmware  Initialisieren; Firmware NUR hochladen, wenn\n"
        << "                     HWST & 0x02 gesetzt ist (explizite Freigabe)\n"
        << "  --initialize       Vollständige Initialisierung inkl. ggf. Upload\n"
        << "                     bei Bedarf (wie --upload-firmware, dokumentiert)\n"
        << "  --lamp-status      Einmalige Bereitschafts-/Aufwärmabfrage (TUR+Sense)\n"
        << "  --wait-ready       Warten, bis TEST UNIT READY erfolgreich ist\n"
        << "  --self-test        Nur bestätigte Initialisierungsoperationen\n"
        << "                     (kein Scan; Upload nur mit --upload-firmware)\n"
        << "  --scan             Eigenstaendiger Scan: initialisiert automatisch\n"
        << "                     (inkl. Firmware-Upload falls noetig), kalibriert,\n"
        << "                     scannt und schreibt eine BMP-Datei. Optionen:\n"
        << "    --capabilities        Zentrale Capability-Tabelle (kein Geraetezugriff)\n"
        << "    --list-resolutions/--list-modes/--list-depths/--list-sources (geraetefrei)\n"
        << "    --transparency-info   TPU-Erkennung aus INQUIRY 120/139 (kein Scan)\n"
        << "    --dpi <n>        Aufloesung (Standard 300; 50/75/100/150/200/300/\n"
        << "                     400/600/1200/2400; 800/1600/4800 nicht gelistet)\n"
        << "    --x-dpi/--y-dpi <n>  Getrennte X/Y-Aufloesung (X!=Y wird abgelehnt)\n"
        << "    --mode <m>       colour|grey|grey16|lineart|bw (Standard colour)\n"
        << "    --depth/--bit-depth <n>  Bit je Kanal (colour/grey 8|16, lineart 1)\n"
        << "    --threshold <n>  Lineart-Schwelle 0..100 Prozent (Standard 50)\n"
        << "    --gamma-r/g/b <g> Gamma je Kanal (Standard: --gamma)\n"
        << "    --no-lineart-invert  Lineart-Polaritaet nicht umkehren\n"
        << "    --benchmark      Einzelscan, ohne --width/--height 50x50 mm\n"
        << "    --max-raw-mb <n> Rohdaten-Obergrenze MiB (0 = Standard 768)\n"
        << "    --source <q>     flatbed|transparency|tpo (Standard flatbed; adf abgelehnt)\n"
        << "    --film-type <t>  positive|colour-negative|bw-negative (nur mit\n"
        << "                     transparency; Invers-/Maskenverarbeitung in 8b)\n"
        << "    --negative-conversion <k>  bw|colour|off (Alias zu --film-type)\n"
        << "    --no-film-processing  Negativ roh lassen (kein Invertieren)\n"
        << "    --already-inverted  Eingabe schon invertiert (keine 2. Invertierung)\n"
        << "    --film-mask-correction <m>  auto|manual|none (Standard auto)\n"
        << "    --film-base <r,g,b>  Manuelle Filmbasis in Sample-Einheiten\n"
        << "                     (8 Bit: 1..255, 16 Bit: 1..65535)\n"
        << "    --x/--y <mm>     Scanbeginn in Millimetern (Standard 0/0)\n"
        << "    --width/--height <mm>  Scangroesse in mm (Standard 210x297 = A4)\n"
        << "    --output <pfad>  BMP-Ausgabepfad (Standard output/scan-<zeit>.bmp)\n"
        << "    --format <f>     bmp|tiff (Standard bmp; tiff unkomprimiert, 8b)\n"
        << "    --preview        Vorschau-Modus (SET-WINDOW-Operationsbit)\n"
        << "    --raw-output <p> Zusaetzlich planare Rohdaten schreiben (Diagnose)\n"
        << "    --progress       Fortschrittsanzeige (Standard an; --no-progress aus)\n"
        << "    --brightness <n> -400..400 Prozent (Standard 0)\n"
        << "    --contrast <n>   -100..400 Prozent (Standard 0)\n"
        << "    --gamma <g>      Gamma 0..4 (Standard 1.8)\n"
        << "    --bit-depth <n>  Bit je Kanal (s. --depth oben)\n"
        << "    --no-calibration Qualitaetskalibrierung ueberspringen\n"
        << "    --no-transfer-rate Transferraten-Messung ueberspringen\n\n"
        << "Optionen:\n"
        << "  --device <id|nr>   Gerät eindeutig auswählen (Instanz-ID oder Index aus --list)\n"
        << "  --firmware-path <pfad>  Pfad zur Firmwaredatei (Standard: Suche, s. --firmware-info)\n"
        << "  --timeout <ms>     USB-/Bereitschafts-Timeout in ms (Standard 30000, max. 214000)\n"
        << "  --verbose          Ausführliche Protokollierung (Datei und Konsole)\n"
        << "  --log <pfad>       Logdatei (Standard: <exe-Verzeichnis>/logs/snapscan-diag-*.log)\n"
        << "  --version          Version anzeigen\n"
        << "  --help             Diese Hilfe anzeigen\n\n"
        << "Exit-Codes: 0 OK, 1 Fehler, 2 Eingabefehler, 3 kein unterstütztes Gerät,\n"
        << "            4 Gerät nicht eindeutig identifiziert, 5 Zugriff verweigert (open).\n";
}

bool parseOptions(int argc, char** argv, Options& options, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto valueAfterEquals = [&](const char* name) -> std::optional<std::string> {
            const std::string prefix = std::string(name) + "=";
            if (arg.rfind(prefix, 0) == 0) {
                return arg.substr(prefix.size());
            }
            return std::nullopt;
        };
        auto nextValue = [&](const char* name) -> std::optional<std::string> {
            if (i + 1 >= argc) {
                error = std::string("Option ") + name + " erwartet einen Wert";
                return std::nullopt;
            }
            return std::string(argv[++i]);
        };

        // --- Etappe 4: Scan-Optionen (als --opt wert und --opt=wert) ---
        {
            std::string value;
            auto grab = [&](const char* name) -> int {
                if (arg == name) {
                    if (i + 1 >= argc) {
                        error = std::string("Option ") + name + " erwartet einen Wert";
                        return -1;
                    }
                    value = argv[++i];
                    return 1;
                }
                auto eq = valueAfterEquals(name);
                if (eq.has_value()) {
                    if (eq->empty()) {
                        error = std::string("Option ") + name + "= erwartet einen Wert";
                        return -1;
                    }
                    value = *eq;
                    return 1;
                }
                return 0;
            };
            int handled = 0;
            if ((handled = grab("--dpi")) != 0) {
                if (handled < 0 || !parseUint(value, options.scanDpi)) { error = "--dpi erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--x-dpi")) != 0) {
                std::uint32_t parsed = 0;
                if (handled < 0 || !parseUint(value, parsed)) { error = "--x-dpi erwartet eine Zahl"; return false; }
                options.scanXDpi = parsed;
                continue;
            }
            if ((handled = grab("--y-dpi")) != 0) {
                std::uint32_t parsed = 0;
                if (handled < 0 || !parseUint(value, parsed)) { error = "--y-dpi erwartet eine Zahl"; return false; }
                options.scanYDpi = parsed;
                continue;
            }
            if ((handled = grab("--depth")) != 0) {
                if (handled < 0 || !parseUint(value, options.scanBitDepth)) { error = "--depth erwartet eine Zahl"; return false; }
                options.scanBitDepthSet = true;
                continue;
            }
            if ((handled = grab("--bit-depth")) != 0) {
                if (handled < 0 || !parseUint(value, options.scanBitDepth)) { error = "--bit-depth erwartet eine Zahl"; return false; }
                options.scanBitDepthSet = true;
                continue;
            }
            if ((handled = grab("--x")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanX)) { error = "--x erwartet eine Zahl (mm)"; return false; }
                continue;
            }
            if ((handled = grab("--y")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanY)) { error = "--y erwartet eine Zahl (mm)"; return false; }
                continue;
            }
            if ((handled = grab("--width")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanWidth)) { error = "--width erwartet eine Zahl (mm)"; return false; }
                options.scanWidthSet = true;
                continue;
            }
            if ((handled = grab("--height")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanHeight)) { error = "--height erwartet eine Zahl (mm)"; return false; }
                options.scanHeightSet = true;
                continue;
            }
            if ((handled = grab("--brightness")) != 0) {
                if (handled < 0 || !parseInt(value, options.scanBrightness)) { error = "--brightness erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--contrast")) != 0) {
                if (handled < 0 || !parseInt(value, options.scanContrast)) { error = "--contrast erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--gamma")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanGamma)) { error = "--gamma erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--gamma-r")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanGammaR)) { error = "--gamma-r erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--gamma-g")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanGammaG)) { error = "--gamma-g erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--gamma-b")) != 0) {
                if (handled < 0 || !parseDouble(value, options.scanGammaB)) { error = "--gamma-b erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--threshold")) != 0) {
                if (handled < 0 || !parseInt(value, options.scanThreshold)) { error = "--threshold erwartet eine Zahl"; return false; }
                continue;
            }
            if ((handled = grab("--max-raw-mb")) != 0) {
                std::uint32_t parsed = 0;
                if (handled < 0 || !parseUint(value, parsed)) { error = "--max-raw-mb erwartet eine Zahl"; return false; }
                options.scanMaxRawMb = parsed;
                continue;
            }
            if ((handled = grab("--mode")) != 0) {
                if (handled < 0) return false;
                options.scanMode = value;
                continue;
            }
            if ((handled = grab("--source")) != 0) {
                if (handled < 0) return false;
                options.scanSource = value;
                continue;
            }
            if ((handled = grab("--film-type")) != 0) {
                if (handled < 0) return false;
                options.scanFilmType = value;
                continue;
            }
            if ((handled = grab("--negative-conversion")) != 0) {
                if (handled < 0) return false;
                options.scanNegativeConversion = value;
                continue;
            }
            if ((handled = grab("--film-mask-correction")) != 0) {
                if (handled < 0) return false;
                options.scanFilmMask = value;
                continue;
            }
            if ((handled = grab("--film-base")) != 0) {
                if (handled < 0) return false;
                options.scanFilmBase = value;
                continue;
            }
            if ((handled = grab("--output")) != 0) {
                if (handled < 0) return false;
                options.scanOutput = value;
                continue;
            }
            if ((handled = grab("--format")) != 0) {
                if (handled < 0) return false;
                options.scanFormat = value;
                continue;
            }
            if ((handled = grab("--raw-output")) != 0) {
                if (handled < 0) return false;
                options.scanRawOutput = value;
                continue;
            }
            if (arg == "--scan") { options.scan = true; continue; }
            if (arg == "--benchmark") { options.benchmark = true; options.scan = true; continue; }
            if (arg == "--capabilities") { options.capabilities = true; continue; }
            if (arg == "--list-resolutions") { options.listResolutions = true; continue; }
            if (arg == "--list-modes") { options.listModes = true; continue; }
            if (arg == "--list-depths") { options.listDepths = true; continue; }
            if (arg == "--list-sources") { options.listSources = true; continue; }
            if (arg == "--transparency-info") { options.transparencyInfo = true; continue; }
            if (arg == "--no-lineart-invert") { options.scanLineartInvert = false; continue; }
            if (arg == "--no-film-processing") { options.scanFilmProcessing = false; continue; }
            if (arg == "--film-processing") { options.scanFilmProcessing = true; continue; }
            if (arg == "--already-inverted") { options.scanFilmAlreadyInverted = true; continue; }
            if (arg == "--preview") { options.scanPreview = true; continue; }
            if (arg == "--progress") { options.scanProgress = true; continue; }
            if (arg == "--no-progress") { options.scanProgress = false; continue; }
            if (arg == "--no-calibration") { options.scanQualityCalibration = false; continue; }
            if (arg == "--no-transfer-rate") { options.scanMeasureTransferRate = false; continue; }
        }

        if (arg == "--help" || arg == "-h" || arg == "--h") {
            options.help = true;
        } else if (arg == "--version" || arg == "-V") {
            options.version = true;
        } else if (arg == "--list") {
            options.list = true;
        } else if (arg == "--info") {
            options.info = true;
        } else if (arg == "--driver") {
            options.driver = true;
        } else if (arg == "--open") {
            options.open = true;
        } else if (arg == "--inquiry") {
            options.inquiry = true;
        } else if (arg == "--status") {
            options.status = true;
        } else if (arg == "--test") {
            options.test = true;
        } else if (arg == "--firmware-info") {
            options.firmwareInfo = true;
        } else if (arg == "--firmware-status") {
            options.firmwareStatus = true;
        } else if (arg == "--upload-firmware") {
            options.uploadFirmware = true;
        } else if (arg == "--initialize") {
            options.initialize = true;
        } else if (arg == "--lamp-status") {
            options.lampStatus = true;
        } else if (arg == "--wait-ready") {
            options.waitReady = true;
        } else if (arg == "--self-test") {
            options.selfTest = true;
        } else if (arg == "--firmware-path") {
            auto firmwareValue = nextValue("--firmware-path");
            if (!firmwareValue) return false;
            options.firmwarePath = *firmwareValue;
        } else if (auto firmwareEqValue = valueAfterEquals("--firmware-path")) {
            if (firmwareEqValue->empty()) { error = "--firmware-path= erwartet einen Pfad"; return false; }
            options.firmwarePath = *firmwareEqValue;
        } else if (arg == "--verbose" || arg == "-v") {
            options.verbose = true;
        } else if (arg == "--log") {
            auto logValue = nextValue("--log");
            if (!logValue) return false;
            options.logPath = *logValue;
        } else if (auto logEqValue = valueAfterEquals("--log")) {
            if (logEqValue->empty()) { error = "--log= erwartet einen Pfad"; return false; }
            options.logPath = *logEqValue;
        } else if (arg == "--device") {
            auto deviceValue = nextValue("--device");
            if (!deviceValue) return false;
            options.deviceSelector = *deviceValue;
        } else if (auto deviceEqValue = valueAfterEquals("--device")) {
            if (deviceEqValue->empty()) { error = "--device= erwartet einen Wert"; return false; }
            options.deviceSelector = *deviceEqValue;
        } else if (arg == "--timeout") {
            auto timeoutValue = nextValue("--timeout");
            if (!timeoutValue) return false;
            if (!parseUint(*timeoutValue, options.timeoutMs)) {
                error = "--timeout erwartet eine Zahl zwischen 1 und 214000";
                return false;
            }
        } else if (auto timeoutEqValue = valueAfterEquals("--timeout")) {
            if (!parseUint(*timeoutEqValue, options.timeoutMs)) {
                error = "--timeout erwartet eine Zahl zwischen 1 und 214000";
                return false;
            }
        } else {
            error = "Unbekannte Option: " + arg;
            return false;
        }
    }
    return true;
}

std::string exeDirectory() {
    char buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return ".";
    }
    const std::filesystem::path exe(buffer);
    return exe.has_parent_path() ? exe.parent_path().string() : std::string(".");
}

std::string defaultLogPath() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_s(&local, &time);
    char stamp[32] = {};
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
    const std::filesystem::path path =
        std::filesystem::path(exeDirectory()) / "logs" / (std::string("snapscan-diag-") + stamp + ".log");
    return path.string();
}

std::string hex16(std::uint16_t value) {
    char buffer[8] = {};
    std::snprintf(buffer, sizeof(buffer), "%04X", value);
    return buffer;
}

std::string shown(const std::string& value) {
    return value.empty() ? std::string("nicht verfügbar") : value;
}

void printSourceList(); // Etappe 8a, unten definiert

// Etappe 6: zentrale Capability-Tabelle ausgeben (kein Geraetezugriff).
void printCapabilitiesTable() {
    const auto& table = snapscan::capabilityTable2480();
    std::cout << "Scanner: " << table.modelName << "\n"
              << "  Optisch Hauptscan (X): " << table.opticalResolutionX << " dpi\n"
              << "  Subscan (Y) nur mit Micro-Step belegt: " << table.opticalResolutionYMicroStep
              << " dpi (kein X/Y-Scanwert im SnapScan-Protokoll)\n"
              << "  Max. Flaeche: " << table.maxWidthMm << " x " << table.maxHeightMm << " mm\n"
              << "  Helligkeit " << table.ranges.brightnessMinPercent << ".."
              << table.ranges.brightnessMaxPercent << " %, Kontrast "
              << table.ranges.contrastMinPercent << ".." << table.ranges.contrastMaxPercent
              << " %, Gamma (0," << table.ranges.gammaMax << "], Threshold "
              << table.ranges.thresholdMinPercent << ".." << table.ranges.thresholdMaxPercent
              << " %\n\nAufloesungen (2480-SANE-Liste; 800/1600/4800 nicht gelistet):\n";
    for (const auto& r : table.resolutions) {
        std::cout << "  " << r.dpi << " dpi  kind="
                  << (r.kind == snapscan::ResolutionKind::SaneStep ? "SANE" : "nicht-gelistet")
                  << " engine=" << (r.engineImplemented ? "ja" : "nein")
                  << " hw-getestet=" << (r.hardwareTested ? "ja" : "nein");
        if (r.note[0] != '\0') std::cout << "  (" << r.note << ")";
        std::cout << "\n";
    }
    std::cout << "\nModi/Tiefen (SET-WINDOW-Composition aus der Tabelle):\n";
    for (const auto& m : table.modes) {
        std::cout << "  " << m.name << " comp=0x" << std::hex << static_cast<int>(m.setWindowComposition)
                  << std::dec << " sane=" << (m.saneListed ? "ja" : "nein")
                  << " engine=" << (m.engineImplemented ? "ja" : "nein") << " tiefen=";
        for (std::size_t i = 0; i < m.bitDepths.size(); ++i) {
            std::cout << (i ? "," : "") << m.bitDepths[i];
        }
        std::cout << " hw-getestet=";
        for (std::size_t i = 0; i < m.hardwareTestedDepths.size(); ++i) {
            std::cout << (i ? "," : "") << m.hardwareTestedDepths[i];
        }
        if (m.hardwareTestedDepths.empty()) std::cout << "keine";
        if (m.note[0] != '\0') std::cout << "  (" << m.note << ")";
        std::cout << "\n";
    }
    std::cout << "\n";
    printSourceList();
}

void printResolutionList() {
    const auto& table = snapscan::capabilityTable2480();
    std::cout << "Aufloesungen (SANE-gelistet = engine-implementiert, ausser als vermerkt):\n";
    for (const auto& r : table.resolutions) {
        std::cout << "  " << r.dpi << " dpi engine=" << (r.engineImplemented ? "ja" : "nein")
                  << " hw-getestet=" << (r.hardwareTested ? "ja" : "nein") << "\n";
    }
}

void printModeList() {
    const auto& table = snapscan::capabilityTable2480();
    std::cout << "Modi (--mode-Werte colour/color, grey/gray, lineart/bw):\n";
    for (const auto& m : table.modes) {
        std::cout << "  " << m.name << " engine=" << (m.engineImplemented ? "ja" : "nein") << "\n";
    }
}

// Etappe 8a: Scan-Quellen + Filmtypen aus der zentralen Tabelle.
void printSourceList() {
    const auto& table = snapscan::capabilityTable2480();
    std::cout << "Scan-Quellen (--source-Werte flatbed|transparency|tpo):\n";
    for (const auto& s : table.sources) {
        std::cout << "  " << s.name << " (SANE \"" << s.saneName << "\") max="
                  << s.maxWidthMm << "x" << s.maxHeightMm << " mm"
                  << " set-window-bit=0x" << std::hex << static_cast<int>(s.setWindowOperationModeBit)
                  << std::dec << " sane=" << (s.saneListed ? "ja" : "nein")
                  << (s.conditionalOnInquiryBit ? "(bedingt: INQUIRY-HCFG-Bit)" : "")
                  << " engine=" << (s.engineImplemented ? "ja" : "nein")
                  << " hw-getestet=" << (s.hardwareTested ? "ja" : "nein");
        if (s.note[0] != '\0') std::cout << "  (" << s.note << ")";
        std::cout << "\n";
    }
    std::cout << "Filmtypen (--film-type, nur mit transparency):\n";
    for (const auto& f : table.filmTypes) {
        std::cout << "  " << f.name << " verarbeitung=" << (f.processingImplemented ? "ja" : "nein")
                  << " hw-getestet=" << (f.hardwareTested ? "ja" : "nein");
        if (f.note[0] != '\0') std::cout << "  (" << f.note << ")";
        std::cout << "\n";
    }
}

void printDepthList() {
    const auto& table = snapscan::capabilityTable2480();
    std::cout << "Bit-Tiefen je Kanal (--depth/--bit-depth):\n";
    for (const auto& m : table.modes) {
        std::cout << "  " << m.name << ": ";
        for (std::size_t i = 0; i < m.bitDepths.size(); ++i) {
            std::cout << (i ? ", " : "") << m.bitDepths[i] << " Bit";
        }
        std::cout << "\n";
    }
}

void printDeviceList(const std::vector<snapscan::DeviceCandidate>& candidates) {
    if (candidates.empty()) {
        std::cout << "Keine Epson-USB-Geräte (VID 04B8) gefunden.\n";
        return;
    }
    std::cout << "Gefundene Epson-USB-Geräte: " << candidates.size() << "\n";
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto& device = candidates[i];
        std::cout << "  [" << i << "] VID=" << hex16(device.vendorId)
                  << " PID=" << hex16(device.productId) << "  " << shown(device.productName)
                  << "\n      Instanz-ID: " << shown(device.deviceInstanceId)
                  << "\n      Erkannt (2480): " << (device.recognized2480 ? "ja" : "nein")
                  << "  usbscan.sys: " << (device.usbscanBound ? device.driver.service : std::string("nein"))
                  << "  Unterstützt: " << (device.supportedScanner ? "ja" : "nein") << "\n";
    }
}

void printInfo(const snapscan::DeviceInfo& device) {
    std::cout << "Geräteinformationen:\n"
              << "  VID:PID            : " << hex16(device.vendorId) << ":" << hex16(device.productId) << "\n"
              << "  Hersteller (PnP)   : " << shown(device.manufacturerName) << "\n"
              << "  Produktname (PnP)  : " << shown(device.productName) << "\n"
              << "  Seriennummer (PnP) : " << shown(device.serialNumber) << "\n"
              << "  Instanz-ID         : " << shown(device.deviceInstanceId) << "\n"
              << "  Hardware-IDs       : " << shown(device.hardwareIds) << "\n"
              << "  Kompatible IDs     : " << shown(device.compatibleIds) << "\n"
              << "  Geräte-Status      : " << shown(device.deviceStatus) << "\n";
    std::cout << "  Schnittstellenpfade:\n";
    if (device.interfacePaths.empty()) {
        std::cout << "    nicht verfügbar\n";
    }
    for (const std::string& path : device.interfacePaths) {
        std::cout << "    " << path << "\n";
    }
    std::cout << "  Bevorzugter Pfad   : " << shown(device.deviceInterfacePath) << "\n"
              << "  Erkannt als 2480   : " << (device.recognized2480 ? "ja" : "nein") << "\n"
              << "  usbscan-gebunden   : " << (device.usbscanBound ? "ja" : "nein") << "\n"
              << "  Unterstützt        : " << (device.supportedScanner ? "ja" : "nein") << "\n"
              << "  Begründung         : " << shown(device.supportReason) << "\n";
    if (device.usbDescriptor.available) {
        std::cout << "  USB-Deskriptor     : bcdDevice=0x" << std::hex << device.usbDescriptor.bcdDevice
                  << " lang=0x" << device.usbDescriptor.languageId << std::dec
                  << " Klasse=" << static_cast<int>(device.usbDescriptor.deviceClass)
                  << "/" << static_cast<int>(device.usbDescriptor.deviceSubClass)
                  << "/" << static_cast<int>(device.usbDescriptor.deviceProtocol)
                  << " Konfigurationen=" << static_cast<int>(device.usbDescriptor.numConfigurations) << "\n"
                  << "    Hersteller (USB) : " << shown(device.usbDescriptor.manufacturer) << "\n"
                  << "    Produkt (USB)      : " << shown(device.usbDescriptor.product) << "\n"
                  << "    Seriennummer (USB) : " << shown(device.usbDescriptor.serialNumber) << "\n"
                  << "    Quelle             : " << device.usbDescriptor.source << "\n";
    } else {
        std::cout << "  USB-Deskriptor     : nicht verfügbar (wird erst nach --open gelesen)\n";
    }
    if (!device.endpoints.empty()) {
        std::cout << "  Endpunkte/Pipes:\n";
        for (const auto& endpoint : device.endpoints) {
            char address[8] = {};
            std::snprintf(address, sizeof(address), "0x%02X", endpoint.address);
            std::cout << "    " << address << " " << (endpoint.isInput ? "IN " : "OUT")
                      << " " << endpoint.type << " maxPacket=" << endpoint.maximumPacketSize
                      << " interval=" << static_cast<int>(endpoint.interval)
                      << " (" << endpoint.source << ")\n";
        }
    }
}

void printDriverInfo(const snapscan::DeviceInfo& device) {
    std::cout << "Treiberinformationen:\n"
              << "  Verfügbar   : " << (device.driver.available ? "ja" : "nein") << "\n"
              << "  Anbieter    : " << shown(device.driver.provider) << "\n"
              << "  Beschreibung: " << shown(device.driver.description) << "\n"
              << "  Version     : " << shown(device.driver.version) << "\n"
              << "  Datum       : " << shown(device.driver.date) << "\n"
              << "  INF         : " << shown(device.driver.infPath) << "\n"
              << "  INF-Abschnitt: " << shown(device.driver.infSection) << "\n"
              << "  Service     : " << shown(device.driver.service) << "\n";
}

void printProtocolError(const char* step, const snapscan::ProtocolError& error, snapscan::Logger& logger) {
    const std::string message =
        std::string(step) + " fehlgeschlagen: " + snapscan::SnapScanProtocol::protocolStatusName(error.status) +
        " (" + error.message + ") transport=" + snapscan::transportStatusName(error.transportStatus) +
        " win32=" + std::to_string(error.win32Error) +
        " scanner_status=0x" + [&] {
            char buffer[8] = {};
            std::snprintf(buffer, sizeof(buffer), "%02X", error.scannerStatusByte);
            return std::string(buffer);
        }() +
        " transaction=0x" + [&] {
            char buffer[8] = {};
            std::snprintf(buffer, sizeof(buffer), "%02X", error.transactionStatus);
            return std::string(buffer);
        }();
    std::cerr << "FEHLER: " << message << "\n";
    logger.error("Diag", message);
}

std::optional<std::size_t> selectSupported(const std::vector<snapscan::DeviceCandidate>& candidates,
                                           const Options& options, int& exitCode, snapscan::Logger& logger) {
    std::vector<std::size_t> supported;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (candidates[i].supportedScanner || snapscan::isSupportedEpson2480(candidates[i])) {
            supported.push_back(i);
        }
    }
    if (supported.empty()) {
        std::cerr << "FEHLER: Kein unterstütztes Gerät (Epson Perfection 2480 Photo über usbscan.sys) gefunden. "
                     "Es wurden keine Kommandos gesendet.\n";
        logger.error("Diag", "Kein unterstütztes Gerät gefunden");
        exitCode = kExitNotFound;
        return std::nullopt;
    }
    if (options.deviceSelector.has_value()) {
        const std::string& selector = *options.deviceSelector;
        std::uint32_t indexValue = 0;
        const bool numeric = !selector.empty() &&
            std::all_of(selector.begin(), selector.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; }) &&
            parseUint(selector, indexValue);
        if (numeric) {
            // Numerischer Selektor = Index in der vollständigen --list-Ausgabe.
            if (indexValue < candidates.size()) {
                const std::size_t index = indexValue;
                if (candidates[index].supportedScanner || snapscan::isSupportedEpson2480(candidates[index])) {
                    return index;
                }
            }
            std::cerr << "FEHLER: Ausgewähltes Gerät [" << selector << "] ist nicht unterstützt.\n";
            exitCode = kExitAmbiguous;
            return std::nullopt;
        }
        for (std::size_t index : supported) {
            if (candidates[index].deviceInstanceId == selector ||
                candidates[index].deviceInstanceId.find(selector) != std::string::npos) {
                return index;
            }
        }
        std::cerr << "FEHLER: Kein unterstütztes Gerät mit Instanz-ID '" << selector << "'.\n";
        exitCode = kExitAmbiguous;
        return std::nullopt;
    }
    if (supported.size() > 1) {
        std::cerr << "FEHLER: Mehrere unterstützte Geräte gefunden; bitte --device <Instanz-ID|Index aus --list> "
                     "angeben. Es wurden keine Kommandos gesendet.\n";
        logger.error("Diag", "Geräteauswahl nicht eindeutig");
        exitCode = kExitAmbiguous;
        return std::nullopt;
    }
    return supported.front();
}

std::vector<std::string> firmwareSearchDirs() {
    const std::string exeDir = exeDirectory();
    const std::filesystem::path cwd = std::filesystem::current_path();
    return {exeDir, (std::filesystem::path(exeDir) / "firmware").string(),
            cwd.string(), (cwd / "firmware").string()};
}

void printFirmwareInfo(const snapscan::FirmwareInfo& info) {
    std::cout << "Firmwaredatei: " << shown(info.path) << "\n"
              << "  Dateigröße     : " << info.fileSize << " Byte\n"
              << "  Payloadlänge   : " << info.payloadLength
              << " Byte (Epson-Info-Block, Offset -0x64)\n"
              << "  SHA-256        : " << shown(info.sha256Hex) << "\n"
              << "  Strukturell OK : " << (info.structurallyValid ? "ja" : "nein") << "\n"
              << "  Referenzdatei  : "
              << (info.referenceMatch ? "ja (esfw41.bin, Perfection 2480)" : "nein") << "\n"
              << "  Status         : " << snapscan::FirmwareManager::statusName(info.status)
              << " (" << info.message << ")\n";
}

void printInquiryBrief(const snapscan::InquiryData& data) {
    std::cout << "  INQUIRY: vendor=\"" << data.vendor << "\" product=\"" << data.product
              << "\" revision=\"" << data.revision << "\" HWST=0x" << std::hex
              << static_cast<int>(data.hardwareStatus) << std::dec
              << " Firmware erforderlich (HWST & 0x02): "
              << (data.firmwareRequired ? "ja" : "nein") << "\n";
}

int runInquirySteps(snapscan::SnapScanProtocol& protocol, snapscan::Logger& logger) {
    const auto mini = protocol.miniInquiry();
    if (!mini.ok()) {
        printProtocolError("INQUIRY (mini)", mini.error, logger);
        return kExitError;
    }
    std::cout << "Mini-INQUIRY: vendor=\"" << mini.data.vendor << "\" model=\"" << mini.data.model << "\"\n";
    logger.info("Diag", "Mini-INQUIRY vendor=" + mini.data.vendor + " model=" + mini.data.model);

    const auto inquiry = protocol.inquiry(120);
    if (!inquiry.ok()) {
        printProtocolError("INQUIRY", inquiry.error, logger);
        return kExitError;
    }
    const auto& data = inquiry.data;
    std::cout << "INQUIRY (120 Byte): vendor=\"" << data.vendor << "\" product=\"" << data.product
              << "\" revision=\"" << data.revision << "\" deviceType=0x" << std::hex
              << static_cast<int>(data.deviceType) << std::dec
              << " HWST=0x" << std::hex << static_cast<int>(data.hardwareStatus)
              << " HWMI=0x" << static_cast<int>(data.hardwareModelId) << std::dec << "\n"
              << "  HCFG=0x" << std::hex << static_cast<int>(data.hardwareConfig) << std::dec
              << " pixelsPerLine=" << data.pixelsPerLine
              << " bytesPerLine=" << data.bytesPerLine
              << " lines=" << data.lines
              << " opticalResolution=" << data.opticalResolution << "\n"
              << "  Firmware erforderlich (HWST & 0x02): " << (data.firmwareRequired ? "ja" : "nein")
              << " (in diesem Modus kein Upload; dafür --upload-firmware verwenden)\n";
    logger.info("Diag", "INQUIRY vendor=" + data.vendor + " product=" + data.product +
                        " hwst=" + std::to_string(data.hardwareStatus));

    if (!data.firmwareRequired) {
        // Wie SANE: Ist die Firmware geladen (HWST-Bit 0x02 klar), liefert die
        // 139-Byte-INQUIRY die Epson-Zusatzdaten (u. a. HCFG-Byte 138). Ein
        // Fehlschlag hier macht das 120-Byte-Ergebnis nicht ungültig, wird
        // aber als Warnung gemeldet statt verschwiegen.
        const auto inquiry139 = protocol.inquiry(139);
        if (!inquiry139.ok()) {
            std::cout << "WARNUNG: INQUIRY (139 Byte) fehlgeschlagen: "
                      << snapscan::SnapScanProtocol::protocolStatusName(inquiry139.error.status)
                      << " (" << inquiry139.error.message << ")\n";
            logger.warn("Diag", "INQUIRY 139 fehlgeschlagen: " + inquiry139.error.message);
        } else {
            std::cout << "INQUIRY (139 Byte): Epson-HCFG (Byte 138)=0x" << std::hex
                      << static_cast<int>(inquiry139.data.epsonHardwareConfig) << std::dec
                      << " bytesPerLine=" << inquiry139.data.bytesPerLine << "\n";
            logger.info("Diag", "INQUIRY 139 Epson-HCFG=" +
                                std::to_string(inquiry139.data.epsonHardwareConfig));
        }
    }
    return kExitOk;
}

// Etappe 8a: TPU-Erkennung nur aus INQUIRY (120, bei geladener Firmware
// zusaetzlich 139 fuer Byte 138) - kein SET WINDOW, kein Scan, keine
// Lampe. Ergebnis und Bereich exakt nach SANE-HCFG_TPO ableiten.
int runTransparencyInfo(snapscan::SnapScanProtocol& protocol, snapscan::Logger& logger) {
    const auto inquiry = protocol.inquiry(120);
    if (!inquiry.ok()) {
        printProtocolError("INQUIRY (120)", inquiry.error, logger);
        return kExitError;
    }
    const auto& data = inquiry.data;
    std::uint8_t epsonHcfg = 0;
    bool hasEpsonHcfg = false;
    if (!data.firmwareRequired) {
        const auto inquiry139 = protocol.inquiry(139);
        if (!inquiry139.ok()) {
            std::cout << "WARNUNG: INQUIRY (139 Byte) fehlgeschlagen: "
                      << snapscan::SnapScanProtocol::protocolStatusName(inquiry139.error.status)
                      << " (" << inquiry139.error.message
                      << ") - Bereichs-Umschaltung (Byte 138) unbekannt.\n";
            logger.warn("Diag", "INQUIRY 139 fuer transparency-info fehlgeschlagen: " +
                                    inquiry139.error.message);
        } else {
            epsonHcfg = inquiry139.data.epsonHardwareConfig;
            hasEpsonHcfg = true;
        }
    }
    const bool tpo = snapscan::transparencyPresentFromConfig(data.hardwareConfig);
    const bool adf = snapscan::adfPresentFromConfig(data.hardwareConfig);
    double widthMm = 0.0;
    double heightMm = 0.0;
    const bool hasRange =
        snapscan::transparencyRangeFromConfig(data.hardwareConfig, epsonHcfg, widthMm, heightMm);
    std::cout << "Durchlichteinheit (Transparency Adapter):\n"
              << "  INQUIRY-HCFG (Byte 37) : 0x" << std::hex
              << static_cast<int>(data.hardwareConfig) << std::dec << "\n"
              << "  TPO-Bit 0x20           : " << (tpo ? "gesetzt (SANE: Quelle anbieten)"
                                                     : "nicht gesetzt (keine TPU erkannt)")
              << "\n"
              << "  ADF-Bit 0x40           : " << (adf ? "gesetzt" : "nicht gesetzt") << "\n"
              << "  Epson-HCFG (Byte 138)  : "
              << (hasEpsonHcfg ? ("0x" + [&] {
                      char buffer[8] = {};
                      std::snprintf(buffer, sizeof(buffer), "%02X",
                                    static_cast<unsigned>(epsonHcfg));
                      return std::string(buffer);
                  }())
                               : std::string("nicht verfuegbar (Firmware nicht geladen?)"))
              << "\n";
    if (hasRange) {
        std::cout << "  Gueltiger Bereich      : " << widthMm << " x " << heightMm << " mm"
                  << ((hasEpsonHcfg && (epsonHcfg & snapscan::kEpsonHcfg2580Range) != 0)
                          ? " (2580-Bereich, Byte-138-Bit 0x20)"
                          : " (2480-Bereich)")
                  << "\n";
    } else {
        std::cout << "  Gueltiger Bereich      : keiner (TPU nicht erkannt)\n";
    }
    std::cout << "  Scan-Auswahl           : --source transparency (Engine prueft erneut)\n";
    logger.info("Diag", std::string("transparency-info tpo=") + (tpo ? "ja" : "nein") +
                            " hcfg=" + std::to_string(data.hardwareConfig));
    return kExitOk;
}

// --- Etappe 4: Eigenstaendiger Scan (--scan) ------------------------------
// Voraussetzung: Initialisierung wurde bereits ausgefuehrt (Zustand Ready,
// Firmware geladen). Die eigentliche Scan-Logik liegt in snapscan::ScanEngine
// (unabhaengig von dieser Console); hier nur Parameteruebergabe, Anzeige,
// BMP-/Rohdatei-Ausgabe und strukturierte Protokollierung.
int runScanMode(const Options& options, snapscan::IScannerTransport& transport,
                snapscan::SnapScanProtocol& protocol, snapscan::Logger& logger) {
    snapscan::ScanParameters params;
    // --x-dpi/--y-dpi: fehlender Partner erbt den gesetzten Wert (Paar),
    // sonst --dpi; X != Y lehnt die Engine ehrlich ab (kein Ersatz).
    params.horizontalDpi = options.scanXDpi.value_or(options.scanDpi);
    params.verticalDpi = options.scanYDpi.value_or(params.horizontalDpi);
    const std::string mode = lowerAscii(options.scanMode);
    snapscan::ScanMode scanMode = snapscan::ScanMode::Colour;
    bool grey16Alias = false;
    if (mode == "grey" || mode == "gray" || mode == "grayscale" || mode == "greyscale") {
        scanMode = snapscan::ScanMode::Greyscale;
    } else if (mode == "grey16" || mode == "gray16" || mode == "greyscale16") {
        scanMode = snapscan::ScanMode::Greyscale;
        grey16Alias = true;
    } else if (mode == "lineart" || mode == "bw" || mode == "blackwhite" || mode == "binary") {
        scanMode = snapscan::ScanMode::Lineart;
    } else if (mode == "halftone-colour" || mode == "halftone-color" || mode == "halftone_colour") {
        scanMode = snapscan::ScanMode::HalftoneColour;
    } else if (mode == "halftone-grey" || mode == "halftone-gray" || mode == "halftone_grey") {
        scanMode = snapscan::ScanMode::HalftoneGreyscale;
    }
    params.mode = scanMode;
    const std::string source = lowerAscii(options.scanSource);
    params.source = source == "transparency" || source == "tpo"
                        ? snapscan::ScanSource::Transparency
                        : (source == "adf" ? snapscan::ScanSource::ADF
                                           : snapscan::ScanSource::Flatbed);
    // Etappe 8b: --film-type waehlt die hostseitige Verarbeitung;
    // die Engine lehnt unpassende Kombinationen ehrlich ab.
    const std::string filmType = lowerAscii(options.scanFilmType);
    params.filmType =
        (filmType == "colour-negative" || filmType == "color-negative" ||
         filmType == "negative" || filmType == "negativ")
            ? snapscan::FilmType::ColourNegative
            : (filmType == "bw-negative" || filmType == "blackwhite-negative" ||
               filmType == "bw_negative")
                  ? snapscan::FilmType::BWNegative
                  : snapscan::FilmType::PositiveFilm;
    // Tiefen-Default: explizite Angabe > grey16-Alias (16) > lineart (1) > 8.
    params.bitDepth = options.scanBitDepthSet ? options.scanBitDepth
                        : grey16Alias              ? 16U
                        : scanMode == snapscan::ScanMode::Lineart ? 1U
                                                                  : 8U;
    // Etappe 8b: --negative-conversion (Alias) und Filmverarbeitung.
    if (!options.scanNegativeConversion.empty()) {
        const std::string conversion = lowerAscii(options.scanNegativeConversion);
        if (conversion == "bw" || conversion == "blackwhite" ||
            conversion == "bw-negative") {
            params.filmType = snapscan::FilmType::BWNegative;
        } else if (conversion == "colour" || conversion == "color" ||
                   conversion == "colour-negative" || conversion == "color-negative") {
            params.filmType = snapscan::FilmType::ColourNegative;
        } else if (conversion == "off" || conversion == "none" ||
                   conversion == "positive") {
            params.filmType = snapscan::FilmType::PositiveFilm;
        }
    }
    params.filmProcessing = options.scanFilmProcessing;
    params.filmAlreadyInverted = options.scanFilmAlreadyInverted;
    {
        const std::string mask = lowerAscii(options.scanFilmMask);
        if (mask == "auto" || mask == "automatic" || mask == "automatic-edge" ||
            mask == "edge") {
            params.filmBaseMode = snapscan::FilmBaseMode::AutomaticEdge;
        } else if (mask == "manual") {
            params.filmBaseMode = snapscan::FilmBaseMode::Manual;
        } else if (mask == "none" || mask == "off") {
            params.filmBaseMode = snapscan::FilmBaseMode::None;
        }
    }
    if (!options.scanFilmBase.empty()) {
        if (params.filmBaseMode == snapscan::FilmBaseMode::None) {
            std::cerr << "FEHLER: --film-base widerspricht "
                         "--film-mask-correction=none. Der Scan wurde nicht "
                         "gestartet.\n";
            return kExitUsage;
        }
        params.filmBaseMode = snapscan::FilmBaseMode::Manual;
        const std::uint32_t maxSample = params.bitDepth == 16 ? 65535U : 255U;
        std::vector<std::string> tokens;
        std::string current;
        for (char c : options.scanFilmBase) {
            if (c == ',') {
                tokens.push_back(current);
                current.clear();
            } else if (c != ' ' && c != '\t') {
                current.push_back(c);
            }
        }
        tokens.push_back(current);
        bool baseOk = tokens.size() == 3;
        std::uint32_t values[3] = {0, 0, 0};
        if (baseOk) {
            for (std::size_t i = 0; i < 3; ++i) {
                baseOk = parseUint(tokens[i], values[i]) && values[i] >= 1 &&
                         values[i] <= maxSample;
                if (!baseOk) break;
            }
        }
        if (!baseOk) {
            std::cerr << "FEHLER: --film-base erwartet \"r,g,b\" mit Werten "
                         "1.."
                      << maxSample << ", erhalten: " << options.scanFilmBase
                      << ". Der Scan wurde nicht gestartet.\n";
            return kExitUsage;
        }
        for (int ch = 0; ch < 3; ++ch) {
            params.filmBase[ch] = values[ch];
        }
        params.hasFilmBase = true;
    }
    params.xMm = options.scanX;
    params.yMm = options.scanY;
    // --benchmark ohne explizite Masse: kleiner Scan statt A4-Vollformat.
    params.widthMm = options.benchmark && !options.scanWidthSet ? 50.0 : options.scanWidth;
    params.heightMm = options.benchmark && !options.scanHeightSet ? 50.0 : options.scanHeight;
    // Etappe 8a: Transparency ohne explizite Masse = dokumentierter
    // SANE-Bereich des 2480 (55x125 mm aus der zentralen Tabelle),
    // nicht die A4-Flatbed-Defaults.
    if (params.source == snapscan::ScanSource::Transparency && !options.benchmark) {
        const snapscan::SourceCapability* cap =
            snapscan::findSourceCapability(snapscan::ScanSource::Transparency);
        if (cap != nullptr && !options.scanWidthSet) {
            params.widthMm = cap->maxWidthMm;
        }
        if (cap != nullptr && !options.scanHeightSet) {
            params.heightMm = cap->maxHeightMm;
        }
    }
    params.brightness = options.scanBrightness;
    params.contrast = options.scanContrast;
    params.gamma = options.scanGamma;
    params.gammaR = options.scanGammaR;
    params.gammaG = options.scanGammaG;
    params.gammaB = options.scanGammaB;
    params.threshold = options.scanThreshold;
    params.lineartInvert = options.scanLineartInvert;
    params.preview = options.scanPreview;
    params.qualityCalibration = options.scanQualityCalibration;
    params.measureTransferRate = options.scanMeasureTransferRate;

    std::string outputPath;
    if (options.scanOutput.has_value()) {
        outputPath = *options.scanOutput;
    } else {
        const auto now = std::chrono::system_clock::now();
        const std::time_t time = std::chrono::system_clock::to_time_t(now);
        std::tm local{};
        localtime_s(&local, &time);
        char stamp[32] = {};
        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
        outputPath = (std::filesystem::current_path() / "output" /
                      (std::string("scan-") + stamp +
                       (lowerAscii(options.scanFormat) == "tiff" ? ".tiff" : ".bmp")))
                         .string();
    }
    {
        std::error_code ec;
        const std::filesystem::path parent = std::filesystem::path(outputPath).parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, ec);
            if (ec) {
                std::cerr << "FEHLER: Ausgabeordner kann nicht angelegt werden: "
                          << parent.string() << " (" << ec.message() << ")\n";
                logger.error("Diag", "create_directories fehlgeschlagen: " + ec.message());
                return kExitError;
            }
        }
        if (options.scanRawOutput.has_value()) {
            const std::filesystem::path rawParent =
                std::filesystem::path(*options.scanRawOutput).parent_path();
            if (!rawParent.empty()) {
                std::filesystem::create_directories(rawParent, ec);
            }
        }
    }

    const snapscan::ModeCapability* modeCap = snapscan::findModeCapability(params.mode);
    std::cout << "Scan angefordert: dpi=" << params.horizontalDpi << "x" << params.verticalDpi
              << " modus=" << (modeCap != nullptr ? modeCap->name : "unbekannt")
              << " bitTiefe=" << params.bitDepth
              << " quelle="
              << (params.source == snapscan::ScanSource::Flatbed
                      ? "flatbed"
                      : (params.source == snapscan::ScanSource::Transparency
                             ? "transparency"
                             : "adf"))
              << " flaeche=" << params.xMm << "," << params.yMm << " + "
              << params.widthMm << "x" << params.heightMm << " mm"
              << " helligkeit=" << params.brightness << " kontrast=" << params.contrast
              << " gamma=" << params.gamma << " threshold=" << params.threshold
              << (options.benchmark ? " benchmark=ja" : "") << "\n"
              << "  Ausgabe: " << outputPath << " (Format " << options.scanFormat << ")\n";
    logger.info("Diag", "Scan angefordert dpi=" + std::to_string(params.horizontalDpi) +
                             " breiteMm=" + std::to_string(params.widthMm) +
                             " hoeheMm=" + std::to_string(params.heightMm) +
                             " ausgabe=" + outputPath);

    snapscan::ScanEngine engine(transport, protocol, &logger);
    snapscan::ScanOptions scanOptions;
    scanOptions.warmupTimeoutMilliseconds = options.timeoutMs;
    scanOptions.finishTimeoutMilliseconds = 30000;
    scanOptions.keepRawPlanar = options.scanRawOutput.has_value();
    scanOptions.maxRawBytes = options.scanMaxRawMb * 1024ULL * 1024ULL;
    scanOptions.cancelFlag = &g_cancelRequested;

    snapscan::ScanCallbacks callbacks;
    int lastPercent = -1;
    snapscan::ScanState lastPhase = snapscan::ScanState::Idle;
    callbacks.onStateChanged = [](snapscan::ScanState state, const std::string& reason) {
        std::cout << "  Phase: " << snapscan::scanStateName(state)
                  << (reason.empty() ? "" : " (" + reason + ")") << std::endl;
    };
    if (options.scanProgress) {
        callbacks.onProgress = [&lastPercent, &lastPhase](const snapscan::ScanProgress& progress) {
            const int percent = static_cast<int>(progress.fraction * 100.0);
            if (progress.phase != lastPhase || percent >= lastPercent + 5 || percent == 100) {
                std::cout << "    Fortschritt " << snapscan::scanStateName(progress.phase)
                          << ": " << percent << "%"
                          << " (Zeilen " << progress.linesReceived << "/" << progress.linesTotal
                          << ", Byte " << progress.bytesReceived << "/" << progress.bytesExpected
                          << ")" << std::endl;
                lastPercent = percent;
                lastPhase = progress.phase;
            }
        };
    }
    callbacks.onError = [](const snapscan::ScanErrorInfo& error) {
        std::cerr << "  Scanfehler [" << snapscan::scanErrorCodeName(error.code)
                  << "]: " << error.message << "\n";
    };

    const auto result = engine.scan(params, scanOptions, callbacks);

    auto loggerMs = [&logger](const char* name, double ms) {
        logger.info("Diag", std::string(name) + "=" + std::to_string(static_cast<long long>(ms)) + "ms");
    };
    loggerMs("scanWarmup", result.warmupMilliseconds);
    loggerMs("scanConfiguration", result.configurationMilliseconds);
    loggerMs("scanGamma", result.gammaMilliseconds);
    loggerMs("scanCalibration", result.calibrationMilliseconds);
    loggerMs("scanTransferRate", result.transferRateMilliseconds);
    loggerMs("scanStart", result.scanStartMilliseconds);
    loggerMs("scanReceive", result.receiveMilliseconds);
    loggerMs("scanProcess", result.processMilliseconds);
    loggerMs("scanFinishing", result.finishingMilliseconds);
    loggerMs("scanTotal", result.totalMilliseconds);
    logger.info("Diag", "scanBytes received=" + std::to_string(result.rawBytesReceived) +
                             " expected=" + std::to_string(result.rawBytesExpected) +
                             " bytesPerSecond=" +
                             std::to_string(static_cast<long long>(result.receiveBytesPerSecond)));

    if (!result.capabilities.pixelsPerLine && !result.ok) {
        // Frueher Fehler vor der Konfiguration: keine weiteren Masse ausgeben.
    } else {
        std::cout << "  Tatsaechlich: pixelsPerLine=" << result.capabilities.pixelsPerLine
                  << " bytesPerLine=" << result.capabilities.bytesPerLine
                  << " zeilen=" << result.capabilities.lines
                  << " chromaZeilen=" << static_cast<int>(result.capabilities.chromaLines)
                  << " optische Aufloesung=" << result.capabilities.opticalResolution << " dpi\n";
    }

    if (!result.ok) {
        std::cerr << "FEHLER: Scan fehlgeschlagen [" << snapscan::scanErrorCodeName(result.error.code)
                  << "]: " << result.error.message << "\n";
        if (!result.error.protocol.operation.empty()) {
            printProtocolError("SCAN", result.error.protocol, logger);
        }
        logger.error("Diag", "Scan fehlgeschlagen: " + result.error.message);
        std::cout << "  Keine Ausgabedatei geschrieben (unvollstaendige Scans werden "
                     "nicht als Erfolg gespeichert).\n";
        if (result.error.code == snapscan::ScanErrorCode::InvalidParameters ||
            result.error.code == snapscan::ScanErrorCode::UnsupportedParameter) {
            return kExitUsage;
        }
        return kExitError;
    }

    std::cout << "  Empfangen: " << result.rawBytesReceived << "/" << result.rawBytesExpected
              << " Byte Rohdaten in " << static_cast<long long>(result.receiveMilliseconds)
              << " ms (" << static_cast<long long>(result.receiveBytesPerSecond) << " Byte/s)\n";
    std::cout << "  Bild: " << result.image.width << "x" << result.image.height << " px, "
              << result.image.channels << " Kanal/Kanaele, " << result.image.bitDepth
              << " Bit\n";
    if (params.filmType != snapscan::FilmType::PositiveFilm) {
        std::cout << "  Filmverarbeitung: " << result.filmReport.message;
        if (result.filmReport.hasBase) {
            std::cout << " (Basis " << result.filmReport.baseSource << ": "
                      << result.filmReport.base[0] << "/" << result.filmReport.base[1]
                      << "/" << result.filmReport.base[2] << ")";
        }
        std::cout << "\n";
    }

    const auto writeStarted = std::chrono::steady_clock::now();
    // Dispatch nach Format/Tiefe: bmp -> BMP24/48/1 nach Tiefe;
    // tiff -> unkomprimiertes TIFF (48 Bit bleibt 48 Bit, Etappe 8b).
    const auto written =
        lowerAscii(options.scanFormat) == "tiff"
            ? snapscan::writeTiff(outputPath, result.image, params.horizontalDpi,
                                  params.verticalDpi)
            : snapscan::writeBmp(outputPath, result.image, params.horizontalDpi,
                                 params.verticalDpi);
    const double writeMs = static_cast<double>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                              writeStarted)
            .count());
    loggerMs("scanBmpWrite", writeMs);
    if (!written.ok) {
        std::cerr << "FEHLER: Bild wurde gescannt, Schreiben fehlgeschlagen: " << written.message
                  << "\n";
        logger.error("Diag", "Bild schreiben fehlgeschlagen: " + written.message);
        return kExitError;
    }
    std::cout << "  Bild gespeichert: " << outputPath << " (" << written.bytesWritten
              << " Byte, Schreiben " << static_cast<long long>(writeMs) << " ms)\n";

    if (options.scanRawOutput.has_value()) {
        std::ofstream raw(*options.scanRawOutput, std::ios::binary | std::ios::trunc);
        if (!raw) {
            std::cerr << "FEHLER: Rohdatei konnte nicht geoeffnet werden: "
                      << *options.scanRawOutput << "\n";
            logger.error("Diag", "Rohdatei nicht schreibbar: " + *options.scanRawOutput);
            return kExitError;
        }
        raw.write(reinterpret_cast<const char*>(result.rawPlanar.data()),
                  static_cast<std::streamsize>(result.rawPlanar.size()));
        raw.close();
        if (!raw) {
            std::cerr << "FEHLER: Rohdatei schreiben fehlgeschlagen: " << *options.scanRawOutput
                      << "\n";
            std::error_code ec;
            std::filesystem::remove(*options.scanRawOutput, ec);
            return kExitError;
        }
        std::cout << "  Rohdaten gespeichert: " << *options.scanRawOutput << " ("
                  << result.rawPlanar.size() << " Byte)\n";
    }

    std::cout << "Scan erfolgreich abgeschlossen. Gesamtdauer "
              << static_cast<long long>(result.totalMilliseconds) << " ms\n";
    logger.info("Diag", "Scan erfolgreich: " + std::to_string(result.image.width) + "x" +
                             std::to_string(result.image.height) + " -> " + outputPath);
    return kExitOk;
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    std::string parseError;
    if (!parseOptions(argc, argv, options, parseError)) {
        std::cerr << "FEHLER: " << parseError << "\n\n";
        printHelp(argv[0]);
        return kExitUsage;
    }
    if (options.help) {
        printHelp(argv[0]);
        return kExitOk;
    }
    if (options.version) {
        std::cout << "snapscan-diag " << SNAPSCAN_DIAG_VERSION << "\n";
        return kExitOk;
    }
    const bool anyMode = options.list || options.info || options.driver || options.open ||
                         options.inquiry || options.status || options.test ||
                         options.firmwareInfo || options.firmwareStatus ||
                         options.uploadFirmware || options.initialize ||
                         options.lampStatus || options.waitReady || options.selfTest ||
                         options.scan || options.capabilities || options.listResolutions ||
                         options.listModes || options.listDepths || options.listSources ||
                         options.transparencyInfo;
    if (!anyMode) {
        std::cerr << "FEHLER: Kein Modus angegeben (z. B. --list oder --test).\n\n";
        printHelp(argv[0]);
        return kExitUsage;
    }
    // Etappe 6: Capability-Listings sind geraetefrei. Ohne weiteren
    // Geraetemodus sofort beantworten (kein Transport, kein Log noetig);
    // kombiniert mit anderen Modi werden sie zusaetzlich ausgegeben.
    {
        const bool otherDeviceMode = options.list || options.info || options.driver ||
                                     options.open || options.inquiry || options.status ||
                                     options.test || options.firmwareStatus ||
                                     options.uploadFirmware || options.initialize ||
                                     options.lampStatus || options.waitReady ||
                                     options.selfTest || options.scan || options.transparencyInfo;
        const bool wantsCapabilities = options.capabilities || options.listResolutions ||
                                       options.listModes || options.listDepths ||
                                       options.listSources;
        if (wantsCapabilities) {
            if (options.capabilities) printCapabilitiesTable();
            if (options.listResolutions) printResolutionList();
            if (options.listModes) printModeList();
            if (options.listDepths) printDepthList();
            if (options.listSources) printSourceList();
            if (!otherDeviceMode) {
                return kExitOk;
            }
        }
    }
    if (options.scan) {
        const std::string fmt = lowerAscii(options.scanFormat);
        const std::string mode = lowerAscii(options.scanMode);
        const std::string source = lowerAscii(options.scanSource);
        const bool formatOk = fmt == "bmp" || fmt == "tiff";
        const bool modeOk = mode == "colour" || mode == "color" || mode == "grey" ||
                            mode == "gray" || mode == "grayscale" || mode == "greyscale" ||
                            mode == "grey16" || mode == "gray16" || mode == "greyscale16" ||
                            mode == "lineart" || mode == "bw" || mode == "blackwhite" ||
                            mode == "binary" || mode == "halftone-colour" ||
                            mode == "halftone-color" || mode == "halftone-grey" ||
                            mode == "halftone-gray";
        const bool sourceOk =
            source == "flatbed" || source == "transparency" || source == "tpo" || source == "adf";
        const std::string filmType = lowerAscii(options.scanFilmType);
        const bool filmOk = filmType == "positive" || filmType == "positive-film" ||
                            filmType == "slide" || filmType == "colour-negative" ||
                            filmType == "color-negative" || filmType == "negative" ||
                            filmType == "negativ" || filmType == "bw-negative" ||
                            filmType == "blackwhite-negative" || filmType == "bw_negative";
        const std::string conversion = lowerAscii(options.scanNegativeConversion);
        const bool conversionOk =
            conversion.empty() || conversion == "bw" || conversion == "blackwhite" ||
            conversion == "bw-negative" || conversion == "colour" ||
            conversion == "color" || conversion == "colour-negative" ||
            conversion == "color-negative" || conversion == "off" ||
            conversion == "none" || conversion == "positive";
        const std::string mask = lowerAscii(options.scanFilmMask);
        const bool maskOk = mask == "auto" || mask == "automatic" ||
                            mask == "automatic-edge" || mask == "edge" ||
                            mask == "manual" || mask == "none" || mask == "off";
        if (!formatOk || !modeOk || !sourceOk || !filmOk || !conversionOk || !maskOk) {
            std::cerr << "FEHLER: Ungueltige Scan-Angabe (format=" << options.scanFormat
                      << ", mode=" << options.scanMode << ", source=" << options.scanSource
                      << ", film-type=" << options.scanFilmType
                      << ", negative-conversion=" << options.scanNegativeConversion
                      << ", film-mask-correction=" << options.scanFilmMask
                      << "). Der Scan wurde nicht gestartet.\n";
            printHelp(argv[0]);
            return kExitUsage;
        }
    }

    snapscan::Logger logger;
    logger.setVerbose(options.verbose);
    const std::string logPath = options.logPath.value_or(defaultLogPath());
    const bool logOk = logger.configureFile(logPath, options.verbose);
    if (!logOk) {
        std::cerr << "WARNUNG: Logdatei konnte nicht geöffnet werden: " << logPath << "\n";
    }
    logger.info("Diag", std::string("snapscan-diag ") + SNAPSCAN_DIAG_VERSION + " gestartet");
    std::cout << "Logdatei: " << logPath << "\n";
    SetConsoleCtrlHandler(&consoleCtrlHandler, TRUE);

    // --firmware-info braucht keinen Gerätezugriff.
    if (options.firmwareInfo) {
        const auto found = snapscan::FirmwareManager::findFirmware(
            options.firmwarePath, firmwareSearchDirs());
        if (!found.has_value()) {
            const std::string wanted =
                options.firmwarePath.value_or(snapscan::kExpectedFirmwareFileName);
            std::cerr << "FEHLER: Firmwaredatei nicht gefunden (gesucht: " << wanted
                      << "). Suche in: ";
            for (const std::string& dir : firmwareSearchDirs()) {
                std::cerr << dir << "; ";
            }
            std::cerr << "sowie ./firmware und Epson-Programmverzeichnissen.\n";
            logger.error("Diag", "Firmwaredatei nicht gefunden: " + wanted);
            const bool otherMode = options.list || options.info || options.driver ||
                                   options.open || options.inquiry || options.status ||
                                   options.test || options.firmwareStatus ||
                                   options.uploadFirmware || options.initialize ||
                                   options.lampStatus || options.waitReady || options.selfTest || options.scan;
            if (!otherMode) {
                return kExitNotFound;
            }
        } else {
            const auto info = snapscan::FirmwareManager::inspect(*found);
            printFirmwareInfo(info);
            logger.info("Diag", "Firmwareinfo Pfad=" + info.path + " Größe=" +
                                    std::to_string(info.fileSize) + " Payload=" +
                                    std::to_string(info.payloadLength) +
                                    " SHA256=" + info.sha256Hex);
            const bool otherMode = options.list || options.info || options.driver ||
                                   options.open || options.inquiry || options.status ||
                                   options.test || options.firmwareStatus ||
                                   options.uploadFirmware || options.initialize ||
                                   options.lampStatus || options.waitReady || options.selfTest || options.scan;
            if (!otherMode) {
                return info.structurallyValid ? kExitOk : kExitError;
            }
        }
    }

    auto transport = snapscan::createUsbscanTransport();
    transport->setLogger(&logger);
    transport->setTimeout(options.timeoutMs);
    std::cout << "Transport: " << transport->transportName() << "\n";

    const auto candidates = transport->enumerateDevices();
    if (!transport->getLastError().ok() && candidates.empty() && (options.list || options.info)) {
        std::cerr << "FEHLER: Geräteaufzählung fehlgeschlagen: "
                  << transport->getLastError().message << " (Win32=" << transport->getLastError().win32Error << ")\n";
        logger.error("Diag", "enumerateDevices: " + transport->getLastError().message);
        return kExitError;
    }

    int exitCode = kExitOk;
    if (options.list) {
        printDeviceList(candidates);
    }

    const bool enumerationOnly = (options.list || options.info || options.driver) &&
                                 !options.open && !options.inquiry && !options.status &&
                                 !options.test && !options.firmwareStatus &&
                                 !options.uploadFirmware && !options.initialize &&
                                 !options.lampStatus && !options.waitReady && !options.selfTest &&
                                 !options.scan && !options.transparencyInfo;
    if (enumerationOnly) {
        if (options.info || options.driver) {
            auto selected = selectSupported(candidates, options, exitCode, logger);
            if (!selected.has_value()) {
                // --info/--driver für das (einzige) gelistete Gerät zeigen, wenn vorhanden.
                if (!candidates.empty() && options.deviceSelector.has_value() == false &&
                    candidates.size() == 1 && exitCode == kExitAmbiguous) {
                    // selectSupported meldet Ambiguous nur bei >1 oder falschem Selektor;
                    // hier kein Fallback: ehrlich mit Exit-Code beenden.
                }
                if (exitCode == kExitNotFound && !candidates.empty()) {
                    // Gerät ist vorhanden, aber nicht unterstützt: Info/Treiber dennoch anzeigen.
                    if (options.info) printInfo(candidates.front());
                    if (options.driver) printDriverInfo(candidates.front());
                    return kExitOk;
                }
                return exitCode;
            }
            if (options.info) printInfo(candidates[*selected]);
            if (options.driver) printDriverInfo(candidates[*selected]);
        }
        return kExitOk;
    }

    // Alle folgenden Modi öffnen das Gerät: nur eindeutig identifizierte,
    // unterstützte Scanner sind zulässig.
    auto selected = selectSupported(candidates, options, exitCode, logger);
    if (!selected.has_value()) {
        return exitCode;
    }
    if (options.info) {
        printInfo(candidates[*selected]);
    }
    if (options.driver) {
        printDriverInfo(candidates[*selected]);
    }

    const snapscan::TransportResult openResult = transport->open(candidates[*selected]);
    if (!openResult.ok()) {
        std::cerr << "FEHLER: Gerät konnte nicht geöffnet werden: " << openResult.error.message
                  << " (" << snapscan::transportStatusName(openResult.error.status)
                  << ", Win32=" << openResult.error.win32Error << ")\n";
        logger.error("Diag", "open fehlgeschlagen: " + openResult.error.message);
        return openResult.error.status == snapscan::TransportStatus::AccessDenied ? kExitAccessDenied : kExitError;
    }
    logger.info("Diag", "Gerät geöffnet: " + candidates[*selected].deviceInstanceId);
    if (options.verbose || options.open) {
        printInfo(transport->getDeviceInfo());
    }

    snapscan::SnapScanProtocol protocol(*transport, &logger);
    int result = kExitOk;

    if (options.status && result == kExitOk) {
        const auto ready = protocol.waitReady(options.timeoutMs);
        if (!ready.ok()) {
            printProtocolError("TEST UNIT READY (waitReady)", ready.error, logger);
            result = kExitError;
        } else {
            std::cout << "Status: Scanner bereit (TEST UNIT READY erfolgreich).\n";
            result = runInquirySteps(protocol, logger);
        }
        if (protocol.lastSense().valid) {
            const auto& sense = protocol.lastSense();
            std::cout << "  Letzte Sense-Daten: key=0x" << std::hex << static_cast<int>(sense.senseKey)
                      << " ASC/ASCQ=0x" << static_cast<int>(sense.additionalSenseCode)
                      << "/0x" << static_cast<int>(sense.additionalSenseQualifier) << std::dec
                      << " ASI1=" << static_cast<int>(sense.additionalSenseInfo1)
                      << " ASI2=" << static_cast<int>(sense.additionalSenseInfo2) << "\n";
        }
    }

    if (options.inquiry && result == kExitOk) {
        result = runInquirySteps(protocol, logger);
    }

    if (options.transparencyInfo && result == kExitOk) {
        result = runTransparencyInfo(protocol, logger);
    }

    // --- Etappe 3: Firmware / Initialisierung / Bereitschaft ---
    {
        snapscan::ScannerInitializer initializer(*transport, protocol, &logger);

        if (options.firmwareStatus && result == kExitOk) {
            const auto fw = initializer.firmwareStatus();
            if (!fw.ok) {
                printProtocolError("FIRMWARE STATUS", fw.error, logger);
                result = kExitError;
            } else {
                std::cout << "Firmwarezustand: " << fw.message << "\n"
                          << "  Zustand: " << snapscan::scannerStateName(fw.state) << "\n";
                if (fw.hasInquiry) {
                    printInquiryBrief(fw.inquiry);
                }
            }
        }

        if (options.lampStatus && result == kExitOk) {
            const auto lamp = initializer.lampStatus();
            std::cout << "Lampen-/Bereitschaftsstatus (einmalige TUR-Abfrage):\n"
                      << "  bereit (TUR OK)   : " << (lamp.ready ? "ja" : "nein") << "\n"
                      << "  aufwärmend        : " << (lamp.warmingUp ? "ja" : "nein") << "\n"
                      << "  Status bekannt    : " << (lamp.known ? "ja" : "nein") << "\n"
                      << "  Meldung           : " << lamp.message << "\n";
            if (lamp.sense.valid) {
                std::cout << "  Sense: key=0x" << std::hex
                          << static_cast<int>(lamp.sense.senseKey) << " ASC/ASCQ=0x"
                          << static_cast<int>(lamp.sense.additionalSenseCode) << "/0x"
                          << static_cast<int>(lamp.sense.additionalSenseQualifier) << std::dec
                          << " ASI1=" << static_cast<int>(lamp.sense.additionalSenseInfo1)
                          << " ASI2=" << static_cast<int>(lamp.sense.additionalSenseInfo2)
                          << "\n";
            }
            logger.info("Diag", "Lampenstatus ready=" + std::string(lamp.ready ? "ja" : "nein") +
                                    " warming=" + std::string(lamp.warmingUp ? "ja" : "nein") +
                                    " " + lamp.message);
            result = lamp.ready ? kExitOk : kExitError;
        }

        if (options.waitReady && result == kExitOk) {
            const auto waited = initializer.waitForReady(options.timeoutMs);
            std::cout << "Bereitschaft: " << waited.message << "\n"
                      << "  Zustand: " << snapscan::scannerStateName(waited.state) << "\n";
            if (!waited.ok) {
                printProtocolError("WAIT READY", waited.error, logger);
                result = kExitError;
            }
        }

        const bool wantInitialize =
            options.initialize || options.uploadFirmware || options.selfTest || options.scan;
        if (wantInitialize && result == kExitOk) {
            snapscan::InitializationOptions initOptions;
            initOptions.firmwarePath = options.firmwarePath;
            initOptions.firmwareSearchDirectories = firmwareSearchDirs();
            // Upload nur bei ausdrücklicher Freigabe: --upload-firmware
            // oder das dokumentierte --initialize. --self-test allein lädt
            // keine Firmware hoch.
            initOptions.allowFirmwareUpload =
                options.uploadFirmware || options.initialize || options.scan;
            initOptions.requireFirmwareReferenceMatch = true;
            initOptions.timeoutMilliseconds = options.timeoutMs;
            initOptions.cancelFlag = &g_cancelRequested;
            int lastPercent = -1;
            initOptions.progress = [&lastPercent](std::size_t sent, std::size_t total) {
                if (total == 0) {
                    return true;
                }
                const int percent = static_cast<int>(sent * 100 / total);
                if (sent == 0 || percent >= lastPercent + 10 || sent == total) {
                    std::cout << "  Firmware-Upload: " << sent << "/" << total << " Byte ("
                              << percent << "%)\n";
                    lastPercent = percent;
                }
                return !g_cancelRequested.load();
            };
            if (options.selfTest && !initOptions.allowFirmwareUpload) {
                std::cout << "Selbsttest: bestätigte Initialisierung ohne Firmware-Upload\n";
            }
            const auto init = initializer.initialize(initOptions);
            std::cout << "Initialisierung: " << init.message << "\n"
                      << "  Zustand: " << snapscan::scannerStateName(init.state)
                      << "  Dauer: " << static_cast<long long>(init.elapsedMilliseconds)
                      << " ms\n"
                      << "  Firmware hochgeladen: " << (init.firmwareUploaded ? "ja" : "nein")
                      << (init.firmwareResponseMissing ? " (keine Abschlussantwort, SANE-Verhalten)" : "")
                      << (init.transportReopened ? " (Transport nach Upload neu geöffnet)" : "")
                      << "\n";
            if (init.hasFirmwareInfo) {
                printFirmwareInfo(init.firmware);
            }
            if (init.hasInquiry) {
                printInquiryBrief(init.inquiry);
            }
            if (!init.ok) {
                if (init.state == snapscan::ScannerState::FirmwareRequired) {
                    std::cerr << "HINWEIS: " << init.message << "\n";
                    logger.warn("Diag", init.message);
                } else {
                    printProtocolError("INITIALIZE", init.error, logger);
                }
                result = kExitError;
            } else if (options.selfTest) {
                std::cout << "Testergebnis: PASS (Selbsttest/Initialisierung, kein Scan)\n";
            }
        }
    }

    if (options.scan && result == kExitOk) {
        result = runScanMode(options, *transport, protocol, logger);
    }

    if (options.test && result == kExitOk) {
        std::cout << "Testfolge (zustandsneutral, kein Scan, kein Firmware-Download):\n";
        const auto ready = protocol.waitReady(options.timeoutMs);
        if (!ready.ok()) {
            printProtocolError("TEST UNIT READY", ready.error, logger);
            result = kExitError;
        } else {
            std::cout << "  [1/4] TEST UNIT READY via waitReady: OK\n";
            result = runInquirySteps(protocol, logger);
            if (result == kExitOk) {
                std::cout << "  [2/4] INQUIRY: OK (siehe oben)\n";
                const auto sense = protocol.requestSense();
                if (!sense.ok()) {
                    std::cout << "  [3/4] REQUEST SENSE: kein gültiger Sense-Block ("
                              << snapscan::SnapScanProtocol::protocolStatusName(sense.error.status)
                              << ", " << sense.error.message << ") - Hinweis, kein harter Fehler\n";
                    logger.warn("Diag", "REQUEST SENSE ohne gültige Daten: " + sense.error.message);
                } else {
                    std::cout << "  [3/4] REQUEST SENSE: key=0x" << std::hex
                              << static_cast<int>(sense.data.senseKey) << " ASC/ASCQ=0x"
                              << static_cast<int>(sense.data.additionalSenseCode) << "/0x"
                              << static_cast<int>(sense.data.additionalSenseQualifier) << std::dec
                              << " ASI1=" << static_cast<int>(sense.data.additionalSenseInfo1)
                              << " ASI2=" << static_cast<int>(sense.data.additionalSenseInfo2) << "\n";
                }
                const auto readyAgain = protocol.testUnitReady();
                if (!readyAgain.ok()) {
                    printProtocolError("TEST UNIT READY (Abschluss)", readyAgain.error, logger);
                    result = kExitError;
                } else {
                    std::cout << "  [4/4] TEST UNIT READY (Abschluss): OK\n";
                    std::cout << "Testergebnis: PASS (Transport + zustandsneutrales Protokoll)\n";
                }
            }
        }
    }

    transport->close();
    logger.info("Diag", result == kExitOk ? "Erfolgreich beendet" : "Mit Fehler beendet");
    return result;
}
