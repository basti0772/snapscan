# PROJECT_STATUS.md — Aktueller Projektstand

> 2026-12-17 · Epson Perfection 2480 Photo, Windows 11 x64 im Testmodus, WIA 0.1.0.44 lokal testsigniert. A4-Farbscans (210 × 297 mm) bei 150, 300 und 600 dpi bestanden. WIA-Transfer, BMP-Maße, Auflösung, Dateilänge und Farbdaten geprüft. Messwerte in [release/TEST_REPORT.md](release/TEST_REPORT.md). Bilder und Logs nur lokal unter build/a4-wia-01/. Kein neuer Build.

> 2026-12-17 · Hardwareabnahme WIA auf diesem PC (TESTSIGNING in SystemStartOptions). Abweichung zur alten Hamrick-Bestandsaufnahme: vor Test bereits SnapScan oem45.inf .43, Farbscan OK. Nach Freigabe lokale Kopie aus dem SHA-256-geprüften Portable-Release v0.1.0-alpha.1 mit vorhandenem SnapScan-Testzertifikat signiert, Katalog für INF und DLL geprüft, per PnPUtil installiert. Aktiv bleibt oem46.inf 0.1.0.44, registrierte DLL hashgleich zur signierten Kopie. WIA real-usbscan, 50 × 50 mm, Farbe 150 dpi 295 × 295 und Grau 300 dpi 590 × 590 (24-Bit-BMP mit identischen Kanälen) erfolgreich, BMP-Längen geprüft. Portable-Direktscan 150 dpi 296 × 295 OK. Dateien in build/hw-check-2110/ nur lokal. Keine Sicherheitsänderung, GitHub-Paket weiterhin unsigniert. Firmware bereits geladen, Rev. 1.14. Kein Kaltstart, kein Upload der Oktober-Version, kein GUI- oder Vollflächentest. README und release/TEST_REPORT.md dokumentieren den Windows-11-Test. Kein neues Binärpaket. Nächster Schritt bei Bedarf separater Kaltstarttest.


> 2026-12-17 · D-024 ersetzt die Beschränkung aus D-023 für das ausdrücklich freigegebene unsignierte Pre-Release v0.1.0-alpha.1. Setup sucht lokal und lädt nach Zustimmung epson12204.exe. Zwei feste SHA-256/Größen-Paare. Keine Firmware im Paket. Release-Build inkl. TWAIN x86/x64 und WIA, CTest 6/6, alle fünf Paketprüfsummen und vier ZIPs OK. Online-/Offline-Extraktion, Diagnose und DryRun OK. Fehlende Zustimmung und falsches Paket abgelehnt. Oktober-Firmware und GUI nicht am Gerät getestet. O-007 offen. 2026-12-17 · Veröffentlichung abgeschlossen. https://github.com/basti0772/snapscan/releases/tag/v0.1.0-alpha.1 ist öffentlich (Pre-Release, kein Entwurf). GitHub Actions 50111665020 erfolgreich inklusive TWAIN x86/x64, CTest, Paketierung und SHA-256. API bestätigt alle 5 Pakete plus SHA256SUMS.txt. Tag und origin/main = 7d4d6d5. Öffentliche Builds haben eigene Prüfsummen. Veröffentlichung über GitHub-App, frühere Anmeldehinweise hinfällig. Lokalen main mit logs/ und alten codex/public nicht pushen. Für Folgearbeiten von origin/main ausgehen. Offen sind GUI-/Gerätetest mit Oktober-Firmware, Signierung und Lizenzprüfung.


> 2026-12-17 · D-023 hat Vorrang vor älteren Sperrvermerken. Quellcode für basti0772/snapscan freigegeben. Keine Firmware, lokalen Logs oder Binärreleases. O-007 bleibt fachlich offen.
> x64 Debug und Release gebaut. Sandbox je 4/6 (ProgramData-Sperre und Get-FileHash), außerhalb je 5/6. Installer-DryRun separat je bestanden mit PSModulePath=%SystemRoot%\System32\WindowsPowerShell\v1.0\Modules für CTest. Kein neuer Hardwaretest.
> Nächster Schritt nach dem Push ist die Prüfung des GitHub-Actions-Laufs. Für Folgeänderungen auf dem öffentlichen Stand aufbauen, lokale Historie mit logs/ nicht zusammenführen.


Stand: 2026-12-17 · Letzte Aktualisierung: **Etappe 9c (Lizenzen, Release-Pakete, GitHub-Vorbereitung) abgeschlossen** (`LICENSE` als Arbeitsannahme GPL-2.0-or-later, `THIRD_PARTY_NOTICES.md`, `scripts/package-release.ps1`, unsignierte Pakete + `SHA256SUMS.txt` in `release/` real gebaut/validiert inkl. Setup-Nutzlastprüfung; GitHub-Actions-Workflow nur Artefakt-Upload, mangels Remote nicht ausgeführt; Setup-Fund „fehlende erste 4 ZIP-Bytes“ behoben; Debug+Release CTest je 6/6; keine Veröffentlichung, O-007 bleibt Blocker); **Etappe 9b (Installer, System-Check, Skripte) umgesetzt und im Dry-Run getestet** (natives Win32-Setup DE/EN, 10 Schritte, 7 Komponenten, asInvoker; snapscan-system-check.exe; Master-/Uninstall-/Update-/Diagnose-/Status-/Recovery-Skripte; GUI-Klickstrecke und echte Installation bewusst nicht durchgeführt); **Etappe 9a (Build/Version/QA) abgeschlossen** (zentrale Version
`0.1.0-alpha.1` in CMake/VERSIONINFO/WIA/TWAIN/Diag; statische
Release-Laufzeit `/MT` ohne VC++-Redistributable; INF `DriverVer
12/17/2026,0.1.0.44` numerisch validiert; Debug+Release x64 gebaut,
CTest je 3/3, Core 245/245, WIA 83/83, TWAIN 143/143 Debug+Release
x64 sowie Release x86/x64; QA-Matrix `docs/qa_test_matrix.md`;
unsigniertes Staging, Live-Bindung unverändert `0.1.0.43`/`oem45.inf`);
**Etappe 8c (Windows-Integration Film, D-021) umgesetzt** (TWAIN
`ICAP_LIGHTPATH`/`ICAP_FILMTYPE` + UI Quelle/Filmtyp, WIA
`WIA_CATEGORY_FILM` mit `FILM_SCAN_MODE`; TWAIN 143/143 je
Architektur/Konfiguration, WIA 83/83, Core 245/245; Pakete
2026-12-16 installiert (TWAIN-`.ds` x86/x64, WIA `0.1.0.43`/
`oem45.inf` test-signiert, Validierung OK);
Hardware-Filmscans ausstehend — kein Halter/Film verfügbar),
**Etappe 8b (Filmverarbeitung, D-020)** (BW-/Farbnegativ hostseitig
mit Auto-/manueller Basiskorrektur, 16-Bit-Pipeline, TIFF-Schreiber;
synthetisch 245/245) und
**Etappe 8a (TPU-Hardwarequelle, D-019) `IN BEARBEITUNG`**
(SET-WINDOW-Bit `0x08` + Schwarzpegel-Pass `0x89` Mock-geprüft;
TPU-Erkennung am Gerät per INQUIRY hardware-belegt) und
**Etappe 7 (TWAIN,
7a/7b/7c, D-016) `GETESTET` abgeschlossen (D-018)**
(116 TWAIN-Prüfungen je Architektur Debug+Release grün; echte
32-/64-Bit-Scans über den DSM Exit 0; Regression TWAIN→Diag→WIA
Exit 0; Konkurrenz TWAIN↔TWAIN Busy ok. Vorschau-Paletten-Fix
installiert + UI-Vorschau-/UI-Scan-Nachweis bestanden
(Collect-Fix 20:54 installiert),
App-Tests: IrfanView 4.76 `ModalUI`-Fix 2026-12-15 installiert,
Einzel+Batch-Retest bestanden; **NAPS2 8.6.1 (portable) TWAIN+WIA
2026-12-15 bestanden** (TWAIN nach `ENDXFER`/`RESET`-Fix);
**offizielle Sample-App x64 2026-12-15 unaided bestanden**
(TIFF 2552×3507 RGB24; DS-Fixes `TWON_DONTCARE16` + Thread-Weckruf,
D-018; GIMP-/Acrobat-/x64-Fremd-UI-Tests als akzeptierte Lücken),
WIA-Paket `.42` installiert —
Konkurrenztest WIA↔TWAIN bestanden; 64-Bit-DSM 2.4.3
systeminstalliert + echter x64-Scan über System-DSM)
und **Etappe 6 (6a/6b/6c) seit 2026-12-15 `GETESTET`** (D-017;
VueScan-Neuvergleich als akzeptierte Lücke),
Treiber live test-signiert **0.1.0.43 (`oem45.inf`)** (8c-Stand; D-013/D-014/D-015; zuvor `.42`/`oem44.inf`, `.41`/`oem43.inf`):
zentrale Capability-Tabelle,
Auflösungen bis 2400 dpi (mit Deinterlacer), RGB24/RGB48, Grey8/16,
BW1 (1 Bit), Gamma je Kanal/Threshold, 768-MiB-Rohdaten-Obergrenze
(Engine/Diag; **WIA per D-015 auf 2.047 MiB** — A4@2400 startet,
live mit Abbruch nach ~10 % Transfer belegt) mit Streaming;
begrenzte Hardwaretests (kleine Flächen) und
WIA-Scans bei 300/2400 dpi Exit 0; **A4@600, isolierte
Einzelparameter + dpi-Stufen 50–400 am 2026-12-15
hardware-geprüft** (s. Etappe 6 unten).
Offen bleiben u. a. Hardware-Filmscans B–H + Film-App-Tests
(8a/8b/8c umgesetzt und installiert; Schritt-2-Regression
bestanden, Film-App-Tests offen)
+ Etappe 9 (9a/9b/9c abgeschlossen, Abnahme/Veröffentlichung offen),
Halftone (D-014-Nichtanbietung) und Produktions-Signierung O-006;
**Etappe 5 seit 2026-12-15 `GETESTET`** (test-signiert;
Test E/NAPS2 bestanden). Etappe 4 bleibt hardware-getestet.
Details: `TEST_STATUS.md` („Etappe 5 Live“, „Etappe 6“),
`docs/scanner_capabilities.md`, `docs/resolution_test_matrix.md`

## Projektversion

- **0.1.0-alpha.1** (Produktkennzeichnung; CMake-Projektversion bleibt
  `0.1.0` wegen CMake-SemVer-Regel) — Alpha, kein veröffentlichtes Release;
  **lokales Git-Repository** vorhanden (D-008, erster Commit =
  Etappe-2-Stand), kein Remote/keine Veröffentlichung. Die Live-WIA-Bindung
  ist noch der test-signierte Paketstand `0.1.0.43`/`oem45.inf`; das
  9a-Staging `0.1.0.44` ist unsigniert und nicht installiert.

## Aktuelle Entwicklungsetappen

- **Etappe 0 — Bestandsaufnahme/Dokumentation: ABGESCHLOSSEN** (2026-12-11).
- **Etappe 1 — Ziel-/Treiberuntersuchung: ABGESCHLOSSEN** (2026-12-11).
- **Etappe 2 — Native USB-Kommunikation: GETESTET** (2026-12-11). Umgesetzt:
  C++20/CMake/MSVC-Projekt, `SnapScanTransport` (usbscan.sys),
  `SnapScanProtocol` (nur TUR/INQUIRY/REQUEST SENSE), `snapscan-diag.exe`,
  43 Mock-Prüfungen (CTest Debug+Release grün) und zustandsneutrale
  Hardwaretests (alle Modi Exit 0, Logs in `logs/hw*.log`). **Kein** Scan
  (Etappe 3 lieferte den Firmware-Upload nach).
- **Etappe 3 — Firmware/Initialisierung: GETESTET** (2026-12-12).
  Umgesetzt: `SnapScanFirmware` (lokale `esfw41.bin` validieren),
  `SEND`-Upload ins RAM (Einzelübertragung, SANE-konform),
  `ScannerInitializer`-Zustandsmaschine (INQUIRY-first, Reopen nach
  Neustart, Lampenstatus), erweiterter Diag, **88 Mock-Prüfungen**
  (CTest Debug+Release grün). Hardwaretests A–D bestanden: bereits
  geladen / Kaltstart-Upload verifiziert (`Scanner1` 1.14, `HWST=0x00`)
  / Wiederholung ohne Re-Upload / VueScan-Gegenscan erfolgreich
  (Benutzer). (Damals noch kein eigener Scan — Etappe 4 s. u.)
- **Etappe 4 — Basis-Scan: GETESTET** (2026-12-12). Umgesetzt:
  `SnapScanScan` (`ScanEngine` nach SANE-2480-Sequenz, begrenzte
  Phasen, Callbacks, thread-sicherer Abbruch), `SnapScanImage`
  (planare Entflechtung mit Chroma-Versatz, 24-Bit-BMP-Schreiber),
  Protokoll um `RESERVE`/`RELEASE`/`SET WINDOW`/`SCAN`/`READ`/`SEND`
  erweitert, Diag-Modus `--scan` (Auto-Initialisierung), **143
  Mock-Prüfungen** (CTest Debug+Release grün). Hardwaretests A–G
  bestanden: 50×50 mm (592×590 px) und A4 (2480×3507 px) bei
  300 dpi/Farbe als korrekte BMPs, drei Folgescans, Kaltstart mit
  Auto-Upload, kontrollierter Ctrl-C-Abbruch + Folgescan,
  VueScan-Vergleich (deckungsgleich; nur Trial-Wasserzeichen/JPEG)
  und finaler VueScan-Check. **Zum Abschluss von Etappe 4: kein
  WIA/TWAIN** (nur Vorbereitung; WIA folgte in Etappe 5).
- **Etappe 5 — WIA-Minidriver: GETESTET** (test-signiert, Live seit
  2026-12-13, D-013). 5a/5b umgesetzt: `SnapScanWIA.dll`
  (`IStiUSD`/`IWiaMiniDrv`, Root+Flatbed, ehrliche Properties),
  `SnapScanWiaSupport` (Übersetzung/BMP-Transfer/Dienst-Log/
  Backends), Echt-Backend über `ScanEngine` in-process,
  simuliertes Backend nur explizit, `snapscan-wia-test.exe` (nur
  WIA-APIs), **67 Mock-Prüfungen** (CTest Debug+Release grün).
  5c live **test-signiert** installiert (Entwicklungsrechner,
  durch Etappe 6 jetzt 0.1.0.40/`oem42.inf`): Tests A/B/C/F/G
  bestanden, Paint-Vorschau/Scan/Neustart bestanden (unter .38
  erneut verifiziert), WFS-Vorschau/Scan .37 bestanden
  (DATATYPE/COMPRESSION als ehrliche RW-Listen),
  **Test E (NAPS2) 2026-12-15 bestanden** (portable ZIP, Exit 0);
  Paint-Abbruch-Meldung beim Fenster-X ohne Scan bleibt als
  Paint-Abbruchverhalten klassifiziert (alle Treiber-Calls `S_OK`);
  Produktions-Signierung (O-006) bleibt Vertriebsblocker. Details:
  `TEST_STATUS.md` („Etappe 5 Live“), `DECISIONS.md` D-013.
- **Etappe 6 — Bestätigte Fähigkeiten/Bildqualität/WIA-Vervollständigung:
  GETESTET (6a/6b/6c umgesetzt 2026-12-14; D-014, Abschluss
  D-017 am 2026-12-15).**
  Zentrale Capability-Tabelle (`capabilities.h/.cpp`) als einzige
  Quelle; Auflösungen 50–2400 dpi (800/1600/4800/X≠Y ehrlich
  abgelehnt), Colour 8/16, Greyscale 8/16, Lineart 1 Bit,
  Halftone nur SANE-gelistet (nicht implementiert), 2400-dpi-
  Deinterlacer, Gamma je Kanal + Threshold (firmwarebasiert),
  16-Bit-Kalibrierung, `planScanSize` mit 768-MiB-Obergrenze +
  Streaming, BMP48/BMP1, Diag-Listings gerätefrei; **191/191 +
  69/69 Mock-Prüfungen** (Debug+Release/CTest grün). Hardware klein
  belegt: 300 RGB24/Grey8/BW1, 600 RGB24, 1200 Grey16, 2400
  RGB24/RGB48; WIA `.39` mit 2400-Liste, Scans 300/2400 dpi Exit 0.
  **A4@600-Wiederholung, isolierte Einzelparameter +
  übrige dpi-Stufen 50–400 (2026-12-15) hardware-geprüft**
  (Diag 100×100 mm/300 dpi: Helligkeit −100
  klar dunkler, Gamma richtungskorrekt, Lineart-Schwelle monoton
  invertiert; Helligkeit +100 durch Lauf-Streuung nicht isoliert
  belegbar — Details `TEST_STATUS.md` Etappe 6). Abgeschlossen
  per D-017: VueScan-Neuvergleich mit definierter Vorlage als
  akzeptierte Lücke (nicht durchgeführt/behauptet); Halftone
  bleibt D-014-Nichtanbietung.
  Kein TWAIN, keine Durchlichteinheit. Details:
  `docs/{scanner_capabilities,resolutions,color_modes,image_quality,memory_management,resolution_test_matrix,vuescan_comparison}.md`.
- **Etappe 7 — Native TWAIN-Datenquellen 32/64 Bit: GETESTET
  (2026-12-15, D-018; 7a/7b/7c-Code 2026-12-14, D-016).** `SnapScanTWAIN32.ds`/
  `SnapScanTWAIN64.ds` aus derselben Quellbasis (`SnapScanTwainSupport`:
  DS-Zustandsmaschine 3–7, Capabilities aus zentraler Tabelle
  Etappe 6, MEM/NATIVE/FILE-Transfer, Win32-UI mit Vorschau+
  Rechteckauswahl, RealBackend über `ScanEngine` mit
  `%ProgramData%`-Firmwarepfad, SimulatedBackend nur explizit);
  Testclients `snapscan-twain-test32/64.exe` nur über DSM-APIs;
  Skripte `scripts/build-twain.ps1`, `install-twain.ps1`,
  `uninstall-twain.ps1`, `validate-twain.ps1`; **116/116**
  TWAIN-Mock-Prüfungen je Architektur (Debug+Release grün;
  +1 Regressionstest `TWON_DONTCARE16`, D-018).
  **Installation 2026-12-14 erfolgt** (Fix-Builds 2026-12-15
  nachinstalliert, validate OK)
  (beide `.ds` nach `%SystemRoot%\twain_32\SnapScan\` bzw.
  `twain_64\SnapScan\`, validate OK). DSM-Scans belegt: simuliert
  x86 MEM/NATIVE/FILE + x64 MEM Exit 0; **echt** x86 MEMORY/FILE und
  x64 NATIVE (25×25 mm, 300 dpi) Exit 0; Regression
  TWAIN→TWAIN→Diag→WIA Exit 0; Konkurrenz TWAIN↔TWAIN Busy ok.
  UI-Smoke-Test fand Stack-Überlauf in der Vorschau-Zeichnung —
  **behoben und 2026-12-14 20:16 nachinstalliert**; Vorschau-
  Nachweis mit Fix bestanden (simuliert). Dabei zweiter UI-Befund:
  UI-Scan meldete Erfolg als „TWCC=0“-Fehler (Timer sammelte das
  Async-Ergebnis nie ein) — **behoben + Regressionstest**, neue
  `.ds` 20:54 installiert, UI-Scan-Nachweis bestanden (simuliert).
  **Sample-App bestanden (2026-12-15):** offizielle
  `twain_app_sample01` (x64 Release) gegen System-DSM + 64-Bit-DS
  unaided erfolgreich (TIFF 2552×3507 RGB24, 25.088.886 B) —
  nach zwei DS-Fixes (Befund A `TWON_DONTCARE16`-Wildcard,
  Befund B Thread-Weckruf ohne Callback, s. D-018).
  **Akzeptierte Restlücken (D-018):** GIMP-TWAIN-Test
  (3.2.6 ohne TWAIN-Plug-in, verifiziert), Acrobat-Test
  (nicht installiert), echter x64-DS-UI-Scan in Fremd-App
  (nur simuliert belegt; Fremd-App-UI-Scans s. u. über
  32-Bit-Hosts/32-Bit-DS).
  Erledigt: IrfanView 4.76 — Befund `ModalUI=FALSE` ignoriert,
  **Fix 2026-12-15 installiert, Einzel- (2552×3507×24) +
  Batch-Retest (JPG) bestanden**; **NAPS2 8.6.1 (portable)
  TWAIN 2026-12-15 bestanden** nach `ENDXFER`/`RESET`-Fix
  (DS füllte `PENDINGXFERS` bei `ENDXFER` nicht → `SeqError`
  in NTwain/NAPS2; Fix installiert, Retest Exit 0).
  **NAPS2-GUI-UI-Scan 2026-12-15 bestanden**: Profil mit
  „Scanner-Dialog verwenden“ gescannt, DS-Oberfläche im
  x86-`NAPS2.Worker` (32-Bit-DS), Bild in der GUI angezeigt;
  ebenso **IrfanView64-Retest mit aktuellem Build**
  (08:35–08:39) bestanden — IrfanView nutzt einen
  32-Bit-Stub-Host (32-Bit-DS). Echter x64-DS-UI-Scan in
  Fremd-App nicht gefahren — akzeptierte Lücke (D-018; Sample-x64
  UI-los bestanden, x64-UI nur simuliert belegt).
  64-Bit-DSM 2.4.3 als `System32\twain_64.dll` installiert
  (offizielles Release, SHA-256 `F01F4ABB…D08BD0C783`) und echter
  x64-Scan ohne `SNAPSCAN_DSM_PATH` Exit 0 (261.960 B);
  WIA-Paket `.42` mit Zwei-Ebenen-Sperre
  (Dateisperre+Mutex) installiert (`oem44.inf`) — Konkurrenztest
  WIA↔TWAIN beide Richtungen bestanden (`file=busy`, keine
  USB-Berührung des Wartenden; `.41`-Mutex-Guard war fehlgeschlagen,
  s. `docs/device_locking.md`).
  Details: `TEST_STATUS.md` („Etappe 7“),
  `docs/{twain_architecture,twain_state_machine,twain_capabilities,twain_transfer,twain_ui,twain_installation,twain_application_tests,x86_x64_compatibility,device_locking}.md`.

- **Etappe 8 — Durchlichteinheit/Filmscan: IN BEARBEITUNG
  (8a 2026-12-15 D-019, 8b 2026-12-16 D-020,
  8c 2026-12-16 D-021 umgesetzt; Hardware B–H offen).** SANE-snapscan 1.4.53
  (Build 53, HEAD `32c762f9`) als alleinige Protokollquelle
  (Datei/Funktion in `docs/transparency_unit.md`): TPU-Erkennung
  über INQUIRY-HCFG Bit `0x20`, Bereich 2480 **55×125 mm**
  (2580-Umschaltung über Byte 138), SET-WINDOW-Umschaltung Bit
  `0x08`, Schwarzpegel-Kalibrierpass `READ`/`SEND 0x89` (128
  Zeilen) nur für Transparency. Zentrale Tabelle kennt jetzt
  Quellen (Flatbed/Transparency implementiert, ADF abgelehnt)
  und Filmtypen (PositiveFilm = Rohdaten; Colour-/BW-Negativ seit
  8b hostseitig verarbeitet, D-020). **8b (2026-12-16):**
  Invertierung + Masken-/Basiskorrektur (Auto-Kante/Manuell/Aus,
  keine Doppel-Invertierung, Roh-Passthrough immer möglich),
  16-Bit-Pipeline ohne Quantisierung, `cropImage()`-Rahmen,
  unkomprimierter TIFF-Schreiber (klassisch ≤4 GiB); Diag
  `--negative-conversion`, `--no-film-processing`,
  `--already-inverted`, `--film-mask-correction`, `--film-base`,
  `--format tiff`. **Mock/synthetisch:** 245/245 x64
  Debug+Release, TWAIN x86/x64-Staging je 116/116.
  **Hardware:** Erkennung belegt (HCFG `0xBD`, Epson-HCFG `0x01`,
  Exit 0, nur INQUIRY); **keine Filmscans** (Benutzerangabe
  2026-12-15: kein Halter/Film verfügbar; B–H ausstehend,
  `docs/film_scan_test_matrix.md`). Kein Digital ICE (2480
  nicht belegt), keine Auto-Rahmenerkennung/Batch in 8b.
  **8c (2026-12-16, D-021):** TWAIN `ICAP_LIGHTPATH` → Quelle,
  `ICAP_FILMTYPE` als Projektion (Negativ-Feinheit aus Pixeltyp),
  quellenabhängige `ICAP_PHYSICALWIDTH/HEIGHT`, DS-UI mit
  Quelle/Filmtyp + quellenabhängiger Roh-Vorschau; WIA
  `WIA_CATEGORY_FILM` (55×125 mm) mit
  `WIA_IPS_FILM_SCAN_MODE` und Wurzel-`FILM_TPA`/
  Transparenz-Capabilities (`DOCUMENT_HANDLING_SELECT` bleibt
  `FLATBED`). Simulierte Backends wenden Filmverarbeitung echt an
  (ausgewiesen). **Mock:** TWAIN 143/143 je Arch./Konfig., WIA
  83/83, Core 245/245, CTest 3/3 je Konfig. Pakete 2026-12-16
  installiert (TWAIN-`.ds` x86/x64, WIA `0.1.0.43`/`oem45.inf`
  test-signiert; Validierung OK, s. Fallstrick 22 in `HANDOVER.md` und
  `TEST_STATUS.md`; Schritt 2: Flachbett-Regression mit
  installierten Paketen (TWAIN x86/x64 + WIA) Exit 0). Flatbed
  unverändert; Hardware-Filmscans B–H weiter ausstehend.

- **Etappe 9 — Installer, Qualitätssicherung, Release-Vorbereitung:
  IN BEARBEITUNG (9a+9b+9c abgeschlossen 2026-12-17; Abnahme/
  Veröffentlichung durch Blocker offen).**
  - **9a Build/Version/QA:** `SNAPSCAN_PRODUCT_VERSION "0.1.0-alpha.1"`
    zentral (CMake, `include/snapscan/version.h`), VERSIONINFO-Ressourcen
    für WIA-DLL/TWAIN-`.ds`/Diag/Testclients; TWAIN-Identität und
    WIA-Property nutzen denselben Wert. MSVC-Runtime Release statisch
    (`/MT`), keine VC++-Redistributable-Abhängigkeit (dumpbin). INF
    `DriverVer=12/17/2026,0.1.0.44` (numerisch, da INF kein SemVer
    akzeptiert); `validate-driver.ps1` prüft Format + DLL-Version und
    besteht (unsigniertes Staging). Builds: Debug+Release x64,
    TWAIN Release x86/x64; Tests: Core 245/245, WIA 83/83, TWAIN
    143/143 (Debug+Release x64; Release x86/x64), CTest je 3/3.
    **Nicht durchgeführt:** `Inf2Cat`/`infverif` (WDK nicht installiert),
    Neuinstallation des 9a-Stagings (bewusst unsigniert; Live-Bindung
    bleibt `0.1.0.43`/`oem45.inf`). QA-Matrix `docs/qa_test_matrix.md`.
  - **9b Installer/System-Check/Skripte (2026-12-17):** natives
    Win32-Setup `snapscan-setup.exe` (DE/EN, 10 Seiten, 7 wählbare
    Komponenten, asInvoker-Manifest, UAC nur für ausgewählte
    Admin-Schritte, Zustimmung für USB-Bindung, Komponentenstatus,
    kein Gesamt-OK bei WIA-Fehler; Firmware-Suche/-Prüfung/-Kopie nur
    mit gültiger `esfw41.bin`, keine Firmware im Paket; Uninstall-
    Keep-Abfragen; CLI `--version/--help/--validate-payload/--payload/
    --report`; angehängte Nutzlast-ZIP). `snapscan-system-check.exe`
    (rein lesend, 7 Abschnitte, UTF-8-Bericht `--report`).
    Skripte `snapscan-common.ps1`, `install-snapscan.ps1`,
    `uninstall-snapscan.ps1`, `update-snapscan.ps1`,
    `diagnose-snapscan.ps1`, `status-snapscan.ps1`, `recover-driver.ps1`
    (Dry-Run ohne Admin, real nur Admin+Bestätigung; Ergebnisformat
    `OVERALL|...`/`COMPONENT|...`; fremde Treiber/Dateien/Scanbilder
    bleiben unberührt; keine Sicherheits-/Signaturänderungen).
    Tests: Debug+Release CTest je 6/6 (neue Tests `snapscan-system-check-
    smoke`, `snapscan-setup-cli`, `snapscan-installer-dryrun`); reale
    GUI-Klickstrecke, echte Installation/Deinstallation/Update/
    Wiederherstellung und reale Firmware-Kopie **nicht durchgeführt**
    (nur Dry-Run/CLI); Live-Bindung unverändert `0.1.0.43`/`oem45.inf`.
    Details `docs/qa_test_matrix.md` §6, `TEST_STATUS.md`.
  - **9c Lizenzen/Release/GitHub-Vorbereitung (2026-12-17):**
    `LICENSE` (Arbeitsannahme GPL-2.0-or-later, O-007 weiter offen),
    `THIRD_PARTY_NOTICES.md`, `docs/licenses.md`, Release-Doku unter
    `release/` aktualisiert. `scripts/package-release.ps1` erzeugt
    `SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe` (angehängte
    Nutzlast-ZIP), `-Portable.zip`, `-WIA-UNSIGNED.zip`,
    `-TWAIN-x86.zip`, `-TWAIN-x64.zip`, `SHA256SUMS.txt`; Lauf
    tatsächlich ausgeführt: Setup-Nutzlastprüfung `Ergebnis: OK`,
    alle SHA-256-Werte verglichen (match), keine `*.bin`/Firmware in
    ZIPs. Setup-Fund behoben (fehlende erste vier Bytes `PK..` beim
    Entpacken der angehängten ZIP; Seek-Fix, Debug+Release neu gebaut);
    CTest Debug+Release je 6/6 nach Fix. `.github/workflows/build.yml`
    (nur Build/Test + Workflow-Artefakt-Upload, `contents: read`, keine
    Signatur/kein Release/Push) und Issue-Templates vorbereitet; Lauf
    auf GitHub mangels Remote **nicht durchgeführt**. Release-Pakete
    lokal in `release/` vorhanden (git-ignoriert), keine Veröffentlichung.
    Details `TEST_STATUS.md` Etappe 9c, `docs/qa_test_matrix.md` §9.
  - **Offen/Blockiert:** Hardware-Filmscans B–H (kein Halter/Film),
    frische-Windows-11-/VM-USB-Tests (keine Umgebung), unsignierte
    WIA-Installation auf unverändertem Win11 (Signaturpflicht), O-006
    (Produktionssignierung), O-007 (Lizenzklärung vor Veröffentlichung).

## Technikstapel (D-007)

- C++20, CMake 4.4.4, MSVC 19.44 (VS 2022 BuildTools 17.14), Windows SDK
  10.0.26100.0. Kein WDK, kein Qt in den Projektbibliotheken
  (Qt 5.15.2 nur als Test-SDK für `twain-samples`). Kernbibliotheken (Transport/Protokoll/
  Scan) bleiben WIA/TWAIN-frei; die WIA-Schicht (`src/wia/`) ist eine
  separate Verbraucher-Schicht der Engine. Treiberentscheidung D-006:
  vorhandene `usbscan.sys`-Bindung nutzen (`docs/driver_strategy.md`),
  für den WIA-Minidriver per `STI.USBSection` fortgeschrieben (D-011).

## Hardware- und Treiberstatus (Etappe 1 + Etappe-2-Hardwaretest)

- **Scanner:** Epson Perfection 2480 Photo (USB `VID_04B8&PID_0121`, REV_0110),
  Windows-Status OK, Instanz `USB\VID_04B8&PID_0121\<Instanz>`.
- **Funktionstest (Benutzerangabe):** Vollständiger Scan mit VueScan unter
  Windows 11 erfolgreich (2026-12-11).
- **Aktive Treiberbindung:** Hamrick-INF `oem31.inf`/`scadrv60.inf` v1.0.0.199
  → `sti.inf` → Microsoft-`usbscan.sys`. Vom Diag verifiziert: Anbieter
  Hamrick Software, Service `usbscan`, INF-Abschnitt `USBScanner`.
- **Etappe-2-Hardwaretest (2026-12-11, VueScan geschlossen):** `--list`,
  `--info`, `--driver`, `--open`, `--status`, `--inquiry`, `--test` alle
  Exit 0. INQUIRY: `EPSON Scanner1`, Rev. `1.14`, HWST `0x00` (Firmware
  **geladen**, kein Download nötig/genutzt), HCFG `0xBD`, 2400 dpi,
  Epson-HCFG (139 Byte) `0x01`. Bulk-Pipes: OUT `0x02`, IN `0x81`.
  TUR meldete nach Kaltstart/Idle Aufwärmen (Sense-Key `0x02`, ASC/ASCQ
  `0x04/0x01`, ASI1-Countdown bis ~16 s) — `waitReady` wartet das aus
  (Standard-Timeout 30 s). Ein einmaliges Öffnen nach längerer Idle-Zeit
  dauerte 120 s (`logs/hw-test.log` 20:59→21:01); spätere Opens ~90 ms —
  nicht reproduziert, als Beobachtung dokumentiert.
- **Etappe-3-Hardwaretest (2026-12-12, VueScan geschlossen):** Kaltstart
  per vollständigem USB+Power-Trennzyklus reproduziert (Bootloader
  `EPSON Scanner` Rev. `0110`, `HWST=0x02`); Upload von 57024 Byte in
  einer Übertragung, danach verifiziert `EPSON Scanner1` Rev. `1.14`,
  `HWST=0x00`, Zustand `Ready` (43,1 s inkl. Neustart-Polling, Log
  `logs/hw3-cold-upload5.log`). Wiederholte Initialisierung ohne
  Re-Upload (~20 ms). Bootloader-Fallstricke hardware-bewiesen: TUR
  hängt Gerät, EP0-Fetches stallten ~120 s, synchrones ReadFile
  ignorierte Timeout — behoben (INQUIRY-first, EP0-Skip, Overlapped-I/O,
  D-009 in `DECISIONS.md`). **Test D bestanden:** VueScan-Referenzscan
  durch Benutzer nach Etappe-3-Betrieb erfolgreich („VueScan
  erfolgreich“); PnP danach OK.
- **Etappe-4-Hardwaretest (2026-12-12, VueScan geschlossen):** Test A
  50×50 mm@300 dpi/Farbe → 592×590 px, 1.062.048 Byte in 2.178 ms
  (`output\hw4-testA-50x50.bmp`, visuell korrekt). Test B A4
  210×297 mm → **2480×3507 px**, 26.151.600 Byte in 15.283 ms
  (1,71 MB/s, `output\hw4-testB-A4.bmp`; Text lesbar, nicht
  gespiegelt, keine Kanalfehler). Test D dreimal Folgescan je
  ~6,7 s Exit 0. Test E Kaltstart: Auto-Upload (57024 Byte) +
  Scan Exit 0. Test F: echtes Ctrl+C während Empfang →
  `Cancelling → Idle`, keine BMP, Folgescan Exit 0. Test C/G:
  VueScan-Vergleich und -Vorschau durch Benutzer OK (Details:
  `docs/hardware_test.md`). Auffällig: Abschluss-Bereitschafts-Wait
  traf in A/E die 30-s-Grenze (Warnung, Bild vollständig; sonst
  ~2,7 s) — beobachtet, Ursache ungeklärt.
- **VueScan:** x64 9.8.60.07 (`C:\Program Files\VueScan\vuescan.exe`) —
  Referenzinstallation, **nicht verändert**, war bei den KI-Tests geschlossen
  und ist danach weiter vorhanden; Geräte-PnP-Status danach OK (s. o.).
- **WIA:** Eigener Minidriver (`SnapScanWIA.dll`, CLSID
  `{F8C684D3-…-04C6FD3699E5}`) ist seit 2026-12-13 auf diesem
  Rechner **test-signiert installiert und aktiv** (0.1.0.40,
  `oem42.inf`, PnP OK; D-013/D-014/D-015; 2400 dpi seit Etappe 6 in der
  WIA-Liste aus der Capability-Tabelle). Hamrick `oem31.inf` bleibt im Store
  und wurde per Rollback-Gegenprobe (2026-12-13, VueScan erfolgreich)
  als Rückfallweg verifiziert. Produktions-Signatur fehlt (O-006).
- **WinUSB:** inbox vorhanden, Gerät nicht gebunden; keine Umbindung.

## Bereits implementierte Funktionen

- Geräteaufzählung/-identifikation (VID/PID, Namen, Seriennummer falls
  verfügbar, Instanz-ID, Treiber-/Service-Daten, Schnittstellenpfade,
  USB-Deskriptor, Endpunkte/Pipes) mit expliziter „nicht verfügbar“-Markierung.
- Strikte Geräteprüfung vor `open()` (2480 + `usbscan`-Service) und
  Deskriptor-Verifikation nach dem Öffnen; strukturierte Fehler/Timings.
- Zustandsneutrale Protokollkommandos: `TEST UNIT READY` (+ `waitReady` mit
  Sense-Wartezeit), `INQUIRY` mini/120/139 Byte (Parser inkl. HWST/
  Firmware-Bit), `REQUEST SENSE` (auch verschachtelt bei CHECK CONDITION),
  plus Firmware-Upload `SEND 0x87` (Einzelübertragung, RAM-only).
- Firmwareverwaltung: lokale `esfw41.bin` finden/prüfen (Epson-LE16-
  Payloadlänge, SHA-256, Referenzgleichheit 64000/57024/`983e09f1…b01`);
  Upload nur mit Freigabe gegen Referenzdatei.
- Initialisierung als Zustandsmaschine (INQUIRY-first): Firmware-
  Erkennung/-Upload, Verifikation, Reopen nach Geräte-Neustart,
  Lampen-/Aufwärmstatus, Cancel, wiederholte Initialisierung.
- `snapscan-diag.exe` mit Modi `--list/--info/--driver/--open/--status/
  --inquiry/--test` **plus** `--firmware-info/--firmware-path/
  --upload-firmware/--firmware-status/--initialize/--lamp-status/
  --wait-ready/--self-test`, `--verbose`, `--log`, `--version`, `--help`
  (zusätzlich `--device`, `--timeout`); Logs in `logs/` mit Hexdumps.
- Mock-Transport-Tests (143 Prüfungen): Etappe-2-Abdeckung (falsche IDs,
  Open/AccessDenied, disconnected, Timeout, Disconnect, Partial,
  ungültige Antworten, CHECK CONDITION→SENSE→Busy, Busy-Retry, Close,
  Parser, Logger) plus Etappe-3-Fälle (Firmware-Fehler, Upload ok/
  unvollständig, Upload+Reopen→Ready, kein Upload ohne Freigabe,
  Lampenstatus, Cancel, Wiederholung) plus Etappe-4-Fälle
  (Scan-Parameter/-Sequenzen, Kalibrierung, planare Verarbeitung,
  BMP, Abbruch, Wiederholung; Details `TEST_STATUS.md`).

- **Eigenständiger Scan (Etappe 4 GETESTET):** `ScanEngine` mit
  zentraler `ScanParameters`-Validierung, SANE-Sequenz (Warm-up,
  `RESERVE`/`SET WINDOW`, Gamma, Epson-Kalibrierung,
  Transferraten-Messung, `SCAN`, chunked `READ`, `RELEASE`),
  planare Bildverarbeitung und BMP-Ausgabe; Diag `--scan` inkl.
  Auto-Initialisierung, Fortschritt und Rohdaten-Diagnose.
- Mock-Tests jetzt **143 Prüfungen**: zusätzlich Scan-Validierung/
  -Sequenzen (Erfolg/Farbe/Grau, Kalibrier-/Busy-Fehler, Disconnect,
  Warm-up-Timeout, falsche Zeilenlänge, unvollständig, Abbruch,
  Wiederholung), planare Verarbeitung (Kanäle/Chroma/Orientierung),
  BMP-Korrektheit, `SET WINDOW`-Bytes.
- **WIA-Minidriver (Etappe 5, live test-signiert seit 2026-12-13):**
  `SnapScanWIA.dll` mit `IStiUSD`/`IWiaMiniDrv` (Root+Flatbed,
  Properties gem. `docs/wia_properties.md`, BMP/MEMORYBMP-Transfer
  mit Fortschritt/Abbruch, definierte Fehlerabbildung, keine
  Ausnahmen über COM); `SnapScanWiaSupport`-Übersetzung
  (dpi/intent/depth/Rechteck/Brightness/Contrast → `ScanParameters`,
  Pixel-Semantik für Extents); Echt-Backend in-process (prozessweit
  gemeinsam, Transport schließt nach jedem Scan), Simulation nur
  explizit; Dienst-Log (`%ProgramData%`, Rotation);
  `snapscan-wia-test.exe` (nur WIA-APIs: `--list/--info/--properties/
  --scan`). Treiberpaket in `driver/` (INF über `STI.USBSection` →
  `usbscan.sys`, CAT gestagt) — **test-signiert** installiert
  (D-013), Produktionssignatur offen (O-006).
- **WIA-Mock-Tests (Etappe 5):** `snapscan-wia-tests`, **67
  Prüfungen** (Übersetzung gültig/ungültig inkl. Pixelmaße,
  Maße/Padding, BMP/DIB, Simulation Erfolg/Abbruch/Wiederholung/
  Busy, Backend-Wahl, Fehlerabbildung, Logger) — Debug+Release grün.

## Teilweise implementiert / noch fehlend

- Geräteerkennung, Firmware-Initialisierung und Basis-Scan sind
  hardware-getestet (Etappen 2–4, s. o.); WIA-Minidriver ist
  live getestet (Paint/WFS/eigener Client/NAPS2-Test E bestanden),
  mit offenen Punkten Paint-Abbruch-Meldung
  (Paint-Abbruchverhalten) und Produktions-Signierung.
- **Noch fehlend/offen:** Produktions-Signierung (O-006),
  Halftone (Dither-Download, D-014-Nichtanbietung),
  Transparency/TPO/ADF, TIFF/PNG/JPEG-Ausgabe (Engine-seitig);
  TWAIN-App-Tests Sample (x64 bestanden) / GIMP (3.2.6 ohne
  TWAIN-Plug-in, verifiziert) / Acrobat (nicht installiert) +
  echter x64-DS-UI-Scan in Fremd-App sind als akzeptierte
  Lücken per D-018 geschlossen (Etappe 7 `GETESTET`;
  x86-DS-UI in NAPS2-GUI/IrfanView belegt);
  VueScan-Neuvergleich Etappe 6 per D-017 als akzeptierte
  Lücke geschlossen.
  (2400 dpi, 16 Bit, Grau-Hardwaretests und isolierte
  Einzelparameter sind seit Etappe 6 belegt, s. Etappe 6 oben.)

## Bekannte Probleme

1. **Abschluss-Wait (Etappe 4, beobachtet):** In Test A/E traf das
   Warten auf Bereitschaft nach `RELEASE UNIT` die 30-s-Grenze
   (Warnung im Log, Bild vollständig, danach `Completed`); in allen
   anderen Läufen ≈2,7 s. Ursache ungeklärt — weiter beobachten,
   ggf. Finish-Timeout/Verhalten in Etappe 5 bewerten. Nach jedem
   Ausschalten ist die Firmware wieder weg (RAM); `--scan`
   initialisiert dann automatisch (inkl. Upload).
2. **Git nur lokal:** Repository existiert (D-008), aber **kein Remote/Push/
   GitHub** ohne neue Freigabe — erst nach Signierung (O-006) und Lizenz-
   klärung (O-007). Commit-Autorenidentität ist neutral lokal gesetzt.
3. **Vertriebsblocker offen:** Treiber-Signierung (O-006), GPL/MS-PL-Lizenz-
   klärung vor Veröffentlichung (O-007), Firmware nicht redistribuierbar.
4. **Etappe 5 offen (D-013):** WIA läuft test-signiert nur auf
   diesem Entwicklungsrechner; für Vertrieb/fremde Systeme fehlt
   WHQL/Attestation (O-006). Paint zeigt beim bloßen Schließen des
   Scanfensters ohne Scan eine Übertragungs-Fehlermeldung ohne
   Transfer — als Paint-Abbruchverhalten klassifiziert (.38:
   Meldung in beiden Lebenszyklus-Varianten, alle Calls `S_OK`;
   WFS schließt fehlerfrei). (WFS-Papierquelle ist seit .37
   behoben: `WIA_IPA_DATATYPE` als RW+LIST.) Nach Installzyklen
   kann `CM_PROB_FAILED_START` auftreten (nur USB+Power-Zyklus
   hilft).
5. **120-s-Öffnung (Etappe 2) teils aufgeklärt:** Im Bootloader-Zustand
   stallten EP0-Deskriptor/String-Fetches ~120 s (2026-12-12 belegt,
   jetzt übersprungen). Die einmalige Idle-Öffnung bei geladener
   Firmware (Etappe 2) bleibt nicht reproduziert/beobachtet.
6. **Aufwärmzeit:** TUR nach Kaltstart bis ~16 s „Busy“ — durch 30-s-Standard-
   Timeout abgedeckt; `--timeout` kann erhöht werden (max. 214 s).

## Letzter verifizierter funktionsfähiger Stand

- **Etappe 4, 2026-12-12:** `snapscan-diag.exe` (Debug+Release x64 gebaut),
  CTest 143 Mock-Prüfungen grün in beiden Konfigurationen, Hardwaretests
  A–G bestanden (Klein-/A4-Scan als korrekte BMPs, Folgescans,
  Kaltstart-Auto-Upload, Ctrl-C-Abbruch + Folgescan,
  VueScan-Vergleich/-Vorschau OK; Logs `logs/hw4-*.log`, Bilder
  `output\hw4-*.bmp` lokal). VueScan danach unverändert funktionsfähig.
  Belege: `TEST_STATUS.md`, `docs/hardware_test.md`.
- **Etappe 5 (5a/5b), 2026-12-12:** Debug+Release x64 gebaut
  (`SnapScanWIA.dll`, `snapscan-wia-test.exe`), CTest 143+60 grün,
  Paket gestagt/validiert (**unsigniert**), `--list` ohne Treiber
  ehrlich leer. **Kein** Live-/Dienst-Nachweis — 5c blockiert (D-012).
- **Etappe 5 Live (test-signiert), 2026-12-13/14:** 0.1.0.38 aktiv
  (`oem40.inf`); Debug+Release + CTest 67/67 grün; eigener Client
  (50×50 mm/A4, unter .38 erneut Exit 0), Paint Vorschau+Scan+
  Neustart (unter .38 erneut verifiziert), WFS Vorschau+Scan
  (.37; Vorschau-Schließen unter .38 fehlerfrei), Abbruch,
  Kaltstart und Rollback+VueScan-Gegenprobe erfolgreich;
  **Test E (NAPS2) 2026-12-15 bestanden** — Etappe 5 damit
  `GETESTET` (test-signiert). Offen: Paint-Abbruch-Meldung
  (Paint-Abbruchverhalten), Produktions-Signierung (O-006).
  Details: `TEST_STATUS.md`.
- **Etappe 6 (6a/6b/6c), 2026-12-14:** Debug+Release gebaut,
  CTest sequenziell grün (**191/191** Engine + **69/69** WIA);
  Diag-Listings (`--capabilities` u. a.) gerätefrei OK;
  Hardware klein OK (300 RGB24/Grey8/BW1, 600 RGB24, 1200 Grey16,
  2400 RGB24/RGB48 — Transfer/Geometrie/BMP-Köpfe); Treiber
  **0.1.0.40 (`oem42.inf`)** test-signiert installiert, WIA-Scans
  300 dpi und 2400 dpi (12×12 mm) Exit 0; **A4@600 (4960×7015)
  + isolierte Einzelparameter 2026-12-15 Exit 0** (s. `TEST_STATUS.md`).
  VueScan-Neuvergleich per D-017 als akzeptierte Lücke geschlossen;
  Halftone bleibt D-014-Nichtanbietung.
  Details: `TEST_STATUS.md` („Etappe 6“),
  `docs/resolution_test_matrix.md`.
- **Etappe 7 (TWAIN), 2026-12-14/15:** Debug+Release x86/x64
  gebaut (`SnapScanTWAIN32/64.ds` mit `DS_Entry`, Maschinen
  14C/8664 verifiziert), CTest sequenziell **100 %**
  (196 Engine + 69 WIA + 115 TWAIN je Konfiguration, Stand
  2026-12-14; TWAIN-Stand 2026-12-15: **116/116** Debug+Release,
  D-018); `.ds` beider Architekturen installiert (validate OK),
  simulierte + echte DSM-Scans (MEMORY/NATIVE/FILE) Exit 0,
  64-Bit-DSM 2.4.3 systeminstalliert, Konkurrenz WIA↔TWAIN mit
  `.42` bestanden; **ModalUI-Fix 2026-12-15 installiert +
  IrfanView-Einzel (2552×3507×24) + Batch (JPG) bestanden**;
  **`ENDXFER`/`RESET`-Fix 2026-12-15 installiert + NAPS2-TWAIN
  (portable) Exit 0 bestanden** (vorher `SeqError`);
  **offizielle Sample-App x64 2026-12-15 unaided bestanden**
  (TIFF 2552×3507 RGB24; DS-Fixes `TWON_DONTCARE16`-Wildcard +
  Thread-Weckruf ohne Callback, D-018) → **Etappe 7 `GETESTET`**
  (GIMP/Acrobat/x64-Fremd-UI als akzeptierte Lücken).
  Details: `TEST_STATUS.md` („Etappe 7“),
  `docs/twain_application_tests.md`.

## Zuletzt bearbeitete Dateien (2026-12-12, Etappen 4–5)

- Etappe 4: `include/snapscan/{scan,image}.h`, `src/scan/ScanEngine.cpp`,
  `src/image/{ImageProcessor,BmpWriter}.cpp`,
  `docs/{scan_engine,scan_sequence,calibration,image_format,wia_integration_plan}.md`,
  `output/hw4-*.bmp` (lokal, git-ignoriert), `logs/hw4-*.log`.
- Etappe 5: `src/wia/*`, `tools/snapscan-wia-test/main.cpp`,
  `tests/wia_test_main.cpp` (60 Prüfungen), `driver/*` (INF/Skripte;
  `driver/package/` lokal gestagt, git-ignoriert),
  `docs/{wia_architecture,wia_properties,wia_transfer,wia_service_permissions,wia_application_tests,driver_installation,driver_signing,driver_rollback,licenses}.md`,
  `logs/hw5-state0.log` (Ausgangslage).
- Aktualisiert (Etappe 5): `CMakeLists.txt`, `README.md`,
  `PROJECT_STATUS.md`, `ROADMAP.md`, `DECISIONS.md` (D-011/D-012),
  `HANDOVER.md`, `TEST_STATUS.md`, `CHANGELOG.md`, `.gitignore`,
  `docs/architecture.md` (§12), `docs/hardware_test.md`,
  `docs/wia_integration_plan.md` (Nachtrag).

## Einordnung der Erkenntnisse

### Nachgewiesene Fakten

- Gerät, Bindung und Treiber-Version wie oben (PnP + Diag-Ausgaben).
- INQUIRY/SENSE-Antworten der Hardware (Logs `logs/hw*.log`): Produkt
  `EPSON Scanner1`, Rev. `1.14`, HWST `0x00`, 139-Byte-INQUIRY gültig.
- Builds/CTests wie in `TEST_STATUS.md` (tatsächlich ausgeführt 2026-12-11).

### Annahmen

- Bulk über `usbscan.sys` ohne explizite Pipe-Adressierung in `ReadFile`/
  `WriteFile` ist korrekt (Microsoft-Modell); Endpunkt im API-Parameter ist
  Protokollierung. Durch Transaktionsverläufe im Log gestützt.
- Die einmalige 120-s-Öffnung hängt mit Idle/Wake des Geräts zusammen
  (Annahme, nicht reproduziert).

### Ungeklärte Sachverhalte

- ~~Firmware-Upload-Pfad~~ — erledigt 2026-12-12 (Test B verifiziert,
  D-009); lokale `esfw41.bin` vorhanden (Referenz-Hash s. `README.md`/
  `docs/firmware.md`), bleibt git-ignoriert.
- Remote/GitHub (D-008: nur lokal), Signierung (O-006), Lizenz (O-007),
  Bedienform (O-005; TWAIN/GUI weiterhin offen);
  ~~2400-dpi-Deinterlacer, 16 Bit~~ — erledigt in Etappe 6
  (implementiert + klein hardware-getestet, D-014); offen bleiben
  TPO/ADF und TIFF sowie der VueScan-Neuvergleich der Etappe-6-Modi
  mit definierter Vorlage (`docs/vuescan_comparison.md`);
  Ursache des 30-s-Abschluss-Waits in Test A/E.
