# TEST_STATUS.md — Teststand

> 2026-12-17 · Epson Perfection 2480 Photo, Windows 11 x64 im Testmodus, WIA 0.1.0.44 lokal testsigniert. A4-Farbscans (210 × 297 mm) bei 150, 300 und 600 dpi bestanden. WIA-Transfer, BMP-Maße, Auflösung, Dateilänge und Farbdaten geprüft. Messwerte in [release/TEST_REPORT.md](release/TEST_REPORT.md). Bilder und Logs nur lokal unter build/a4-wia-01/. Kein neuer Build.

> 2026-12-17 · Hardwareabnahme WIA auf diesem PC (TESTSIGNING in SystemStartOptions). Abweichung zur alten Hamrick-Bestandsaufnahme: vor Test bereits SnapScan oem45.inf .43, Farbscan OK. Nach Freigabe lokale Kopie aus dem SHA-256-geprüften Portable-Release v0.1.0-alpha.1 mit vorhandenem SnapScan-Testzertifikat signiert, Katalog für INF und DLL geprüft, per PnPUtil installiert. Aktiv bleibt oem46.inf 0.1.0.44, registrierte DLL hashgleich zur signierten Kopie. WIA real-usbscan, 50 × 50 mm, Farbe 150 dpi 295 × 295 und Grau 300 dpi 590 × 590 (24-Bit-BMP mit identischen Kanälen) erfolgreich, BMP-Längen geprüft. Portable-Direktscan 150 dpi 296 × 295 OK. Dateien in build/hw-check-2110/ nur lokal. Keine Sicherheitsänderung, GitHub-Paket weiterhin unsigniert. Firmware bereits geladen, Rev. 1.14. Kein Kaltstart, kein Upload der Oktober-Version, kein GUI- oder Vollflächentest. README und release/TEST_REPORT.md dokumentieren den Windows-11-Test. Kein neues Binärpaket. Nächster Schritt bei Bedarf separater Kaltstarttest.


> 2026-12-17 · D-024 ersetzt die Beschränkung aus D-023 für das ausdrücklich freigegebene unsignierte Pre-Release v0.1.0-alpha.1. Setup sucht lokal und lädt nach Zustimmung epson12204.exe. Zwei feste SHA-256/Größen-Paare. Keine Firmware im Paket. Release-Build inkl. TWAIN x86/x64 und WIA, CTest 6/6, alle fünf Paketprüfsummen und vier ZIPs OK. Online-/Offline-Extraktion, Diagnose und DryRun OK. Fehlende Zustimmung und falsches Paket abgelehnt. Oktober-Firmware und GUI nicht am Gerät getestet. O-007 offen. 2026-12-17 · Veröffentlichung abgeschlossen. https://github.com/basti0772/snapscan/releases/tag/v0.1.0-alpha.1 ist öffentlich (Pre-Release, kein Entwurf). GitHub Actions 50111665020 erfolgreich inklusive TWAIN x86/x64, CTest, Paketierung und SHA-256. API bestätigt alle 5 Pakete plus SHA256SUMS.txt. Tag und origin/main = 7d4d6d5. Öffentliche Builds haben eigene Prüfsummen. Veröffentlichung über GitHub-App, frühere Anmeldehinweise hinfällig. Lokalen main mit logs/ und alten codex/public nicht pushen. Für Folgearbeiten von origin/main ausgehen. Offen sind GUI-/Gerätetest mit Oktober-Firmware, Signierung und Lizenzprüfung.


> 2026-12-17 · D-023 hat Vorrang vor älteren Sperrvermerken. Quellcode für basti0772/snapscan freigegeben. Keine Firmware, lokalen Logs oder Binärreleases. O-007 bleibt fachlich offen.
> x64 Debug und Release gebaut. Sandbox je 4/6 (ProgramData-Sperre und Get-FileHash), außerhalb je 5/6. Installer-DryRun separat je bestanden mit PSModulePath=%SystemRoot%\System32\WindowsPowerShell\v1.0\Modules für CTest. Kein neuer Hardwaretest.
> Nächster Schritt nach dem Push ist die Prüfung des GitHub-Actions-Laufs. Für Folgeänderungen auf dem öffentlichen Stand aufbauen, lokale Historie mit logs/ nicht zusammenführen.


Stand: 2026-12-17 (Etappe 9c abgeschlossen: Lizenzen, Release-Pakete + SHA256SUMS real gebaut/geprüft, Setup-Nutzlastfund behoben, CTest Debug+Release je 6/6; 9b Installer/System-Check/Skripte; 9a Build/Version/QA; Etappe 8c/8b/8a umgesetzt, Hardware-Filmscans B-H ausstehend; Etappe 7 GETESTET; WIA live 0.1.0.43/oem45.inf; Details in den Abschnitten unten)

> Eiserne Regel (`AGENTS.md` §2): Ein Test gilt nur als gelaufen, wenn er
> tatsächlich ausgeführt und hier mit Datum/Ergebnis eingetragen wurde.
> „Nicht durchgeführt“ ist ein zulässiges, ehrliches Ergebnis.
> **Mock-Ergebnisse sind keine Hardware-Ergebnisse.**

## Vorhandene Tests

- **Automatisch:** `snapscan-tests` (CTest, Mock-Transport, **keine Hardware**),
  **245 Prüfungen** in `tests/test_main.cpp` (Etappen 2-8b: Transport,
  Protokoll, Firmware, Engine, Bild/TIFF, Capabilities, Scanner-Sperre,
  Filmverarbeitung). Zusätzlich `snapscan-wia-tests` (CTest, **keine
  Hardware**): **83 Prüfungen** in `tests/wia_test_main.cpp` (Etappe 8c
  inkl. Film-Item/Caps). Zusätzlich `snapscan-twain-tests` (CTest,
  **keine Hardware**, nur simuliertes Backend): **143 Prüfungen** in
  `tests/twain_test_main.cpp` (Etappe 8c inkl. Lightpath/Filmtyp/
  Physikmaße). Stand 2026-12-17: Core 245/245, WIA 83/83, TWAIN 143/143
  (x64 Debug+Release; TWAIN x86 Release 143/143 am 2026-12-16).
  Testclients `snapscan-twain-test32/64.exe` (nur DSM/TWAIN-APIs).
  **Etappe 9b:** CTest zusätzlich `snapscan-system-check-smoke`,
  `snapscan-setup-cli`, `snapscan-installer-dryrun` → Debug+Release
  je **6/6** (100 %).- **Manuell/Hardware:** `snapscan-diag.exe`-Modi, zustandsneutrale
  Kommandos, Logs in `logs/` (Protokoll: `docs/hardware_test.md`).

## Befehle zur Testausführung

```
# Builds (automatisch, ohne Rückfrage)
cmake -S . -B build\Debug   -G "Visual Studio 17 2022" -A x64
cmake --build build\Debug   --config Debug
cmake -S . -B build\Release -G "Visual Studio 17 2022" -A x64
cmake --build build\Release --config Release

# Mock-Tests
ctest --test-dir build\Debug   -C Debug   --output-on-failure
ctest --test-dir build\Release -C Release --output-on-failure

# Hardware (VueScan geschlossen, Gerät exklusiv, nur zustandsneutral)
build\Release\Release\snapscan-diag.exe --list --verbose --log logs\<name>.log
build\Release\Release\snapscan-diag.exe --info --driver
build\Release\Release\snapscan-diag.exe --open --verbose
build\Release\Release\snapscan-diag.exe --status
build\Release\Release\snapscan-diag.exe --inquiry
build\Release\Release\snapscan-diag.exe --test --verbose

# Etappe-4-Scan (VueScan geschlossen, Vorlage bereit, Deckel zu)
build\Release\Release\snapscan-diag.exe --scan --dpi 300 --mode colour --width 50 --height 50 --output output\scan.bmp --timeout 120000 --log logs\scan.log
build\Release\Release\snapscan-diag.exe --scan --dpi 300 --width 210 --height 297 --output output\scan-a4.bmp

# Etappe 5: Treiberpaket (nur lesend) + WIA-Testclient (ohne installierten Treiber:
# --list meldet ehrlich 0 Geraete; Scan erfordert die freigegebene Installation)
powershell -File driver\build-driver.ps1 -Configuration Release
powershell -File driver\validate-driver.ps1
build\Release\Release\snapscan-wia-test.exe --help
build\Release\Release\snapscan-wia-test.exe --list
```

Falls `cmake`/`ctest` nicht im PATH: vollständige Pfade s. `README.md`.

## Erfolgreiche Tests (2026-12-11 Etappe 2 + 2026-12-12 Etappen 3–4, tatsächlich ausgeführt)

### Builds

| Konfiguration | Befehlsergebnis |
|---|---|
| Debug x64 | Exit 0 (nach `INITGUID`-/Shadowing-Fixes fehlerfrei) |
| Release x64 | Exit 0 |

### Mock-Tests (CTest, ohne Hardware)

| Konfiguration | Ergebnis |
|---|---|
| Debug | `100% tests passed` (143/143 direkt gezählt) |
| Release | `100% tests passed` (143/143 direkt gezählt) |

Abdeckung Etappe 2 (43 Prüfungen): Identifikation/falsche VID/PID/kein usbscan-Service/
leeres Gerät; enumerate leer (disconnected); Open Erfolg; Close schließt;
AccessDenied (kein Open); NotFound; Protokoll vor Open → NotOpen; Parser
INQUIRY 120 (OK, HWST/Firmware-Bit, Zahlenfelder, zu kurz, nicht druckbar),
Mini-INQUIRY (OK, zu kurz), Sense (Busy-Werte, ungültig ohne Bit 7);
Happy-Paths TEST UNIT READY / INQUIRY 120 / Mini-INQUIRY (Kommando-Bytes
geprüft); Timeout; Disconnect; Partial Write; Partial Read; ungültiger
Abschlussstatus; ungültige ASCII-Antwort; CHECK CONDITION→REQUEST SENSE→Busy;
SCSI BUSY; `waitReady` Retry nach Busy; Close→NotOpen; Logger-Hexdump.

### Hardwaretests (zustandsneutral, VueScan geschlossen, 2026-12-11)

| Modus | Exit | Ergebnis (Kurzform) | Log |
|---|---|---|---|
| `--version` | 0 | `snapscan-diag 0.1.0` | Konsole |
| `--help` | 0 | Hilfe inkl. Exit-Codes | Konsole |
| `--list` | 0 | 1 Kandidat `04B8:0121`, unterstützt ja | `logs/hw2-list.log` |
| `--info` | 0 | PnP/Treiber/Deskriptor-Daten, `nicht verfügbar` wo nötig | `logs/hw-info.log` |
| `--driver` | 0 | Hamrick, oem31.inf, `USBScanner`, usbscan, v1.0.0.199 | `logs/hw2-driver.log` |
| `--open` | 0 | Geöffnet, Deskriptor+Pipes (OUT 0x02/IN 0x81), ~90 ms | `logs/hw2-open.log` |
| `--status` | 0 | TUR OK; INQUIRY `EPSON Scanner1` Rev 1.14, HWST 0x00, Firmware geladen; 139 Byte Epson-HCFG 0x01 | `logs/hw2-status.log` |
| `--inquiry` | 0 | Mini + 120 + 139 Byte fehlerfrei | `logs/hw2-inquiry.log` |
| `--test` | 0 | [1/4] TUR OK [2/4] INQUIRY OK [3/4] REQUEST SENSE key=0x0 [4/4] TUR OK → PASS | `logs/hw2-test.log` |
| `--status --timeout 90000` (Kaltstart) | 0 | Busy-Countdown 16→0 s per Sense (ASI1) abgewartet, danach TUR OK | `logs/hw-status-long.log` |

Gegenprobe nach den Tests: PnP-Status **OK**, VueScan-Prozess nicht laufend,
`C:\Program Files\VueScan\vuescan.exe` vorhanden und unverändert. Keine
Treiber-/Signaturänderung.

### Etappe 3 — Mock + Hardware (2026-12-12, tatsächlich ausgeführt)

**Builds:** Debug x64 Exit 0, Release x64 Exit 0 (erneut ausgeführt
2026-12-12 vor Commit). **CTest:** Debug+Release `100% tests passed`;
`88/88 bestanden` in beiden Konfigurationen (direkt gezählt).
Neue Abdeckung: Firmware-Inspizieren/Fehlend/Längenfeld falsch/
Referenzmismatch, Upload ok/unvollständig, Upload+Transportfehler+
Reopen→Ready, fehlende Firmwaredatei, kein Upload ohne Freigabe,
Lampenstatus, Cancel, doppelte Initialisierung, Disconnect/Timeout/
Busy im Initialisierer.

**Hardware (VueScan geschlossen, Prozesszahl 0):**

| Test | Befehl(e) | Exit | Ergebnis | Log |
|---|---|---|---|---|
| A | `--firmware-info/--firmware-status/--initialize/--lamp-status/--wait-ready/--self-test/--upload-firmware` | 0 | alle OK; `--upload-firmware` korrekt ohne Upload (`Ready`, kein HWST-Bit) | `logs/hw3-firmware-*.log`, `logs/hw3-initialize*.log`, `logs/hw3-lamp.log` u. a. |
| B | Kaltstart (Trennzyklus durch Benutzer) + `--firmware-path firmware\esfw41.bin --upload-firmware --timeout 90000` | 0 | Upload verifiziert: 57024/57024 B, danach `EPSON Scanner1` Rev. `1.14`, `HWST=0x00`, Zustand `Ready` (43,1 s) | `logs/hw3-cold-upload5.log` |
| C | `--initialize` ×2, `--self-test`, Regressionsmodi `--version/--list/--driver/--test/--status` | 0 | `Ready` ohne Re-Upload (~20 ms); PASS | `logs/hw3-final-*.log` |
| D | VueScan-Referenzscan (Benutzer, GUI) | — | **bestanden** (Benutzer: „VueScan erfolgreich“, 2026-12-12); KI-Nachprüfung lesend: PnP OK, kein VueScan-Prozess danach | Benutzerbestätigung; s. `docs/hardware_test.md` |

Bootloader-Zwischenbefunde (keine Endstands-Fehlschläge): Chunk-Upload
18:00 lud Firmware nicht (weiter `HWST=0x02`); TUR an Bootloader hing
/Gerät verklemmt (Trennzyklus nötig); EP0-Fetches stallten ~120 s;
synchrones BulkRead ignorierte Timeout (>10-min-Hang) — behoben durch
Einzelübertragung, Overlapped-I/O, EP0-Skip, Reopen (D-009).

### Etappe 4 — Mock + Hardware (2026-12-12, tatsächlich ausgeführt)

**Builds:** Debug x64 Exit 0, Release x64 Exit 0 (Endläufe
`logs/build-*-final.txt`, lokal; keine Warnungen). **CTest:**
Debug+Release `100% tests passed`; **143/143 bestanden** in beiden
Konfigurationen (direkt gezählt). Neue Abdeckung: Parameter-
Validierung (inkl. Ablehnung 2400 dpi/16 Bit/TPO/ADF), `SET WINDOW`-
Bytes, `SCAN`/`RESERVE`/`RELEASE`/`READ`-Länge-0/`SEND` über Mock,
Engine-Sequenzen (Erfolg Farbe/Grau, mit/ohne Kalibrierung und
Transferraten-Messung, Firmware fehlt, Disconnect, Warm-up-Timeout,
falsche Zeilenlänge, Kalibrier-Busy, unvollständig, Abbruch vor
Start/während Kalibrierung, Wiederholung, Rohdaten-Erhalt),
planare Verarbeitung (Kanäle, Chroma-Versatz, Orientierung),
BMP-Erzeugung (Kopf, Padding, RGB→BGR), Gamma-Tabellen.

**Hardware (VueScan geschlossen, farbige Vorlage des Benutzers):**

| Test | Befehl / Bilder | Exit | Ergebnis (Kurzform) | Log |
|---|---|---|---|---|
| A | `--scan --dpi 300 --width 50 --height 50 --output output\hw4-testA-50x50.bmp --raw-output …` | 0 | 592×590 px, 1062048/1062048 B in 2178 ms (487625 B/s); BMP visuell korrekt; Abschluss-Wait 30-s-Warnung (s. u.) | `logs/hw4-testA.log` |
| B | `--scan --dpi 300 --width 210 --height 297 --output output\hw4-testB-A4.bmp --raw-output …` | 0 | **2480×3507 px**, 26151600 B in 15283 ms (1711156 B/s); Text lesbar, nicht gespiegelt, keine Kanalfehler; BMP-Schreiben 523 ms | `logs/hw4-testB.log` |
| C | VueScan-Vergleichsscan (Benutzer, gleiche Vorlage) | — | **bestanden**: 2480×3507 px (`output\hw4-testC-vuescan.jpg.jpg`), gleiche Geometrie/Orientierung/Farben; nur Trial-Wasserzeichen + JPEG | Benutzer; s. `docs/hardware_test.md` |
| D | `--scan` 50×50 mm ×3 (`hw4-testD{1,2,3}.bmp`) | 0 | je 592×590 px, 2164–2179 ms, gesamt 6703–6758 ms | `logs/hw4-testD*.log` |
| E | Trennzyklus (Benutzer) + `--scan` 50×50 mm (Auto-Upload) | 0 | Bootloader `HWST=0x02` → Upload 57024 B → `Scanner1`/`1.14`/`HWST=0x00`; Scan 592×590 px in 2294 ms | `logs/hw4-testE.log` |
| F | Echtes Ctrl+C während A4-Empfang (Benutzer) + Folgescan | 0 (Folgescan) | Abbruch `Cancelled`, 8868480/26151600 B, **keine BMP**; Folgescan 592×590 px Exit 0 | `logs/hw4-testF-user.log`, `logs/hw4-testF-after.log` |
| G | VueScan-Vorschau (Benutzer) | — | **bestanden** („Vorschau OK“); VueScan/Bindung unverändert | Benutzerbestätigung |

Phasenzeiten (Beispiele, ms): Konfiguration 31–48, Gamma 18–97,
Kalibrierung ~1700–2000 (kalt 3195), Transferrate 14–38,
Empfang s. Tabelle, Verarbeitung 2–123, BMP-Schreiben 7–523,
Abschluss sonst ~2700 (A4 7256; Ausnahme Test A/E s. u.).

### Etappe 5 — WIA-Minidriver (5a/5b, 2026-12-12, tatsächlich ausgeführt)

**Builds:** Debug x64 Exit 0, Release x64 Exit 0 (inkl.
`SnapScanWIA.dll`, `snapscan-wia-test.exe`, `snapscan-wia-tests.exe`;
Endläufe ohne Warnungen außer behobener MSVC-Hinweise). **CTest:**
Debug+Release je `100% tests passed` — `snapscan-tests` **143/143**
und `snapscan-wia-tests` **60/60** (direkt gezählt).
Neue WIA-Abdeckung: Übersetzung Farbe/Grau gültig; Ablehnung von
2400 dpi, unbekannter/falscher dpi-Kombination, Text-Intent,
Intent≠Depth, Extent 0/außerhalb, negativer Position,
Helligkeit/Kontrast außerhalb; Maße/Padding; BMP+ DIB-Bytes
(Bottom-up, BGR, Padding) und Ablehnung unvollständiger Bilder;
simuliertes Backend (Erfolg/Wiederholung/Abbruch vor Beginn/
2400-dpi-Ablehnung/Parallel-Busy); Backend-Wahl nur explizit;
Fehlerabbildung; Logger-Datei.

**Paket (nur lesend/stagend, keine Installation):** Ausgangslage
Etappe 5 per `snapscan-diag.exe --firmware-status` belegt
(`logs/hw5-state0.log`: `EPSON Scanner1` Rev. `1.14`, `HWST=0x00`).

| Schritt | Exit | Ergebnis |
|---|---|---|
| `driver\build-driver.ps1 -Configuration Release` | 0 | Staging `driver\package\`: DLL 378368 B + INF + CAT (`makecat.exe`), Zustand ausdrücklich **UNSIGNIERT** gemeldet |
| `driver\validate-driver.ps1` | 0 | INF-Pflichtinhalte + DLL-Exporte (`DllGetClassObject`/`DllCanUnloadNow`/`DllRegisterServer`/`DllUnregisterServer`) OK; CAT: „NICHT signiert“ (Win11-Installation würde abgelehnt); Gerätebindung weiterhin Hamrick `oem31.inf` |
| `snapscan-wia-test.exe --help` | 0 | Hilfe ausgegeben |
| `snapscan-wia-test.exe --list` (ohne installierten Treiber) | 1 | Ehrlich: `WIA-Geraete: 0` (kein Absturz; früherer `CoUninitialize`-vor-Release-Fehler behoben) |

**Nicht durchgeführt (5a/5b-Stand 2026-12-12):** Installation des
Pakets (unsigniert, keine Freigabe) — durch die Live-Phase
2026-12-13 (D-013) überholt, s. u.

### Etappe 5 Live — test-signiert (2026-12-13, tatsächlich ausgeführt)

Installation auf diesem Rechner per Testsignatur/Testmodus nach
Benutzer-Freigabe (D-013; **keine** Produktions-Signierung, O-006
offen). Zuletzt aktiv in Etappe 5: **0.1.0.38** (`oem40.inf`,
2026-12-14; durch Etappe 6 auf **0.1.0.39/`oem41.inf`** abgelöst,
s. Etappe 6 unten), USB-Instanz
`…\<Instanz>` PnP OK. Dienst-Logs:
`C:\ProgramData\SnapScan-Windows\Logs\wia-2026-12-13.log` und
`wia-2026-12-14.log`.
**Mock-Tests aktuell: 67/67** (`snapscan-wia-tests`, Debug+Release;
`ctest` je `100%`). Detailprotokoll: `docs/wia_application_tests.md`.

| Test | Ergebnis (2026-12-13) |
|---|---|
| A Erkennung | **bestanden** — `--list` Exit 0 (1 Gerät,…, Exit 0), `--info` Exit 0 |
| B Baum/Properties | **bestanden** — Root+Flatbed, ehrliche Properties; Paint liest/schreibt fehlerfrei (kein `0x80070057` in Vorschau-Sequenzen) |
| C Eigener Client | **bestanden** — 50×50 mm@300 Exit 0 (590×590 px, 1.045.534 B, via Crop/Pad auf angekündigte Größe); A4 2550×3507 px Exit 0 |
| D Windows-App (Paint) | **bestanden mit Einschränkung** — Vorschau + Vollscan in Paint erfolgreich (425×584@50 dpi-Vorschau exakt; Vollscan u. a. 2550×3507/1880×2598 px; unter .38 erneut verifiziert: Vorschau 425×584 + Vollscan 1880×2586 am 2026-12-14 07:03/07:04); Neustart nach vollständigem Schließen wiederholt erfolgreich (ab .30/.31/.38). **Einschränkung:** Beim X-Schließen des Scanfensters ohne Scan zeigt Paint „es konnte kein Bild vom Gerät übertragen werden“ — im Log **kein** Treiber-Transfer und kein Fehler (alle Calls `S_OK`); als Paint-Abbruchverhalten klassifiziert (Details s. u.) |
| D Windows-App (WFS) | **bestanden (.37, 2026-12-14)** — Vorschau und Vollscans erfolgreich; Dateien in `%USERPROFILE%\Documents\Scanned Documents\Bild*.jpg` (u. a. 2550×3507 px, Dienst-Transfers 00:13–00:17). Ursache des früheren „Fehler beim Initialisieren der ausgewählten Papierquelle.“ (.31–.36): `WIA_IPA_DATATYPE` (4103) war READ/NONE definiert; WFS verlangt per `GetPropertyAttributes` LIST/RANGE. .37: `DATATYPE` RW+LIST `{COLOR,GRAYSCALE}`, `WIA_IPA_COMPRESSION` RW+LIST `{NONE}`, DATATYPE→Intent/Tiefe-Sync in der Validierung. Eigener Client gegen .37: `--list/--info/--store-probe/--probe` Exit 0 (4103 Flags `0x23`, 4107=0 vorhanden), 50×50-mm-Scan Exit 0 (`output\wia37-50x50.bmp`, 1.045.534 B) |
| E NAPS2 | **bestanden (2026-12-15)** — NAPS2 8.6.1 (portable ZIP, keine Systeminstallation; SHA-256 `62EDD2B2…27AE`) über WIA gescannt: `--driver wia` listet `Epson Perfection2480`, Scan 1×1 Zoll/300 dpi/Farbe Exit 0 (`naps2-wia.jpg`, 1.560 B) |
| F Stabilität | **bestanden** — Folgescans Exit 0; Abbruch (`--simulate-cancel-ms`) Exit 1/`0x80210008` ohne Datei, Folgescan Exit 0; Kaltstart: Firmware-Upload im Log + Scan Exit 0 (ggf. einmaliger Firmware-Check-Fehler direkt nach Stromzyklus, nächster Scan Exit 0). Bekannt: Nach Installzyklen ggf. `CM_PROB_FAILED_START` → vollständiger USB+Power-Zyklus (~30 s, USB zuletzt) nötig |
| G Rollback | **bestanden** — Hamrick-Bindung wiederhergestellt (`oem31.inf`, PnP OK), **VueScan-Testscan erfolgreich** (Benutzerangabe 2026-12-13); danach .33–.38 wieder installiert. Befund: Reines Hamrick-`/add-driver` genügt **nicht** (Ranking: unser `DriverVer`-Datum 2026 schlägt Hamrick 2006) — wirksam war: Gerät entfernen, SnapScan-INFs aus Store löschen, Hamrick installieren, USB neu enumerieren (D-013). `restore-driver.ps1`/`driver_rollback.md` wurden 2026-12-14 auf diesen Ablauf nachgezogen (Syntax/Guard geprüft, nicht erneut ausgeführt) |

**Paint-Abbruch-Meldung (Einzelbefund, .38 abgeschlossen):**
Sequenz in .30–.37 jeweils: Öffnen des Scanfensters
(Property-Reads, alle `S_OK`) → X-Klick → Fehlermeldung, **ohne**
`drvAcquireItemData`/`drvDeleteItem`/`drvWriteItemProperties` im
Log; saubere `drvUnInitializeWia` (`unlinkHr=0`, `IStiDevice`
behalten, Unlock gültig). Hypothese „ständig zerlegter Baum
invalidiert Paints Verbindung“ (.38-Lebenszyklus auf
ProdScan-Muster umgestellt: Baum nur bei `clients==0` zerlegen)
durch Log widerlegt: Meldung trat am 2026-12-14 01:00 mit
behaltenem Baum (`tree=behalten(clients>0)`) **und** um 07:04 mit
sauberem `clients=0`-Zerlegen auf — in beiden Fällen alle
Treiber-Calls `S_OK`, kein Transfer, kein Fehler. WFS schließt
nach Vorschau unter denselben Bedingungen fehlerfrei (06:54,
ein `drvUnInitializeWia`, `tree=behalten`); Paint-Vorschau und
-Vollscan unter .38 erfolgreich (07:03/07:04). **Klassifizierung:**
Paint-Abbruchverhalten (der Dienst bricht die vom Benutzer
abgebrochene Acquisition ab, bevor der Treiber aufgerufen wird;
Paint meldet den Abbruch generisch). Gegenbeweis per
Referenz-WIA-Treiber nicht möglich (Hamrick stellt kein
WIA-Gerät bereit, `--list` = 0). Kein weiterer Treiber-Fix
abgeleitet; .38 bleibt als sample-konformer Lebenszyklus aktiv.
**Frische Bestätigung unter .39 (2026-12-14 15:26, Benutzer-
Meldung „Fenster gleich mit X geschlossen“):** Sitzung
`drvInitializeWia` 15:26:01 → nur Property-Reads/Validate (alle
`hr=0x0` außer bekanntem Dienst-`0x80070057/chg=0` bei 6151/6152)
→ 15:26:08 zweimal `drvUnInitializeWia` (`unlinkHr=0`); **kein**
`drvAcquireItemData`, **kein** ERROR-Eintrag. Meldung kommt also
auch unter .39 allein aus Paints Verarbeitung des Dialog-Abbruchs
(kein Transfer fand statt, den man hätte melden können).

### Etappe 6 — Fähigkeiten/Bildqualität/WIA (2026-12-14, tatsächlich ausgeführt)

Builds: Debug x64 Exit 0, Release x64 Exit 0 (jeweils vollständig,
inkl. `SnapScanWIA.dll`, `snapscan-diag.exe`, beide Test-Binaries).
**Mock:** `snapscan-tests` **191/191**, `snapscan-wia-tests`
**69/69** (Debug direkt gezählt; CTest Debug und Release je
`100% tests passed` — **sequenziell** gelaufen, s. Fallstrick 9 in
`HANDOVER.md`). Diag-Listings `--capabilities/--list-resolutions/
--list-modes/--list-depths` gerätefrei ausgeführt (Tabellen aus
`capabilityTable2480()`), `--help` geprüft.

**Hardware (kleine Flächen, keine definierte Testvorlage;
Nachweis = Transfer/Geometrie/BMP-Köpfe, Details
`docs/resolution_test_matrix.md`):** 300 RGB24 (Referenz), 300 BW1
(304×295 px), 300 Grey8, 600 RGB24 (592×590 px), 1200 Grey16
(1184×1181 px, BMP48), 2400 RGB24 (2364×2366 px, 17.233.560 B
Rohdaten, Deinterlacer), 2400 RGB48 12×12 mm (1136×1137 px, BMP48)
— alle vollständig (`Completed`). Erster Versuch nach Idle:
30-s-Bereitschafts-Timeout; nach `--status` alle Folgeläufe OK
(Aufwärmung, s. `docs/image_quality.md`).

**WIA `.39` (test-signiert, `oem41.inf`, Log `logs/hw6-install.log`):**
`--properties` meldet OPTICAL 2400; eigene Client-Scans
300 dpi 25×25 mm und 2400 dpi 12×12 mm je **Exit 0** (Wiederholung),
BMP24 gültig (2400: 1133×1133 px, 3.852.254 B). Anmerkung: erster
2400-Lauf endete im Client mit Exit 1 **nach** vollständiger,
gültiger Datei — als Client-/Shutdown-Artefakt geführt, nicht als
Transferfehler (s. Testmatrix).

**WIA-Obergrenze D-015 (`.40`, 2026-12-14):** Paint-A4@2400 wurde
zweimal vor Scanstart abgelehnt (15:19:39/15:41:29: 1.717.861.260 B
> 768 MiB). Auf Benutzeranweisung setzt das WIA-RealBackend jetzt
2.047 MiB; Paket **0.1.0.40/`oem42.inf`** test-signiert installiert
(Log `logs/hw6-install40.log`), Builds/Tests unverändert grün
(191/191, 69/69). Live: A4@2400-Testclient-Start (`itemSize=
1718180190`, „Scan startet“, **keine** Grenz-Ablehnung mehr),
Transfer ~10 %, dann Test-Abbruch sauber (`0x80210008`); Regression
300 dpi klein Exit 0. **Nicht durchgeführt:** vollständiger
A4@2400-Lauf (~45–50 Min., ~1,72 GB in Dienst/Paint).

**A4@600-Wiederholung erledigt (2026-12-15):** Diag-Scan
210×297 mm/600 dpi/Farbe Exit 0 (4960×7015 px, 104.621.280 B
Rohdaten, 37,9 s Gesamtdauer).

**Übrige dpi-Stufen erledigt (2026-12-15):** Diag-Scans
25×25 mm/Farbe für 50/75/100/150/200/400 dpi je **Exit 0**
(Ist-Maße 52×49, 76×73, 100×98, 148×147, 196×196,
396×393 px; Rohdaten vollständig, BMP-Köpfe per
Python-Parser valide) — damit ist jede SANE-Stufe klein
hardware-geprüft. `hardwareTested`-Flags der zentralen
Tabelle gesetzt; Neubau x64 Debug+Release + CTest
sequenziell **100 %** (Engine/WIA/TWAIN-Suiten) Exit 0.
Erster `--status`-Lauf nach Idle erneut Aufwärm-Timeout
(bekannt), Folgeläufe fehlerfrei. Details:
`docs/resolution_test_matrix.md`.

**Isolierte Einzelparameter erledigt (2026-12-15):** Diag-Scans
100×100 mm/300 dpi/Farbe, gleiche Vorlage im Glas (Flugblatt),
alle Exit 0; Pixelstatistik (BMP24-Mittelwert BGR):
Basis 190,5/196,1/200,6; Helligkeit −100 klar dunkler
(148,4/151,6/155,5); Gamma 1.0 heller (204,2/208,2/212,1),
Gamma 2.6 leicht dunkler (188,0/193,0/197,6) als Basis —
Wirkrichtungen korrekt. Helligkeit +100 dagegen **nicht**
isoliert belegbar: 170,7 bzw. 204,0/217,7/211,9
(Wiederholung) gegenüber Basis-Wiederholung
213,8/217,8/221,4 — die Lauf-zu-Lauf-Streuung der
Aufnahme (~23 Stufen) überdeckt den Effekt bei +100.
Lineart-Schwelle monoton invertiert: Schwarzanteil
86,54 % (T20) → 74,00 % (T50) → 60,02 % (T80); höherer
Schwellenwert = weniger Schwarz (Polarität wie
implementiert, vgl. `--no-lineart-invert`).
Kontrast (ergänzt 2026-12-15, gleiche Vorlage/Serie):
Pixel-Streuung (Standardabweichung BGR) bei −100
(57,5/54,7/52,7) < Basis 0 (81,5/76,4/73,1) < +400
(84,7/82,2/78,5) — Spreizung richtungskorrekt (Expansion
bei +400 durch Clipping an den Rändern nur schwach
ausgeprägt).

**Nicht durchgeführt (Etappe 6):** VueScan-Vergleich der neuen
Modi mit definierter Vorlage (`docs/vuescan_comparison.md`;
VueScan-GUI ist proprietär gezeichnet/nicht UIA-automatisierbar,
Referenzinstallation darf nicht verändert werden). Per
Entscheidung **D-017 (2026-12-15)** als akzeptierte Lücke
geschlossen — Etappe 6 damit `GETESTET`, alle übrigen
Abnahmekriterien tatsächlich belegt; Halftone bleibt bewusst
nicht angeboten (D-014, kein stiller Ersatz).

### Etappe 7 — TWAIN-Datenquellen (2026-12-14, tatsächlich ausgeführt, soweit nicht anders markiert)

**Builds:** Debug+Release je x86/x64 Exit 0 (`scripts\build-twain.ps1`,
Staging `output\twain\<Configuration>\`); `.ds`-Maschinen/Exporte per
`validate-twain.ps1` OK (14C/8664, `DS_Entry`). **Mock:**
`snapscan-twain-tests` **116/116** je Architektur (direkt gezählt,
Exit 0; 2026-12-14: 115 inkl. UI-Pfad-Regressionstest;
2026-12-15: +1 `TWON_DONTCARE16`-Regressionstest, D-018);
CTest x64 Debug+Release sequenziell: `snapscan-tests` 191 +
`snapscan-wia-tests` 69 + `snapscan-twain-tests` **100 % bestanden**.
WIA-Tests nach CrossProcess-Mutex-Ergänzung (Etappe 7) erneut
69/69 grün.

**DSM-Erkennung:** x86: `snapscan-twain-test32.exe --list` gegen
System-DSM `twain_32.dll` — `OPENDSM` erfolgreich (Elternfenster
nötig, Message-only-Fallback im Client), listet u. a. die
`wiatwain.ds`-Quelle, Exit 0. x64: ohne System-DSM Exit 2
(ehrlich); mit nachgebautem offiziellen DSM (`SNAPSCAN_DSM_PATH`,
aus `twain-dsm` VS2022/Release x64 gebaut, **nicht installiert**) —
`OPENDSM` + Liste („VueScan TWAIN“) Exit 0.

**Installation + DSM-Scans (2026-12-14, Zustimmung erteilt):**
`scripts\install-twain.ps1 -ConfirmInstall` (UAC) kopierte beide
`.ds` nach `%SystemRoot%\twain_32\SnapScan\` bzw.
`twain_64\SnapScan\` (validate OK). Danach: `--list` zeigt unsere DS
in beiden Architekturen; **simuliert** x86 MEMORY/NATIVE/FILE und
x64 MEMORY Exit 0; **echt** x86 MEMORY (296×295), x64 NATIVE
(BMP 296×295×24) und x86 FILE je Exit 0 (25×25 mm, 300 dpi).

**64-Bit-DSM-Systeminstallation (2026-12-14 verifiziert):** Das
offizielle TWAIN-DSM-Release **2.4.3**
(`dsm_020403\windows\64\TWAINDSM.dll`) wurde unter
`output\twain\DSM64\twain_64.dll` gestagt (SHA-256
`F01F4ABB051C38DDDA4169F93E0878FD00D57FB3D95F472B497208D08BD0C783`)
und per `scripts\install-dsm64.ps1 -ConfirmInstall` (UAC, Exit 0)
als `C:\WINDOWS\System32\twain_64.dll` installiert. Vorher war
keine `twain_64.dll` vorhanden; der 32-Bit-DSM und die
Datenquellen blieben unverändert. `validate-twain.ps1` meldet
32-/64-Bit-DSM OK. Funktionstest mit **gelöschter**
`SNAPSCAN_DSM_PATH`: Client meldet
`DSM: C:\WINDOWS\System32\twain_64.dll`; `--list` Exit 0 (VueScan +
SnapScan) und **echter x64-Scan** (25×25 mm, 300 dpi) Exit 0
(IMAGEINFO 296×295, 261.960 B transferiert, `CLOSEDSM rc=0`).

**UI (automatisierter Smoke-Test, simuliert):** Fenster +
Buttons erscheinen; Vorschau-Klick fand einen Stack-Überlauf in
der DS-Zeichnung (`BITMAPINFO.bmiColors`, 0xC0000409) — **behoben
(eigenes Palette-Struct), neu gebaut und 2026-12-14 20:16
nachinstalliert** (`.bak-20261214-201630`; SHA-256
Staging==Installation danach belegt). **Vorschau-Nachweis mit Fix
bestanden:** BM_CLICK „Vorschau“ → Status „Vorschau bereit.“,
Prozess lebt (kein Absturz). Derselbe Test fand einen zweiten
Befund am „Scannen“-Pfad: trotz erfolgreichem simulierten Scan
„fehlgeschlagen (TWCC=0)“ + Fenster schließt nie, weil der
UI-Timer `collectFinishedScan()` nie erreicht (läuft nur in
DS-Entry-Aufrufen; `ENABLEDS` blockiert modal). **Behoben**
(`collectFinishedScanIfDone()` im Timer + Regressionstest
`[UI-Pfad]`, 115/115 grün). Neu gebaute `.ds` am 2026-12-14 um
20:54 installiert (`install-twain.ps1 -ConfirmInstall` Exit 0,
Backup `.bak-20261214-205448`, `validate-twain.ps1` OK).
**UI-Scan-Nachweis bestanden** (simuliert x86, BM_CLICK):
Vorschau ok, Scannen schließt das Fenster, `ENABLEDS rc=0`,
IMAGEINFO 295×295, 261.075 B, `CLOSEDSM rc=0`. Simulierte
Nicht-UI-Scans mit installierter `.ds`: x86 Exit 0, x64 (über
nachgebauten DSM dsm_020401) Exit 0, je 261.075 B. x64-UI-Pfad
nicht separat automatisiert (gleiche Quellbasis).

**Regression/Konkurrenz (2026-12-14):** TWAIN32→TWAIN64→TWAIN32-FILE
→Diag→WIA je Exit 0 (VueScan-Quelle unverändert sichtbar, kein
eigener VueScan-Gegenscan). Konkurrenz TWAIN↔TWAIN: zweiter Scan
Busy/Exit 4, erster vollständig (24.111.672 B). Konkurrenz
WIA→TWAIN: WIA mit Busy (0x8021000A) abgewiesen, aber das
installierte WIA-Paket `.40` (ohne Cross-Process-Guard) störte per
INQUIRY den laufenden Transfer (~95 % → ehrlicher Fehler).
**Konkurrenztest mit Paket `.41` (Mutex-only-Guard, installiert
21:08, `oem43.inf`) am 2026-12-14 FEHLGESCHLAGEN:** WIA sandte
21:09:23 trotz Guard ein INQUIRY in den laufenden TWAIN-Transfer
(600 dpi, 120×120 mm); TWAIN brach bei 18.998.364/24.247.800 B
(~78 %) ehrlich ab (`docs/device_locking.md`). Ursache:
`Global\`-Mutex-Instanz zwischen Benutzerprozess und SYSTEM-Dienst
nicht sichergestellt (Namespace/Privileg). **Fix gebaut:**
gemeinsame `ScannerLockGuard` (Dateisperre
`%ProgramData%\...\scanner.lock` + Mutex), Regressionstest
`testScannerLock` grün (Engine jetzt **196** Prüfungen; WIA 69,
TWAIN 115 unverändert; x64 Debug+Release CTest sequenziell 100 %,
TWAIN x86/x64 je 115/115). WIA-Paket `.42` + TWAIN-`.ds` gebaut/
gestagt/validiert und am 2026-12-14 installiert (UAC Exit 0;
`validate-twain.ps1` SHA OK; Treiber `.42`/`oem44.inf`).
**Konkurrenztest mit Fix bestanden, beide Richtungen:**
(1) TWAIN-Langscan (600 dpi, 120×120 mm) + WIA-Parallelstart →
WIA `file=busy` ohne INQUIRY (WIA-Log 21:53:15), TWAIN vollständig
(24.111.672 B, `CLOSEDSM rc=0`); (2) WIA-Langscan +
TWAIN-Parallelstart → TWAIN `file=busy` ohne
`ensureReady`/INQUIRY (TWAIN-Log 21:54:00, Exit 4, kein Bild),
WIA vollständig (24.100.390 B).

**IrfanView-App-Test (2026-12-14, Etappe 7):** IrfanView 4.76
(64 Bit) ist installiert (`i_view64.exe`, 32-Bit-TWAIN über Stub;
Korrektur früherer „nicht installiert“-Einträge). Quelle
`Epson 2480 Photo (SnapScan) (32-32)` gewählt. Einzelmodus
(300 dpi volle Fläche + 50 dpi): DS-UI-Scan jeweils erfolgreich
(Backend-Log `scan ok`, 26.910.840 B bzw. 424×584), IrfanView
zeigte **kein Bild**. Batch-Modus (300 dpi): Backend ok, **keine
Datei** im Zielordner. Diagnose per DS-Eingangs-Logging: Sequenz
`OPENDS → CAP/SET → ENABLEDS → DISABLEDS → CLOSEDS` ohne
`PENDINGXFERS`/`PROCESSEVENT` — die DS ignorierte `ModalUI=FALSE`
und blockierte modal in `ENABLEDS`; IrfanView erwartet sofortige
Rückkehr + Event-Steuerung (`MSG_XFERREADY`). **Fix gebaut:**
`ENABLEDS` mit `ModalUI=FALSE` jetzt modellose UI auf eigenem
Thread + sofortige Rückkehr, Fertigstellung per
Callback/`PROCESSEVENT` (`XFERREADY`/`CLOSEDSREQ`); Release x86/x64
gebaut, Mock-Tests 115/115 je grün. **Installation + Retest
bestanden (2026-12-15):** Fix-Build per `install-twain.ps1
-ConfirmInstall` installiert (UAC Exit 0, `validate-twain.ps1` OK);
IrfanView Einzel-Scan zeigt das Bild (2552×3507×24), Batch-Scan
speichert `ScanImage01.jpg` (899.477 B); Log-Sequenz: `ENABLEDS`
sofort → `PROCESSEVENT`-Polling → `IMAGENATIVEXFER` → `ENDXFER`.
Testclient-UI (simuliert, `ModalUI=FALSE`) x86 **und x64** je
erfolgreich (1.047.843 B, `CLOSEDSM rc=0`). Unabhängiger
Verify-Rerun 2026-12-15 (06:33–06:37) erneut bestanden
(Einzel: 2552×3507×24; Batch: `ScanImage02.jpg` 902.898 B);
installierte `.ds` SHA-256 == Staging (Stand ModalUI-Fix: x86 `4486C5D4…F014`,
x64 `2B675E75…C97`; aktuelle Hashes nach dem `ENDXFER`-Fix s. NAPS2-Abschnitt unten), `validate-twain.ps1` OK; TWAIN-Mock
115/115 je Architektur (Release-Testbinaries) Exit 0.

**NAPS2-App-Test (2026-12-15):** NAPS2 8.6.1 als portable ZIP
(GitHub-Release, SHA-256 `62EDD2B2…27AE`, keine
Systeminstallation) in den Temp-Ordner entpackt.
`--driver twain --listdevices` Exit 0
(`Epson 2480 Photo (SnapScan)`). Erster TWAIN-Scan
(1×1 Zoll/300 dpi/Farbe) speicherte das Bild, endete aber
mit `TWAIN error: SeqError`, Exit 1. Diagnose (NTwain-
TransferLogic als Referenz): die DS füllte die
`TW_PENDINGXFERS`-Struktur bei `MSG_ENDXFER` nicht
(`Count` blieb 1 → NTwain versuchte ein zweites,
nicht existierendes Bild) und kannte `MSG_RESET`
(Spec-Stepdown 6→5) nicht; `PENDINGXFERS.GET` meldete
zudem `EOJ` immer 0. **Fix:** `ENDXFER`/`RESET` füllen
`Count=0`/`EOJ=1` zurück, `GET` meldet `EOJ=1`, wenn ein
Bild bereitsteht (Flachbett-Einzelbild). Rebuild Release
x86/x64, Mock-Tests je 115/115 (ENDXFER-Prüfung auf
`Count=0`/`EOJ=1` verstärkt; `EOJ` allein genügte im
Zwischenstand nicht), Installation per `install-twain.ps1`
(UAC Exit 0, `validate-twain.ps1` OK; installierte
SHA-256 == Staging: x86 `9F4EDFA3…DE50`,
x64 `7CF52C26…E0FA4`). **Retest bestanden:** Exit 0 ohne
`SeqError` (`naps2-twain3.jpg`, 1.225 B). Regression mit
Fix-Build: Testclient-UI simuliert x86 Exit 0
(591×591, 1.047.843 B, `CLOSEDSM rc=0`); IrfanView-
Einzelmodus-Retest bestanden (Bild 2552×3507). NAPS2-
Konsole hat **keine** Option für die Scanner-UI
(`--help` geprüft) — der Scan lief UI-los über die
NTwain-Session der x64-App
(`docs/twain_application_tests.md`).

**NAPS2-GUI-UI-Scan + IrfanView64-Retest (2026-12-15):**
NAPS2-**GUI**-Profil „Epson 2480 Photo (SnapScan)“
(TWAIN-Treiber, „Scanner-Dialog verwenden“) angelegt und
per GUI gescannt: Die DS-Oberfläche öffnete im
`NAPS2.Worker.exe`-Prozess (PE x86 — NAPS2 lagert TWAIN in
einen 32-Bit-Worker aus), Log-Sequenz im 32-Bit-DS-Log:
`OPENDS` (echte Hardware erkannt) → `ENABLEDS` →
modellose UI (`ModalUI=FALSE`) → `PROCESSEVENT`-Polling →
echter Scan 2552×3507 px / 26.910.840 B (08:22:30–08:23:14)
→ `MSG_XFERREADY` → Transfer → `MSG_ENDXFER` →
`DISABLEDS`/`CLOSEDS`; das gescannte Bild wurde in der
NAPS2-GUI angezeigt. **Echter UI-Scan (32-Bit-DS) in
Fremd-App bestanden.** IrfanView64 (`i_view64.exe`) wurde
mit dem aktuellen Build erneut gefahren (08:35–08:39):
IrfanView routet TWAIN über seinen 32-Bit-Stub-Client
(`Plugins\STUB_P~1.EXE`); die DS-Oberfläche lief im
Stub-Prozess (32-Bit-DS, `twain32`-Log, `originId=185`),
echter Scan 2552×3507 px, `XFERREADY` → Transfer →
`ENDXFER`; Bild `*ScanImage001` in IrfanView64 angezeigt.
**Fazit Bitness:** Beide Fremd-Apps fahren die DS über
32-Bit-Hosts (NAPS2-Worker x86, IrfanView-Stub x86); ein
echter **x64-DS**-UI-Scan (64-Bit-DS via `twain_64`-DSM,
von einer 64-Bit-App mit UI gesteuert) ist in einer
Fremd-App weiterhin **nicht** gefahren (x64-UI bisher nur
simuliert über den Testclient belegt).

**Sample-App + Etappe-7-Abschluss (2026-12-15, D-018):**
Offizielle `twain_app_sample01` (x64 Release via Qt-5.15.2-qmake
in VS2022-Shell gebaut; nur Temp-Patches: `const char*`,
FreeImage/user32-Libs, `VerifySignature.cpp`, Release) gegen
System-DSM 2.4.3 + 64-Bit-DS gefahren. Zwei DS-Befunde behoben
und nachinstalliert (`validate-twain.ps1` OK; SHA-256
Staging==Installation x86 `FD8634C9…E517`, x64
`6535BA9D…B6255C`): **(A)** `MSG_GET` mit
`ConType=TWON_DONTCARE16` (0xFFFF) wurde als `TWCC_BADPROTOCOL`
abgelehnt — Wildcard jetzt akzeptiert (+Regressionstest,
**116 Prüfungen** je Architektur Debug+Release grün);
**(B)** ohne registrierten Callback blieb die Sample
(blockiert in `GetMessage`) nach fertigem Scan ohne
`PROCESSEVENT`-Poll hängen — `sendEvent` weckt jetzt den
`ENABLEDS`-Thread per `WM_NULL`. Retest unaided **bestanden**:
Sample speicherte `FROM_SCANNER_000001M.tif`
(2552×3507 px, RGB24, 25.088.886 B, Exit 0; nur
`ICAP_FRAMES`-`BADCAP` im Sample-Log, von ihr toleriert).
Regression Testclient echt x86+x64 (25×25 mm/300 dpi) je
Exit 0 (261.960 B). **Nicht durchgeführt (akzeptiert, D-018):**
GIMP-TWAIN (3.2.6 installiert, verifiziert kein
TWAIN-Plug-in vorhanden — nur u. a. `wia`), Acrobat (nicht
installiert), echter x64-DS-UI-Scan in Fremd-App (x64-UI nur
simuliert; Fremd-UI-Scans über 32-Bit-Hosts). Etappe 7 damit
**`GETESTET`** (2026-12-15). Details:
`docs/twain_application_tests.md`.

### Referenz (Etappe 1)

- VueScan-Vollscan durch Benutzer erfolgreich (2026-12-11), lesende
  PnP/`pnputil`-Erhebungen (`docs/architecture.md`).

## Fehlgeschlagene Tests / Auffälligkeiten

- **Früherer Mock-Lauf (vor Fix, nicht der Endstand):** Test hing wegen UB
  (zwei Temporär-Vektoren im Iteratorbereich) — behoben, danach grün (s. o.).
- **Einmalige 120-s-Öffnung** bei einem `--test`-Lauf (20:59:13→21:01:13,
  `logs/hw-test.log`); Transaktionen danach sofort OK, spätere Opens ~90 ms.
  Ursache ungeklärt (Idle/Wake vermutlich), nicht reproduziert.
- Keine Fehlschläge im Endstand (Debug/Release/Hardware s. o.). Die
  Etappe-3-Zwischenbefunde oben (Chunk-Upload, Bootloader-Hangs) sind
  behoben und durch Test B (18:54) + Mocks abgedeckt.
- **Etappe 4, Mock-Zwischenstand:** Kalibrier-Akkumulation zunächst
  flach über den Chunk → Mock-Absturz (`0xC0000005`); behoben durch
  zeilenweise Verschachtelung wie SANE, danach 143/143 grün.
- **Etappe 4, Abbruch-Automatisierung (Zwischenversuche):** Ctrl-C
  per Skript an Prozesse ohne eigene Konsole wirkte nicht sicher;
  abgewürgte Läufe hinterließen den Scanner pausiert (Trennzyklus
  nötig). Maßgeblich bestanden durch echtes Ctrl+C des Benutzers
  (Test F); Details `docs/hardware_test.md`. Die Zwischen-Logs
  (`hw4-testF.log`, Konsolen-Texte) sind git-ignorierte Lokal-Artefakte.
- **Etappe 4, Abschluss-Wait (Tests A/E):** 30-s-Warnung nach
  `RELEASE` („nicht bereit“), Bild dennoch vollständig/`Completed`;
  alle anderen Läufe ~2,7 s. Ursache ungeklärt (beobachtet).
- **Etappe 5 Live, Paint-Abbruch-Meldung (2026-12-13):** X-Schließen
  des Scanfensters ohne Vorschau zeigt „es konnte kein Bild vom
  Gerät übertragen werden“, obwohl im Dienst-Log kein Transfer und
  **kein** Treiberfehler auftreten (alle Reads `S_OK`). Kein
  Gegenbeweis verfügbar (Hamrick = kein WIA-Gerät). Als App-Ebene
  geführt, Ursache **ungeklärt** (Details Etappe-5-Live oben).
- **Etappe 5 Live, WFS-Papierquelle (.31–.36, behoben in .37):**
  „Fehler beim Initialisieren der ausgewählten Papierquelle.“
  Reproduzierbar in .31–.36; sämtliche WFS-Reads (`4125, 3103,
  6165, 6166, 6147, 6148, 6154, 6155, 6164, 4103`) lieferten `S_OK`
  und plausible Werte, danach kein weiterer Treiber-Call. Ursache:
  `WIA_IPA_DATATYPE` (4103) READ/NONE erfüllt WFS’ LIST/RANGE-
  Erwartung aus `GetPropertyAttributes` nicht. .37 definiert
  DATATYPE/COMPRESSION ehrlich als RW+LIST und synchronisiert
  DATATYPE-Writes; WFS-Vorschau/Scan danach bestanden (s. o.).

## Nicht durchgeführt (ehrlich)

- ~~2400 dpi, 16 Bit nur Mock~~ — **erledigt 2026-12-14 (Etappe 6):**
  klein hardware-getestet (2400 RGB24/RGB48, 1200 Grey16, 300
  Grey8/BW1; s. Etappe 6 oben). ~~Transparency/TPO/ADF bleiben
  nicht geprüft (von der Engine abgelehnt)~~ — **Etappe 8a
  2026-12-15:** TPU-Erkennung hardware-geprüft (nur INQUIRY),
  Filmscan ausstehend; ADF weiter abgelehnt.
- TIFF/PNG/JPEG: nicht implementiert (nur BMP24/BMP48/BMP1 bzw.
  WIA-24-Bit-BMP).
- Kein Hardwaretest mit abgestecktem/falschem Gerät (nur Mock).
- Pixelgenauer VueScan-Vergleich: nicht durchgeführt (JPEG/Wasserzeichen; visueller Vergleich s. Test C).
- Kein USBPcap-Mitschnitt (Treiber nicht installiert).
- WIA-Livetests A–G: **2026-12-13 durchgeführt**, WFS-Nachtrag
  **2026-12-14 (.37) bestanden** (s. Etappe-5-Live oben) —
  ausstehend bleibt nur die Produktions-Signierung (O-006;
  Testsignatur nur Entwicklung, D-013) — Test E (NAPS2) am
  2026-12-15 bestanden (s. o.).
- Kein Build auf leerem Rechner (nur dieses eingerichtete System nach
  `README.md`-Schritten: VS BuildTools + CMake + SDK).
- ~~Kaltstart mit `HWST & 0x02` nicht reproduziert~~ — **erledigt
  2026-12-12** (Test B, s. o.).

## Etappe 8a — Transparency-Quelle (2026-12-15, tatsächlich ausgeführt)

- **Mock (keine Hardware):** `snapscan-tests` x64 Debug+Release
  **224/224** bestanden (25 neue 8a-Prüfungen: Quellen-/Filmtypen-
  Tabelle, HCFG-Erkennung inkl. 2580-Bereich, quellenbezogene
  Validierung, fehlende TPU ohne SET WINDOW, vollständiger
  TPO-Mockscan mit Passen `0x82`/`0x89`, Rückkehr zu Flatbed);
  `snapscan-wia-tests` und Core-CTest grün; **TWAIN x86+x64
  Debug+Release je 116/116** (unverändert, `build-twain.ps1 -RunTests`).
- **Diag (gerätefrei):** `--list-sources` Exit 0 (Quellen/Filmtypen
  aus der Tabelle); `--capabilities` enthält die Quellen.
- **Hardware (nur Erkennung, kein Scan):** `--transparency-info`
  Exit 0 — HCFG `0xBD` (TPO gesetzt, ADF nicht), Epson-HCFG `0x01`,
  Bereich 55×125 mm. **Kein** Filmscan gefahren (Filmmaterial/
  Halter-Verfügbarkeit offen; s. `docs/film_scan_test_matrix.md`).
- **Nicht durchgeführt (8a):** Hardware-Filmscans B–H, Negativ-
  Verarbeitung (8b), TWAIN/WIA-Film (8c), Digital-ICE (nicht
  angeboten, für 2480 nicht belegt).

## Etappe 8b — Filmverarbeitung (2026-12-16, tatsächlich ausgeführt)

- **Synthetisch/Mock (keine Hardware):** `snapscan-tests` x64
  Debug+Release **245/245** bestanden (21 neue 8b-Prüfungen:
  BW-Invertierung in 8/1 Bit, keine Doppel-Invertierung,
  Roh-Passthrough, Farbnegativ manuell/auto/ohne Maske inkl.
  Rand-Median mit Ausreißer, 16-Bit-Werterhalt, `cropImage()`,
  Engine-Mockscans Farbnegativ + Rohvariante, TIFF RGB48/Grau
  mit bekannten Pixeln); Core-CTest (Debug+Release) 3/3 grün.
  **TWAIN x86+x64 Debug+Release je 116/116** (`build-twain.ps1
  -RunTests`, nur Staging gebaut — installiert wurde nichts).
- **Diag (gerätefrei):** `--list-sources` zeigt Filmtypen mit
  `verarbeitung=ja` (HW `nein`); `--help` listet die neuen
  Film-Flags.
- **Hardware: nicht durchgeführt (8b).** Kein Halter/Film
  verfügbar (Benutzerangabe 2026-12-15) ⇒ keine Filmscans B–F,
  kein TIFF-Hardwaretest E, kein Quellenwechsel an der Hardware.
  Simulierte Ergebnisse werden nicht als Hardware-Ergebnisse
  geführt (`docs/film_scan_test_matrix.md`).
- **Nicht in 8b:** automatische Rahmenerkennung, Scanner-Batch
  (beide optional/später), Digital ICE (nicht angeboten),
  TWAIN/WIA-Film (8c).

## Etappe 8c — Windows-Integration Film (2026-12-16, tatsächlich ausgeführt)

- **TWAIN (Mock, simuliertes Backend, keine Hardware):**
  `snapscan-twain-tests` **143/143** je Architektur (x86+x64) und
  Konfiguration (Debug+Release, `build-twain.ps1 -RunTests`, nur
  Staging `output\twain\` gebaut — installiert wurde nichts).
  Neu geprüft: `ICAP_LIGHTPATH`/`ICAP_FILMTYPE` GET/SET/RESET/
  QUERYSUPPORT + BADVALUE, Filmtyp-Projektion (NEGATIVE+RGB →
  ColourNegative, +Grau → BWNegative), quellenabhängige
  `ICAP_PHYSICALWIDTH` (55 mm in Zoll), Parameter-Mapping
  (Transmissive → `ScanSource::Transparency`), Negativ auf Flatbed
  ehrlich abgelehnt, simuliertes Backend wendet Filmverarbeitung
  echt an (Meldung weist sie aus).
- **WIA (reine Übersetzung + simuliertes Backend):**
  `snapscan-wia-tests` **83/83** x64 Debug+Release (CTest-äquivalent
  direkt gefahren). Neu: Film-Item Slide/Farbnegativ/SW-Negativ →
  `Transparency` + Engine-Filmtyp, Farbnegativ nur mit Farb-Intent,
  Nicht-Slide am Flachbett abgelehnt, Filmflächen-Grenze 55×125 mm,
  simulierte Inversion am Muster (fast schwarze Maske) vs.
  Positiv-Referenz (roter Rahmen).
- **Core/Regression:** `snapscan-tests` **245/245** x64
  Debug+Release; CTest sequenziell Debug+Release je **3/3 (100 %)**.
- **Pakete/Installation (2026-12-16 auf Zuruf ausgeführt):**
  TWAIN-`.ds` Release x86 SHA-256 `2873E481…F2C8`, x64
  `62CB8553…443` (vollständig in `HANDOVER.md`) via
  `scripts\install-twain.ps1 -ConfirmInstall` installiert
  (Exit 0; Vorgänger als `.bak-20261216-063737` gesichert;
  `validate-twain.ps1` OK, SHA Staging == Installation).
  WIA-Paket `0.1.0.43` mit dem vorhandenen Testzertifikat
  (Store `CurrentUser\My`, Thumbprint `6D2F3663…36D`) signiert
  (DLL SHA-256 `9684821D…BDCC1`, CAT `B315BA5C…ACFA2`;
  Reihenfolge DLL→CAT→Signatur wie `build-driver.ps1`) und via
  `driver\install-driver.ps1 -ConfirmInstall` installiert
  (pnputil Exit 0; Bindung jetzt `0.1.0.43`/`oem45.inf`,
  Gerätestatus OK; Log `driver\logs\install-20261216-063747.txt`).
  `signtool verify` meldet Kettenfehler zum Testzertifikat
  (erwartbar); pnputil akzeptierte das Paket im bestehenden
  Testmodus. An Signatur-/Sicherheits-/Testmodus-Einstellungen
  wurde nichts geändert. Vor der Installation war das Paket
  unsigniert gestagt (`validate-driver` ohne Paketfehler).
- **Hardware/App: nicht durchgeführt (8c).** Keine Filmscans
  (kein Halter/Film), keine Fremd-App-Filmtests und kein
  WIA-Dienst-/App-Live-Nachweis mit den installierten
  8c-Paketen (nur PnP-Bindung + Validierungen s. o.; Flachbett-
  Regression s. nächster Punkt). B–H bleiben ausstehend
  (`docs/film_scan_test_matrix.md`); simulierte Ergebnisse werden
  nicht als Hardware-Ergebnisse geführt.
- **Schritt 2 Regression mit installierten Paketen (2026-12-16
  tatsächlich ausgeführt):** TWAIN-Listen über System-DSMs
  (`twain_64.dll`/`twain_32.dll`) zeigen die installierte
  8c-`.ds` (je Exit 0); simulierter TWAIN-Scan x64 über die
  installierte `.ds` Exit 0 (BMP 28.812 B, 100 dpi 25×25 mm);
  **echte Flachbett-Scans** 300 dpi 25×25 mm: TWAIN x64 Exit 0
  (296×295 RGB24, 261.960 B), TWAIN x86 Exit 0 (gleiche Maße/
  Größe), WIA gegen `.43` Exit 0 (262.014 B); WIA `--list`/
  `--properties` Exit 0 (Flatbed-Item unverändert; das
  Film-Item ist mit dem vorhandenen Testclient nicht
  auslesbar, weil er hart das Flatbed-Item wählt — Live-Nachweis
  des Film-Baums damit **nicht durchgeführt**, Mock-Ebene s. o.).
  Fremd-App-Filmtests und Hardware-Filmscans B–H weiterhin
  **nicht durchgeführt** (kein Halter/Film); die Scans oben sind
  Flachbett-Regression über DSM-/WIA-APIs mit Projektclients,
  keine Fremd-App- oder Filmnachweise.

## Etappe 9a - Build, Version, QA (2026-12-17, tatsächlich ausgeführt)

- **Version:** `SNAPSCAN_PRODUCT_VERSION "0.1.0-alpha.1"` zentral in
  `CMakeLists.txt` (einmalig; als C-String-Literal definiert),
  `include/snapscan/version.h`; Windows-VERSIONINFO-Ressourcen
  (`resources/version.rc.in`) in SnapScanWIA.dll, SnapScanTWAIN32/64.ds,
  snapscan-diag, snapscan-wia-test, snapscan-twain-test32/64,
  snapscan-tests/wia-tests/twain-tests. Geprüft:
  `snapscan-diag --version` = `snapscan-diag 0.1.0-alpha.1`; PowerShell
  `VersionInfo`: FileVersion/ProductVersion `0.1.0-alpha.1` für WIA-DLL,
  TWAIN32/64, TWAIN-Testclients, WIA-Testclient, Diag. TWAIN-Identität
  `SnapScan-Windows 0.1.0-alpha.1`, WIA-Property
  `WIA_DPA_FIRMWARE_VERSION` `0.1.0-alpha.1` (Quelle).
- **Laufzeit:** `CMAKE_MSVC_RUNTIME_LIBRARY` statisch (`/MT` Release,
  `/MTd` Debug). `dumpbin /dependents` (Release): snapscan-diag nur
  SETUPAPI/CFGMGR32/KERNEL32; SnapScanWIA.dll nur WIA-/OLE-/System-DLLs;
  SnapScanTWAIN64.ds nur SETUPAPI/CFGMGR32/ADVAPI32/USER32/GDI32/
  COMCTL32/KERNEL32; kein VCRUNTIME/MSVCP.
- **Builds:** `build\Debug` und `build\Release` x64 erfolgreich
  (MSVC 19.44, SDK 10.0.26100.0); TWAIN Release x64/x86 via
  `scripts\build-twain.ps1 -Configuration Release -RunTests` erfolgreich.
- **Tests (direkt ausgeführt):** `snapscan-tests` **245/245** x64
  Debug+Release; `snapscan-wia-tests` **83/83** x64 Debug+Release;
  `snapscan-twain-tests` **143/143** x64 Debug+Release sowie Release
  x86. CTest sequenziell: Debug 3/3 (100 %, 21,8 s), Release 3/3
  (100 %, 4,4 s). TWAIN x86/x64 Debug in 9a nicht neu gebaut.
- **WIA-Paket:** `driver\build-driver.ps1 -Configuration Release`:
  Staging unsigniert (SnapScanWIA.dll 756.736 B mit Version
  `0.1.0-alpha.1`, INF `DriverVer=12/17/2026,0.1.0.44`, CAT unsigniert).
  `driver\validate-driver.ps1` Exit 0: alle Inhalte/Exporte/Versionen OK,
  CAT nicht vertrauenswürdig signiert (erwartet). `Inf2Cat`/`infverif`
  nicht vorhanden (WDK nicht installiert) - **nicht durchgeführt**.
  Live-Bindung unverändert `0.1.0.43`/`oem45.inf`, Status OK; keine
  Signatur-/Sicherheits-/Testmodus-Änderung.
- **TWAIN-Validierung:** `validate-twain.ps1` Exit 1 wegen erwarteter
  SHA-256-Differenz Staging (neuer 0.1.0-alpha.1-Build) gegenüber
  installiertem 8c-Stand (bewusst nicht neu installiert, da Installation
  Admin/Systemänderung und nicht freigegeben). Exporte/Maschinen/DSM
  weiterhin OK.
- **QA-Matrix:** `docs/qa_test_matrix.md` mit allen geforderten
  Funktionen und ehrlichen Statusangaben (u. a. Hardware-Filmscans B–H
  ausstehend, USB-Trennung während Scan nicht durchgeführt,
  frische-Win11-/VM-Tests ausstehend, Produktionssignierung blockiert).
- **9b/9c:** noch offen (Installer, System-Check, Lizenzen, Release-
  Artefakte, GitHub Actions); Ergebnisse werden hier nachgetragen.

## Etappe 9b - Installer, System-Check, Skripte (2026-12-17, tatsächlich ausgeführt)

- **Builds:** `snapscan-system-check.exe` und `snapscan-setup.exe` in
  Debug und Release x64 erfolgreich gebaut (MSVC 19.44, SDK 10.0.26100.0);
  Setup mit eingebettetem `asInvoker`-Manifest, `/MANIFEST:NO` gegen
  Duplikate. Keine neuen Warnungen/Fehler.
- **Neue CTest-Tests (Debug+Release je 6/6, 100 %):**
  - `snapscan-system-check-smoke`: `--version` = `snapscan-system-check
    0.1.0-alpha.1`, `--help`, `--report` schreibt UTF-8-Bericht mit allen
    7 Abschnitten (System, Scanner/USB-Bindung, WIA, TWAIN, Firmware,
    Laufzeit/Bibliotheken, Rechte/bekannte Probleme) und realen Daten;
    keine Schreibzugriffe. Zusätzlich manuell `diagnose-snapscan.ps1`
    Exit 0 und Bericht geprüft.
  - `snapscan-setup-cli`: `--version`, `--help` (inkl.
    `--validate-payload`), unbekanntes Argument Exit 2. Zusätzlich
    `snapscan-setup.exe --validate-payload --payload <Staging>` Exit 0
    mit `Ergebnis: OK` (alle erwarteten Dateien vorhanden; Platzhalter
    LICENSE/THIRD_PARTY_NOTICES wurden nur für den temporären Test
    angelegt, nicht im Repo).
  - `snapscan-installer-dryrun`: baut temporäre Nutzlast aus Repo- und
    Release-Binaries und prüft: Master-Dry-Run OK/SKIPs ohne Schreiben
    von `Packages`/`Firmware`/`Config`; USB ohne `-ConfirmUsbBinding`
    FAIL/Exit 1; mit Zustimmung SKIP/Exit 0; ungültige `esfw41.bin`
    (64000 Nullbytes) FAIL/SHA-Meldung; gültige lokale Firmware
    (64000 B, Referenz-SHA) SKIP; keine Komponente Exit 2; echte
    Installation ohne `-ConfirmInstall` Exit 2; fehlende Quelldatei
    FAIL; Uninstall-Dry-Run OK und fremde Datei bleibt unberührt;
    Uninstall ohne `-ConfirmUninstall` Exit 2; Update-Dry-Run explizit
    OK/SKIPs; Diagnose Exit 0 + Bericht; Status Exit 0; Recovery-Dry-Run
    Vorschau ohne Änderung.
- **Manueller GUI-Durchlauf:** **nicht durchgeführt** (kein Klicken der
  10-Schritt-Strecke/UAC-Abfragen auf diesem Rechner, um Live-Bindung
  und System nicht ungefragt zu ändern; `snapscan-setup.exe` nur als
  CLI/Smoke gestartet). Echte WIA-Neuinstallation, echte
  Deinstallation/Update/Wiederherstellung und reale Firmware-Kopie:
  **nicht durchgeführt**; Dry-Run-Ergebnisse sind keine Live-Nachweise.
- **Dokumentation:** `docs/qa_test_matrix.md` Abschnitt 6 aktualisiert,
  Skripte in `scripts/` (ASCII-only, Parserprüfung 12/12 Dateien ohne
  Fehler). Offen/blockiert bleiben unsignierte WIA-Live-Installation auf
  unverändertem Windows 11, frische Win11-/VM-Tests, Hardware-Filmscans.

## Etappe 9c - Lizenzen, Release-Pakete, GitHub-Vorbereitung (2026-12-17, tatsächlich ausgeführt)

- **Setup-Fund und Fix:** Der erste Lauf von
  `scripts\package-release.ps1` erzeugte das Setup-Paket, aber
  `--validate-payload` schlug fehl (`Die angehaengte Nutzlast konnte
  nicht entpackt werden`). Ursache: `extractAppendedPayload` las zur
  ZIP-Signaturprüfung 4 Bytes, setzte den Dateizeiger vor dem Kopieren
  aber nicht auf `zipOffset` zurück, sodass der entpackten ZIP die
  ersten vier Bytes (`PK..`) fehlten. Fix in
  `tools\snapscan-setup\setup_process.cpp` (Seek zurück nach der
  Signaturprüfung); `snapscan-setup` Debug und Release neu gebaut
  (MSBuild Exit 0).
- **Release-Paketierung (zweiter Lauf, `-SkipBuild`, Exit 0):**
  - `SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe` (3.002.934 B,
    Nutzlast-ZIP 2.539.558 B, angehängt) → `--validate-payload`:
    angehängte ZIP erfolgreich entpackt und validiert,
    `Ergebnis: OK`.
  - `SnapScan-Windows-0.1.0-alpha.1-Portable.zip` (5.277.578 B, 86
    Einträge), `-WIA-UNSIGNED.zip` (393.726 B, 15 Einträge),
    `-TWAIN-x86.zip` (475.239 B, 7 Einträge), `-TWAIN-x64.zip`
    (543.917 B, 7 Einträge).
  - ZIP-Inhaltsprüfung: 0 `.bin`/Firmware-Einträge in allen vier ZIPs.
  - `release\SHA256SUMS.txt` erzeugt; alle 5 SHA-256-Werte per
    `Get-FileHash` nachgerechnet → alle `match=True` (Setup
    `e9f8dbd4…6fd2`, Portable `210790fa…e701`, WIA `1ca9a0c7…1d24`,
    TWAIN-x86 `a4e0b688…56f9`, TWAIN-x64 `9abb2527…cb97`). Prüfsummen
    sind keine Signatur. (Paketierung nach finaler Doku-Aktualisierung
    erneut gelaufen; WIA-/TWAIN-Hashes unverändert.)
- **CTest nach dem Fix (sequenziell):** Release **6/6** (53,23 s),
  Debug **6/6** (51,50 s), 100 %; alle Suiten (Core/WIA/TWAIN inkl.
  Zählungen aus 9a, `snapscan-system-check-smoke`, `snapscan-setup-cli`,
  `snapscan-installer-dryrun`) bestanden.
- **Lizenzen/Doku:** `LICENSE` (GPL-2.0-or-later-Arbeitsannahme, O-007
  offen), `THIRD_PARTY_NOTICES.md`, `docs/licenses.md`,
  `release/{RELEASE_NOTES,INSTALLATION_DE,INSTALLATION_EN,KNOWN_ISSUES,TEST_REPORT}.md`,
  `DECISIONS.md` (D-022), README/AGENTS/CHANGELOG/ROADMAP/
  PROJECT_STATUS/HANDOVER/QA-Matrix aktualisiert.
- **GitHub Actions/Issue-Templates:** `.github/workflows/build.yml`
  (windows-latest, x64 Release, TWAIN-Build+Mock-Tests, WIA-Staging,
  CTest, Paketierung, Upload nur als Workflow-Artefakt,
  `permissions: contents: read`, keine Signatur/kein Release/Push) und
  `.github/ISSUE_TEMPLATE/*` angelegt. **Nicht ausgeführt:** Lauf auf
  GitHub (kein Remote/keine Freigabe).
- **Nicht durchgeführt:** GUI-Klickstrecke, echte Installation/
  Deinstallation/Update/Wiederherstellung, reale Firmware-Kopie,
  frische Win11-/VM-Tests, Hardware-Filmscans B–H, Fremd-App-Filmtests,
  `Inf2Cat`/`infverif` (WDK fehlt). Kein Push/Release/Tag.

## Noch notwendige Tests (geplant, abhängig von `ROADMAP.md`)

| Etappe | Testart | Zweck |
|---|---|---|
| 3 | Hardwaretest | **erledigt 2026-12-12 (Tests A–D bestanden, s. o.)** |
| 4 | Manueller Hardwaretest | **erledigt 2026-12-12 (Tests A–G bestanden, s. o.)** |
| 5 | Automatisch + Hardwaretest | 5a/5b automatisch (67 Prüfungen); Live A–G **2026-12-13 test-signiert durchgeführt**, D-WFS-Nachtrag **2026-12-14 (.37) bestanden**, **Test E (NAPS2) 2026-12-15 bestanden** (A/B/C/D-Paint/D-WFS/E/F/G bestanden) — s. Etappe-5-Live oben; Produktions-Signierung O-006 bleibt für den Vertrieb offen |
| 6 | Automatisch + Hardwaretest (begrenzt) | **2026-12-14 durchgeführt:** 191+69 Mock grün (Debug+Release, CTest sequenziell), HW klein 300–2400 dpi/alle Tiefen OK, WIA `.39` 300/2400 dpi Exit 0, **A4@600 2026-12-15 Exit 0**, **isolierte Einzelparameter 2026-12-15 geprüft**, **übrige dpi-Stufen 50–400 HW 2026-12-15 Exit 0** (s. Etappe-6 oben); **Etappe 6 `GETESTET` 2026-12-15 (D-017)** — VueScan-Neuvergleich als akzeptierte Lücke, Halftone bewusst nicht angeboten |
| 7 | Automatisch + DSM + Hardware/App-Tests | **2026-12-14 durchgeführt:** 115 TWAIN-Mock je Architektur grün (Debug+Release), DSM-`--list` x86/x64 Exit 0, **DS installiert**, simulierte + echte Scans x86 (MEMORY/FILE) und x64 (NATIVE) Exit 0, Regression TWAIN→Diag→WIA Exit 0, Konkurrenz TWAIN↔TWAIN Busy ok, UI-Vorschau- + UI-Scan-Nachweis mit Fixes bestanden (simuliert x86; Collect-Fix-`.ds` 20:54 installiert); IrfanView 4.76: Ersttest App empfing nichts (Ursache `ModalUI=FALSE` ignoriert); **Fix installiert 2026-12-15, Retest bestanden** (Einzel: Bildanzeige 2552×3507; Batch: JPG 899.477 B), Testclient-UI simuliert x86+x64 je Exit 0; **NAPS2 8.6.1 (portable) TWAIN 2026-12-15 bestanden** (nach `ENDXFER`/`RESET`-Fix, s. Etappe-7-Abschnitt; WIA-Test E ebenfalls bestanden); **Sample-App x64 2026-12-15 unaided bestanden** (TIFF 2552×3507 RGB24, 25.088.886 B; DS-Fixes DONTCARE16 + Thread-Weckruf, D-018; Mock jetzt 116/116); GIMP 3.2.6 ohne TWAIN-Plug-in verifiziert + Acrobat nicht installiert + x64-Fremd-UI nicht gefahren = akzeptierte Lücken (D-018, **Etappe 7 `GETESTET`**); WIA-Paket `.42` (Zwei-Ebenen-Sperre) installiert + Konkurrenztest WIA↔TWAIN beide Richtungen bestanden (`.41`-Mutex-only-Guard war im Live-Test fehlgeschlagen, s. Etappe-7-Abschnitt); 64-Bit-DSM **2.4.3 systeminstalliert** (SHA-256 `F01F4ABB…D08BD0C783`) + echter x64-Scan über System-DSM ohne `SNAPSCAN_DSM_PATH` Exit 0; **NAPS2-GUI-UI-Scan + IrfanView64-Retest 2026-12-15 bestanden** (jeweils 32-Bit-DS über 32-Bit-Host; x64-DS-UI in Fremd-App nicht gefahren = akzeptierte Lücke D-018, s. Etappe-7-Abschnitt) — s. `docs/twain_application_tests.md` |
| 8 | Durchlichteinheit (TPU) | **8a 2026-12-15:** Mock 224/224 + TWAIN 116/116 je Arch., Hardware-Erkennung bestanden (nur INQUIRY). **8b 2026-12-16:** synthetisch 245/245 + TWAIN 116/116 je Arch. (Staging), TIFF-Schreiber belegt. **8c 2026-12-16:** TWAIN 143/143 je Arch./Konfig., WIA 83/83, Core 245/245, CTest 3/3 je Konfig.; Pakete 2026-12-16 installiert (TWAIN-`.ds` x86/x64, WIA `0.1.0.43`/`oem45.inf`, Validierung OK); Hardware-Filmscans B–H + App-Filmtests ausstehend (kein Halter/Film) — s. `docs/film_scan_test_matrix.md` |
| 9 | Gesamtabnahme | Alle obigen Prüfungen gegen die Anforderungen aus Etappe 1 |

## Bekannte Regressionen

- Keine. Frühere Etappe-2-Zwischenfehler (s. o.) sind behoben und durch die
  grünen Läufe abgedeckt.

## Pflegehinweis

Nach jedem Testlauf (auch Fehlschlag) in dieser Sitzung aktualisieren und in
`HANDOVER.md` darauf verweisen. Etappen erst dann auf `GETESTET` setzen,
wenn ihre Abnahmekriterien hier nachgewiesen sind.
