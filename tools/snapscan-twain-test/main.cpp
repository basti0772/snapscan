// snapscan-twain-test (Etappe 7b): reiner TWAIN-Client ueber den
// DSM (DSM_Entry aus twain_32.dll bzw. twain_64.dll). Keine direkte
// Engine-/USB-/Firmware-Nutzung. Die simulierte Datenquelle ist nur
// aktiv, wenn SNAPSCAN_TWAIN_BACKEND=SIMULATED in der Umgebung der
// Datenquelle (gleicher Prozess hier) gesetzt ist.
//
// Verwendung:
//   --list
//   --info                  (erste Datenquelle oeffnen, Caps anzeigen)
//   --scan [--dpi 300] [--mode rgb|gray|bw] [--depth 8|16]
//          [--mech memory|native|file] [--width-mm 50] [--height-mm 50]
//          [--output datei.bmp|datei.raw] [--timeout-ms 180000]
//          [--show-ui]
//
// Rueckgabecodes: 0 Erfolg, 1 TWAIN-Fehler, 2 DSM nicht gefunden,
// 3 ungueltige Argumente, 4 Zeitueberschreitung.

#include <windows.h>

// twain.h verlangt windef.h zuerst (FAR/HANDLE ueber windows.h).
#include "twain.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

DSMENTRYPROC g_dsmEntry = nullptr;
TW_IDENTITY g_appIdentity{};
TW_IDENTITY g_destIdentity{};
HMODULE g_dsmModule = nullptr;

// DSM_Entry(origin=Anwendung, dest=Quelle, DG, DAT, MSG, Daten).
// g_destIdentity wird vor quellspezifischen Aufrufen gesetzt
// (OPENDS liefert die vergebene DS-Id zurueck).
TW_UINT16 dsmRaw(pTW_IDENTITY dest, TW_UINT32 dg, TW_UINT16 dat, TW_UINT16 msg, TW_MEMREF data) {
    return g_dsmEntry(&g_appIdentity, dest, dg, dat, msg, data);
}
TW_UINT16 dsmCall(TW_UINT32 dg, TW_UINT16 dat, TW_UINT16 msg, TW_MEMREF data) {
    return dsmRaw(&g_destIdentity, dg, dat, msg, data);
}

// DSM oeffnen/schliessen (DG_CONTROL/DAT_PARENT), wie im offiziellen
// Sample (Twain_App_sample01). Ohne OPENDSM liefert der DSM keine
// Datenquellenliste. Als Elternfenster dient der Konsolen-Handle oder
// ersatzweise ein verstecktes Message-only-Fenster (der DSM darf ein
// NULL-Elternfenster abweisen).
HWND g_parentWindow = nullptr;

HWND parentWindow() {
    if (g_parentWindow != nullptr) {
        return g_parentWindow;
    }
    g_parentWindow = ::GetConsoleWindow();
    if (g_parentWindow == nullptr) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = ::DefWindowProcW;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.lpszClassName = L"SnapScanTwainTestParent";
        ::RegisterClassW(&wc);
        g_parentWindow = ::CreateWindowExW(0, wc.lpszClassName, L"snapscan-twain-test", 0,
                                           0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    }
    return g_parentWindow;
}

bool openDsm() {
    HWND parent = parentWindow();
    std::cout << "Parent-HWND=" << parent << "\n";
    const TW_UINT16 rc =
        dsmRaw(nullptr, DG_CONTROL, DAT_PARENT, MSG_OPENDSM, reinterpret_cast<TW_MEMREF>(&parent));
    std::cout << "OPENDSM rc=" << rc << "\n";
    if (rc != TWRC_SUCCESS) {
        TW_STATUS status{};
        if (dsmRaw(nullptr, DG_CONTROL, DAT_STATUS, MSG_GET, &status) == TWRC_SUCCESS) {
            std::cout << "  TWCC=" << status.ConditionCode << "\n";
        }
    }
    return rc == TWRC_SUCCESS;
}
void closeDsm() {
    HWND parent = parentWindow();
    const TW_UINT16 rc =
        dsmRaw(nullptr, DG_CONTROL, DAT_PARENT, MSG_CLOSEDSM, reinterpret_cast<TW_MEMREF>(&parent));
    std::cout << "CLOSEDSM rc=" << rc << "\n";
}

void printStatus(const char* context) {
    TW_STATUS status{};
    const TW_UINT16 rc = dsmCall(DG_CONTROL, DAT_STATUS, MSG_GET, &status);
    if (rc == TWRC_SUCCESS) {
        std::cout << "  TWCC=" << status.ConditionCode << "(" << context << ")\n";
    }
}

bool loadDsm() {
    std::filesystem::path candidates[4];
    std::wstring overridePath;
    DWORD len = ::GetEnvironmentVariableW(L"SNAPSCAN_DSM_PATH", nullptr, 0);
    if (len > 0) {
        std::vector<wchar_t> buffer(len + 1, L'\0');
        ::GetEnvironmentVariableW(L"SNAPSCAN_DSM_PATH", buffer.data(), len + 1);
        candidates[0] = buffer.data();
    }
    wchar_t windowsDir[MAX_PATH] = {};
    ::GetWindowsDirectoryW(windowsDir, MAX_PATH);
#if defined(_WIN64)
    candidates[1] = std::filesystem::path(windowsDir) / "System32" / "twain_64.dll";
    candidates[2] = std::filesystem::path(windowsDir) / "SysWOW64" / "twain_64.dll";
#else
    candidates[1] = std::filesystem::path(windowsDir) / "SysWOW64" / "twain_32.dll";
    candidates[2] = std::filesystem::path(windowsDir) / "System32" / "twain_32.dll";
#endif
    candidates[3] = std::filesystem::path(windowsDir) / "twain_32.dll";

    for (const auto& candidate : candidates) {
        if (candidate.empty() || !std::filesystem::exists(candidate)) {
            continue;
        }
        g_dsmModule = ::LoadLibraryW(candidate.c_str());
        if (g_dsmModule != nullptr) {
            FARPROC proc = ::GetProcAddress(g_dsmModule, "DSM_Entry");
            if (proc != nullptr) {
                g_dsmEntry = reinterpret_cast<DSMENTRYPROC>(proc);
                std::cout << "DSM: " << candidate.string() << "\n";
                return true;
            }
            ::FreeLibrary(g_dsmModule);
            g_dsmModule = nullptr;
        }
    }
    std::cout << "DSM nicht gefunden (twain_32.dll/twain_64.dll). "
                 "SNAPSCAN_DSM_PATH kann auf ein gebautes TWAINDSM zeigen.\n";
    return false;
}

void fillAppIdentity() {
    std::memset(&g_appIdentity, 0, sizeof(g_appIdentity));
    g_appIdentity.Id = 0;
    g_appIdentity.Version.MajorNum = 2;
    g_appIdentity.Version.MinorNum = 4;
    g_appIdentity.Version.Language = TWLG_ENGLISH_USA;
    g_appIdentity.Version.Country = TWCY_USA;
    std::strncpy(g_appIdentity.Version.Info, "SnapScan TWAIN Testclient", sizeof(g_appIdentity.Version.Info) - 1);
    g_appIdentity.ProtocolMajor = 2;
    g_appIdentity.ProtocolMinor = 4;
    g_appIdentity.SupportedGroups = DG_CONTROL | DG_IMAGE;
    std::strncpy(g_appIdentity.Manufacturer, "SnapScan-Windows", sizeof(g_appIdentity.Manufacturer) - 1);
    std::strncpy(g_appIdentity.ProductFamily, "Testclient", sizeof(g_appIdentity.ProductFamily) - 1);
    std::strncpy(g_appIdentity.ProductName, "snapscan-twain-test", sizeof(g_appIdentity.ProductName) - 1);
}

// ---- Container-Helfer (App-Seite, unabhaengig vom DS-Code) ----

HGLOBAL makeContainer(const std::vector<std::uint8_t>& bytes) {
    HGLOBAL handle = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes.empty() ? 1 : bytes.size());
    if (handle == nullptr) {
        return nullptr;
    }
    void* p = ::GlobalLock(handle);
    if (p != nullptr && !bytes.empty()) {
        std::memcpy(p, bytes.data(), bytes.size());
    }
    ::GlobalUnlock(handle);
    return handle;
}

void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
}

TW_FIX32 makeFix32(double value) {
    TW_FIX32 result{};
    const double scaled = std::round(value * 65536.0);
    if (scaled >= 0.0) {
        result.Whole = static_cast<TW_INT16>(scaled / 65536.0);
        result.Frac = static_cast<TW_UINT16>(static_cast<std::uint32_t>(scaled) -
                                             static_cast<std::uint32_t>(result.Whole) * 65536U);
    } else {
        const double magnitude = -scaled;
        const auto whole = static_cast<std::uint32_t>(magnitude / 65536.0);
        const auto frac = static_cast<std::uint32_t>(magnitude) - whole * 65536U;
        result.Whole = static_cast<TW_INT16>(-static_cast<std::int32_t>(whole));
        result.Frac = static_cast<TW_UINT16>(frac);
        if (frac != 0) {
            result.Whole = static_cast<TW_INT16>(result.Whole - 1);
            result.Frac = static_cast<TW_UINT16>(65536U - frac);
        }
    }
    return result;
}

bool setCapU16(TW_UINT16 cap, TW_UINT16 value, const char* name) {
    std::vector<std::uint8_t> bytes;
    appendU16(bytes, TWTY_UINT16);
    appendU16(bytes, value);
    TW_CAPABILITY capability{};
    capability.Cap = cap;
    capability.ConType = TWON_ONEVALUE;
    capability.hContainer = makeContainer(bytes);
    const TW_UINT16 rc = dsmCall(DG_CONTROL, DAT_CAPABILITY, MSG_SET, &capability);
    if (capability.hContainer != nullptr) {
        ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
    }
    std::cout << "  SET " << name << " -> rc=" << rc << "\n";
    if (rc != TWRC_SUCCESS) {
        printStatus("SET");
    }
    return rc == TWRC_SUCCESS;
}

bool setCapFix32(TW_UINT16 cap, double value, const char* name) {
    std::vector<std::uint8_t> bytes;
    appendU16(bytes, TWTY_FIX32);
    const TW_FIX32 fix = makeFix32(value);
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&fix);
    bytes.insert(bytes.end(), raw, raw + sizeof(fix));
    TW_CAPABILITY capability{};
    capability.Cap = cap;
    capability.ConType = TWON_ONEVALUE;
    capability.hContainer = makeContainer(bytes);
    const TW_UINT16 rc = dsmCall(DG_CONTROL, DAT_CAPABILITY, MSG_SET, &capability);
    if (capability.hContainer != nullptr) {
        ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
    }
    std::cout << "  SET " << name << " -> rc=" << rc << "\n";
    if (rc != TWRC_SUCCESS) {
        printStatus("SET");
    }
    return rc == TWRC_SUCCESS;
}

bool listSources(std::vector<TW_IDENTITY>& out) {
    TW_IDENTITY source{};
    TW_UINT16 rc = dsmRaw(nullptr, DG_CONTROL, DAT_IDENTITY, MSG_GETFIRST, &source);
    while (rc == TWRC_SUCCESS) {
        out.push_back(source);
        std::cout << "  DS: " << source.ProductName << " | " << source.ProductFamily
                  << " | Id=" << source.Id << "\n";
        std::memset(&source, 0, sizeof(source));
        rc = dsmRaw(nullptr, DG_CONTROL, DAT_IDENTITY, MSG_GETNEXT, &source);
    }
    return !out.empty();
}

bool openSource(TW_IDENTITY& source) {
    // Sample-konform (Twain_App_sample01): dest=0, Daten=Identitaet der
    // zu oeffnenden Quelle (dieselbe Struktur, die GETFIRST lieferte).
    // Ein separates dest-Objekt mit abweichender Id lehnt der
    // System-DSM mit TWCC_SEQERROR ab (Live-Befund 2026-12-14).
    g_destIdentity = source;
    const TW_UINT16 rc =
        dsmRaw(nullptr, DG_CONTROL, DAT_IDENTITY, MSG_OPENDS, &g_destIdentity);
    source = g_destIdentity;
    std::cout << "OPENDS " << source.ProductName << " -> rc=" << rc << "\n";
    if (rc != TWRC_SUCCESS) {
        printStatus("OPENDS");
    }
    return rc == TWRC_SUCCESS;
}

void closeSource(TW_IDENTITY& source) {
    g_destIdentity = source;
    TW_USERINTERFACE ui{};
    dsmCall(DG_CONTROL, DAT_USERINTERFACE, MSG_DISABLEDS, &ui);
    // Wie OPENDS im Sample: dest=0, Daten=Identitaet.
    dsmRaw(nullptr, DG_CONTROL, DAT_IDENTITY, MSG_CLOSEDS, &g_destIdentity);
}

bool writeAll(const std::filesystem::path& path, const void* data, std::size_t size) {
    FILE* file = nullptr;
    if (fopen_s(&file, path.string().c_str(), "wb") != 0 || file == nullptr) {
        return false;
    }
    const std::size_t written = std::fwrite(data, 1, size, file);
    std::fclose(file);
    return written == size;
}

bool writeDibFile(const std::filesystem::path& path, HGLOBAL dib) {
    void* p = ::GlobalLock(dib);
    if (p == nullptr) {
        return false;
    }
    const std::size_t dibSize = ::GlobalSize(dib);
    const auto* header = static_cast<const BITMAPINFOHEADER*>(p);
    BITMAPFILEHEADER fileHeader{};
    fileHeader.bfType = 0x4D42; // BM
    fileHeader.bfSize = static_cast<DWORD>(sizeof(fileHeader) + dibSize);
    const std::uint32_t paletteEntries =
        header->biBitCount <= 8
            ? (std::uint32_t{1u} << static_cast<std::uint32_t>(header->biBitCount))
            : 0u;
    fileHeader.bfOffBits = static_cast<DWORD>(sizeof(fileHeader) + header->biSize +
                                              paletteEntries * sizeof(RGBQUAD));
    FILE* file = nullptr;
    bool ok = fopen_s(&file, path.string().c_str(), "wb") == 0 && file != nullptr;
    if (ok) {
        ok = std::fwrite(&fileHeader, sizeof(fileHeader), 1, file) == 1 &&
             std::fwrite(p, 1, dibSize, file) == dibSize;
        std::fclose(file);
    }
    ::GlobalUnlock(dib);
    return ok;
}

struct Options {
    std::string command = "list";
    std::uint32_t dpi = 300;
    std::string mode = "rgb";
    std::uint32_t depth = 8;
    std::string mech = "memory";
    double widthMm = 50.0;
    double heightMm = 50.0;
    std::string output = "twain-scan.raw";
    std::uint32_t timeoutMs = 180000;
    bool showUi = false;
};

bool parseOptions(int argc, char** argv, Options& options) {
    auto nextValue = [&](int& index, const char* name) -> std::string {
        if (index + 1 >= argc) {
            std::cout << "Fehlender Wert fuer " << name << "\n";
            return "";
        }
        return argv[++index];
    };
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--list" || arg == "--info" || arg == "--scan") {
            options.command = arg.substr(2);
        } else if (arg == "--show-ui") {
            options.showUi = true;
        } else if (arg == "--dpi") {
            const std::string v = nextValue(i, "--dpi");
            if (v.empty()) return false;
            options.dpi = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
        } else if (arg == "--mode") {
            options.mode = nextValue(i, "--mode");
            if (options.mode.empty()) return false;
        } else if (arg == "--depth") {
            const std::string v = nextValue(i, "--depth");
            if (v.empty()) return false;
            options.depth = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
        } else if (arg == "--mech") {
            options.mech = nextValue(i, "--mech");
            if (options.mech.empty()) return false;
        } else if (arg == "--width-mm") {
            const std::string v = nextValue(i, "--width-mm");
            if (v.empty()) return false;
            options.widthMm = std::strtod(v.c_str(), nullptr);
        } else if (arg == "--height-mm") {
            const std::string v = nextValue(i, "--height-mm");
            if (v.empty()) return false;
            options.heightMm = std::strtod(v.c_str(), nullptr);
        } else if (arg == "--output") {
            options.output = nextValue(i, "--output");
            if (options.output.empty()) return false;
        } else if (arg == "--timeout-ms") {
            const std::string v = nextValue(i, "--timeout-ms");
            if (v.empty()) return false;
            options.timeoutMs = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "snapscan-twain-test [--list|--info|--scan] [--dpi N] [--mode rgb|gray|bw]\n"
                         "  [--depth 8|16] [--mech memory|native|file] [--width-mm X] [--height-mm Y]\n"
                         "  [--output DATEI] [--timeout-ms N] [--show-ui]\n";
            return false;
        } else {
            std::cout << "Unbekanntes Argument: " << arg << "\n";
            return false;
        }
    }
    return true;
}

int runInfo() {
    std::vector<TW_IDENTITY> sources;
    if (!listSources(sources)) {
        std::cout << "Keine TWAIN-Datenquelle gefunden.\n";
        return 1;
    }
    TW_IDENTITY source = sources.front();
    if (!openSource(source)) {
        return 1;
    }
    const TW_UINT16 caps[] = {CAP_SUPPORTEDCAPS, ICAP_PIXELTYPE, ICAP_XRESOLUTION,
                              ICAP_BITDEPTH, ICAP_XFERMECH, CAP_DEVICEONLINE, CAP_FEEDERENABLED};
    for (TW_UINT16 cap : caps) {
        TW_CAPABILITY capability{};
        capability.Cap = cap;
        capability.ConType = TWON_ONEVALUE;
        capability.hContainer = nullptr;
        const TW_UINT16 rc = dsmCall(DG_CONTROL, DAT_CAPABILITY, MSG_GETCURRENT, &capability);
        std::cout << "  CAP 0x" << std::hex << cap << std::dec << " GETCURRENT rc=" << rc;
        if (capability.hContainer != nullptr) {
            ::GlobalFree(static_cast<HGLOBAL>(capability.hContainer));
        }
        std::cout << "\n";
        if (rc != TWRC_SUCCESS) {
            printStatus("GETCURRENT");
        }
    }
    closeSource(source);
    return 0;
}

int runScan(const Options& options) {
    std::vector<TW_IDENTITY> sources;
    if (!listSources(sources)) {
        std::cout << "Keine TWAIN-Datenquelle gefunden.\n";
        return 1;
    }
    TW_IDENTITY source = sources.front();
    for (const auto& candidate : sources) {
        if (std::strstr(candidate.ProductName, "2480") != nullptr ||
            std::strstr(candidate.ProductFamily, "2480") != nullptr) {
            source = candidate;
            break;
        }
    }
    if (!openSource(source)) {
        return 1;
    }

    TW_UINT16 pixelType = TWPT_RGB;
    if (options.mode == "gray") {
        pixelType = TWPT_GRAY;
    } else if (options.mode == "bw") {
        pixelType = TWPT_BW;
    } else if (options.mode != "rgb") {
        std::cout << "Unbekannter Modus: " << options.mode << "\n";
        closeSource(source);
        return 3;
    }
    TW_UINT16 mech = TWSX_MEMORY;
    if (options.mech == "native") {
        mech = TWSX_NATIVE;
    } else if (options.mech == "file") {
        mech = TWSX_FILE;
    } else if (options.mech != "memory") {
        std::cout << "Unbekannter Mechanismus: " << options.mech << "\n";
        closeSource(source);
        return 3;
    }

    setCapU16(ICAP_PIXELTYPE, pixelType, "ICAP_PIXELTYPE");
    setCapU16(ICAP_XFERMECH, mech, "ICAP_XFERMECH");
    const TW_UINT16 depth = pixelType == TWPT_BW ? 1 : static_cast<TW_UINT16>(options.depth);
    setCapU16(ICAP_BITDEPTH, depth, "ICAP_BITDEPTH");
    setCapFix32(ICAP_XRESOLUTION, options.dpi, "ICAP_XRESOLUTION");
    setCapFix32(ICAP_YRESOLUTION, options.dpi, "ICAP_YRESOLUTION");

    // Scanrahmen in Zoll (Einheiten-Default der DS ist Zoll).
    const double leftInch = 0.0;
    const double topInch = 0.0;
    TW_IMAGELAYOUT layout{};
    layout.Frame.Left = makeFix32(leftInch);
    layout.Frame.Top = makeFix32(topInch);
    layout.Frame.Right = makeFix32(leftInch + options.widthMm / 25.4);
    layout.Frame.Bottom = makeFix32(topInch + options.heightMm / 25.4);
    TW_UINT16 rc = dsmCall(DG_IMAGE, DAT_IMAGELAYOUT, MSG_SET, &layout);
    std::cout << "SET IMAGELAYOUT rc=" << rc << "\n";
    if (rc != TWRC_SUCCESS) {
        printStatus("IMAGELAYOUT");
        closeSource(source);
        return 1;
    }

    if (mech == TWSX_FILE) {
        TW_SETUPFILEXFER setup{};
        std::strncpy(setup.FileName, options.output.c_str(), sizeof(setup.FileName) - 1);
        setup.Format = TWFF_BMP;
        rc = dsmCall(DG_CONTROL, DAT_SETUPFILEXFER, MSG_SET, &setup);
        std::cout << "SET SETUPFILEXFER rc=" << rc << "\n";
        if (rc != TWRC_SUCCESS) {
            printStatus("SETUPFILEXFER");
            closeSource(source);
            return 1;
        }
    }

    TW_USERINTERFACE ui{};
    ui.ShowUI = options.showUi ? TRUE : FALSE;
    ui.ModalUI = FALSE;
    ui.hParent = ::GetConsoleWindow();
    rc = dsmCall(DG_CONTROL, DAT_USERINTERFACE, MSG_ENABLEDS, &ui);
    std::cout << "ENABLEDS rc=" << rc << "\n";
    if (rc != TWRC_SUCCESS) {
        printStatus("ENABLEDS");
        closeSource(source);
        return 1;
    }

    // Auf Transferbereit warten (ohne UI: Poll auf PENDINGXFERS +
    // PROCESSEVENT; mit UI hat ENABLEDS bereits blockiert).
    const ULONGLONG deadline = ::GetTickCount64() + options.timeoutMs;
    TW_PENDINGXFERS pending{};
    bool ready = false;
    while (::GetTickCount64() < deadline) {
        // Windows: TW_EVENT.pEvent muss auf eine gueltige MSG zeigen;
        // der System-DSM dereferenziert sie (sonst Absturz in
        // twain_32.dll, Live-Befund 2026-12-14, Eventlog 1000).
        MSG windowsMessage{};
        TW_EVENT event{};
        event.pEvent = &windowsMessage;
        rc = dsmCall(DG_CONTROL, DAT_EVENT, MSG_PROCESSEVENT, &event);
        if (rc == TWRC_DSEVENT && event.TWMessage == MSG_XFERREADY) {
            ready = true;
            break;
        }
        rc = dsmCall(DG_CONTROL, DAT_PENDINGXFERS, MSG_GET, &pending);
        if (rc == TWRC_SUCCESS && pending.Count > 0) {
            ready = true;
            break;
        }
        ::Sleep(50);
    }
    if (!ready) {
        std::cout << "Timeout: kein Bild bereit.\n";
        printStatus("PENDINGXFERS");
        closeSource(source);
        return 4;
    }

    TW_IMAGEINFO info{};
    rc = dsmCall(DG_IMAGE, DAT_IMAGEINFO, MSG_GET, &info);
    std::cout << "IMAGEINFO rc=" << rc << " " << info.ImageWidth << "x" << info.ImageLength
              << " samples=" << info.SamplesPerPixel << " bpp=" << info.BitsPerPixel
              << " type=" << info.PixelType << "\n";

    std::uint64_t transferred = 0;
    int exitCode = 0;
    if (mech == TWSX_NATIVE) {
        TW_MEMREF dib = nullptr;
        rc = dsmCall(DG_IMAGE, DAT_IMAGENATIVEXFER, MSG_GET, &dib);
        std::cout << "IMAGENATIVEXFER rc=" << rc << "\n";
        if (rc == TWRC_XFERDONE && dib != nullptr) {
            transferred = ::GlobalSize(static_cast<HGLOBAL>(dib));
            if (options.output.size() >= 4 &&
                options.output.substr(options.output.size() - 4) == ".bmp") {
                writeDibFile(options.output, static_cast<HGLOBAL>(dib));
            } else {
                void* p = ::GlobalLock(static_cast<HGLOBAL>(dib));
                if (p != nullptr) {
                    writeAll(options.output, p, static_cast<std::size_t>(transferred));
                }
                ::GlobalUnlock(static_cast<HGLOBAL>(dib));
            }
            ::GlobalFree(static_cast<HGLOBAL>(dib));
        } else {
            printStatus("NATIVE");
            exitCode = 1;
        }
    } else if (mech == TWSX_FILE) {
        rc = dsmCall(DG_IMAGE, DAT_IMAGEFILEXFER, MSG_GET, nullptr);
        std::cout << "IMAGEFILEXFER rc=" << rc << "\n";
        if (rc != TWRC_XFERDONE) {
            printStatus("FILE");
            exitCode = 1;
        } else {
            std::error_code ec;
            transferred = std::filesystem::file_size(options.output, ec);
        }
    } else {
        TW_SETUPMEMXFER setup{};
        rc = dsmCall(DG_CONTROL, DAT_SETUPMEMXFER, MSG_GET, &setup);
        std::cout << "SETUPMEMXFER rc=" << rc << " preferred=" << setup.Preferred << "\n";
        FILE* rawFile = nullptr;
        const bool toRaw = options.output.find(".raw") != std::string::npos ||
                           options.output.find(".bin") != std::string::npos;
        if (toRaw && fopen_s(&rawFile, options.output.c_str(), "wb") != 0) {
            rawFile = nullptr;
        }
        std::vector<std::uint8_t> collected;
        const std::size_t bufferSize = std::max<std::uint32_t>(setup.Preferred, 4096);
        bool done = false;
        for (int guard = 0; guard < 100000 && !done; ++guard) {
            HGLOBAL buffer = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bufferSize);
            TW_IMAGEMEMXFER xfer{};
            xfer.Compression = TWCP_NONE;
            xfer.Memory.Length = static_cast<TW_UINT32>(bufferSize);
            xfer.Memory.TheMem = buffer;
            xfer.Memory.Flags = 0;
            rc = dsmCall(DG_IMAGE, DAT_IMAGEMEMXFER, MSG_GET, &xfer);
            if (rc == TWRC_FAILURE) {
                printStatus("MEMXFER");
                exitCode = 1;
                ::GlobalFree(buffer);
                break;
            }
            void* p = ::GlobalLock(buffer);
            if (p != nullptr && xfer.BytesWritten > 0) {
                if (rawFile != nullptr) {
                    std::fwrite(p, 1, xfer.BytesWritten, rawFile);
                } else {
                    const auto* bytes = static_cast<const std::uint8_t*>(p);
                    collected.insert(collected.end(), bytes, bytes + xfer.BytesWritten);
                }
                transferred += xfer.BytesWritten;
            }
            ::GlobalUnlock(buffer);
            ::GlobalFree(buffer);
            done = rc == TWRC_XFERDONE;
        }
        if (rawFile != nullptr) {
            std::fclose(rawFile);
        } else if (!collected.empty()) {
            writeAll(options.output, collected.data(), collected.size());
        }
    }

    TW_PENDINGXFERS endXfer{};
    dsmCall(DG_CONTROL, DAT_PENDINGXFERS, MSG_ENDXFER, &endXfer);
    closeSource(source);
    std::cout << "Transferiert: " << transferred << " Bytes -> " << options.output << "\n";
    return exitCode;
}

} // namespace

int main(int argc, char** argv) {
    std::cout << std::unitbuf; // Diagnosen auch bei Absturz sichtbar
    Options options;
    if (!parseOptions(argc, argv, options)) {
        return options.command.empty() ? 3 : 0;
    }
    fillAppIdentity();
    if (!loadDsm()) {
        return 2;
    }
    if (!openDsm()) {
        if (g_dsmModule != nullptr) {
            ::FreeLibrary(g_dsmModule);
        }
        return 1;
    }
    int result = 1;
    if (options.command == "list") {
        std::vector<TW_IDENTITY> sources;
        result = listSources(sources) ? 0 : 1;
    } else if (options.command == "info") {
        result = runInfo();
    } else if (options.command == "scan") {
        result = runScan(options);
    }
    closeDsm();
    if (g_dsmModule != nullptr) {
        ::FreeLibrary(g_dsmModule);
    }
    return result;
}
