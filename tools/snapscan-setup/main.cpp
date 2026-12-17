// SnapScan-Windows grafischer Installer (native Win32, ohne externe Laufzeit).
// Zweisprachig Deutsch/Englisch, 10-Schritt-Assistent, Manifest asInvoker.
// Administrative Schritte laufen ausschliesslich ueber explizit per UAC
// gestartete PowerShell-Helfer. Keine Aenderung an Secure Boot, Testmodus,
// BitLocker, Speicherintegritaet, Code-Integrity, Zertifikatsspeichern oder
// der Signaturerzwingung.

#include "setup_util.h"
#include "snapscan/version.h"

#include <windows.h>
#include <objbase.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace setup;

namespace {

constexpr int kWindowW = 860;
constexpr int kWindowH = 640;
constexpr UINT_PTR kInstallTimer = 1;

enum ControlId : int {
    IDC_BACK = 100,
    IDC_NEXT = 101,
    IDC_CANCEL = 102,
    IDC_LANG_DE = 110,
    IDC_LANG_EN = 111,
    IDC_UNINSTALL = 112,
    IDC_ACCEPT = 120,
    IDC_RESCAN = 121,
    IDC_CONSENT_BINDING = 122,
    IDC_COMP_WIA = 130,
    IDC_COMP_TWAIN32 = 131,
    IDC_COMP_TWAIN64 = 132,
    IDC_COMP_USB = 133,
    IDC_COMP_TOOLS = 134,
    IDC_COMP_FIRMWARE = 135,
    IDC_COMP_DOCS = 136,
    IDC_FW_PATH = 140,
    IDC_FW_BROWSE = 141,
    IDC_FW_SEARCH = 142,
    IDC_FW_COPY = 143,
    IDC_FW_STATUS = 144,
    IDC_FW_DOWNLOAD = 145,
    IDC_START_INSTALL = 150,
    IDC_INSTALL_LOG = 151,
    IDC_INSTALL_STATUS = 152,
    IDC_VERIFY_NOW = 153,
    IDC_VERIFY_TEXT = 154,
    IDC_RESULT_TEXT = 160,
    IDC_SAVE_REPORT = 161
};

enum class Lang { De, En };

struct App {
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    HFONT font = nullptr;
    HFONT boldFont = nullptr;
    HFONT titleFont = nullptr;
    HWND hBack = nullptr;
    HWND hNext = nullptr;
    HWND hCancel = nullptr;
    std::vector<HWND> pageControls;

    Lang lang = Lang::De;
    int page = 0;
    bool licenseAccepted = false;
    bool consentBinding = false;
    bool compWia = false;
    bool compTwain32 = true;
    bool compTwain64 = true;
    bool compUsb = false;
    bool compTools = true;
    bool compFirmware = true;
    bool compDocs = true;

    WindowsInfo windows;
    ScannerInfo scanner;
    ExistingDrivers drivers;

    std::wstring firmwarePath;
    bool firmwareValid = false;
    std::wstring firmwareMessage;

    std::wstring exeDir;
    std::wstring payloadDir;
    std::wstring cleanupDir;
    std::wstring workDir;
    std::wstring logPath;
    std::wstring resultPath;
    std::wstring verifyReportPath;
    bool payloadOk = false;

    bool installing = false;
    bool installDone = false;
    bool verifyDone = false;
    bool installStarted = false;
    HANDLE installProcess = nullptr;
    DWORD installExit = 0;
    InstallResults results;
    std::wstring verifyText;
    std::wstring resultReportText;

    HWND hLogEdit = nullptr;
    HWND hInstallStatus = nullptr;
    HWND hFwEdit = nullptr;
    HWND hFwStatus = nullptr;
    HWND hVerifyEdit = nullptr;
    HWND hResultEdit = nullptr;

    std::wstring T(const wchar_t* de, const wchar_t* en) const {
        return lang == Lang::De ? std::wstring(de) : std::wstring(en);
    }

    std::wstring installDir() const {
        return joinPath(getProgramFiles(), L"SnapScan-Windows");
    }

    std::wstring firmwareDir() const {
        return joinPath(getProgramData(), L"SnapScan-Windows\\Firmware");
    }

    void setPageDefaults() {
        // Wird beim ersten Oeffnen/Sprachwechsel genutzt.
    }

    void destroyPageControls() {
        for (HWND control : pageControls) {
            if (control != nullptr && ::IsWindow(control)) {
                ::DestroyWindow(control);
            }
        }
        pageControls.clear();
        hLogEdit = nullptr;
        hInstallStatus = nullptr;
        hFwEdit = nullptr;
        hFwStatus = nullptr;
        hVerifyEdit = nullptr;
        hResultEdit = nullptr;
    }

    HWND addControl(const wchar_t* cls, const std::wstring& text, DWORD style, DWORD exStyle,
                    int x, int y, int w, int h, int id, HFONT useFont) {
        HWND control = ::CreateWindowExW(
            exStyle, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, x, y, w, h, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        if (control != nullptr && useFont != nullptr) {
            ::SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(useFont), TRUE);
        }
        if (control != nullptr) {
            pageControls.push_back(control);
        }
        return control;
    }

    HWND addStatic(const std::wstring& text, int x, int y, int w, int h, int id = 0,
                   DWORD style = 0, HFONT useFont = nullptr) {
        return addControl(L"STATIC", text, style, 0, x, y, w, h, id,
                          useFont != nullptr ? useFont : font);
    }

    HWND addButton(const std::wstring& text, int x, int y, int w, int h, int id) {
        return addControl(L"BUTTON", text, BS_PUSHBUTTON, 0, x, y, w, h, id, font);
    }

    HWND addCheck(const std::wstring& text, int x, int y, int w, int h, int id, bool checked) {
        HWND control =
            addControl(L"BUTTON", text, BS_AUTOCHECKBOX, 0, x, y, w, h, id, font);
        if (control != nullptr) {
            ::SendMessageW(control, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        return control;
    }

    HWND addRadio(const std::wstring& text, int x, int y, int w, int h, int id, bool checked,
                  bool groupStart) {
        HWND control = addControl(L"BUTTON", text,
                                  BS_AUTORADIOBUTTON | (groupStart ? WS_GROUP : 0), 0, x, y, w, h,
                                  id, font);
        if (control != nullptr) {
            ::SendMessageW(control, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        return control;
    }

    HWND addEdit(const std::wstring& text, int x, int y, int w, int h, int id, bool multiline,
                 bool readOnly) {
        DWORD style = WS_TABSTOP | ES_AUTOHSCROLL;
        if (multiline) {
            style = WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
        }
        if (readOnly) {
            style |= ES_READONLY;
        }
        return addControl(L"EDIT", text, style, WS_EX_CLIENTEDGE, x, y, w, h, id, font);
    }

    void addHeader(const wchar_t* titleDe, const wchar_t* titleEn, int stepNumber) {
        wchar_t step[128] = {};
        std::swprintf(step, sizeof(step) / sizeof(step[0]),
                      lang == Lang::De ? L"Schritt %d von 10: %ls" : L"Step %d of 10: %ls",
                      stepNumber, (lang == Lang::De ? titleDe : titleEn));
        addStatic(L"SnapScan-Windows " + std::wstring(SNAPSCAN_PRODUCT_VERSION_W) + L"  -  Setup (UNSIGNED)",
                  20, 12, 820, 24, 0, 0, titleFont);
        addStatic(step, 20, 40, 820, 22, 0, 0, boldFont);
        addStatic(L"", 20, 64, 820, 1, 0, SS_ETCHEDHORZ, font);
    }

    void updateNav();
    void showPage(int newPage);
    void buildPage(int newPage);
    void buildWelcome();
    void buildLicense();
    void buildCompatibility();
    void buildScanner();
    void buildDrivers();
    void buildComponents();
    void buildFirmware();
    void buildInstall();
    void buildVerification();
    void buildResult();
    void invalidateInstall();
    void startInstall();
    void pollInstall();
    void finishInstall();
    void runVerification();
    void buildResultReport();
    void saveResultReport();
    void startUninstall();
    void validateFirmwareField(bool updateUi);
    void browseFirmware();
    void searchFirmware();
    void downloadFirmware();
    void copyFirmwareNow();
    void onCommand(int id, HWND control, UINT code);
    void onNext();
    void onCloseRequest();
    bool appendLog(bool force);
    bool isComponentSelected() const {
        return compWia || compTwain32 || compTwain64 || compUsb || compTools || compFirmware ||
               compDocs;
    }
};

App* g_app = nullptr;

std::wstring readLicenseText(const App& app) {
    std::wstring text;
    if (readTextFile(joinPath(app.payloadDir, L"LICENSE"), text) && !text.empty()) {
        return text;
    }
    return L"SnapScan-Windows steht unter der GNU General Public License v2.0 oder spaeter "
           L"(GPL-2.0-or-later).\n\nDer vollstaendige Lizenztext liegt in LICENSE bei; "
           L"Drittanbieterhinweise in THIRD_PARTY_NOTICES.md. Die rechtliche Endpruefung "
           L"(O-007) ist vor einer Veroeffentlichung noch offen.";
}

std::wstring componentSummary(const App& app) {
    std::wstring text;
    auto addLine = [&](bool selected, const wchar_t* de, const wchar_t* en) {
        if (selected) {
            text += L"  [x] " + app.T(de, en) + L"\r\n";
        }
    };
    addLine(app.compWia, L"WIA-Treiberpaket (x64, unsigniert)", L"WIA driver package (x64, unsigned)");
    addLine(app.compUsb, L"USB-Treiberintegration (Bindung USB\\VID_04B8&PID_0121)",
            L"USB driver integration (binding USB\\VID_04B8&PID_0121)");
    addLine(app.compTwain32, L"TWAIN 32 Bit (SnapScanTWAIN32.ds)", L"TWAIN 32-bit (SnapScanTWAIN32.ds)");
    addLine(app.compTwain64, L"TWAIN 64 Bit (SnapScanTWAIN64.ds)", L"TWAIN 64-bit (SnapScanTWAIN64.ds)");
    addLine(app.compTools, L"Diagnosewerkzeuge (snapscan-diag/system-check/Testclients)",
            L"Diagnostic tools (snapscan-diag/system-check/test clients)");
    addLine(app.compFirmware, L"Firmwareverwaltung (Ordner/Kopie, keine Firmware im Paket)",
            L"Firmware management (folder/copy, no firmware bundled)");
    addLine(app.compDocs, L"Dokumentation und Skripte", L"Documentation and scripts");
    if (text.empty()) {
        text = app.T(L"  (keine Komponente ausgewaehlt)", L"  (no component selected)");
    }
    return text;
}

std::wstring statusDisplayName(const wchar_t* status) {
    if (wcscmp(status, L"OK") == 0) {
        return L"OK";
    }
    if (wcscmp(status, L"WARN") == 0) {
        return L"WARN";
    }
    if (wcscmp(status, L"FAIL") == 0) {
        return L"FAIL";
    }
    if (wcscmp(status, L"SKIP") == 0) {
        return L"SKIP";
    }
    return status;
}

void appendControlText(HWND edit, const std::wstring& text) {
    if (edit == nullptr || !::IsWindow(edit)) {
        return;
    }
    ::SetWindowTextW(edit, text.c_str());
    const int len = ::GetWindowTextLengthW(edit);
    ::SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(len), static_cast<LPARAM>(len));
    ::SendMessageW(edit, EM_SCROLLCARET, 0, 0);
}

void App::updateNav() {
    if (hwnd == nullptr) {
        return;
    }
    ::EnableWindow(hBack, !installing && page > 0);
    bool nextEnabled = !installing;
    if (page == 7 && !installDone) {
        nextEnabled = false;
    }
    if (page == 8 && !installDone) {
        nextEnabled = false;
    }
    ::EnableWindow(hNext, nextEnabled);
    ::EnableWindow(hCancel, !installing);
    if (hNext != nullptr) {
        if (page == 9) {
            ::SetWindowTextW(hNext, T(L"Fertig", L"Finish").c_str());
        } else {
            ::SetWindowTextW(hNext, T(L"Weiter >", L"Next >").c_str());
        }
    }
    if (hBack != nullptr) {
        ::SetWindowTextW(hBack, T(L"< Zurueck", L"< Back").c_str());
    }
    if (hCancel != nullptr) {
        ::SetWindowTextW(hCancel, page == 9 ? T(L"Schliessen", L"Close").c_str()
                                            : T(L"Abbrechen", L"Cancel").c_str());
    }
}

void App::showPage(int newPage) {
    if (newPage < 0 || newPage > 9) {
        return;
    }
    destroyPageControls();
    page = newPage;
    buildPage(newPage);
    updateNav();
    if (page == 7) {
        appendLog(true);
    }
}

void App::buildPage(int newPage) {
    switch (newPage) {
    case 0:
        buildWelcome();
        break;
    case 1:
        buildLicense();
        break;
    case 2:
        buildCompatibility();
        break;
    case 3:
        buildScanner();
        break;
    case 4:
        buildDrivers();
        break;
    case 5:
        buildComponents();
        break;
    case 6:
        buildFirmware();
        break;
    case 7:
        buildInstall();
        break;
    case 8:
        buildVerification();
        break;
    case 9:
        buildResult();
        break;
    default:
        break;
    }
}

void App::buildWelcome() {
    addHeader(L"Willkommen und Version", L"Welcome and version", 1);
    const std::wstring text =
        L"SnapScan-Windows " + std::wstring(SNAPSCAN_PRODUCT_VERSION_W) +
        T(L" - Entwicklerversion (Alpha), UNSIGNIERT.\r\n\r\n"
          "Dieser Assistent richtet ausgewaehlte Komponenten fuer den Epson Perfection 2480 Photo "
          "(USB VID_04B8&PID_0121) ein. Die Schritte: Willkommen, Lizenz, Windows-Kompatibilitaet, "
          "Scannerpruefung, vorhandene Treiber, Komponentenauswahl, Firmware, Installation, "
          "Verifikation, Ergebnisbericht.\r\n\r\n"
          "WICHTIG: Der WIA-Treiber ist nicht signiert und wird von unveraendertem Windows 11 "
          "voraussichtlich abgelehnt. Der Installer aendert KEINE Sicherheitsfunktionen (Secure Boot, "
          "Testmodus, BitLocker, Speicherintegritaet, Code-Integrity, Zertifikatsspeicher, "
          "Signaturerzwingung). TWAIN-Datenquellen sind ohne Signatur nutzbar. Administratorrechte "
          "werden nur fuer ausgewaehlte Administrationsschritte per UAC angefordert; Scannen "
          "erfordert keine Administratorrechte. Epson-Firmware ist nicht im Paket enthalten.\r\n\r\n"
          "Diese Version ist nicht fuer den produktiven Einsatz als regulaerer Windows-Treiber "
          "freigegeben. Lesen Sie KNOWN_ISSUES.md und TEST_REPORT.md.",
          L" - developer version (alpha), UNSIGNED.\r\n\r\n"
          "This wizard installs selected components for the Epson Perfection 2480 Photo "
          "(USB VID_04B8&PID_0121). Steps: welcome, license, Windows compatibility, scanner check, "
          "existing drivers, component selection, firmware, installation, verification, result "
          "report.\r\n\r\n"
          "IMPORTANT: The WIA driver is unsigned and will likely be rejected by unmodified "
          "Windows 11. The installer does NOT change any security features (Secure Boot, test "
          "mode, BitLocker, memory integrity, code integrity, certificate stores, signature "
          "enforcement). TWAIN data sources are usable without a signature. Administrator rights "
          "are requested via UAC only for selected administrative actions; scanning requires no "
          "administrator rights. Epson firmware is not bundled.\r\n\r\n"
          "This version is not approved for production use as a regular Windows driver. Read "
          "KNOWN_ISSUES.md and TEST_REPORT.md.");
    addStatic(text, 20, 82, 800, 300);
    addStatic(T(L"Sprache / Language:", L"Language / Sprache:"), 20, 395, 180, 22, 0, 0, boldFont);
    addRadio(L"Deutsch", 200, 392, 120, 24, IDC_LANG_DE, lang == Lang::De, true);
    addRadio(L"English", 330, 392, 120, 24, IDC_LANG_EN, lang == Lang::En, false);
    addButton(T(L"Komponenten deinstallieren...", L"Uninstall components..."), 20, 440, 250, 32,
              IDC_UNINSTALL);
    const std::wstring payloadInfo =
        payloadOk ? T(L"Nutzlast gefunden: ", L"Payload found: ") + payloadDir
                  : T(L"WARNUNG: Nutzlast unvollstaendig oder nicht gefunden: ",
                      L"WARNING: payload incomplete or not found: ") +
                        payloadDir;
    addStatic(payloadInfo, 20, 490, 800, 40);
}

void App::buildLicense() {
    addHeader(L"Lizenz", L"License", 2);
    addStatic(T(L"Projektlizenz: GNU General Public License v2.0 oder spaeter (GPL-2.0-or-later). "
                L"Drittanbieterhinweise stehen in THIRD_PARTY_NOTICES.md und docs/licenses.md. "
                L"Die endgueltige rechtliche Pruefung (O-007) ist vor einer Veroeffentlichung offen; "
                L"diese Alpha wird nicht oeffentlich verbreitet.",
                L"Project license: GNU General Public License v2.0 or later (GPL-2.0-or-later). "
                L"Third-party notices are in THIRD_PARTY_NOTICES.md and docs/licenses.md. Final legal "
                L"review (O-007) remains open before publication; this alpha is not publicly "
                L"distributed."),
              20, 80, 800, 64);
    addEdit(readLicenseText(*this), 20, 150, 800, 260, 0, true, true);
    addCheck(T(L"Ich akzeptiere die Lizenzbedingungen (GPL-2.0-or-later) und die "
               L"Drittanbieterhinweise.",
               L"I accept the license terms (GPL-2.0-or-later) and the third-party notices."),
             20, 425, 800, 26, IDC_ACCEPT, licenseAccepted);
    addStatic(T(L"Firmware (Epson) und fremde Treiber (VueScan/Hamrick) sind nicht Teil des "
                L"Projekts und werden weder mitgeliefert noch veraendert.",
                L"Firmware (Epson) and third-party drivers (VueScan/Hamrick) are not part of this "
                L"project and are neither bundled nor modified."),
              20, 465, 800, 44);
}

void App::buildCompatibility() {
    addHeader(L"Windows-Kompatibilitaet", L"Windows compatibility", 3);
    windows = getWindowsInfo();
    std::wstring text;
    text += T(L"Erkanntes Betriebssystem: ", L"Detected operating system: ") + windows.label;
    if (!windows.displayVersion.empty()) {
        text += L" (" + windows.displayVersion + L")";
    }
    text += L"\r\n";
    text += T(L"Produktname (Registry): ", L"Product name (registry): ") +
            (windows.productName.empty() ? L"(unbekannt)" : windows.productName) + L"\r\n";
    text += T(L"Systemarchitektur: ", L"System architecture: ") +
            (windows.is64BitOs ? (windows.isArm64 ? L"ARM64" : L"x64") : L"32-Bit") + L"\r\n";
    text += T(L"Prozessarchitektur: ", L"Process architecture: ") +
            (sizeof(void*) == 8 ? L"64-Bit" : L"32-Bit (WOW64)") + L"\r\n";
    text += T(L"Unterstuetzung: ", L"Support: ") +
            (windows.supported
                 ? T(L"OK - Windows 10 1809+ / Windows 11 x64 erkannt",
                     L"OK - Windows 10 1809+ / Windows 11 x64 detected")
                 : T(L"NICHT UNTERSTUETZT - Windows 10 1809+ oder Windows 11 x64 erforderlich "
                     L"(ARM64/32-Bit werden nicht unterstuetzt)",
                     L"NOT SUPPORTED - Windows 10 1809+ or Windows 11 x64 required "
                     L"(ARM64/32-bit are not supported)")) +
            L"\r\n";
    text += T(L"Prozess laeuft erhoeht: ", L"Process is elevated: ") +
            (windows.elevated ? L"ja/yes" : L"nein/no") + L"\r\n";
    text += T(L"Mitglied der Administratorgruppe: ", L"Member of Administrators group: ") +
            (windows.adminGroup ? L"ja/yes" : L"nein/no") + L"\r\n\r\n";
    text += T(L"Der Assistent aendert keine Windows-Sicherheitseinstellungen. Fuer "
              L"Installationsschritte werden Administratorrechte ausschliesslich per UAC "
              L"angefordert; die reine Pruefung und spaetere Scans benoetigen keine "
              L"Administratorrechte.",
              L"The wizard does not modify Windows security settings. For installation steps, "
              L"administrator rights are requested exclusively via UAC; read-only checks and later "
              L"scans require no administrator rights.");
    addStatic(text, 20, 82, 800, 330);
}

void App::buildScanner() {
    addHeader(L"Scannerpruefung", L"Scanner check", 4);
    scanner = findScanner();
    std::wstring text;
    if (!scanner.found) {
        text = T(L"Kein Geraet unter USB\\VID_04B8&PID_0121 gefunden.\r\n\r\n"
                 "Moegliche Ursachen: Scanner ausgeschaltet, USB-Kabel getrennt oder anderes "
                 "Modell. Die Installation kann trotzdem vorbereitet werden; ein Scan ist ohne "
                 "verbundenen Scanner nicht moeglich. Der Installer aendert keine "
                 "USB-Einstellungen.",
                 L"No device found under USB\\VID_04B8&PID_0121.\r\n\r\n"
                 "Possible causes: scanner powered off, USB cable disconnected or a different "
                 "model. Installation can still be prepared; scanning is not possible without a "
                 "connected scanner. The installer does not change USB settings.");
    } else {
        text = T(L"Scanner gefunden:\r\n", L"Scanner found:\r\n");
        text += L"  " + T(L"Instanz-ID: ", L"Instance ID: ") + scanner.instanceId + L"\r\n";
        text += L"  " + T(L"Name: ", L"Name: ") +
                (!scanner.friendlyName.empty() ? scanner.friendlyName : scanner.description) +
                L"\r\n";
        text += L"  " + T(L"Hardware-ID: ", L"Hardware ID: ") +
                L"USB\\VID_04B8&PID_0121 (Epson Perfection 2480 Photo)\r\n";
        text += L"  " + T(L"PnP-Status: ", L"PnP status: ") +
                (scanner.statusOk ? T(L"OK", L"OK") : T(L"Problem", L"problem")) +
                (scanner.statusText.empty() ? L"" : L" (" + scanner.statusText + L")") + L"\r\n";
        text += L"  " + T(L"Gebundener Treiber: ", L"Bound driver: ") +
                (scanner.driverDesc.empty() ? L"(unbekannt)" : scanner.driverDesc) + L"\r\n";
        text += L"  " + T(L"Anbieter: ", L"Provider: ") +
                (scanner.provider.empty() ? L"(unbekannt)" : scanner.provider) + L"\r\n";
        text += L"  " + T(L"Treiberversion: ", L"Driver version: ") +
                (scanner.driverVersion.empty() ? L"(unbekannt)" : scanner.driverVersion) + L"\r\n";
        text += L"  " + T(L"INF: ", L"INF: ") +
                (scanner.infPath.empty() ? L"(unbekannt)" : scanner.infPath) + L"\r\n";
        text += L"  " + T(L"Dienst: ", L"Service: ") +
                (scanner.service.empty() ? L"(unbekannt)" : scanner.service) + L"\r\n";
        text += L"  " + T(L"SnapScan-WIA-Bindung: ", L"SnapScan WIA binding: ") +
                (scanner.snapscanBound ? T(L"aktiv", L"active")
                                       : T(L"nicht aktiv (andere Bindung, z. B. Hamrick/VueScan)",
                                           L"not active (other binding, e.g. Hamrick/VueScan)")) +
                L"\r\n";
    }
    text += L"\r\n" +
            T(L"Die Pruefung ist rein lesend. Der aktuelle Treiber/die aktuelle Bindung wird "
              "auf dem naechsten Schritt angezeigt.",
              L"This check is read-only. The current driver/binding is shown on the next step.");
    addStatic(text, 20, 82, 800, 300);
    addButton(T(L"Erneut suchen", L"Scan again"), 20, 400, 180, 32, IDC_RESCAN);
}

void App::buildDrivers() {
    addHeader(L"Vorhandene Treiber und Bindung", L"Existing drivers and binding", 5);
    drivers = findExistingDrivers();
    scanner = findScanner();
    std::wstring text;
    text += T(L"Aktuelle Bindung fuer USB\\VID_04B8&PID_0121:\r\n",
              L"Current binding for USB\\VID_04B8&PID_0121:\r\n");
    if (scanner.found) {
        text += L"  " + scanner.instanceId + L"\r\n";
        text += L"  " + T(L"Treiber: ", L"Driver: ") +
                (scanner.driverDesc.empty() ? L"(unbekannt)" : scanner.driverDesc) + L" | " +
                T(L"Anbieter: ", L"Provider: ") +
                (scanner.provider.empty() ? L"(unbekannt)" : scanner.provider) + L" | " +
                T(L"Version: ", L"Version: ") +
                (scanner.driverVersion.empty() ? L"(unbekannt)" : scanner.driverVersion) + L"\r\n";
        text += L"  " + T(L"INF: ", L"INF: ") +
                (scanner.infPath.empty() ? L"(unbekannt)" : scanner.infPath) + L" | " +
                T(L"Dienst: ", L"Service: ") +
                (scanner.service.empty() ? L"(unbekannt)" : scanner.service) + L"\r\n\r\n";
    } else {
        text += T(L"  Kein Geraet gegenwaertig angeschlossen/gefunden.\r\n\r\n",
                  L"  No device currently connected/found.\r\n\r\n");
    }
    text += T(L"Vorhandene SnapScan-Windows-OEM-Pakete im Store: ",
              L"Existing SnapScan-Windows OEM packages in store: ");
    if (drivers.snapscanOems.empty()) {
        text += T(L"keine", L"none");
    } else {
        for (size_t i = 0; i < drivers.snapscanOems.size(); ++i) {
            if (i > 0) {
                text += L", ";
            }
            text += drivers.snapscanOems[i];
        }
    }
    text += L"\r\n";
    text += T(L"Vorhandene Hamrick/VueScan-INF: ", L"Existing Hamrick/VueScan INF: ");
    if (drivers.hamrickOems.empty()) {
        text += T(L"keine gefunden", L"none found");
    } else {
        for (size_t i = 0; i < drivers.hamrickOems.size(); ++i) {
            if (i > 0) {
                text += L", ";
            }
            text += drivers.hamrickOems[i];
        }
    }
    text += L"\r\n\r\n";
    text += T(L"Schutz bestehender Bindungen:\r\n"
              "- Ohne ausdrueckliche Zustimmung und ohne Auswahl von "
              "'USB-Treiberintegration' wird keine vorhandene Treiberbindung veraendert.\r\n"
              "- Vor einer moeglichen Umbindung werden Hardware-ID, Geraeteinstanz, bisheriger "
              "Treiber samt Version protokolliert, eine Sicherung des Pakets versucht und eine "
              "Wiederherstellungsanleitung vorbereitet.\r\n"
              "- Fremde Pakete (Hamrick/VueScan) werden weder entfernt noch veraendert.\r\n"
              "- Die Wiederherstellung erfolgt ueber scripts\\recover-driver.ps1 bzw. "
              "driver\\restore-driver.ps1.",
              L"Protection of existing bindings:\r\n"
              "- Without explicit consent and without selecting 'USB driver integration', no "
              "existing driver binding is changed.\r\n"
              "- Before any possible rebinding, hardware ID, device instance, previous driver and "
              "version are logged, a package backup is attempted, and recovery instructions are "
              "prepared.\r\n"
              "- Third-party packages (Hamrick/VueScan) are neither removed nor modified.\r\n"
              "- Recovery uses scripts\\recover-driver.ps1 or driver\\restore-driver.ps1.");
    addStatic(text, 20, 80, 800, 318);
    addCheck(T(L"Ich stimme einer moeglichen Aenderung der USB-Treiberbindung ausschliesslich "
               L"dann zu, wenn ich 'USB-Treiberintegration' auswaehle. Vorherige Bindung wird "
               L"protokolliert/gesichert; Wiederherstellung ist vorbereitet.",
               L"I consent to a possible USB driver binding change only if I select 'USB driver "
               L"integration'. Previous binding is logged/backed up; recovery is prepared."),
             20, 412, 800, 44, IDC_CONSENT_BINDING, consentBinding);
}

void App::buildComponents() {
    addHeader(L"Komponentenauswahl", L"Component selection", 6);
    addStatic(T(L"Waehlen Sie die zu installierenden Komponenten. Jede Komponente wird einzeln "
                L"gemeldet; ein Fehlschlag (z. B. unsigniertes WIA-Paket) wird nicht als "
                L"Gesamterfolg ausgegeben. TWAIN ist ohne WIA nutzbar, sofern der vorhandene "
                L"USB-Pfad (usbscan.sys) gebunden ist.",
                L"Select the components to install. Each component is reported separately; a "
                L"failure (e.g. unsigned WIA package) is not reported as full success. TWAIN is "
                L"usable without WIA if the existing USB path (usbscan.sys) is bound."),
              20, 78, 800, 54);
    addCheck(T(L"WIA-Treiberpaket (x64, SnapScanWIA.inf/.dll/.cat) - UNSIGNIERT",
               L"WIA driver package (x64, SnapScanWIA.inf/.dll/.cat) - UNSIGNED"),
             20, 140, 800, 24, IDC_COMP_WIA, compWia);
    addCheck(T(L"USB-Treiberintegration: Bindung USB\\VID_04B8&PID_0121 auf SnapScan-WIA "
               L"(erfordert WIA-Paket und Zustimmung auf Schritt 5; aendert die aktuelle Bindung)",
               L"USB driver integration: bind USB\\VID_04B8&PID_0121 to SnapScan WIA "
               L"(requires WIA package and consent on step 5; changes current binding)"),
             40, 172, 780, 24, IDC_COMP_USB, compUsb);
    addCheck(T(L"TWAIN 32 Bit (SnapScanTWAIN32.ds)", L"TWAIN 32-bit (SnapScanTWAIN32.ds)"),
             20, 210, 400, 24, IDC_COMP_TWAIN32, compTwain32);
    addCheck(T(L"TWAIN 64 Bit (SnapScanTWAIN64.ds)", L"TWAIN 64-bit (SnapScanTWAIN64.ds)"),
             430, 210, 390, 24, IDC_COMP_TWAIN64, compTwain64);
    addCheck(T(L"Diagnosewerkzeuge (snapscan-diag, snapscan-system-check, Testclients)",
               L"Diagnostic tools (snapscan-diag, snapscan-system-check, test clients)"),
             20, 250, 800, 24, IDC_COMP_TOOLS, compTools);
    addCheck(T(L"Firmwareverwaltung (Ordner %ProgramData%\\SnapScan-Windows\\Firmware; "
               L"Kopie einer gueltigen esfw41.bin, falls auf Schritt 7 gewaehlt; keine Firmware "
               L"im Paket)",
               L"Firmware management (folder %ProgramData%\\SnapScan-Windows\\Firmware; "
               L"copy of a valid esfw41.bin if selected on step 7; no firmware bundled)"),
             20, 290, 800, 40, IDC_COMP_FIRMWARE, compFirmware);
    addCheck(T(L"Dokumentation und Skripte", L"Documentation and scripts"), 20, 340, 800, 24,
             IDC_COMP_DOCS, compDocs);
    addStatic(T(L"Administratorrechte (UAC) werden nur fuer die eigentlichen Systemaenderungen "
                L"benoetigt: WIA-Paket/USB-Bindung, TWAIN-Installation, Werkzeuge/Dokumente nach "
                L"Program Files, Firmware-Kopie nach ProgramData. Der Assistent selbst laeuft "
                L"ohne Administratorrechte (asInvoker).",
                L"Administrator rights (UAC) are required only for the actual system changes: WIA "
                L"package/USB binding, TWAIN installation, tools/docs to Program Files, firmware "
                L"copy to ProgramData. The wizard itself runs without administrator rights "
                L"(asInvoker)."),
              20, 385, 800, 60);
    addStatic(T(L"Hinweis: 'USB-Treiberintegration' setzt 'WIA-Treiberpaket' voraus und benoetigt "
                L"die Zustimmung auf Schritt 5. Ohne diese Auswahl bleibt eine bestehende Bindung "
                L"(z. B. Hamrick/VueScan) unveraendert. Fuer TWAIN allein genuegt die vorhandene "
                L"usbscan.sys-Bindung.",
                L"Note: 'USB driver integration' requires the 'WIA driver package' and consent on "
                L"step 5. Without this selection an existing binding (e.g. Hamrick/VueScan) stays "
                L"unchanged. For TWAIN alone the existing usbscan.sys binding is sufficient."),
              20, 450, 800, 60);
}

void App::buildFirmware() {
    addHeader(L"Firmware-Setup (optional)", L"Firmware setup (optional)", 7);
    const std::wstring info =
        T(L"Der Epson Perfection 2480 Photo benoetigt nach dem Kaltstart die Betriebsfirmware "
          "esfw41.bin (64000 Byte, RAM-Upload). Die Originalfirmware ist proprietÃ¤r und wird "
          "NICHT mitgeliefert. Beschaffen Sie sie rechtmaessig (z. B. ueber die "
          "Epson-Originaltreiber-Installation) und waehlen Sie die vorhandene Datei aus.\r\n\r\n"
          "Erwartet: Dateiname esfw41.bin, Groesse 64000 Byte. SHA-256 der hardwaregetesteten Version: "
          "983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01 (Modell Epson "
          "Perfection 2480 Photo). Ohne Firmware kann der Scanvorgang fehlschlagen; die "
          "Treiberinstallation kann dennoch vorbereitet werden (klare Warnung).",
          L"The Epson Perfection 2480 Photo needs the operating firmware esfw41.bin (64000 bytes, "
          "RAM upload) after a cold start. The original firmware is proprietary and is NOT "
          "bundled. Obtain it lawfully (e.g. via Epson's original driver installation) and select "
          "the existing file.\r\n\r\n"
          "Expected: filename esfw41.bin, size 64000 bytes. Hardware-tested version SHA-256: "
          "983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01 (model Epson Perfection "
          "2480 Photo). Without firmware scanning may fail; driver installation can still be "
          "prepared (with a clear warning).");
    addStatic(info, 20, 78, 800, 102);
    addStatic(T(L"Datei:", L"File:"), 20, 194, 60, 22, 0, 0, boldFont);
    if (firmwarePath.empty()) firmwarePath = searchKnownFirmwareDirs(exeDir, payloadDir);
    addEdit(firmwarePath, 80, 190, 520, 26, IDC_FW_PATH, false, false);
    hFwEdit = ::GetDlgItem(hwnd, IDC_FW_PATH);
    addButton(T(L"Durchsuchen...", L"Browse..."), 612, 188, 100, 30, IDC_FW_BROWSE);
    addButton(T(L"Suchen", L"Search"), 720, 188, 100, 30, IDC_FW_SEARCH);
    addButton(T(L"Jetzt nach ProgramData kopieren (Admin)", L"Copy to ProgramData now (admin)"),
              20, 230, 320, 32, IDC_FW_COPY);
    addButton(T(L"Von Epson laden...", L"Download from Epson..."), 360, 230, 240, 32, IDC_FW_DOWNLOAD);
    addStatic(L"", 20, 274, 800, 90, IDC_FW_STATUS);
    hFwStatus = ::GetDlgItem(hwnd, IDC_FW_STATUS);
    addStatic(T(L"Bekannte Suchorte: Setup-/Nutzlast-Ordner, firmware-Unterordner, aktuelles "
                L"Verzeichnis, %ProgramData%\\SnapScan-Windows\\Firmware, Downloads/Dokumente/"
                L"Desktop des Benutzers. Die Installation kopiert eine gueltige Datei nach "
                L"%ProgramData%\\SnapScan-Windows\\Firmware\\esfw41.bin. Sie koennen diesen "
                L"Schritt ohne Datei ueberspringen; tragen Sie die Firmware spaeter nach oder "
                L"waehlen Sie sie hier.",
                L"Known search locations: setup/payload folder, firmware subfolder, current "
                L"directory, %ProgramData%\\SnapScan-Windows\\Firmware, user's Downloads/Documents/"
                L"Desktop. Installation copies a valid file to "
                L"%ProgramData%\\SnapScan-Windows\\Firmware\\esfw41.bin. You may skip this step "
                L"without a file; add firmware later or select it here."),
              20, 380, 800, 80);
    validateFirmwareField(true);
}

void App::buildInstall() {
    addHeader(L"Installation", L"Installation", 8);
    std::wstring summary = T(L"Ausgewaehlte Komponenten:\r\n", L"Selected components:\r\n") +
                           componentSummary(*this);
    std::wstring firmwareDisplay;
    if (!compFirmware) {
        firmwareDisplay = T(L"(Firmwareverwaltung nicht ausgewaehlt)",
                            L"(firmware management not selected)");
    } else if (firmwarePath.empty()) {
        firmwareDisplay = T(L"(keine - Warnung: Scannen evtl. nicht moeglich)",
                            L"(none - warning: scanning may not work)");
    } else {
        firmwareDisplay = firmwarePath;
    }
    summary += L"\r\n" + T(L"Firmware-Quelle: ", L"Firmware source: ") + firmwareDisplay +
               L"\r\n" + T(L"Ziel: Werkzeuge/Dokumente nach ", L"Target: tools/docs to ") +
               installDir() + L"; TWAIN nach %SystemRoot%\\twain_32\\SnapScan bzw. "
               L"twain_64\\SnapScan; WIA-Paket nach %ProgramData%\\SnapScan-Windows\\Packages\\WIA;"
               L" Firmware nach " + firmwareDir() + L"\r\n";
    summary += T(L"Fuer Systemaenderungen wird PowerShell mit UAC (runas) gestartet. Der "
                 L"Installer aendert keine Sicherheits-/Signatur-/Testmoduseinstellungen.",
                 L"For system changes PowerShell is started with UAC (runas). The installer does "
                 L"not modify security/signature/test-mode settings.");
    addStatic(summary, 20, 76, 800, 128);
    addButton(T(L"Installation starten", L"Start installation"), 20, 208, 240, 34,
              IDC_START_INSTALL);
    addStatic(T(L"Bereit.", L"Ready."), 280, 214, 540, 24, IDC_INSTALL_STATUS, 0, boldFont);
    hInstallStatus = ::GetDlgItem(hwnd, IDC_INSTALL_STATUS);
    hLogEdit = addEdit(L"", 20, 250, 800, 310, IDC_INSTALL_LOG, true, true);
    if (!installStarted) {
        appendControlText(hLogEdit, T(L"Noch keine Installation gestartet.",
                                      L"Installation not started yet."));
    } else {
        appendLog(true);
        if (installDone && hInstallStatus != nullptr) {
            const std::wstring status = results.parsed
                                            ? results.overallStatus
                                            : T(L"FEHLER: kein Ergebnisbericht", L"ERROR: no result report");
            const std::wstring statusText = status == L"OK"
                                                ? T(L"Abgeschlossen: Erfolg", L"Completed: success")
                                                : (status == L"WARN"
                                                       ? T(L"Abgeschlossen mit Warnungen",
                                                           L"Completed with warnings")
                                                       : T(L"Abgeschlossen mit Fehlern",
                                                           L"Completed with errors"));
            ::SetWindowTextW(hInstallStatus, statusText.c_str());
        } else if (installing && hInstallStatus != nullptr) {
            ::SetWindowTextW(hInstallStatus, T(L"Installation laeuft...", L"Installation running...").c_str());
        }
    }
}

void App::buildVerification() {
    addHeader(L"Verifikation", L"Verification", 9);
    addStatic(T(L"Reine, lesende Nachkontrolle der Installation (System-Check). Aendert keine "
                L"Einstellungen. WIA-Paket/Bindung, TWAIN 32/64, Firmware, Laufzeit und Rechte "
                L"werden angezeigt; ein fehlgeschlagenes unsigniertes WIA-Paket bleibt als Fehler "
                L"sichtbar.",
                L"Read-only post-install check (system check). Does not modify settings. WIA "
                L"package/binding, TWAIN 32/64, firmware, runtime and privileges are shown; a "
                L"failed unsigned WIA package remains visible as an error."),
              20, 76, 800, 58);
    hVerifyEdit = addEdit(L"", 20, 140, 800, 350, IDC_VERIFY_TEXT, true, true);
    addButton(T(L"Erneut pruefen", L"Run check again"), 20, 505, 200, 32, IDC_VERIFY_NOW);
    if (!verifyDone) {
        runVerification();
    } else if (hVerifyEdit != nullptr) {
        appendControlText(hVerifyEdit, verifyText);
    }
}

void App::buildResult() {
    addHeader(L"Ergebnisbericht", L"Result report", 10);
    hResultEdit = addEdit(L"", 20, 78, 800, 390, IDC_RESULT_TEXT, true, true);
    addButton(T(L"Bericht speichern...", L"Save report..."), 20, 485, 200, 32, IDC_SAVE_REPORT);
    if (resultReportText.empty()) {
        buildResultReport();
    }
    appendControlText(hResultEdit, resultReportText);
}

std::wstring overallHeadline(const std::wstring& status, Lang lang) {
    if (status == L"OK") {
        return lang == Lang::De ? L"GESAMTERGEBNIS: Erfolgreich (alle ausgewaehlten Komponenten OK)"
                                : L"OVERALL: Successful (all selected components OK)";
    }
    if (status == L"WARN") {
        return lang == Lang::De ? L"GESAMTERGEBNIS: Abgeschlossen mit Warnungen"
                                : L"OVERALL: Completed with warnings";
    }
    if (status == L"FAIL") {
        return lang == Lang::De ? L"GESAMTERGEBNIS: Abgeschlossen mit Fehlern (kein Gesamterfolg)"
                                : L"OVERALL: Completed with errors (not a full success)";
    }
    return lang == Lang::De ? L"GESAMTERGEBNIS: Unbekannt/kein Ergebnisbericht"
                            : L"OVERALL: unknown/no result report";
}

std::wstring formatResultsText(const InstallResults& results, Lang lang) {
    std::wstring text;
    if (!results.parsed) {
        text += lang == Lang::De ? L"Kein Ergebnisbericht vorhanden.\r\n"
                                 : L"No result report available.\r\n";
        return text;
    }
    text += overallHeadline(results.overallStatus, lang) + L"\r\n";
    if (!results.overallDetail.empty()) {
        text += results.overallDetail + L"\r\n";
    }
    text += L"\r\n";
    for (const auto& component : results.components) {
        text += L"[" + component.status + L"] " + component.name;
        if (!component.detail.empty()) {
            text += L": " + component.detail;
        }
        text += L"\r\n";
    }
    return text;
}

void App::invalidateInstall() {
    if (installing) {
        return;
    }
    if (installStarted || installDone || verifyDone) {
        installStarted = false;
        installDone = false;
        verifyDone = false;
        installExit = 0;
        results = InstallResults{};
        verifyText.clear();
        resultReportText.clear();
    }
}

bool App::appendLog(bool force) {
    (void)force;
    if (logPath.empty()) {
        return false;
    }
    std::wstring text;
    if (!readTextFile(logPath, text)) {
        return false;
    }
    if (hLogEdit != nullptr && ::IsWindow(hLogEdit)) {
        appendControlText(hLogEdit, text);
    }
    return true;
}

void App::validateFirmwareField(bool updateUi) {
    std::wstring path = firmwarePath;
    if (hFwEdit != nullptr && ::IsWindow(hFwEdit)) {
        const int len = ::GetWindowTextLengthW(hFwEdit);
        std::vector<wchar_t> buffer(static_cast<size_t>(len) + 1, L'\0');
        ::GetWindowTextW(hFwEdit, buffer.data(), static_cast<int>(buffer.size()));
        path = trimRightNewlines(buffer.data());
    }
    while (!path.empty() && (path.front() == L' ' || path.front() == L'\t')) {
        path.erase(path.begin());
    }
    while (!path.empty() && (path.back() == L' ' || path.back() == L'\t')) {
        path.pop_back();
    }
    firmwarePath = path;
    if (firmwarePath.empty()) {
        firmwareValid = false;
        firmwareMessage = T(L"Keine Firmware-Datei ausgewaehlt. Sie koennen fortfahren; ohne "
                             L"Firmware kann der Scanvorgang fehlschlagen.",
                             L"No firmware file selected. You may continue; without firmware "
                             L"scanning may fail.");
    } else {
        const FirmwareCheck check = checkFirmwareFile(firmwarePath);
        firmwareValid = check.valid;
        firmwareMessage = check.valid ? T(L"GUELTIG: ", L"VALID: ") + check.message
                                      : T(L"UNGUELTIG: ", L"INVALID: ") + check.message;
    }
    if (updateUi && hFwStatus != nullptr && ::IsWindow(hFwStatus)) {
        ::SetWindowTextW(hFwStatus, firmwareMessage.c_str());
        HWND copyButton = ::GetDlgItem(hwnd, IDC_FW_COPY);
        if (copyButton != nullptr) {
            ::EnableWindow(copyButton, firmwareValid ? TRUE : FALSE);
        }
    }
}

void App::browseFirmware() {
    wchar_t fileName[32768] = {};
    if (!firmwarePath.empty()) {
        wcsncpy_s(fileName, firmwarePath.c_str(), _TRUNCATE);
    }
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Firmware (*.bin)\0*.bin\0Alle Dateien (*.*)\0*.*\0";
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(fileName) / sizeof(fileName[0]));
    ofn.lpstrTitle = T(L"Firmware-Datei auswaehlen", L"Select firmware file").c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (::GetOpenFileNameW(&ofn)) {
        firmwarePath = fileName;
        if (hFwEdit != nullptr) {
            ::SetWindowTextW(hFwEdit, firmwarePath.c_str());
        }
        validateFirmwareField(true);
        invalidateInstall();
    }
}

void App::downloadFirmware() {
    const auto prompt = T(
        L"Epson-Lizenz: https://epson.com/SoftwareLicenseAgreement\r\n\r\n"
        L"Mit Ja akzeptieren Sie die Epson-Bedingungen und laden epson12204.exe (21 MB). "
        L"Das Paket wird nur entpackt. Diese Firmware ist noch nicht am Scanner getestet. Fortfahren?",
        L"Epson license: https://epson.com/SoftwareLicenseAgreement\r\n\r\n"
        L"Yes accepts Epson's terms and downloads epson12204.exe (21 MB). "
        L"The package is only extracted. This revision has not been hardware tested. Continue?");
    if (MessageBoxW(hwnd, prompt.c_str(), L"Epson", MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
    const auto path = joinPath(workDir, L"esfw41.bin");
    if (!checkFirmwareFile(path).valid) {
        const auto script = joinPath(payloadDir, L"scripts\\get-epson-firmware.ps1");
        const auto args = L"-NoProfile -NonInteractive -ExecutionPolicy Bypass -File " +
                          quoteArg(script) + L" -Destination " + quoteArg(workDir) + L" -AcceptEpsonLicense";
        DWORD code = 1;
        ::SetWindowTextW(hFwStatus, T(L"Download und Pruefung...", L"Downloading and verifying...").c_str());
        ::UpdateWindow(hFwStatus);
        if (!payloadOk || !runProcessAndWait(powershellPath(), args, workDir, code, true) ||
            code != 0 || !checkFirmwareFile(path).valid) {
            validateFirmwareField(true);
            MessageBoxW(hwnd, T(L"Download oder Pruefung fehlgeschlagen. Bitte lokale Datei waehlen.",
                                L"Download or verification failed. Select a local file.").c_str(),
                        L"Epson", MB_OK | MB_ICONWARNING);
            return;
        }
    }
    compFirmware = true;
    ::SetWindowTextW(hFwEdit, path.c_str());
    validateFirmwareField(true);
    invalidateInstall();
}

void App::searchFirmware() {
    const std::wstring found = searchKnownFirmwareDirs(exeDir, payloadDir);
    if (found.empty()) {
        MessageBoxW(hwnd,
                    T(L"Keine gueltige esfw41.bin in den bekannten Verzeichnissen gefunden. Bitte "
                      L"die Datei manuell auswaehlen (rechtmaessig beschaffen, nicht im Paket "
                      L"enthalten).",
                      L"No valid esfw41.bin found in known directories. Please select the file "
                      L"manually (obtain lawfully, not bundled).")
                        .c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONINFORMATION);
        return;
    }
    firmwarePath = found;
    if (hFwEdit != nullptr) {
        ::SetWindowTextW(hFwEdit, firmwarePath.c_str());
    }
    validateFirmwareField(true);
    invalidateInstall();
}

void App::copyFirmwareNow() {
    validateFirmwareField(true);
    if (!firmwareValid) {
        MessageBoxW(hwnd, T(L"Bitte zuerst eine gueltige esfw41.bin auswaehlen.",
                            L"Please select a valid esfw41.bin first.").c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
        return;
    }
    if (!payloadOk) {
        MessageBoxW(hwnd, T(L"Nutzlast/Skripte nicht verfuegbar.", L"Payload/scripts unavailable.").c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONERROR);
        return;
    }
    ensureDirectory(workDir);
    const std::wstring log = joinPath(workDir, L"firmware-copy.log");
    const std::wstring result = joinPath(workDir, L"firmware-copy.result.txt");
    ::DeleteFileW(log.c_str());
    ::DeleteFileW(result.c_str());
    const std::wstring script = joinPath(payloadDir, L"scripts\\install-snapscan.ps1");
    const std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -File " + quoteArg(script) +
                              L" -ConfirmInstall -PayloadRoot " + quoteArg(payloadDir) +
                              L" -FirmwareOnly -FirmwareSource " + quoteArg(firmwarePath) +
                              L" -LogPath " + quoteArg(log) + L" -ResultPath " + quoteArg(result) +
                              L" -InstallDir " + quoteArg(installDir());
    HCURSOR oldCursor = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
    DWORD exitCode = 1;
    DWORD lastError = 0;
    const bool started = runElevatedAndWait(powershellPath(), args, exitCode, lastError);
    ::SetCursor(oldCursor);
    if (!started) {
        const std::wstring msg =
            lastError == ERROR_CANCELLED
                ? T(L"UAC wurde abgebrochen. Es wurde nichts kopiert.",
                    L"UAC was cancelled. Nothing was copied.")
                : T(L"PowerShell konnte nicht erhoeht gestartet werden (Fehler ",
                    L"Could not start elevated PowerShell (error ") +
                      std::to_wstring(lastError) + L").";
        MessageBoxW(hwnd, msg.c_str(), L"SnapScan-Windows", MB_OK | MB_ICONERROR);
        return;
    }
    const InstallResults parsed = parseInstallResults(result);
    std::wstring message = formatResultsText(parsed, lang);
    if (message.empty()) {
        message = T(L"Kein Ergebnisbericht; Exit-Code ", L"No result report; exit code ") +
                  std::to_wstring(exitCode);
    }
    MessageBoxW(hwnd, message.c_str(), L"SnapScan-Windows",
                MB_OK | (exitCode == 0 && parsed.overallStatus == L"OK" ? MB_ICONINFORMATION
                                                                         : MB_ICONWARNING));
}

void App::startInstall() {
    if (installing) {
        return;
    }
    if (!payloadOk) {
        MessageBoxW(hwnd, T(L"Nutzlast/Skripte nicht verfuegbar.", L"Payload/scripts unavailable.").c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONERROR);
        return;
    }
    if (!isComponentSelected()) {
        MessageBoxW(hwnd, T(L"Bitte mindestens eine Komponente auswaehlen.",
                            L"Please select at least one component.").c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
        return;
    }
    if (compUsb && (!consentBinding || !compWia)) {
        MessageBoxW(hwnd,
                    T(L"USB-Treiberintegration erfordert die Zustimmung auf Schritt 5 und das "
                      L"WIA-Treiberpaket. Bitte Auswahl/Zustimmung pruefen.",
                      L"USB driver integration requires consent on step 5 and the WIA driver "
                      L"package. Please check selection/consent.")
                        .c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
        return;
    }
    if (!firmwarePath.empty()) {
        validateFirmwareField(true);
        if (!firmwareValid) {
            MessageBoxW(hwnd, T(L"Die ausgewaehlte Firmware-Datei ist ungueltig. Bitte korrigieren "
                                L"oder Feld leeren.",
                                L"The selected firmware file is invalid. Please correct it or "
                                L"clear the field.")
                            .c_str(),
                        L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
            return;
        }
    }
    ensureDirectory(workDir);
    logPath = joinPath(workDir, L"install.log");
    resultPath = joinPath(workDir, L"install.result.txt");
    ::DeleteFileW(logPath.c_str());
    ::DeleteFileW(resultPath.c_str());
    results = InstallResults{};
    verifyDone = false;
    verifyText.clear();
    resultReportText.clear();
    installDone = false;
    installExit = 0;
    const std::wstring args = buildInstallScriptArgs(
        payloadDir, logPath, resultPath, compWia, compUsb, compTwain32, compTwain64, compTools,
        compDocs, compFirmware, firmwarePath);
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = powershellPath().c_str();
    info.lpParameters = args.c_str();
    info.lpDirectory = payloadDir.c_str();
    info.nShow = SW_HIDE;
    if (!::ShellExecuteExW(&info)) {
        const DWORD error = ::GetLastError();
        const std::wstring msg =
            error == ERROR_CANCELLED
                ? T(L"UAC wurde abgebrochen. Es wurde nichts installiert.",
                    L"UAC was cancelled. Nothing was installed.")
                : T(L"Erhoehte PowerShell konnte nicht gestartet werden (Fehler ",
                    L"Could not start elevated PowerShell (error ") +
                      std::to_wstring(error) + L").";
        if (hInstallStatus != nullptr) {
            ::SetWindowTextW(hInstallStatus, msg.c_str());
        }
        MessageBoxW(hwnd, msg.c_str(), L"SnapScan-Windows", MB_OK | MB_ICONERROR);
        return;
    }
    installProcess = info.hProcess;
    installing = true;
    installStarted = true;
    ::SetTimer(hwnd, kInstallTimer, 250, nullptr);
    if (hInstallStatus != nullptr) {
        ::SetWindowTextW(hInstallStatus, T(L"Installation laeuft... (UAC bestaetigen)",
                                           L"Installation running... (confirm UAC)").c_str());
    }
    if (hLogEdit != nullptr) {
        appendControlText(hLogEdit, T(L"Installation gestartet...\r\n", L"Installation started...\r\n"));
    }
    updateNav();
}

void App::pollInstall() {
    appendLog(true);
    if (installProcess == nullptr) {
        return;
    }
    if (::WaitForSingleObject(installProcess, 0) == WAIT_OBJECT_0) {
        finishInstall();
    }
}

void App::finishInstall() {
    ::KillTimer(hwnd, kInstallTimer);
    if (installProcess != nullptr) {
        ::GetExitCodeProcess(installProcess, &installExit);
        ::CloseHandle(installProcess);
        installProcess = nullptr;
    }
    installing = false;
    installDone = true;
    results = parseInstallResults(resultPath);
    if (!results.parsed) {
        results.parsed = true;
        results.overallStatus = L"FAIL";
        results.overallDetail =
            T(L"Kein Ergebnisbericht vom Installationsskript erhalten (Exit-Code ",
              L"No result report received from install script (exit code ") +
            std::to_wstring(installExit) + L").";
    } else if (installExit != 0 && results.overallStatus == L"OK") {
        results.overallStatus = L"FAIL";
        results.overallDetail =
            T(L"Installationsskript meldete Exit-Code ", L"Install script returned exit code ") +
            std::to_wstring(installExit) + L".";
    }
    verifyDone = false;
    verifyText.clear();
    resultReportText.clear();
    appendLog(true);
    if (hInstallStatus != nullptr) {
        const std::wstring status = results.overallStatus;
        const std::wstring statusText =
            status == L"OK"
                ? T(L"Abgeschlossen: Erfolg (alle ausgewaehlten Komponenten OK)",
                    L"Completed: success (all selected components OK)")
                : (status == L"WARN" ? T(L"Abgeschlossen mit Warnungen",
                                          L"Completed with warnings")
                                     : T(L"Abgeschlossen mit Fehlern (kein Gesamterfolg)",
                                         L"Completed with errors (not full success)"));
        ::SetWindowTextW(hInstallStatus, statusText.c_str());
    }
    updateNav();
}

void App::runVerification() {
    verifyText.clear();
    if (results.parsed) {
        verifyText += formatResultsText(results, lang);
        verifyText += L"\r\n";
    } else {
        verifyText += T(L"Noch keine Installationsergebnisse vorhanden.\r\n\r\n",
                        L"No installation results available yet.\r\n\r\n");
    }
    ensureDirectory(workDir);
    verifyReportPath = joinPath(workDir, L"verify-report.txt");
    std::wstring report;
    DWORD exitCode = 1;
    const bool ran = runSystemCheck(payloadDir, verifyReportPath, report, exitCode);
    verifyText += L"== System-Check (nur lesend) ==\r\n";
    if (!ran || report.empty()) {
        verifyText += T(L"System-Check konnte nicht ausgefuehrt werden (Werkzeug fehlt oder "
                        L"Start fehlgeschlagen).\r\n",
                        L"System check could not be executed (tool missing or start failed).\r\n");
    } else {
        verifyText += report;
    }
    verifyText += L"\r\n";
    verifyText += T(L"System-Check Exit-Code: ", L"System check exit code: ") +
                  std::to_wstring(exitCode) + L"\r\n";
    verifyDone = true;
    if (hVerifyEdit != nullptr && ::IsWindow(hVerifyEdit)) {
        appendControlText(hVerifyEdit, verifyText);
    }
}

void App::buildResultReport() {
    std::wstring report;
    report += L"SnapScan-Windows " + std::wstring(SNAPSCAN_PRODUCT_VERSION_W) +
              L" - Installationsbericht / Installation report\r\n";
    report += T(L"Zeitpunkt: ", L"Time: ") + timestampForFile() + L"\r\n";
    report += T(L"Paket/Setup: ", L"Package/Setup: ") + exePath() + L"\r\n\r\n";
    report += formatResultsText(results, lang);
    report += L"\r\n";
    report += T(L"Hinweise:\r\n"
                "- Alpha/Entwicklerversion, UNSIGNIERT. Der WIA-Treiber wird auf unveraendertem "
                "Windows 11 ohne gueltige Signatur abgelehnt; dies ist kein Erfolg.\r\n"
                "- Es wurden keine Sicherheits-/Signatur-/Testmoduseinstellungen geaendert und "
                "keine Zertifikate erstellt/installiert.\r\n"
                "- Epson-Firmware (esfw41.bin) ist nicht im Paket; sie muss rechtmaessig lokal "
                "beschafft werden. Ohne Firmware kann Scannen fehlschlagen.\r\n"
                "- TWAIN-Datenquellen koennen ohne WIA-Bindung ueber usbscan.sys genutzt werden; "
                "bestehende Fremdbindungen (Hamrick/VueScan) wurden ohne Zustimmung nicht "
                "veraendert.\r\n"
                "- Gespeicherte Scanbilder werden durch Installation/Deinstallation nie geloescht.\r\n"
                "- Wiederherstellung der vorherigen Bindung: scripts\\recover-driver.ps1 bzw. "
                "driver\\restore-driver.ps1 (Admin).\r\n"
                "- PrÃ¼fsummen sind kein digitaler Signaturnachweis.\r\n",
                L"Notes:\r\n"
                "- Alpha/developer version, UNSIGNED. On unmodified Windows 11 the WIA driver is "
                "rejected without a valid signature; this is not a success.\r\n"
                "- No security/signature/test-mode settings were changed and no certificates were "
                "created/installed.\r\n"
                "- Epson firmware (esfw41.bin) is not bundled; obtain it lawfully locally. "
                "Without firmware scanning may fail.\r\n"
                "- TWAIN data sources can be used without WIA binding via usbscan.sys; existing "
                "third-party bindings (Hamrick/VueScan) were not changed without consent.\r\n"
                "- Saved scan images are never deleted by installation/uninstallation.\r\n"
                "- Restore previous binding: scripts\\recover-driver.ps1 or "
                "driver\\restore-driver.ps1 (admin).\r\n"
                "- Checksums are not a digital signature.\r\n");
    report += L"\r\n" + T(L"Installationsprotokoll: ", L"Installation log: ") + logPath + L"\r\n";
    resultReportText = report;
    if (hResultEdit != nullptr && ::IsWindow(hResultEdit)) {
        appendControlText(hResultEdit, resultReportText);
    }
}

void App::saveResultReport() {
    wchar_t fileName[MAX_PATH * 4] = {};
    std::wstring suggested = L"SnapScan-Windows-" + std::wstring(SNAPSCAN_PRODUCT_VERSION_W) +
                             L"-Installationsbericht.txt";
    wcsncpy_s(fileName, suggested.c_str(), _TRUNCATE);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Textdateien (*.txt)\0*.txt\0Alle Dateien (*.*)\0*.*\0";
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(fileName) / sizeof(fileName[0]));
    ofn.lpstrTitle = T(L"Ergebnisbericht speichern", L"Save result report").c_str();
    ofn.lpstrDefExt = L"txt";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!::GetSaveFileNameW(&ofn)) {
        return;
    }
    buildResultReport();
    if (writeTextFileUtf8Bom(fileName, resultReportText)) {
        MessageBoxW(hwnd,
                    (T(L"Bericht gespeichert:\r\n", L"Report saved:\r\n") + std::wstring(fileName))
                        .c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(hwnd,
                    (T(L"Bericht konnte nicht gespeichert werden:\r\n",
                       L"Report could not be saved:\r\n") + std::wstring(fileName))
                        .c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONERROR);
    }
}

void App::startUninstall() {
    if (!payloadOk) {
        MessageBoxW(hwnd, T(L"Nutzlast/Skripte nicht verfuegbar.", L"Payload/scripts unavailable.").c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONERROR);
        return;
    }
    auto askKeep = [&](const wchar_t* de, const wchar_t* en) -> bool {
        return ::MessageBoxW(hwnd, T(de, en).c_str(),
                             T(L"Deinstallation - Daten behalten?", L"Uninstall - keep data?")
                                 .c_str(),
                             MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON1) == IDYES;
    };
    const bool keepFirmware = askKeep(L"Firmware unter %ProgramData%\\SnapScan-Windows\\Firmware "
                                      L"behalten?\r\nJa = behalten, Nein = entfernen.",
                                      L"Keep firmware under %ProgramData%\\SnapScan-Windows\\Firmware?\r\n"
                                      L"Yes = keep, No = remove.");
    const bool keepConfig = askKeep(L"Konfiguration unter %ProgramData%\\SnapScan-Windows\\Config "
                                    L"behalten?\r\nJa = behalten, Nein = entfernen.",
                                    L"Keep configuration under %ProgramData%\\SnapScan-Windows\\Config?\r\n"
                                    L"Yes = keep, No = remove.");
    const bool keepLogs = askKeep(L"Diagnoseprotokolle unter %ProgramData%\\SnapScan-Windows\\Logs "
                                  L"behalten?\r\nJa = behalten, Nein = entfernen.",
                                  L"Keep diagnostic logs under %ProgramData%\\SnapScan-Windows\\Logs?\r\n"
                                  L"Yes = keep, No = remove.");
    const bool keepCalibration = askKeep(L"Kalibrierdaten unter "
                                         L"%ProgramData%\\SnapScan-Windows\\Calibration behalten?\r\n"
                                         L"Ja = behalten, Nein = entfernen.",
                                         L"Keep calibration data under "
                                         L"%ProgramData%\\SnapScan-Windows\\Calibration?\r\n"
                                         L"Yes = keep, No = remove.");
    const std::wstring confirm =
        T(L"Jetzt SnapScan-Windows-Komponenten entfernen?\r\n\r\n"
          "- Entfernt werden: TWAIN32/64, Werkzeuge, Dokumentation, WIA-Paket; die "
          "USB-Bindung wird, falls auf SnapScan-WIA gebunden, auf die vorhandene "
          "Hamrick/VueScan-INF zurueckgestellt (sofern vorhanden).\r\n"
          "- Fremde Treiber/Dateien und gespeicherte Scanbilder werden nie geloescht.\r\n"
          "- Administratorrechte (UAC) sind erforderlich.\r\n"
          "- Laufende Nutzung durch Anwendungen kann das Entfernen verhindern; das Ergebnis "
          "wird ehrlich gemeldet.",
          L"Remove SnapScan-Windows components now?\r\n\r\n"
          "- Removed: TWAIN32/64, tools, documentation, WIA package; if bound to SnapScan WIA, "
          "the USB binding is restored to the existing Hamrick/VueScan INF (if present).\r\n"
          "- Third-party drivers/files and saved scan images are never deleted.\r\n"
          "- Administrator rights (UAC) are required.\r\n"
          "- Components in use by applications may prevent removal; the result is reported "
          "honestly.");
    if (::MessageBoxW(hwnd, confirm.c_str(), L"SnapScan-Windows",
                      MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    ensureDirectory(workDir);
    const std::wstring log = joinPath(workDir, L"uninstall.log");
    const std::wstring result = joinPath(workDir, L"uninstall.result.txt");
    ::DeleteFileW(log.c_str());
    ::DeleteFileW(result.c_str());
    const std::wstring script = joinPath(payloadDir, L"scripts\\uninstall-snapscan.ps1");
    std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -File " + quoteArg(script) +
                        L" -ConfirmUninstall -NonInteractive -PayloadRoot " + quoteArg(payloadDir) +
                        L" -InstallDir " + quoteArg(installDir()) +
                        L" -RemoveWia -RestoreDriver -RemoveTwain32 -RemoveTwain64 -RemoveTools "
                        L"-RemoveDocs -LogPath " + quoteArg(log) + L" -ResultPath " + quoteArg(result);
    if (keepFirmware) {
        args += L" -KeepFirmware";
    } else {
        args += L" -RemoveFirmware";
    }
    if (keepConfig) {
        args += L" -KeepConfiguration";
    } else {
        args += L" -RemoveConfiguration";
    }
    if (keepLogs) {
        args += L" -KeepDiagnosticLogs";
    } else {
        args += L" -RemoveDiagnosticLogs";
    }
    if (keepCalibration) {
        args += L" -KeepCalibrationData";
    } else {
        args += L" -RemoveCalibrationData";
    }
    HCURSOR oldCursor = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
    DWORD exitCode = 1;
    DWORD lastError = 0;
    const bool started = runElevatedAndWait(powershellPath(), args, exitCode, lastError);
    ::SetCursor(oldCursor);
    if (!started) {
        const std::wstring msg =
            lastError == ERROR_CANCELLED
                ? T(L"UAC wurde abgebrochen. Es wurde nichts deinstalliert.",
                    L"UAC was cancelled. Nothing was uninstalled.")
                : T(L"PowerShell konnte nicht erhoeht gestartet werden (Fehler ",
                    L"Could not start elevated PowerShell (error ") +
                      std::to_wstring(lastError) + L").";
        MessageBoxW(hwnd, msg.c_str(), L"SnapScan-Windows", MB_OK | MB_ICONERROR);
        return;
    }
    const InstallResults parsed = parseInstallResults(result);
    std::wstring message = formatResultsText(parsed, lang);
    if (message.empty()) {
        std::wstring logText;
        if (readTextFile(log, logText) && logText.size() > 2500) {
            logText = logText.substr(logText.size() - 2500);
        }
        message = logText.empty()
                      ? T(L"Kein Ergebnisbericht; Exit-Code ", L"No result report; exit code ") +
                            std::to_wstring(exitCode)
                      : logText;
    }
    MessageBoxW(hwnd, message.c_str(), L"SnapScan-Windows",
                MB_OK | (exitCode == 0 && parsed.overallStatus == L"OK" ? MB_ICONINFORMATION
                                                                         : MB_ICONWARNING));
}

void App::onNext() {
    if (installing) {
        return;
    }
    if (page == 1 && !licenseAccepted) {
        MessageBoxW(hwnd, T(L"Bitte die Lizenzbedingungen akzeptieren.",
                            L"Please accept the license terms.").c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
        return;
    }
    if (page == 2) {
        windows = getWindowsInfo();
        if (!windows.supported) {
            MessageBoxW(hwnd,
                        T(L"Dieses Windows ist nicht unterstuetzt (Windows 10 1809+ oder "
                          L"Windows 11 x64 erforderlich).",
                          L"This Windows version is not supported (Windows 10 1809+ or Windows 11 "
                          L"x64 required).")
                            .c_str(),
                        L"SnapScan-Windows", MB_OK | MB_ICONERROR);
            return;
        }
    }
    if (page == 5) {
        if (!isComponentSelected()) {
            MessageBoxW(hwnd, T(L"Bitte mindestens eine Komponente auswaehlen.",
                                L"Please select at least one component.").c_str(),
                        L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
            return;
        }
        if (compUsb && !compWia) {
            MessageBoxW(hwnd, T(L"USB-Treiberintegration erfordert das WIA-Treiberpaket.",
                                L"USB driver integration requires the WIA driver package.").c_str(),
                        L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
            return;
        }
        if (compUsb && !consentBinding) {
            MessageBoxW(hwnd, T(L"Fuer die USB-Treiberintegration ist die Zustimmung auf Schritt 5 "
                                L"erforderlich.",
                                L"USB driver integration requires consent on step 5.").c_str(),
                        L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
            return;
        }
    }
    if (page == 6) {
        validateFirmwareField(true);
        if (!firmwarePath.empty() && !firmwareValid) {
            MessageBoxW(hwnd, T(L"Die ausgewaehlte Firmware-Datei ist ungueltig. Bitte korrigieren "
                                L"oder Feld leeren.",
                                L"The selected firmware file is invalid. Please correct it or "
                                L"clear the field.")
                            .c_str(),
                        L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
            return;
        }
    }
    if (page == 7 && !installDone) {
        return;
    }
    if (page == 9) {
        onCloseRequest();
        return;
    }
    if (page < 9) {
        showPage(page + 1);
    }
}

void App::onCloseRequest() {
    if (installing) {
        MessageBoxW(hwnd,
                    T(L"Die Installation laeuft noch. Bitte warten, bis sie abgeschlossen ist.",
                      L"Installation is still running. Please wait until it has finished.")
                        .c_str(),
                    L"SnapScan-Windows", MB_OK | MB_ICONWARNING);
        return;
    }
    ::DestroyWindow(hwnd);
}

void App::onCommand(int id, HWND control, UINT code) {
    (void)control;
    if (code == BN_CLICKED) {
        switch (id) {
        case IDC_BACK:
            if (page > 0) {
                showPage(page - 1);
            }
            return;
        case IDC_NEXT:
            onNext();
            return;
        case IDC_CANCEL:
            onCloseRequest();
            return;
        case IDC_LANG_DE:
            if (lang != Lang::De) {
                lang = Lang::De;
                showPage(page);
            }
            return;
        case IDC_LANG_EN:
            if (lang != Lang::En) {
                lang = Lang::En;
                showPage(page);
            }
            return;
        case IDC_UNINSTALL:
            startUninstall();
            return;
        case IDC_ACCEPT:
            licenseAccepted = ::IsDlgButtonChecked(hwnd, IDC_ACCEPT) == BST_CHECKED;
            return;
        case IDC_RESCAN:
            showPage(page);
            return;
        case IDC_CONSENT_BINDING:
            consentBinding = ::IsDlgButtonChecked(hwnd, IDC_CONSENT_BINDING) == BST_CHECKED;
            invalidateInstall();
            return;
        case IDC_COMP_WIA:
            compWia = ::IsDlgButtonChecked(hwnd, IDC_COMP_WIA) == BST_CHECKED;
            if (!compWia) {
                compUsb = false;
                ::CheckDlgButton(hwnd, IDC_COMP_USB, BST_UNCHECKED);
            }
            invalidateInstall();
            return;
        case IDC_COMP_USB:
            compUsb = ::IsDlgButtonChecked(hwnd, IDC_COMP_USB) == BST_CHECKED;
            if (compUsb && !compWia) {
                compWia = true;
                ::CheckDlgButton(hwnd, IDC_COMP_WIA, BST_CHECKED);
            }
            invalidateInstall();
            return;
        case IDC_COMP_TWAIN32:
            compTwain32 = ::IsDlgButtonChecked(hwnd, IDC_COMP_TWAIN32) == BST_CHECKED;
            invalidateInstall();
            return;
        case IDC_COMP_TWAIN64:
            compTwain64 = ::IsDlgButtonChecked(hwnd, IDC_COMP_TWAIN64) == BST_CHECKED;
            invalidateInstall();
            return;
        case IDC_COMP_TOOLS:
            compTools = ::IsDlgButtonChecked(hwnd, IDC_COMP_TOOLS) == BST_CHECKED;
            invalidateInstall();
            return;
        case IDC_COMP_FIRMWARE:
            compFirmware = ::IsDlgButtonChecked(hwnd, IDC_COMP_FIRMWARE) == BST_CHECKED;
            invalidateInstall();
            return;
        case IDC_COMP_DOCS:
            compDocs = ::IsDlgButtonChecked(hwnd, IDC_COMP_DOCS) == BST_CHECKED;
            invalidateInstall();
            return;
        case IDC_FW_BROWSE:
            browseFirmware();
            return;
        case IDC_FW_SEARCH:
            searchFirmware();
            return;
        case IDC_FW_DOWNLOAD:
            downloadFirmware();
            break;
        case IDC_FW_COPY:
            copyFirmwareNow();
            return;
        case IDC_START_INSTALL:
            startInstall();
            return;
        case IDC_VERIFY_NOW:
            verifyDone = false;
            runVerification();
            return;
        case IDC_SAVE_REPORT:
            saveResultReport();
            return;
        default:
            break;
        }
    } else if (code == EN_CHANGE) {
        if (id == IDC_FW_PATH) {
            validateFirmwareField(true);
            invalidateInstall();
        }
    }
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    App* app = reinterpret_cast<App*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<App*>(createStruct->lpCreateParams);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        if (app != nullptr) {
            app->hwnd = hwnd;
        }
    }
    switch (message) {
    case WM_CREATE: {
        if (app == nullptr) {
            return -1;
        }
        app->instance = reinterpret_cast<HINSTANCE>(::GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
        app->font = ::CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        app->boldFont = ::CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        app->titleFont = ::CreateFontW(-20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        auto createBaseButton = [&](const wchar_t* text, int id, int x, int w) -> HWND {
            HWND button = ::CreateWindowExW(
                0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, x, 586, w, 32, hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), app->instance, nullptr);
            if (button != nullptr) {
                ::SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(app->font), TRUE);
            }
            return button;
        };
        app->hBack = createBaseButton(L"< Zurueck", IDC_BACK, 495, 100);
        app->hNext = createBaseButton(L"Weiter >", IDC_NEXT, 605, 110);
        app->hCancel = createBaseButton(L"Abbrechen", IDC_CANCEL, 725, 115);
        app->page = 0;
        app->buildPage(0);
        app->updateNav();
        return 0;
    }
    case WM_COMMAND: {
        if (app != nullptr) {
            app->onCommand(LOWORD(wParam), reinterpret_cast<HWND>(lParam), HIWORD(wParam));
        }
        return 0;
    }
    case WM_TIMER: {
        if (app != nullptr && wParam == kInstallTimer) {
            app->pollInstall();
        }
        return 0;
    }
    case WM_CLOSE: {
        if (app != nullptr) {
            app->onCloseRequest();
        }
        return 0;
    }
    case WM_DESTROY: {
        if (app != nullptr) {
            ::KillTimer(hwnd, kInstallTimer);
            if (app->installProcess != nullptr) {
                ::CloseHandle(app->installProcess);
                app->installProcess = nullptr;
            }
            if (!app->cleanupDir.empty()) {
                removeDirectoryRecursive(app->cleanupDir);
                app->cleanupDir.clear();
            }
            if (!app->workDir.empty()) {
                removeDirectoryRecursive(app->workDir);
                app->workDir.clear();
            }
            if (app->font != nullptr) {
                ::DeleteObject(app->font);
            }
            if (app->boldFont != nullptr) {
                ::DeleteObject(app->boldFont);
            }
            if (app->titleFont != nullptr) {
                ::DeleteObject(app->titleFont);
            }
        }
        ::PostQuitMessage(0);
        return 0;
    }
    default:
        break;
    }
    return ::DefWindowProcW(hwnd, message, wParam, lParam);
}

bool writeCliOutput(const std::wstring& text, const std::wstring& reportFile) {
    bool fileOk = true;
    if (!reportFile.empty()) {
        fileOk = writeTextFileUtf8Bom(reportFile, text);
    }
    ::AttachConsole(ATTACH_PARENT_PROCESS);
    HANDLE out = ::GetStdHandle(STD_OUTPUT_HANDLE);
    bool closeOut = false;
    if (out == nullptr || out == INVALID_HANDLE_VALUE) {
        out = ::CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                            nullptr);
        closeOut = out != INVALID_HANDLE_VALUE;
    }
    if (out != nullptr && out != INVALID_HANDLE_VALUE) {
        const std::string utf8 = wideToUtf8(text);
        DWORD written = 0;
        ::WriteFile(out, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
        if (closeOut) {
            ::CloseHandle(out);
        }
    }
    return fileOk;
}

const wchar_t* kUsageText =
    L"SnapScan-Windows " SNAPSCAN_PRODUCT_VERSION L" Setup (UNSIGNED) - grafischer Installer\r\n"
    L"\r\n"
    L"Aufruf / Usage:\r\n"
    L"  SnapScan-Windows-Setup-UNSIGNED.exe [--payload <Verzeichnis>]\r\n"
    L"      startet den grafischen 10-Schritt-Assistenten (Deutsch/Englisch).\r\n"
    L"  --validate-payload [--payload <Verzeichnis>] [--report <datei>]\r\n"
    L"      prueft die (ggf. angehaengte) Nutzlast, ohne etwas zu installieren.\r\n"
    L"  --version | -V      zeigt die Produktversion.\r\n"
    L"  --help | -h         zeigt diese Hilfe.\r\n"
    L"\r\n"
    L"Der Installer aendert keine Secure-Boot-/Testmodus-/BitLocker-/Code-Integrity-/\r\n"
    L"Zertifikat-/Signaturerzwingungseinstellungen. Administratorrechte werden nur per UAC\r\n"
    L"fuer ausgewaehlte Installationsschritte angefordert. Epson-Firmware ist nicht enthalten.\r\n";

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previousInstance, PWSTR commandLine,
                    int showCommand) {
    (void)previousInstance;
    (void)commandLine;
    (void)showCommand;
    int argc = 0;
    LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
    bool help = false;
    bool version = false;
    bool validate = false;
    std::wstring explicitPayload;
    std::wstring reportFile;
    bool badArgs = false;
    if (argv != nullptr) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg = argv[i];
            if (arg == L"--help" || arg == L"-h" || arg == L"/?") {
                help = true;
            } else if (arg == L"--version" || arg == L"-V") {
                version = true;
            } else if (arg == L"--validate-payload") {
                validate = true;
            } else if (arg == L"--payload") {
                if (i + 1 >= argc) {
                    badArgs = true;
                } else {
                    explicitPayload = argv[++i];
                }
            } else if (arg == L"--report") {
                if (i + 1 >= argc) {
                    badArgs = true;
                } else {
                    reportFile = argv[++i];
                }
            } else {
                badArgs = true;
            }
        }
        ::LocalFree(argv);
    }

    if (badArgs) {
        writeCliOutput(L"Ungueltige Argumente. Hilfe: --help\r\n", reportFile);
        return 2;
    }
    if (help) {
        return writeCliOutput(kUsageText, reportFile) ? 0 : 1;
    }
    if (version) {
        return writeCliOutput(L"SnapScan-Windows Setup " SNAPSCAN_PRODUCT_VERSION L" (UNSIGNED)\r\n",
                              reportFile)
                   ? 0
                   : 1;
    }

    const std::wstring exeDir = exeDirectory();
    if (validate) {
        std::wstring payload;
        std::wstring error;
        std::wstring cleanup;
        bool found = false;
        if (!explicitPayload.empty()) {
            found = findPayloadDirectory(explicitPayload, exeDir, false, payload, error);
        } else {
            if (extractAppendedPayload(exePath(), payload, error)) {
                cleanup = payload;
                found = true;
            } else if (!error.empty()) {
                found = false;
            } else {
                found = findPayloadDirectory(L"", exeDir, false, payload, error);
            }
        }
        if (!found) {
            const std::wstring text = L"FEHLER: " + error + L"\r\n";
            writeCliOutput(text, reportFile);
            return 1;
        }
        std::wstring report;
        int missing = 0;
        validatePayload(payload, report, missing);
        std::wstring text = L"Nutzlastpruefung / Payload validation: " + payload + L"\r\n" + report;
        text += missing == 0 ? L"Ergebnis: OK\r\n" : L"Ergebnis: FEHLER (" + std::to_wstring(missing) +
                                                       L" fehlende Datei(en))\r\n";
        const bool outOk = writeCliOutput(text, reportFile);
        if (!cleanup.empty()) {
            removeDirectoryRecursive(cleanup);
        }
        return (missing == 0 && outOk) ? 0 : 1;
    }

    std::wstring payload;
    std::wstring cleanup;
    std::wstring error;
    bool payloadFound = false;
    if (!explicitPayload.empty()) {
        payloadFound = findPayloadDirectory(explicitPayload, exeDir, false, payload, error);
    } else {
        if (extractAppendedPayload(exePath(), payload, error)) {
            cleanup = payload;
            payloadFound = true;
        } else if (!error.empty()) {
            payloadFound = false;
        } else {
            payloadFound = findPayloadDirectory(L"", exeDir, false, payload, error);
        }
    }
    if (!payloadFound) {
        MessageBoxW(nullptr,
                    (L"SnapScan-Windows Setup konnte keine gueltige Nutzlast finden.\r\n\r\n" + error)
                        .c_str(),
                    L"SnapScan-Windows Setup", MB_OK | MB_ICONERROR);
        return 1;
    }
    std::wstring payloadReport;
    int missing = 0;
    if (!validatePayload(payload, payloadReport, missing)) {
        MessageBoxW(nullptr,
                    (L"Die Nutzlast ist unvollstaendig. Setup wird nicht gestartet.\r\n\r\n" +
                     payloadReport)
                        .c_str(),
                    L"SnapScan-Windows Setup", MB_OK | MB_ICONERROR);
        if (!cleanup.empty()) {
            removeDirectoryRecursive(cleanup);
        }
        return 1;
    }

    ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES;
    ::InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"SnapScanSetupWizardWindow";
    if (!::RegisterClassExW(&wc)) {
        if (!cleanup.empty()) {
            removeDirectoryRecursive(cleanup);
        }
        ::CoUninitialize();
        return 1;
    }

    RECT rect{0, 0, kWindowW, kWindowH};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    ::AdjustWindowRectEx(&rect, style, FALSE, 0);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    const int screenW = ::GetSystemMetrics(SM_CXSCREEN);
    const int screenH = ::GetSystemMetrics(SM_CYSCREEN);
    const int x = std::max(0, (screenW - width) / 2);
    const int y = std::max(0, (screenH - height) / 2);

    App app;
    app.payloadDir = payload;
    app.cleanupDir = cleanup;
    app.exeDir = exeDir;
    app.payloadOk = true;
    app.workDir = joinPath(getTempDirectory(),
                           L"SnapScanSetupWork-" + std::to_wstring(::GetCurrentProcessId()) + L"-" +
                               std::to_wstring(::GetTickCount64()));
    ensureDirectory(app.workDir);
    g_app = &app;

    const std::wstring title = L"SnapScan-Windows " + std::wstring(SNAPSCAN_PRODUCT_VERSION_W) +
                               L" Setup (UNSIGNED)";
    HWND hwnd = ::CreateWindowExW(0, L"SnapScanSetupWizardWindow", title.c_str(), style, x, y,
                                  width, height, nullptr, nullptr, instance, &app);
    if (hwnd == nullptr) {
        g_app = nullptr;
        removeDirectoryRecursive(app.workDir);
        if (!cleanup.empty()) {
            removeDirectoryRecursive(cleanup);
        }
        ::CoUninitialize();
        return 1;
    }
    ::ShowWindow(hwnd, SW_SHOW);
    ::UpdateWindow(hwnd);

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!::IsDialogMessageW(hwnd, &msg)) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
    }
    g_app = nullptr;
    ::CoUninitialize();
    return static_cast<int>(msg.wParam);
}




