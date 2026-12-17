# HANDOVER.md — Übergabe an das nächste KI-Modell

> 2026-12-17 · Epson Perfection 2480 Photo, Windows 11 x64 im Testmodus, WIA 0.1.0.44 lokal testsigniert. A4-Farbscans (210 × 297 mm) bei 150, 300 und 600 dpi bestanden. WIA-Transfer, BMP-Maße, Auflösung, Dateilänge und Farbdaten geprüft. Messwerte in [release/TEST_REPORT.md](release/TEST_REPORT.md). Bilder und Logs nur lokal unter build/a4-wia-01/. Kein neuer Build.

> 2026-12-17 · Hardwareabnahme WIA auf diesem PC (TESTSIGNING in SystemStartOptions). Abweichung zur alten Hamrick-Bestandsaufnahme: vor Test bereits SnapScan oem45.inf .43, Farbscan OK. Nach Freigabe lokale Kopie aus dem SHA-256-geprüften Portable-Release v0.1.0-alpha.1 mit vorhandenem SnapScan-Testzertifikat signiert, Katalog für INF und DLL geprüft, per PnPUtil installiert. Aktiv bleibt oem46.inf 0.1.0.44, registrierte DLL hashgleich zur signierten Kopie. WIA real-usbscan, 50 × 50 mm, Farbe 150 dpi 295 × 295 und Grau 300 dpi 590 × 590 (24-Bit-BMP mit identischen Kanälen) erfolgreich, BMP-Längen geprüft. Portable-Direktscan 150 dpi 296 × 295 OK. Dateien in build/hw-check-2110/ nur lokal. Keine Sicherheitsänderung, GitHub-Paket weiterhin unsigniert. Firmware bereits geladen, Rev. 1.14. Kein Kaltstart, kein Upload der Oktober-Version, kein GUI- oder Vollflächentest. README und release/TEST_REPORT.md dokumentieren den Windows-11-Test. Kein neues Binärpaket. Nächster Schritt bei Bedarf separater Kaltstarttest.


> 2026-12-17 · D-024 ersetzt die Beschränkung aus D-023 für das ausdrücklich freigegebene unsignierte Pre-Release v0.1.0-alpha.1. Setup sucht lokal und lädt nach Zustimmung epson12204.exe. Zwei feste SHA-256/Größen-Paare. Keine Firmware im Paket. Release-Build inkl. TWAIN x86/x64 und WIA, CTest 6/6, alle fünf Paketprüfsummen und vier ZIPs OK. Online-/Offline-Extraktion, Diagnose und DryRun OK. Fehlende Zustimmung und falsches Paket abgelehnt. Oktober-Firmware und GUI nicht am Gerät getestet. O-007 offen. 2026-12-17 · Veröffentlichung abgeschlossen. https://github.com/basti0772/snapscan/releases/tag/v0.1.0-alpha.1 ist öffentlich (Pre-Release, kein Entwurf). GitHub Actions 50111665020 erfolgreich inklusive TWAIN x86/x64, CTest, Paketierung und SHA-256. API bestätigt alle 5 Pakete plus SHA256SUMS.txt. Tag und origin/main = 7d4d6d5. Öffentliche Builds haben eigene Prüfsummen. Veröffentlichung über GitHub-App, frühere Anmeldehinweise hinfällig. Lokalen main mit logs/ und alten codex/public nicht pushen. Für Folgearbeiten von origin/main ausgehen. Offen sind GUI-/Gerätetest mit Oktober-Firmware, Signierung und Lizenzprüfung.


> 2026-12-17 · D-023 hat Vorrang vor älteren Sperrvermerken. Quellcode für basti0772/snapscan freigegeben. Keine Firmware, lokalen Logs oder Binärreleases. O-007 bleibt fachlich offen.
> x64 Debug und Release gebaut. Sandbox je 4/6 (ProgramData-Sperre und Get-FileHash), außerhalb je 5/6. Installer-DryRun separat je bestanden mit PSModulePath=%SystemRoot%\System32\WindowsPowerShell\v1.0\Modules für CTest. Kein neuer Hardwaretest.
> Nächster Schritt nach dem Push ist die Prüfung des GitHub-Actions-Laufs. Für Folgeänderungen auf dem öffentlichen Stand aufbauen, lokale Historie mit logs/ nicht zusammenführen.


> **Dieses Dokument muss jederzeit allein genügen, um die Entwicklung
> fortzusetzen.** Stand: 2026-12-17 (**Etappe 9a/9b/9c abgeschlossen**;
> lokale Commits: 9a `50576cd`, 9b `b84abc6`, 9c = dieser Commit s.
> `git log -1`). Kein Push, kein Remote, keine Veröffentlichung.

**STAND 2026-12-17:**
- **Etappe 9a (Commit `50576cd`):** zentrale Produktversion
  `0.1.0-alpha.1` (`include/snapscan/version.h`, VERSIONINFO in WIA-DLL,
  TWAIN-`.ds`, Diag, Testclients; CMake-Projektversion bleibt `0.1.0`),
  statische Release-Laufzeit `/MT`, WIA-INF `DriverVer 12/17/2026,0.1.0.44`
  numerisch validiert, QA-Matrix `docs/qa_test_matrix.md`.
- **Etappe 9b (Commit `b84abc6`):** natives Win32-Setup
  `snapscan-setup.exe` (DE/EN, 10 Seiten, 7 Komponenten, `asInvoker`,
  angehängte Nutzlast-ZIP mit Footer `uint64 size + SNPZIP01`, CLI
  `--version/--help/--validate-payload/--payload/--report`),
  `snapscan-system-check.exe` (rein lesend, 7 Abschnitte, UTF-8-Bericht),
  Skripte `scripts/snapscan-common.ps1`, `install-snapscan.ps1`,
  `uninstall-snapscan.ps1`, `update-snapscan.ps1`, `diagnose-snapscan.ps1`,
  `status-snapscan.ps1`, `recover-driver.ps1`; Dry-Run-/CLI-/Abbruchtests.
- **Etappe 9c (dieser Commit):** `LICENSE` (Arbeitsannahme
  GPL-2.0-or-later; O-007 weiterhin Veröffentlichungsblocker),
  `THIRD_PARTY_NOTICES.md`, `docs/licenses.md` aktualisiert,
  `release/*.md` an 9b/9c-Stand angepasst, `scripts/package-release.ps1`
  (baut Release, TWAIN, WIA-Staging; erzeugt Setup-EXE mit angehängter
  ZIP-Nutzlast, Portable-/WIA-/TWAIN-ZIPs, `SHA256SUMS.txt`; prüft
  Setup real per `--validate-payload` und verbietet `*.bin`),
  `.github/workflows/build.yml` (build/testet, lädt nur unsignierte
  Workflow-Artefakte hoch; kein Release/kein Push; mangels Remote noch
  nicht auf GitHub gelaufen), `.github/ISSUE_TEMPLATE/*`. Release-Pakete
  lokal in `release/` gebaut und geprüft (Nutzlast OK, Prüfsummen
  übereinstimmend, keine `*.bin` in ZIPs). **Behobener Fund:** Beim
  ersten Paketlauf fehlten der entpackten Nutzlast die ersten vier Bytes
  (`PK..`), weil `extractAppendedPayload` nach der Signaturprüfung den
  Dateizeiger nicht zurücksetzte; Fix in `setup_process.cpp`, Debug+
  Release neu gebaut, Paketprüfung deckt den Fall nun ab (Fallstrick 23).
- **Tests 9c (tatsächlich ausgeführt):** CTest Release **6/6**
  (53,23 s) und Debug **6/6** (51,50 s) nach dem Setup-Fix;
  `package-release.ps1 -SkipBuild`: Setup-Nutzlastprüfung `Ergebnis: OK`,
  SHA-256 aller 5 Pakete gegen `SHA256SUMS.txt` geprüft (alle match),
  ZIP-Inhalte 86/15/7/7 Einträge, 0 `.bin`/Firmware.
- **Offen/Blocker:** O-007 Lizenzklärung (blockiert Veröffentlichung),
  O-006 Produktionssignierung, Hardware-Filmscans B–H (kein Halter/Film),
  frische Win11-/VM-Tests inkl. USB-Passthrough, **nicht durchgeführt:**
  GUI-Klickstrecke des Installers, echte Installation/Deinstallation/
  Update/Treiberwiederherstellung, reale Firmware-Kopie, `Inf2Cat`/
  `infverif` (WDK nicht installiert), GitHub-Actions-Lauf auf GitHub.
  Live-Bindung bleibt unverändert `0.1.0.43`/`oem45.inf` (test-signiert),
  TWAIN-`.ds` bleiben 8c-Build. Kein Push/Release/Tag; optionaler lokaler
  Tag `v0.1.0-alpha.1` nur nach ausdrücklicher Freigabe.

## Zuletzt bearbeitete Aufgabe

**Etappe 9c (2026-12-17, abgeschlossen):** Lizenzen/Drittanbieterhinweise,
Release-Paketierung mit realer Nutzlastprüfung und Prüfsummen,
GitHub-Actions-/Issue-Vorbereitung, finale Release-Dokumente und
Testbericht. Pakete liegen lokal in `release/`:
`SnapScan-Windows-0.1.0-alpha.1-{Setup-UNSIGNED.exe,Portable.zip,
WIA-UNSIGNED.zip,TWAIN-x86.zip,TWAIN-x64.zip}` + `SHA256SUMS.txt`.
Keine Veröffentlichung, kein Push.

## Aktueller Entwicklungsstand

- Version **0.1.0-alpha.1** (Alpha, unsigniert); CMake-Projektversion
  `0.1.0`; WIA-Paketstaging `0.1.0.44`, live gebunden bleibt `0.1.0.43`/
  `oem45.inf` (nicht neu installiert/signiert).
- Builds: Debug+Release x64 Exit 0 (VS2022 BuildTools/MSVC 19.44,
  SDK 10.0.26100.0, CMake 4.4.4, nur `setupapi`/`cfgmgr32`).
  Ziele u. a. `snapscan-diag`, `snapscan-wia-test`, `snapscan-system-check`,
  `snapscan-setup`, WIA-DLL, TWAIN-`.ds` x86/x64 (über
  `scripts/build-twain.ps1`).
- Tests: CTest Debug+Release je **6/6** (Core 245/245, WIA 83/83,
  TWAIN 143/143, System-Check-Smoke, Setup-CLI, Installer-Dry-Run;
  TWAIN x86/x64 Release 143/143). Details `TEST_STATUS.md`,
  `docs/qa_test_matrix.md`.
- Release: `release/` mit 5 Paketen, `SHA256SUMS.txt` (keine Signatur)
  und Doku `RELEASE_NOTES.md`, `INSTALLATION_DE.md`, `INSTALLATION_EN.md`,
  `KNOWN_ISSUES.md`,
  `TEST_REPORT.md`; Paketierung enthält keine Epson-Firmware.
- Hardware: Epson Perfection 2480 Photo vorhanden/gebunden; Flachbett
  hardware-getestet; TPU-Erkennung per INQUIRY; Filmscans B–H ausstehend.
- Entscheidungen: D-019/D-020/D-021 (Etappe 8a/8b/8c), D-022 (9c),
  O-004/O-006/O-007 offen. Kein Remote, kein Push.

## Aktuelle Etappe

- Etappen 0–1 **ABGESCHLOSSEN**, 2–7 **GETESTET** (Details Historie in
  `TEST_STATUS.md`, `DECISIONS.md`).
- Etappe 8 (TPU/Film): 8a/8b/8c umgesetzt, Pakete 8c installiert;
  **IN BEARBEITUNG** bis Hardware-Filmscans B–H (kein Halter/Film).
- Etappe 9 (Testphase/Abnahme): 9a/9b/9c **ABGESCHLOSSEN**, Etappe
  insgesamt **IN BEARBEITUNG**; offene Blocker O-006, O-007,
  Hardware-Filmscans B–H, frische Win11-/VM-Tests, manuelle GUI-/
  Realinstallationsnachweise. Siehe `ROADMAP.md`/`PROJECT_STATUS.md`.

## Zuletzt veränderte Dateien (Etappe 9a/9b/9c, 2026-12-17)

- **9c:** `LICENSE`, `THIRD_PARTY_NOTICES.md`, `docs/licenses.md`,
  `scripts/package-release.ps1`, `.github/workflows/build.yml`,
  `.github/ISSUE_TEMPLATE/*`, `release/*.md`, `.gitignore`
  (generierte Release-Pakete ausgeschlossen), `DECISIONS.md` (D-022),
  `README.md`, `AGENTS.md`, `CHANGELOG.md`, `docs/qa_test_matrix.md`,
  `TEST_STATUS.md`, `PROJECT_STATUS.md`, `ROADMAP.md`, diese Datei;
  lokal generiert: `release/SnapScan-Windows-0.1.0-alpha.1-*`,
  `release/SHA256SUMS.txt` (git-ignoriert).
- **9b (Commit `b84abc6`):** `tools/snapscan-setup/*`,
  `tools/snapscan-system-check/main.cpp`, `resources/setup.manifest`,
  `resources/setup.rc.in`, `scripts/snapscan-common.ps1`,
  `scripts/{install,uninstall,update,diagnose,status,recover}-snapscan.ps1`
  bzw. `recover-driver.ps1`, `tests/{system_check,setup_cli,installer_dryrun}_test.ps1`,
  `CMakeLists.txt`, Doku.
- **9a (Commit `50576cd`):** Version/`/MT`/INF/QA-Matrix u. a.; Details
  `git show --stat 50576cd`.

## Ergebnisse der letzten Build-/Testvorgänge

- **2026-12-17, Etappe 9c (tatsächlich ausgeführt):**
  `setup_process.cpp`-Fix (Seek zurück auf ZIP-Anfang) → `snapscan-setup`
  Release+Debug gebaut (MSBuild Exit 0). `scripts/package-release.ps1
  -SkipBuild` → 5 Pakete + `SHA256SUMS.txt`; Setup-Nutzlastprüfung
  `Ergebnis: OK`; SHA-256-Vergleich aller Pakete: alle match; ZIP-Prüfung:
  keine `.bin`/Firmware. CTest Release 6/6 (53,23 s), Debug 6/6
  (51,50 s). Kein GitHub-Actions-Lauf (kein Remote).
- **2026-12-17, Etappe 9b (Commit `b84abc6`, tatsächlich ausgeführt):**
  Builds Debug+Release; Setup-CLI-Smoke (`--version` 0.1.0-alpha.1,
  `--help`, unbekanntes Argument Exit 2, `--validate-payload` OK);
  System-Check-Smoke (7 Abschnitte, `--report`); Installer-Dry-Run-Test
  (Master OK/SKIP, USB ohne Zustimmung FAIL/Exit 1, mit Zustimmung
  SKIP/Exit 0, ungültige Firmware FAIL, keine Komponente Exit 2, real
  ohne `-ConfirmInstall` Exit 2, Uninstall/Update/Diagnose/Status/
  Recovery-Dry-Run); PowerShell-Parser 12/12; CTest Debug+Release 6/6.
- **2026-12-17, Etappe 9a (Commit `50576cd`, tatsächlich ausgeführt):**
  Core 245/245, WIA 83/83, TWAIN 143/143 (Debug+Release x64; TWAIN x86
  Release 143/143), CTest je 3/3 (vor 9b-Tests), WIA-Staging `0.1.0.44`
  validiert, `/MT`-Importprüfung.
- **Nicht durchgeführt:** GUI-Klickstrecke, echte Installation/
  Deinstallation/Update/Wiederherstellung, reale Firmware-Kopie,
  `Inf2Cat`/`infverif` (kein WDK), frische Win11-/VM-Tests, Hardware-
  Filmscans B–H, Fremd-App-Filmtests, GitHub-Actions-Lauf.

## Aufgetretene Fehler / Fallstricke (alle behandelt)

1. **`wiautil.lib` unbrauchbar:** mit `wchar_t` als `unsigned short`
   gebaut (Mangling `PEAG` statt `PEA_W`) und zieht unauflösbares
   `_vsnprintf` → eigener `SnapPropertyList`-Builder über
   `wiasSetItemPropNames`/`wiasWriteProp*`/`wiasSetItemPropAttribs`.
2. **Testclient-Absturz 0xC0000005 bei Exit:** `CoUninitialize` lief
   vor Freigabe der COM-Pointer → Body in `runWiaTest()` ausgelagert,
   `wmain` initialisiert/deinitialisiert nur noch COM.
3. **Kein WDK:** `Inf2Cat`/`InfVerif` fehlen; CAT wird mit SDK-
   `makecat.exe` erzeugt (CDF-Format: `[CatalogHeader]` mit
   `PublicVersion`/`EncodingType`/`CATATTR1=...OSAttr...`,
   `<hash>File1=...`). `signtool.exe`/`makecat.exe` liegen in
   `Windows Kits\10\bin\10.0.26100.0\x64`.
4. **PowerShell-Stderr-Fallen:** native Tools (`signtool`) im
   Validate-Skript nur mit `$ErrorActionPreference='Continue'`
   aufrufen, sonst bricht das Skript bei „No signature found“ ab.
5. **Frühere Hardware-Fallstricke** (Etappen 2–4, weiter gültig):
   TUR an Bootloader hängt; EP0-Fetches ~120 s; nur vollständiger
   USB+Power-Zyklus (~30 s, USB zuletzt) erholt pausierten Scanner;
   Automations-Ctrl-C unzuverlässig (echtes Terminal-Ctrl-C zählt);
   Abschluss-Wait traf in Etappe-4-Test A/E die 30-s-Grenze
   (Ursache ungeklärt).
6. **Etappe-5-Live-Fallstricke (alle behandelt, D-013):**
   `STI_VERSION_3` nötig (sonst Legacy-Einstufung); Extents sind
   **Pixel** (nicht mm/1000"); Engine-Größe per Crop/Pad auf
   angekündigte Größe; `drvUnInitializeWia` behält `IStiDevice`
   (sonst Unlock `ptr=0` → Paint-Fehler beim Schließen) und
   zerlegt den Baum **seit .38 nur bei `clients==0`**
   (ProdScan-Muster; .30–.37 zerlegten bei jedem Aufruf — der
   Read-after-Unlink-Wedge von .29 war damit geheilt, die
   Paint-X-Meldung aber nicht, s. Fallstrick 8); **ein**
   prozessweites Backend + Transport-Close nach jedem Scan
   (sonst `DeviceLocked`/Timeouts durch verwaiste Handles);
   `drvDeleteItem` = `S_OK` wie Sample. Testclient-`--scan`
   leaked Client-Zähler (kein sauberes UnInitialize) — nur
   Diagnose, kein Treiberfehler; der Dienst erstellt bei Bedarf
   neue USD-Objekte mit Zähler 0 (07:03/07:04 beobachtet).
7. **Rollback:** `restore-driver.ps1` allein bindet Hamrick
   **nicht** zurück (unser `DriverVer`-Datum 2026 schlägt Hamrick
   2006). Wirksam: `pnputil /remove-device` → SnapScan-INFs aus
   Store löschen → Hamrick `/install` → USB neu enumerieren.
   Skript/`docs/driver_rollback.md` wurden 2026-12-14 auf diesen
   Ablauf nachgezogen (Syntax/Guard geprüft, **nicht ausgeführt**).
   Nach Installzyklen ggf. `CM_PROB_FAILED_START` → USB+Power-
   Zyklus (~30 s, USB zuletzt) durch Benutzer nötig.
8. **WFS behoben, Paint-X als App-Verhalten klassifiziert:** Der
   WFS-„Papierquellen“-Abbruch (.31–.36) war ein
   Treiber-Attributfehler: `WIA_IPA_DATATYPE` (4103) war READ/NONE,
   WFS verlangt per `GetPropertyAttributes` aber LIST/RANGE und
   brach clientseitig nach erfolgreichem Read (Wert 3) ohne
   weiteren Treiber-Call ab. .37 definiert DATATYPE/COMPRESSION
   ehrlich als RW+LIST und synchronisiert DATATYPE-Writes nach
   Intent/Tiefe; WFS danach bestanden. Die Paint-X-Abbruchmeldung
   entsteht **ohne** Treiberfehler/-transfer im Log (alle Calls
   `S_OK`). .38-Belege (2026-12-14): Meldung mit behaltenem Baum
   (`tree=behalten(clients>0)`, 01:00) **und** mit sauberem
   `clients=0`-Zerlegen (07:04, `unlinkHr=0`); WFS schließt nach
   Vorschau fehlerfrei (06:54); Paint-Vorschau/-Vollscan unter
   .38 erfolgreich (07:03/07:04). Kein Gegenbeweis möglich
   (Hamrick stellt kein WIA-Gerät bereit, VueScan ist TWAIN).
   `wiasGetChangedValueLong` schlägt für `3100` (PREVIEW) im
   Dienst immer mit `0x80070057` fehl — auch in erfolgreichen
   WFS-Sitzungen; Dienst-Verhalten, kein Fehler.
9. **CTest nicht parallel:** Paralleler Debug+Release-CTest-Lauf
   nach .37 lieferte einmal `snapscan-tests` Exit `0xc0000409`
   plus synthetische Firmware-FAILs; beide Läufe sequenziell
   wiederholt bestanden (`100% tests passed`). CTest-Läufe daher
   sequenziell ausführen.
10. **Etappe-6-Beobachtungen (2026-12-14):** Erster Diag-Scan nach
    Idle scheiterte am 30-s-Bereitschafts-Timeout
    (`Scanner wurde innerhalb des Timeouts nicht bereit`); danach
    `--status` OK (Aufwärmung) und alle Folgescans fehlerfrei →
    Hardwaretests mit `--timeout 120000` fahren. Erster
    2400-WIA-Client-Lauf endete mit Exit 1 **nach** vollständigem
    Transfer + gültiger BMP; Wiederholung Exit 0 → als
    Client-/Shutdown-Artefakt geführt (bekanntes
    UnInitialize-Thema), kein Treiberfehler. Paint-X-Meldung
    unter `.39` erneut bestätigt (2026-12-14 15:26:01
    `InitializeWia` → Reads/Validate alle `hr=0` → 15:26:08
    `UnInitializeWia` ×2, **kein** `AcquireItemData`, **kein**
    ERROR) → Paint-Abbruchverhalten, kein Treiber-Fix abgeleitet
    (s. Fallstrick 8). **D-015 (`.40`, 2026-12-14):** WIA-Grenze
    auf 2.047 MiB angehoben (A4@2400 wurde 15:19/15:41 mit
    1.717.861.260 B > 768 MiB abgelehnt); Live-Nachweis:
    A4@2400-Start (`itemSize=1718180190`), Transfer ~10 %, dann
    Test-Abbruch sauber; Voll-Lauf (45–50 Min.) **nicht** gefahren.
    validate-driver meldet
    die Testsignatur als „nicht vertrauenswürdig signiert“ — für
    Testsignatur-Betrieb auf diesem Rechner erwartbar (D-013),
    Produktion bleibt O-006.
11. **Etappe-7-TWAIN-Fallstricke (alle behandelt, 2026-12-14):**
    DSM_Entry braucht 6 Argumente (origin + dest + DG/DAT/MSG/Daten);
    für `MSG_GETFIRST`/`MSG_OPENDSM` ist dest=0 korrekt (offizielles
    Sample `Twain_App_sample01`). Ohne vorheriges
    `DG_CONTROL/DAT_PARENT/MSG_OPENDSM` liefert `MSG_GETFIRST`
    nichts — OPENDSM ist Pflicht (Anfangsfehler im Testclient:
    „leere“ Liste, kein DS-Fehler). Das Eltern-HWND von OPENDSM darf
    nicht NULL sein: `GetConsoleWindow()` ist ohne Konsole NULL →
    der Testclient nutzt ein verstecktes Message-only-Fenster als
    Fallback (sonst `TWRC_FAILURE` beim OPENDSM; danach Exit 0 mit
    echter Quellenliste). `dumpbin` liegt nicht im PATH (voller
    VC-Pfad nötig, `validate-twain.ps1` findet ihn selbst).
    PowerShell 5.1 liest die UTF-8-Skripte als ANSI — in
    `scripts/*.ps1` nur ASCII (Prüfschrift: keine Bytes >127, sonst
    Parserfehler an Umlauten/Gedankenstrichen). Der 64-Bit-DSM fehlte
    zunächst im System (`twain_64.dll`); ein Nachbau aus `twain-dsm`
    mit VS2022 (`/p:PlatformToolset=v143`) diente als
    Entwicklungsnachweis. **Aktuell:** offizielles Release 2.4.3 per
    `scripts\install-dsm64.ps1` als `System32\twain_64.dll`
    systeminstalliert + verifiziert (s. Punkt 2 der nächsten
    Schritte).
12. **Etappe-7-Live-Fallstricke (2026-12-14, alle behandelt):**
    `TW_EVENT.pEvent` muss auf eine gültige Windows-`MSG` zeigen —
    mit `nullptr` stürzt der **System-DSM** (`twain_32.dll`,
    Eventlog 1000, Offset 0x83e4) beim ersten `MSG_PROCESSEVENT`
    nach `ENABLEDS` ab (Testclient behob das). Vorschau-Zeichnung
    darf `BITMAPINFO.bmiColors[256]` **nicht** auf die
    1-Eintrag-Struktur schreiben (Stack-Überlauf 0xC0000409 in der
    DS; eigenes 256er-Palette-Struct in `TwainUI.cpp`). `usbscan.sys`
    verhindert keinen zweiten Öffner aus anderem Prozess (WIA
    `.40` störte einen TWAIN-Transfer per INQUIRY) — der benannte
    Mutex ist die tragende Sperre, WIA-Seite braucht Paket `.41`.
    **Korrektur (Fallstrick 14):** Der Mutex allein trug live
    nicht; Zwei-Ebenen-Sperre + Paket `.42` sind der Stand.
13. **Etappe-7-UI-Scan-Collect-Bug (2026-12-14 abends, behoben):**
    Vorschau-Paletten-Fix-`.ds` wurde um 20:16 nachinstalliert
    (in der Vor-Session; Doku hinkte hinterher — Beleg:
    `.bak-20261214-201630` + SHA-Gleichheit zur damaligen
    Staging-`.ds`). UI-Smoke (simuliert, BM_CLICK): Vorschau ok
    („Vorschau bereit.“), aber „Scannen“ meldete erfolgreich
    gescannten Simulationsscan als „fehlgeschlagen (TWCC=0)“ und
    das Fenster schloss nie. Ursache: `hasImage_` wird nur in
    `collectFinishedScan()` gesetzt (private, nur aus
    DS-Entry-Aufrufen); der UI-Timer rief nur `hasImage()` —
    im modalen Pfad blockiert `ENABLEDS`, bis die UI schließt
    (Zirkelschluss). Fix: `collectFinishedScanIfDone()` (öffentlich,
    lockt `mutex_`) vom Timer vor der Prüfung aufrufen +
    Regressionstest `[UI-Pfad]` (115/115 je Architektur/Konfig).
    Neue `.ds` am 2026-12-14 um 20:54 installiert (Exit 0, Backup
    `.bak-20261214-205448`, validate OK); **UI-Scan-Nachweis
    danach bestanden** (simuliert x86: Fenster schließt bei
    „Scannen“, `ENABLEDS rc=0`, 261.075 B, `CLOSEDSM rc=0`;
    simulierte Nicht-UI-Scans x86+x64 mit installierter `.ds`
    je Exit 0). x64-UI-Pfad nicht separat automatisiert.
14. **Etappe-7-Sperre trug live nicht (2026-12-14 abends, Fix gebaut):**
    WIA-Paket `.41` (Mutex-Guard) wurde um 21:08 installiert
    (`oem43.inf`, Hash==Paket). Konkurrenztest TWAIN(600 dpi,
    120×120 mm)→WIA-Parallelstart danach **fehlgeschlagen**: WIA
    meldete zwar schnell einen Fehler, sandte aber um 21:09:23 ein
    INQUIRY (`RealBackend.initialize` in `ensureReady`) in den
    laufenden Transfer; TWAIN brach bei 18.998.364/24.247.800 B
    (~78 %, BulkRead-Timeout) ehrlich ab. Ursache: **benannter
    `Global\`-Mutex allein** — Erzeugung/Instanz hängt an
    `SeCreateGlobalPrivilege`/Token und Session-Namespace;
    Benutzerprozess (App, Session 1) und SYSTEM-Dienst (Session 0)
    sahen nicht sicher dieselbe Instanz (Proben: Benutzer-Token
    kann `Global\` erzeugen + contendieren, `whoami /priv` listet
    das Privileg nicht; WIA-Guard blockierte jedenfalls nicht).
    Fix: gemeinsame `ScannerLockGuard` (`include/snapscan/
    scanner_lock.h` + `src/common/ScannerLock.cpp`, beide Backends):
    **Dateisperre** `%ProgramData%\SnapScan-Windows\scanner.lock`
    (`LockFileEx`, explizite ACL SYSTEM/Admins voll + Users RW) als
    sessionunabhängige Primärebene + `Global\`/`Local\`-Mutex als
    zweite Ebene; busy, wenn eine Ebene belegt ist; Teilerwerb wird
    zurückgegeben. Regressionstest `testScannerLock` (196
    Engine-Prüfungen). Builds grün (x64 Debug+Release, TWAIN x86/
    x64), WIA-Paket **`.42`** gestagt/validiert und am 2026-12-14
    installiert (TWAIN-`.ds` ebenso; UAC Exit 0, `validate-twain`
    SHA OK, Treiber `.42`/`oem44.inf`, `logs\hw7-install42.log`).
    **Konkurrenztest mit Fix bestanden, beide Richtungen:**
    (1) TWAIN 600 dpi/120×120 mm + WIA-Start (21:53:15) → WIA
    `file=busy` ohne INQUIRY, TWAIN vollständig (24.111.672 B);
    (2) WIA-Langscan + TWAIN-Start (21:54:00) → TWAIN `file=busy`
    ohne `ensureReady`/INQUIRY (Exit 4, kein Bild), WIA vollständig
    (24.100.390 B). Damit schließt sich die Sperre auch
    SYSTEM↔Benutzerprozess (s. `docs/device_locking.md`).

15. **Etappe-7-IrfanView-Befund (2026-12-14 abends, Fix gebaut;
    2026-12-15 installiert + Retest bestanden):** IrfanView 4.76 (64 Bit) ist installiert
    (frühere „nicht installiert“-Einträge waren falsch; Quelle
    `Epson 2480 Photo (SnapScan) (32-32)` explizit gewählt).
    Einzel- (300/50 dpi) und Batch-Scan (300 dpi) über die DS-UI:
    Backend-Log jeweils `scan ok`, aber IrfanView zeigte kein Bild
    und speicherte keine Datei. Diagnose-Build mit DS-Eingangs-
    Logging (installiert, `TwainDS.entry` im twain32-Log) zeigte:
    `OPENDS → CAPABILITY/SET → ENABLEDS → DISABLEDS → CLOSEDS`
    ohne `PENDINGXFERS`/`PROCESSEVENT`/Callback. Ursache: Die DS
    ignorierte `TW_USERINTERFACE.ModalUI=FALSE` und blockierte
    modal in `ENABLEDS`; IrfanView erwartet sofortige Rückkehr
    und steuert per `PROCESSEVENT`/Callback (`MSG_XFERREADY`).
    **Fix im Quellstand:** Bei `ModalUI=FALSE` läuft die UI auf
    eigenem Thread (`uiThread_`), `ENABLEDS` kehrt sofort zurück;
    Fertigstellung (`TransferReady` + `MSG_XFERREADY`, bei Abbruch
    `MSG_CLOSEDSREQ`/`PROCESSEVENT`) sammelt der Anwendungs-Thread
    in `finishModelessUiIfDone()` ein; `DISABLEDS`/`CLOSEDS`
    beenden den Thread (`stopUiThread`). Modalpfad unverändert.
    Release x86/x64 gebaut + 115/115 Mock je Architektur grün,
    gestagt. **Erledigt 2026-12-15:** Fix-Build per
    `install-twain.ps1 -ConfirmInstall` (UAC, Exit 0) installiert;
    `validate-twain.ps1` OK, SHA-256 Staging == Installation
    (x86 `4486C5D4…F014`, x64 `2B675E75…C97`); vorherige
    UAC-Abbrüche am 2026-12-14 abends damit überholt.
    **IrfanView-Retest bestanden:** Einzel-Scan (300 dpi) zeigt
    das Bild (2552×3507×24, `ScanImage001`); Batch-Scan speichert
    JPG (`ScanImage01.jpg` 899.477 B, 06:25; unabhängiger
    Verify-Rerun 06:33–06:37: `ScanImage02.jpg` 902.898 B).
    Log-Sequenz jetzt: `ENABLEDS` (sofort) → `enableUi` modellose
    UI → `PROCESSEVENT`-Polling (`dat=2`) → `MSG_XFERREADY` (257)
    → `IMAGENATIVEXFER` (`dat=260`) → `ENDXFER` (`msg=1793`).
    Testclient-UI (simuliert, `ModalUI=FALSE`) x86 **und x64** je
    Exit 0 (591×591, 1.047.843 B, `CLOSEDSM rc=0`) — am 2026-12-15
    erneut verifiziert. Offen blieben damals Sample/GIMP/
    Acrobat-Tests + echter x64-DS-UI-Scan in Fremd-App
    (NAPS2/IrfanView s. Fallstricks 16/17; Werkzeuge s. 18).

16. **Etappe-7-NAPS2-Befund (2026-12-15, Fix gebaut + installiert +
    Retest bestanden):** NAPS2 8.6.1 als portable ZIP in den
    Temp-Ordner entpackt (keine Systeminstallation; WIA-Test E
    damit bestanden, Scan Exit 0). TWAIN-Erstlauf: Gerät gelistet,
    Scan speicherte das Bild, NAPS2 meldete danach
    `TWAIN error: SeqError`, Exit 1. Ursache (NTwain-
    `TransferLogic` als Referenz der NAPS2-Session): Die DS
    füllte `TW_PENDINGXFERS` bei `MSG_ENDXFER` nicht — `Count`
    blieb 1, NTwain versuchte ein zweites Bild (ohne Bild →
    `IMAGEINFO`/`SEQERROR`); zudem fehlte `MSG_RESET`
    (Spec-Stepdown 6→5) und `PENDINGXFERS.GET` meldete `EOJ`
    immer 0. **Fix in `TwainTransfer.cpp`:** `ENDXFER`/`RESET`
    füllen `Count=0`/`EOJ=1` zurück, `GET` meldet `EOJ=1` bei
    bereitstehendem Bild; Mock-Test (115/115 je Architektur)
    prüft die Rückfüllung. Nur `EOJ` bei `GET` genügte nicht
    (Zwischen-Retest weiter `SeqError`). Release-Builds
    installiert (UAC Exit 0 nach einem Abbruch; `validate-twain`
    OK; SHA-256 Staging == Installation: x86 `9F4EDFA3…DE50`,
    x64 `7CF52C26…E0FA4` — **ersetzt** die ModalUI-Hashes
    in Fallstrick 15). **Retest:** NAPS2-TWAIN Exit 0 ohne
    `SeqError` (`naps2-twain3.jpg`, 1.225 B); Regression:
    Testclient-UI simuliert Exit 0, IrfanView-Einzel-Retest
    bestanden. Grenze: NAPS2-Konsole ohne Scanner-UI-Option
    (`--help` geprüft) — echter x64-DS-UI-Scan in Fremd-App
    weiter offen (GUI-Nachweis s. Fallstrick 17).

17. **Fremd-App-UI-Scans + Host-Bitness-Befund (2026-12-15,
    beide Scans erfolgreich):** (a) **NAPS2-GUI:**
    Profil „Epson 2480 Photo (SnapScan)“ mit
    „Scanner-Dialog verwenden“ angelegt (TWAIN-Treiber
    gewählt), GUI-Scan ausgelöst → DS-Oberfläche öffnete
    im `NAPS2.Worker.exe`-Prozess (**PE x86**; GUI selbst
    x64). Session in `twain32-2026-12-15.log` 08:18–08:23:
    `OPENDS` (echte Hardware) → modellose UI →
    `PROCESSEVENT` → echter Scan 2552×3507 px /
    26.910.840 B → `XFERREADY` → Transfer → `ENDXFER`;
    Bild in der NAPS2-GUI angezeigt. (b) **IrfanView64:**
    `i_view64.exe` erneut gefahren (08:35–08:39) —
    IrfanView routet TWAIN über seinen **32-Bit-
    Stub-Client** (`Plugins\STUB_P~1.EXE`,
    „IrfanViewStubClient“); DS-Oberfläche im Stub-Prozess,
    Session `twain32` (`originId=185`), Scan ok, Bild
    `*ScanImage001` (2552×3507×24) in IrfanView64
    angezeigt; Quellenliste zeigt „(32-32)“.
    **Fazit:** Echte Fremd-App-UI-Scans sind für die
    **32-Bit-DS** in beiden Apps belegt; ein
    **64-Bit-DS**-UI-Scan in Fremd-App bleibt offen —
    dafür braucht es eine 64-Bit-App, die die DS direkt
    über `twain_64.dll` mit UI (`ModalUI=FALSE`) fährt
    (x64-UI bisher nur simuliert via Testclient).
    Details: `docs/twain_application_tests.md`,
    `TEST_STATUS.md` (Etappe 7).

18. **Testwerkzeuge installiert (2026-12-15):** **GIMP 3.2.6** per winget Exit 0
    (benutzerlokal `%LOCALAPPDATA%\Programs\GIMP 3\bin\gimp.exe`).
    Befund: In GIMP 3.2.6 liegt unter `lib\gimp\3.0\plug-ins`
    **kein TWAIN-Plug-in** (nur u. a. `wia`) — ein TWAIN-Scan
    aus GIMP ist damit ohne Zusatz-Plug-in/ältere GIMP-Version
    nicht fahrbar (WIA-Pfad wäre separat zu prüfen).
    **Qt:** winget führt kein vollständiges Qt-SDK
    (nur `Qt.QtDesigner` 5.11.1); installiert wurde daher via
    `aqtinstall 3.3.0` (pip `--user`) **Qt 5.15.2
    `win64_msvc2019_64` + Modul `qtscript`** nach
    `C:\Qt\5.15.2\msvc2019_64` (für das im Sample-VS-Projekt
    genutzte QtScript). `qmake -v` Exit 0 (Qt 5.15.2); die
    Makefile-Generierung von `Twain_App_sample01.pro` gelang
    nur in der VS2022-DevShell (ohne `cl`: Exit 3) mit
    Exit 0. **Sample-Build/-Lauf s. Fallstrick 19; GIMP-/Acrobat-Tests
    nicht gefahren** (GIMP ohne TWAIN-Plug-in verifiziert,
    Acrobat nicht installiert → akzeptierte Lücken, D-018).
    Das Projekt selbst bleibt Qt-frei
    (D-007/D-016) — Qt ist nur Testwerkzeug für `twain-samples`.

19. **Sample-App-x64-Befunde + Fixes (2026-12-15, D-018):**
    `twain_app_sample01` (x64 Release, Qt-5.15.2-qmake in
    VS2022-Shell, nur Temp-Patches; `TWAINDSM.dll` = Kopie der
    System-`twain_64.dll` + `FreeImage.dll` neben der EXE)
    gegen System-DSM 2.4.3 + 64-Bit-DS gefahren.
    **Befund A:** Sample fordert Caps mit
    `ConType=TWON_DONTCARE16` (`0xFFFF`); DS erkannte nur `0`
    als Wildcard → `TWCC_BADPROTOCOL` auf Enum-/Range-GETs.
    **Fix:** `0xFFFF` (und `0`) in `queryCapability` als
    Wildcard + Mock-Regressionstest (116 Prüfungen).
    **Befund B:** Sample registriert keinen Callback und
    blockiert in `GetMessage` (pollt `PROCESSEVENT` nur bei
    Nachrichten); nach fertigem Scan kein `XFERREADY`-Poll
    (DS-Log `msg=257 registered=0`). **Fix:** `sendEvent`
    weckt ohne Callback den am `ENABLEDS` gemerkten App-Thread
    per `WM_NULL` (`PostThreadMessage`), ID-Reset bei
    `OPENDS`/`DISABLEDS`/`CLOSEDS`.
    **Retest unaided bestanden:** `caps`-Submenüs je mit `q`
    verlassen, dann `scan` — `FROM_SCANNER_000001M.tif`
    (2552×3507, RGB24, 25.088.886 B; TIFF-IFD verifiziert);
    DS-Log „App-Thread geweckt (WM_NULL)“. Fallstrick beim
    Fahren: EOF auf stdin lässt die Sample im Menü spinnen
    (Eingabedatei + Zeitlimit-Wächter verwenden, Ausgabe
    begrenzen). Fix-Builds installiert (validate OK; SHA-256
    x86 `FD8634C9…E517`, x64 `6535BA9D…B6255C`); Regression
    Testclient echt x86+x64 Exit 0; Mock 116/116 Debug+Release.
    Sample-Scan ist UI-los — x64-DS in Fremd-App belegt,
    x64-DS-UI in Fremd-App weiter nur simuliert (D-018-Lücke).

20. **TPU (Etappe 8a, 2026-12-15, D-019):** SANE-snapscan 1.4.53
    Build 53 (master-HEAD `32c762f9`, GitLab-raw-Dateien lokal
    analysiert) ist die einzige TPU-Quelle: Erkennung INQUIRY-HCFG
    Byte 37 Bit `0x20` (`HCFG_TPO`, `snapscan.c`/`inquiry()`);
    Bereich 2480 55×125 mm, 2580-Umschaltung (55×80) über
    Epson-HCFG Byte 138 Bit `0x20` (`init_tpo_range`);
    Umschaltung SET-WINDOW-Bit `0x08` (`set_window`);
    Schwarzpegel-Pass `READ`/`SEND 0x89` mit 128 Zeilen
    (`calibrate_epson`). **Gerät real (nur INQUIRY):** HCFG `0xBD`
    (TPO ja, ADF nein), Byte 138 `0x01` ⇒ 55×125 — Erkennung
    hardware-belegt, **kein Filmscan gefahren**. Mock: TPO-
    Vollscan inkl. beider Pässe + Bit `0x08` im Schreibstrom
    geprüft; fehlende TPU wird vor SET WINDOW abgelehnt.
    Filmtypen sind Software (8b): Colour-/BW-Negativ in 8a
    ehrlich abgelehnt. Kein Digital ICE (für 2480 nicht belegt).
    Details: `docs/transparency_unit.md`,
    `docs/film_calibration.md`, `docs/film_scan_test_matrix.md`.

21. **Filmverarbeitung (Etappe 8b, 2026-12-16, D-020):**
    Negativumkehr ist reine Host-Software
    (`src/image/FilmProcessor.cpp`): Formel
    `out=(base−in)·max/base` (Kanten-Median auto / manuelle Basis /
    reine Invertierung ohne Basis), Tiefe bleibt (8/16/1 Bit),
    `alreadyInverted` = Passthrough gegen Doppel-Invertierung,
    Rohdaten jederzeit (`filmProcessing=false`, PositiveFilm,
    planare Rohdaten). Wichtig: Geräte-Gamma wirkt **vor** der
    Invertierung — keine Farbtreueversprechen
    (`docs/film_processing.md`). **Kein Halter/Film verfügbar**
    (Benutzer 2026-12-15) ⇒ Hardware-Filmscans B–H ausstehend,
    keine Probescans. Synthetisch 245/245 + TWAIN-Staging
    116/116 je Architektur; installiert wurde in 8b nichts
    (TWAIN-Staging-Hashes neu, installierte `.ds` weiter
    Etappe-7-Stand). TIFF: klassisch unkomprimiert ≤4 GiB
    (kein BigTIFF). Keine Auto-Rahmenerkennung/Batch, kein ICE.

22. **Windows-Integration Film (Etappe 8c, 2026-12-16, D-021):**
    TWAIN `ICAP_LIGHTPATH` → `ScanSource`, `ICAP_FILMTYPE` nur
    Positive/Negative (Farb/SW-Negativ folgt beim SET aus dem
    Pixeltyp; interner `FilmType` bleibt fein, UI zeigt alle drei).
    `ICAP_PHYSICALWIDTH/HEIGHT` quellenabhängig (55×125 mm auf TPU);
    Vorschau quellenabhängig als Roh-Grau. WIA: eigenes
    `WIA_CATEGORY_FILM`-Item (55×125 mm) + `WIA_IPS_FILM_SCAN_MODE`,
    Wurzel `FLAT|FILM_TPA` + Transparenz-Capabilities/Status;
    `DOCUMENT_HANDLING_SELECT` bleibt `FLATBED` (`FILM_TPA` ist
    Capability-Flag, kein Select-Flag — `WiaDef.h`); kein
    `DPS_TRANSPARENCY_SELECT` (keine Lampenauswahl vorgetäuscht).
    Simulierte Backends invertieren echt (ausgewiesen). Tests:
    TWAIN 143/143 je Arch./Konfig., WIA 83/83, Core 245/245,
    CTest 3/3 je Konfig. **Installation 2026-12-16 (Schritt 1,
    auf Zuruf):** TWAIN-`.ds` x86 SHA-256
    `2873E481F8C1AE45E773CBA3BE665E510945F54CDF94E9965870EF828DE3F2C8`,
    x64 `62CB85538E50C8EBFDC3C6D1AD106A6E2215FD92DCCC4DF4CD4575FD6382F443`
    via `install-twain.ps1 -ConfirmInstall` installiert (Exit 0;
    Etappe-7-Vorgänger als `.bak-20261216-063737` gesichert;
    `validate-twain.ps1` OK). WIA `0.1.0.43` mit Store-Testzertifikat
    (Thumbprint `6D2F3663…36D`, keine PFX-Datei/Passwort nötig)
    signiert — DLL SHA-256 `9684821D…BDCC1` (473000 B, vor der
    Signatur `77331D0A…8B57E`), CAT `B315BA5C…ACFA2` — und via
    `install-driver.ps1` installiert (pnputil Exit 0; jetzt
    `0.1.0.43`/`oem45.inf`, Status OK; Log
    `driver/logs/install-20261216-063747.txt`). `signtool verify`
    meldet Kettenfehler zum Testzertifikat (erwartbar); pnputil
    akzeptierte das Paket im bestehenden Testmodus. Keine
    Sicherheits-/Testmodus-Einstellung geändert. Hardware-Filmscans
    B–H weiter ausstehend
    (kein Halter/Film); `sourceMaxAreaMm` lehnt unbekannte
    Lichtpfade ehrlich ab (kein Flatbed-Rückfall — Testfund 8c).
    **Nachtrag Schritt 2 (2026-12-16, tatsächlich ausgeführt):**
    Regression mit installierten Paketen bestanden — TWAIN-Listen
    über System-DSMs x86+x64 zeigen die 8c-`.ds` (Exit 0),
    simulierter TWAIN-Scan x64 über installierte `.ds` Exit 0,
    echte Flachbett-Scans 300 dpi/25×25 mm: TWAIN x64 + x86 je
    Exit 0 (296×295 RGB24, 261960 B), WIA (`.43`) Exit 0
    (262014 B) via `snapscan-wia-test.exe`; WIA `--list`/
    `--properties` Exit 0 (Flatbed-Item unverändert). Das
    WIA-Film-Item ist live mit dem vorhandenen Testclient nicht
    auslesbar (er wählt hart Flatbed) — kein Live-Nachweis
    behauptet. Fremd-App-Filmtests + Hardware-Filmscans B–H
    weiter ausstehend (kein Halter/Film). Details:
    `TEST_STATUS.md` (8c, Schritt-2-Punkt).
23. **2026-12-17 (Etappe 9c, behoben): Angehängte Setup-Nutzlast ohne
    erste vier Bytes.** `extractAppendedPayload` prüfte die ZIP-Signatur
    `PK`, las dabei aber 4 Bytes und setzte den Dateizeiger vor dem
    Kopieren nicht auf `zipOffset` zurück. Ergebnis: entpacktes
    `payload.zip` begann bei `\x03\x04...`, `Expand-Archive` schlug fehl
    („Nutzlast konnte nicht entpackt werden"). Fix: `SetFilePointerEx`
    zurück auf `zipOffset` nach der Signaturprüfung; Setup Debug+Release
    neu gebaut. Die Paketierung validiert die angehängte ZIP real per
    `--validate-payload` und fängt solche Fehler künftig ab.

## Nächster konkreter Arbeitsschritt

1. **Optional (nur mit ausdrücklicher Freigabe):** lokaler Tag
   `v0.1.0-alpha.1` auf den 9c-Commit; **kein** Push/Release/Remote.
2. **Offene Abnahme-/Vertriebsblocker:** O-007 juristisch klären (GPL-
   Arbeitsannahme SANE / MS-PL-Nähe); O-006 Produktionssignierung klären;
   danach ggf. GitHub-Veröffentlichung nur mit Freigabe.
3. **Manuelle Nachweise, wenn Umgebung/Zeit es erlaubt (nur mit
   Zustimmung, Live-Bindung nicht ungefragt ändern):** GUI-Klickstrecke
   des Installers, echte Installation/Deinstallation/Update/
   Wiederherstellung/Firmware-Kopie auf geeignetem Testsystem (frische
   Win11-VM mit USB-Passthrough); WIA-Installation auf unverändertem
   Win11 bleibt erwartungsgemäß blockiert.
4. **Hardware-Filmscans B–H** sobald Halter/Film verfügbar; Fremd-App-
   Filmtests mit 8c-Paketen. `Inf2Cat`/`infverif` nur nach WDK-Freigabe.
5. **Regel:** Builds automatisch ausführen; Tests ehrlich in
   `TEST_STATUS.md` dokumentieren; keine Sicherheits-/Signatur-/
   Testmoduseinstellungen ändern; keine Epson-Firmware/Hamrick-Dateien
   verteilen.

## Git

- Lokales Repository (D-008), **kein Remote, kein Push**, keine
  Veröffentlichung. Commits 2026-12-17: 9a `50576cd`, 9b `b84abc6`,
  9c = aktueller HEAD (`git log -1`). Vorgänger u. a. `80c2640` (8a),
  `7136073` (.27–.39 + Etappe 6), `90d5db4`.
- `.gitignore`: `build/`, `output/`, `*.bin` (Firmware), `driver/package/`,
  `driver/logs/`, generierte Release-Pakete `release/*.exe`,
  `release/*.zip`, `release/SHA256SUMS.txt`. Firmware/Scans nie
  einchecken/verteilen (lokal `firmware\esfw41.bin`, 64000 B, SHA-256
  `983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01`).
