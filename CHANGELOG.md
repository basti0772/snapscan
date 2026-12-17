# CHANGELOG.md

Alle nennenswerten Änderungen dieses Projekts. Format: Datum · Kategorie ·
Beschreibung. Versionen folgen `0.x.y` aus `CMakeLists.txt`; das Projekt hat
ein lokales Git-Repository ohne Remote (D-008), aber noch kein Release/Tag.

## [0.1.0-alpha.1] - Erste Entwicklerversion (in Bearbeitung, Etappe 9)

### Etappe 9c - Lizenzen, Release-Pakete, GitHub-Vorbereitung (2026-12-17)

- **Lizenzen:** `LICENSE` (Arbeitsannahme GPL-2.0-or-later; O-007 bleibt
  Veröffentlichungsblocker), `THIRD_PARTY_NOTICES.md` (TWAIN-Header,
  SANE-Referenz, MS-PL-Abgrenzung, nicht enthaltene Komponenten),
  `docs/licenses.md` aktualisiert.
- **Release-Paketierung:** `scripts/package-release.ps1` erzeugt in
  `release/` Setup-EXE mit angehängter ZIP-Nutzlast, Portable-ZIP,
  WIA-UNSIGNED-ZIP, TWAIN-x86/x64-ZIP und `SHA256SUMS.txt` (keine
  Signatur); prüft die Setup-Nutzlast real per `--validate-payload` und
  verweigert `*.bin`/Firmware. Pakete gebaut, Nutzlast `Ergebnis: OK`,
  alle fünf SHA-256-Werte nachgerechnet (match), keine `.bin` in ZIPs.
- **Fix:** `extractAppendedPayload` setzte den Dateizeiger nach der
  ZIP-Signaturprüfung nicht zurück (erste vier Bytes fehlten); behoben,
  `snapscan-setup` Debug+Release neu gebaut, CTest je 6/6.
- **GitHub-Vorbereitung:** `.github/workflows/build.yml` (Build/Tests/
  Paketierung auf `windows-latest`, Upload nur unsignierter
  Workflow-Artefakte, `contents: read`, kein Release/Push) und
  Issue-Templates; Lauf auf GitHub mangels Remote nicht durchgeführt.
- **Doku:** `release/*.md` (Release Notes, Installationsanleitungen
  DE/EN, Known Issues, Test Report) an 9b/9c angepasst; D-022;
  QA-Matrix §9. Kein Push/Release/Tag.

### Etappe 9b - Installer, System-Check, Skripte (2026-12-17)

- **Grafischer Installer** `snapscan-setup.exe` (natives Win32, DE/EN,
  10 Schritte, 7 Komponenten, `asInvoker`-Manifest, UAC nur für
  ausgewählte Admin-Schritte, Zustimmung für USB-Bindung,
  Komponentenstatus, kein Gesamt-OK bei WIA-Fehler, Firmware-Suche/
  -Prüfung/-Kopie nur mit gültiger `esfw41.bin`, Uninstall-Keep-
  Abfragen, CLI `--version/--help/--validate-payload/--payload/--report`,
  angehängte ZIP-Nutzlast). **Nicht durchgeführt:** GUI-Klickstrecke und
  echte Systemänderungen.
- **System-Check** `snapscan-system-check.exe`: rein lesend, 7
  Abschnitte, UTF-8-Bericht via `--report`.
- **Skripte:** `snapscan-common.ps1`, `install-snapscan.ps1`,
  `uninstall-snapscan.ps1`, `update-snapscan.ps1`,
  `diagnose-snapscan.ps1`, `status-snapscan.ps1`, `recover-driver.ps1`
  (Dry-Run ohne Admin, real nur Admin+Bestätigung; Ergebnisformat
  `OVERALL|...`/`COMPONENT|...`; fremde Treiber/Dateien/Scanbilder
  bleiben unberührt; Keep-Abfragen für Firmware/Konfiguration/Logs/
  Kalibrierung).
- **Tests:** neue CTest-Tests `snapscan-system-check-smoke`,
  `snapscan-setup-cli`, `snapscan-installer-dryrun`; Debug+Release je
  **6/6**.

### Etappe 9a - Build, Version, QA (2026-12-17)

- **Zentrale Version** `0.1.0-alpha.1` (`SNAPSCAN_PRODUCT_VERSION` in
  `CMakeLists.txt`; `include/snapscan/version.h`; Windows-VERSIONINFO in
  WIA-DLL, TWAIN-`.ds`, Diag, Testclients): sichtbar in Dateieigenschaften,
  `snapscan-diag --version`, TWAIN-Identität und WIA-Property
  `WIA_DPA_FIRMWARE_VERSION`. CMake-Projektversion bleibt `0.1.0`.
- **Release-Laufzeit statisch** (`/MT`): keine Abhängigkeit von
  VC++-Redistributable/VS/SDK; mit `dumpbin` geprüft. Debug nutzt `/MTd`.
- **WIA-INF:** `DriverVer=12/17/2026,0.1.0.44` (INF erwartet numerische
  Version; SemVer-Suffix `-alpha.1` wäre ungültig). `validate-driver.ps1`
  prüft numerisches DriverVer-Format und DLL-Datei-/Produktversion.
- **Builds/Tests:** Debug+Release x64 gebaut, CTest je 3/3; Core 245/245,
  WIA 83/83, TWAIN 143/143 (Debug+Release x64); TWAIN Release x86/x64
  gebaut + je 143/143. WIA-Staging unsigniert validiert (ohne Inf2Cat/WDK,
  nicht vorhanden); Live-Bindung bleibt `0.1.0.43`/`oem45.inf`.
- **QA-Matrix** `docs/qa_test_matrix.md`: alle geforderten Funktionen mit
  ehrlichem Status (bestanden/Mock/ausstehend/blockiert/nicht durchgeführt).
- **Dokumentation:** Release-Texte unter `release/` begonnen; 9b/9c
  (Installer, System-Check, Lizenzen, Pakete, GitHub Actions) folgen.

### Etappe 8 (abgeschlossen umgesetzt)

- **8a/8b/8c:** Transparency-Quelle (D-019), hostseitige Filmverarbeitung
  inkl. TIFF-Schreiber (D-020), TWAIN `ICAP_LIGHTPATH`/`ICAP_FILMTYPE` +
  WIA `WIA_CATEGORY_FILM`/`WIA_IPS_FILM_SCAN_MODE` (D-021).
- **Tests:** TWAIN 143/143 je Architektur/Konfiguration, WIA 83/83, Core
  245/245; Flachbett-Regression mit installierten Paketen 2026-12-16 Exit 0.
- **Hardware:** Filmscans B–H ausstehend (kein Halter/Film verfügbar);
  keine App-Filmtests. Keine Epson-Firmware in Paketen/Release.
- **Bekannte Einschränkungen:** keine Produktionssignierung (O-006),
  unsigniertes WIA-Paket wird von unverändertem Windows 11 abgelehnt;
  Lizenzklärung O-007 offen.

## [Unreleased] — Etappe 8c (Windows-Integration Film, 2026-12-16, D-021, umgesetzt)

### Hinzugefügt

- **TWAIN:** `ICAP_LIGHTPATH` (Reflective/Transmissive) und
  `ICAP_FILMTYPE` (Positive/Negative als verlustbehaftete Projektion;
  Farb/SW-Negativ folgt beim SET aus dem Pixeltyp), quellenabhängige
  `ICAP_PHYSICALWIDTH/HEIGHT` (216×297 bzw. 55×125 mm) und
  Rahmen-Klemmung beim Quellenwechsel; UI mit Quelle/Filmtyp-
  Auswahl (Filmtyp nur auf Durchlicht), quellenabhängige Vorschau
  (Roh-Grau) und Auswahlrechnung. Headless unverändert.
- **WIA:** `WIA_CATEGORY_FILM`-Item (55×125 mm) mit
  `WIA_IPS_FILM_SCAN_MODE` (Slide/Farbnegativ/SW-Negativ),
  Wurzel-Transparenz-Capabilities/Status (`FILM_TPA`,
  `TRANSPARENCY_STATIC_FRAME_SUPPORT`); Flatbed-Baum/-Properties
  unverändert. Paketversion `0.1.0.43` 2026-12-16 test-signiert
  installiert (`oem45.inf`; TWAIN-`.ds` x86/x64 ebenfalls
  installiert, Validierung OK).
- **Simulierte Backends (TWAIN/WIA):** aktive Filmverarbeitung wird
  auf dem Testmuster echt angewendet und in der Meldung ausgewiesen
  (nie still ignoriert).
- **Tests:** TWAIN 143/143 je Architektur/Konfiguration, WIA 83/83,
  Core 245/245 x64 Debug+Release. **Hardware:** keine Filmscans —
  kein Halter/Film verfügbar, B–H ausstehend.

## [Unreleased] — Etappe 8b (Filmverarbeitung, 2026-12-16, D-020, `IN BEARBEITUNG`)

### Hinzugefügt

- **Filmverarbeitung hostseitig** (`FilmProcessor.cpp`,
  `docs/film_processing.md`): S/W-Negativ-Invertierung (8/16/1 Bit),
  Farbnegativ mit Basis-Normalisierung (Auto-Kanten-Median,
  manuelle Basis oder reine Invertierung), keine Doppel-
  Invertierung (`alreadyInverted`), Roh-Passthrough jederzeit
  (`--no-film-processing`/planare Rohdaten), 16-Bit-Pipeline ohne
  Quantisierung, Bericht in `ScanResult.filmReport`.
- **Rahmen:** manuelle Scanfläche + `cropImage()`-Ausschnitt;
  keine Auto-Rahmenerkennung/Batch in 8b (optional, blockiert
  Manuelles nie).
- **TIFF-Schreiber** (`TiffWriter.cpp`): unkomprimiert klassisch
  (RGB48/Grau16 bleiben 16 Bit, ≤4 GiB, kein BigTIFF);
  Diag `--format bmp|tiff`.
- **Diag:** `--negative-conversion`, `--no-film-processing`,
  `--already-inverted`, `--film-mask-correction`,
  `--film-base r,g,b` (Validierung vor Scanstart).
- **Tests:** 245/245 x64 Debug+Release synthetisch/Mock,
  TWAIN-Staging x86/x64 je 116/116. **Hardware:** keine
  Filmscans — kein Halter/Film verfügbar (Benutzerangabe
  2026-12-15), B–H ausstehend (`docs/film_scan_test_matrix.md`).

## [Unreleased] — Etappe 8a (TPU-Hardwarequelle, 2026-12-15, D-019, `IN BEARBEITUNG`)

### Hinzugefügt

- **Scan-Quellen/Filmtypen in der zentralen Capability-Tabelle:**
  Flatbed/Transparency (implementiert), ADF (abgelehnt);
  PositiveFilm (Rohpfad), Colour-/BW-Negativ (ehrlich abgelehnt,
  Verarbeitung folgt in 8b).
- **TPU-Betrieb nach SANE snapscan 1.4.53:** Erkennung über
  INQUIRY-HCFG Bit `0x20`, Bereich 55×125 mm (2580-Umschaltung
  55×80 über Byte 138), SET-WINDOW-Bit `0x08`, Schwarzpegelpass
  `READ`/`SEND 0x89` (128 Zeilen) nur für Transparency.
- **Diag:** `--list-sources`, `--transparency-info` (nur INQUIRY),
  `--film-type`; Transparency-Standardgeometrie 55×125 mm.
- **Tests:** 25 neue Mock-Prüfungen (224/224 x64 Debug+Release);
  TWAIN x86/x64 unverändert 116/116. **Hardware:** TPU-Erkennung
  per INQUIRY belegt (HCFG `0xBD`); Filmscan ausstehend
  (Filmmaterial/Halter offen, `docs/film_scan_test_matrix.md`).

## [Unreleased] — Etappe 7 (TWAIN): native Datenquellen 32/64 Bit, Code umgesetzt (2026-12-14), `GETESTET` abgeschlossen (2026-12-15, D-018)

### Hinzugefügt

- **E-7.1 TWAIN-Datenquellen** `SnapScanTWAIN32.ds`/`SnapScanTWAIN64.ds`
  (D-016): `DS_Entry` (Export/Maschinen verifiziert), DS-Zustandsmaschine
  3–7, Identität „Epson Perfection 2480 Photo (SnapScan)“ (TWAIN 2.4),
  Capabilities ausschließlich aus zentraler Tabelle (Etappe 6), MEM/
  NATIVE/FILE-Transfer, Win32-UI mit Vorschau/Rechteckauswahl,
  RealBackend über `ScanEngine` (Firmware `%ProgramData%`), nur
  explizites SimulatedBackend, Geräte-Mutex (TWAIN + WIA).
- **E-7.2 Testclients** `snapscan-twain-test32/64.exe` (nur DSM/TWAIN-APIs:
  `--list/--info/--scan`).
- **E-7.3 Skripte** `scripts/build-twain.ps1`, `install-twain.ps1`,
  `uninstall-twain.ps1`, `validate-twain.ps1` (Installation nur mit
  Admin + `-ConfirmInstall`; DSM-Dateien werden nicht überschrieben).
- **E-7.4 Tests/Doku:** 115 TWAIN-Prüfungen je Architektur (CTest
  sequenziell 196+69+115 = 100 %; Stand 2026-12-15: **116/116**
  je Architektur Debug+Release mit `TWON_DONTCARE16`-Regression);
  DSM-Erkennung x86/x64 belegt;
  `docs/twain_*.md`, `docs/x86_x64_compatibility.md`,
  `docs/device_locking.md`; ROADMAP: 7=TWAIN, 8=TPU, 9=Abnahme (D-016).

### Behobene Befunde (Live-Tests 2026-12-14)

- Testclient: `TW_EVENT.pEvent` muss auf eine gültige `MSG` zeigen
  (System-DSM stürzte sonst ab); UI-Vorschau: Stack-Überlauf durch
  `BITMAPINFO.bmiColors[256]` behoben (Fix-`.ds` am 2026-12-14
  20:16 nachinstalliert, Vorschau-Nachweis bestanden).
- UI-Scan: Async-Ergebnis wurde im UI-Timer nie eingesammelt
  (`collectFinishedScan` läuft nur in DS-Entry-Aufrufen) — Erfolg
  wurde als „TWCC=0“-Fehler gemeldet und das Fenster schloss nie.
  Behoben (`collectFinishedScanIfDone`) + Regressionstest;
  `.ds` am 2026-12-14 um 20:54 installiert, UI-Scan-Nachweis
  simuliert bestanden (Fenster schließt, 261.075 B).
- IrfanView 4.76 (64 Bit, installiert): DS-UI-Scans (Einzel 300/50 dpi
  + Batch 300 dpi) waren im Backend erfolgreich, IrfanView zeigte/
  speicherte aber nichts. Eingangs-Logging: Sequenz `OPENDS →
  CAP/SET → ENABLEDS → DISABLEDS → CLOSEDS` ohne
  `PENDINGXFERS`/`PROCESSEVENT`. Ursache: DS ignorierte
  `ModalUI=FALSE` und blockierte modal in `ENABLEDS`. **Fix:**
  modellose UI auf eigenem Thread bei `ModalUI=FALSE` + sofortige
  Rückkehr, `MSG_XFERREADY`/`MSG_CLOSEDSREQ` per Callback/
  `PROCESSEVENT` (Mock-Tests 115/115 je Architektur grün);
  **2026-12-15 installiert** (UAC Exit 0, validate OK) +
  **IrfanView-Retest bestanden** (Einzel: Bild 2552×3507×24;
  Batch: JPG 899.477 B, Verify-Rerun `ScanImage02.jpg` 902.898 B;
  Testclient-UI simuliert x86+x64 je Exit 0). Die UAC-Abbrüche
  am 2026-12-14 abends sind damit überholt.
- Geräte-Sperre: WIA-Paket `.41` (nur `Global\`-Mutex-Guard) erwies
  sich im Live-Konkurrenztest als wirkungslos (INQUIRY in laufenden
  TWAIN-Transfer, Abbruch bei ~78 %). Behoben: gemeinsame
  Zwei-Ebenen-Sperre `ScannerLockGuard` (Dateisperre
  `%ProgramData%\...\scanner.lock` + Mutex) in WIA+TWAIN-Backend,
  Regressionstest grün, Paket `.42` installiert; Konkurrenztest
  beide Richtungen bestanden (`file=busy`, keine USB-Berührung des
  Wartenden; `docs/device_locking.md`).

### Installation/Nachweise (2026-12-14)

- `.ds` x86/x64 mit Zustimmung installiert; simulierte + echte
  Scans (MEMORY/NATIVE/FILE) über den DSM Exit 0; Regression
  TWAIN→Diag→WIA Exit 0; Konkurrenz TWAIN↔TWAIN Busy ok.
- Offizieller 64-Bit-DSM **2.4.3** als `twain_64.dll`
  systeminstalliert (`scripts\install-dsm64.ps1`, SHA-256
  `F01F4ABB…D08BD0C783`); echter x64-Scan ohne
  `SNAPSCAN_DSM_PATH` Exit 0.

- **NAPS2 8.6.1 (portable ZIP, keine Systeminstallation):** TWAIN-
  Erstlauf speicherte das Bild, endete aber mit `SeqError`
  (Exit 1). Ursache: DS füllte `TW_PENDINGXFERS` bei
  `MSG_ENDXFER` nicht (`Count` blieb 1 → NTwain versuchte ein
  zweites Bild) und kannte `MSG_RESET` nicht. **Fix:**
  `ENDXFER`/`RESET` füllen `Count=0`/`EOJ=1`, `GET` meldet
  `EOJ=1` bei bereitstehendem Bild (Mock 115/115 je Arch.);
  installiert (validate OK) + **Retest Exit 0**; IrfanView-/
  Testclient-Regression danach bestanden. WIA-Seite:
  NAPS2-Test E (Etappe 5) ebenfalls bestanden.
- **Etappe 6/5 (2026-12-15):** A4@600-Wiederholung Exit 0
  (4960×7015); isolierte Einzelparameter (Helligkeit/Gamma/
  Schwelle) an Hardware geprüft; Etappe 5 nach Test E auf
  `GETESTET` gehoben (test-signiert).
- **Fremd-App-UI-Scans (2026-12-15):** NAPS2-GUI (Profil
  „Scanner-Dialog verwenden“) und IrfanView64 mit der
  DS-Oberfläche erfolgreich gescannt (echte Scans,
  Bilder in den Apps angezeigt). Befund: Beide Apps
  routen TWAIN über 32-Bit-Hosts (NAPS2-`Worker` x86 bzw.
  IrfanView-Stub-Client) — die DS war jeweils 32-Bit;
  echter x64-DS-UI-Scan in Fremd-App weiter offen.
- **Testwerkzeuge (2026-12-15):** GIMP 3.2.6 per winget
  installiert (in 3.2.6 kein TWAIN-Plug-in gefunden); Qt 5.15.2
  MSVC2019 x64 via `aqtinstall` installiert (`qmake` OK,
  Sample-Makefiles in VS2022-Shell erzeugt).
- **Sample-App + Etappe-7-Abschluss (2026-12-15, D-018):**
  Offizielle `twain_app_sample01` (x64 Release, Qt-qmake/VS2022,
  nur Temp-Patches) gegen System-DSM 2.4.3 + 64-Bit-DS unaided
  bestanden (`FROM_SCANNER_000001M.tif`, 2552×3507 RGB24,
  25.088.886 B). Dazu zwei DS-Fixes: **(A)** `MSG_GET` mit
  `TWON_DONTCARE16` (0xFFFF) wurde als `TWCC_BADPROTOCOL`
  abgelehnt → Wildcard jetzt akzeptiert (+Regressionstest,
  116 Prüfungen); **(B)** ohne registrierten Callback blieb die
  Sample (blockiert in `GetMessage`) ohne `PROCESSEVENT`-Poll
  hängen → `sendEvent` weckt den `ENABLEDS`-Thread per `WM_NULL`.
  Fix-Builds installiert (`validate-twain.ps1` OK; SHA-256
  Staging==Installation x86 `FD8634C9…E517`, x64
  `6535BA9D…B6255C`); Regression Testclient echt x86+x64 Exit 0.
  **Etappe 7 damit `GETESTET`.**

### Bekannt offen / akzeptierte Lücken (D-018)

- GIMP-TWAIN-Test nicht durchgeführt (GIMP 3.2.6 installiert,
  verifiziert kein TWAIN-Plug-in vorhanden); Acrobat-Test nicht
  durchgeführt (nicht installiert); echter x64-DS-UI-Scan in
  Fremd-App nicht gefahren (Sample-x64-Scan UI-los; x86-DS-UI-Scans
  in NAPS2-GUI/IrfanView belegt, x64-UI nur simuliert) — alle
  drei als akzeptierte Lücken per D-018 geschlossen, nicht
  als bestanden behauptet.
  (`docs/twain_application_tests.md`, `docs/device_locking.md`).
  Offen bleiben u. a. Etappe 8 (TPU), Etappe 9 (Abnahme) und
  Produktions-Signierung (O-006).

## [Unreleased] — Etappe 5 (WIA): 5a/5b umgesetzt, 5c-Live blockiert (2026-12-12)

### Hinzugefügt

- **E-5.1 WIA-Minidriver `SnapScanWIA.dll`** (x64): COM-Objekt mit
  `IStiUSD`/`IWiaMiniDrv`, eigener CLSID
  `{F8C684D3-F81F-4A56-A96C-04C6FD3699E5}`; Item-Baum nur Root +
  Flatbed; alle Pflicht-Properties (`docs/wia_properties.md`):
  dpi-Liste 50–1200 (optisch 2400 nur Anzeige), Rechteck bis
  216×297 mm, Farbe/Grau 8 Bit, BMP/MEMORYBMP, Helligkeit/Kontrast
  1:1 in Engine-Grenzen; keine Ausnahmen über die COM-Grenze.
- **E-5.2 `SnapScanWiaSupport`:** reine Parameterübersetzung
  (`WiaTranslation`), BMP/DIB-Transfer mit Fortschritt/Abbruch
  (`BmpTransfer`, `docs/wia_transfer.md`), Dienst-Log mit Rotation
  (`%ProgramData%\SnapScan-Windows\Logs`), Backends: echt
  (`ScanEngine` in-process) / simuliert (nur explizit per
  `SNAPSCAN_WIA_BACKEND=SIMULATED`, nie stiller Fallback).
  Firmware für den Dienst nur aus
  `%ProgramData%\SnapScan-Windows\Firmware`.
- **E-5.3 Testclient `snapscan-wia-test.exe`:** nur öffentliche
  WIA-APIs — `--list/--info/--properties/--scan --output`.
- **E-5.4 Treiberpaket `driver/`:** INF (Class=Image,
  `STI.USBSection` → `usbscan.sys`, nur `USB\VID_04B8&PID_0121`),
  CAT-Staging per `makecat.exe`, Skripte
  `build/validate/install/uninstall/restore-driver.ps1` (install-
  seits nur mit Admin + Bestätigungs-Schalter, vorherige Anzeige
  der Bindung). Paket ist **unsigniert** (D-012).
- **E-5.5 Mock-Tests:** `snapscan-wia-tests`, 60 Prüfungen
  (Übersetzung, BMP/DIB, Simulation inkl. Abbruch/Busy,
  Fehlerabbildung, Logger); CTest Debug+Release grün (143+60).

### Bekannt offen / blockiert

- **5c-Live nicht durchgeführt:** Installation (unsigniert, keine
  Freigabe), Live-Tests A–G über WIA-Dienst/Windows-Scanner-App/
  NAPS2 (`docs/wia_application_tests.md`). Blockiert durch fehlende
  WHQL/Attestation-Signatur + Installationsfreigabe (D-012,
  `docs/driver_signing.md`). Gerätebindung unverändert
  Hamrick/`oem31.inf`; VueScan unberührt.

## [Unreleased] — Etappe 4 umgesetzt und getestet (2026-12-12)

### Hinzugefügt

- **E-4.1 Scan-Engine `SnapScanScan`:** `ScanEngine` mit
  `ScanParameters`/`ScannerCapabilities`/`ScanCallbacks`/
  `ScanResult`, eigener Zustandsmaschine (Idle…Completed/Cancelling/
  Error), begrenzten Phasen (Warm-up, Konfiguration, Gamma,
  Kalibrierung, Transferrate, Empfang, Verarbeitung, Abschluss),
  thread-sicherem Abbruch und Wiederholungsscans — unabhängig von
  WIA/TWAIN/Console/Dateiformat (`docs/scan_engine.md`).
- **E-4.2 Protokoll erweitert:** `RESERVE`/`RELEASE UNIT`,
  `SET WINDOW` (56-Byte-Deskriptor), `SCAN`, `READ`
  (Bild/Transferzeit/Epson-Kalibrierung), `SEND` (Gamma/Kalibrierung);
  INQUIRY-Chroma-Felder (Bytes 54/55 sign-magnitude) — SANE-Sequenz
  `docs/scan_sequence.md`.
- **E-4.3 Bildverarbeitung `SnapScanImage`:** planare Gerätedaten
  (R/G/B-Ebenen) mit Chroma-Zeilenversatz zu interleaved RGB/Grau
  entflochten; abhängigkeitsfreier 24-Bit-BMP-Schreiber (BGR,
  4-Byte-Padding, dpi-Auflösung, Fehler entfernt Teil-Datei) —
  `docs/image_format.md`.
- **E-4.4 Diag `--scan`:** eigenständiger Scan mit Auto-Initialisierung
  (inkl. Firmware-Upload bei `HWST & 0x02`), Parametern
  (`--dpi/--mode/--source/--x/--y/--width/--height/--output/`
  `--format/--raw-output/--brightness/--contrast/--gamma/`
  `--bit-depth/--preview/--progress/--no-calibration/`
  `--no-transfer-rate`), Fortschritt, Phasenzeiten und strukturiertem
  Scan-Log. Etappe-2/3-Modi unverändert.
- **E-4.5 Mock-Tests:** 143 Prüfungen gesamt (+55): Validierung,
  Sequenzen (Farbe/Grau, Kalibrierung, Disconnect, Timeout,
  falsche Zeilenlänge, unvollständig, Abbruch, Wiederholung),
  planare Verarbeitung, BMP.
- **E-4.6 Hardwaretests A–G bestanden (2026-12-12):** A 50×50 mm
  (592×590 px), B A4 (2480×3507 px, 26,15 MB in 15,3 s),
  C VueScan-Vergleich deckungsgleich (nur Wasserzeichen/JPEG),
  D drei Folgescans, E Kaltstart mit Auto-Upload, F Ctrl-C-Abbruch
  + Folgescan, G VueScan-Vorschau OK (`docs/hardware_test.md`,
  Logs `logs/hw4-*.log`, Bilder lokal in `output/`).

### Geändert

- `README.md`, `PROJECT_STATUS.md`, `ROADMAP.md` (Etappe 4 →
  GETESTET), `HANDOVER.md`, `TEST_STATUS.md`, `DECISIONS.md` (D-010),
  `.gitignore` (`output/`); `docs/scanner_protocol.md`,
  `docs/state_machine.md`, `docs/hardware_test.md`,
  `docs/architecture.md` (§11); neu `docs/scan_engine.md`,
  `docs/scan_sequence.md`, `docs/calibration.md`,
  `docs/image_format.md`, `docs/wia_integration_plan.md`.

### Bekannt offen

- 2400 dpi (Deinterlacer), 16 Bit, TPO/ADF, TIFF/PNG/JPEG,
  Grau-Hardwaretest; WIA/GUI; Signierung (O-006), Lizenz/Remote
  (O-007/D-008); 30-s-Abschluss-Wait-Beobachtung (Tests A/E).
  Firmware/BMPs bleiben lokal und werden nie redistribuiert.

## [Unreleased] — Etappe 3 umgesetzt und getestet (2026-12-12)

### Hinzugefügt

- **E-3.1 Firmwarebibliothek `SnapScanFirmware`:** `FirmwareManager`
  (Suche: expliziter Pfad/`SNAPSCAN_FIRMWARE`/Suchverzeichnisse/
  `firmware\`/Epson-/VueScan-Programmverzeichnisse), Epson-
  Info-Block-Validierung (LE16-Payloadlänge bei EOF−0x64), eigene
  SHA-256-Implementierung, Referenzgleichheit für `esfw41.bin`
  (64000 B / 57024 B Payload / SHA-256 `983e09f1…b01`).
- **E-3.2 Firmware-Upload `SnapScanProtocol::sendFirmware()`:** SANE-
  konform `SEND 0x2A`/`0x87`, Länge BE in Bytes 6–8, Payload in
  **einer** Bulk-Übertragung, Abschlussstatus mit 2-s-Timeout
  (fehlend nur mit späterer Verifikation akzeptiert), Fortschritts-/
  Cancel-Callback. Nur RAM, nie Flash.
- **E-3.3 Initialisierung `SnapScanInitialization`:** transport-
  unabhängige Zustandsmaschine (13 Zustände, validierte Übergänge,
  `docs/state_machine.md`), INQUIRY-first-Probe (D-009),
  Firmware-Status/Upload bei `HWST & 0x02`, Reopen der Handle nach
  Upload-Neustart bei Transportfehler, Lampen-/WARMUP-Status über
  TUR+Sense, `waitReady` mit Timeout-Fortsetzung, Cancel, wiederholte
  Initialisierung ohne `Ready` aus bloßer Zeit.
- **E-3.4 Diag erweitert:** `--firmware-info`, `--firmware-path`,
  `--upload-firmware`, `--firmware-status`, `--initialize`,
  `--lamp-status`, `--wait-ready`, `--self-test` (Etappe-2-Modi
  unverändert); Ctrl-C-Abbruch.
- **E-3.5 Transport-Härtung:** EP0-Fetch-Überspringung bei leerem
  Bootloader-Deskriptor (`usLanguageId==0`), PnP-Fallback nur bei
  Null-VID/PID-Deskriptor + Bulk-Pipes OUT `0x02`/IN `0x81`,
  Overlapped-Bulk-I/O mit `CancelIoEx`-Timeout (usbscan-sync-Hangfix).
- **E-3.6 Mock-Tests:** 88 Prüfungen gesamt (+45): Firmware-Fehlerfälle,
  Upload ok/unvollständig, Upload+Reopen, kein Upload ohne Freigabe,
  Lampenstatus, Cancel, Wiederholung, Disconnect/Busy/Timeout.
- **E-3.7 Hardwaretests A–D bestanden (2026-12-12):** A bereits geladen,
  B Kaltstart-Upload verifiziert (`Scanner1`/`1.14`/`HWST=0x00`),
  C Wiederholung ohne Re-Upload, D VueScan-Gegenscan durch Benutzer
  erfolgreich (`docs/hardware_test.md`, Logs `logs/hw3-*.log`).

### Geändert

- `README.md`, `PROJECT_STATUS.md`, `ROADMAP.md` (Etappe 3 →
  GETESTET), `HANDOVER.md`, `TEST_STATUS.md`, `DECISIONS.md` (D-009),
  `docs/scanner_protocol.md`, `docs/hardware_test.md`,
  `docs/architecture.md` (§10); neu `docs/firmware.md`,
  `docs/initialization.md`, `docs/state_machine.md`.

### Bekannt offen

- Eigener Scan (`SET WINDOW`/`SCAN`/`READ`, Etappe 4), WIA/GUI,
  Signierung (O-006), Lizenz/Remote (O-007/D-008). Firmware bleibt
  lokal und wird nie redistribuiert.

## [Unreleased] — Etappe 2 umgesetzt und getestet (2026-12-11)

### Hinzugefügt

- **E-2.1 Projektgerüst:** `CMakeLists.txt` (C++20, MSVC `/W4 /permissive-`,
  nur Windows SDK `setupapi`/`cfgmgr32`, keine Qt-/WIA-/TWAIN-Abhängigkeit),
  Verzeichnisse `include/snapscan/`, `src/common|transport|protocol/`,
  `tools/snapscan-diag/`, `tests/`, `docs/`, `logs/` (Logverzeichnis wird
  zur Laufzeit angelegt).
- **E-2.2 Transportbibliothek `SnapScanTransport`:** Schnittstelle
  `IScannerTransport` + `usbscan.sys`-Implementierung (Aufzählung via
  SetupAPI/CfgMgr, `CreateFile`, `ReadFile`/`WriteFile`,
  `IOCTL_GET_DEVICE_DESCRIPTOR`, `IOCTL_GET_USB_DESCRIPTOR`,
  `IOCTL_SEND_USB_REQUEST`, `IOCTL_GET_PIPE_CONFIGURATION`,
  `IOCTL_SET_TIMEOUT`); strikte VID/PID- und usbscan-Bindungsprüfung vor
  jedem Zugriff; strukturierte Fehler/Timings. Details: `docs/usb_transport.md`.
- **E-2.3 Protokollbibliothek `SnapScanProtocol`:** transportunabhängige,
  zustandsneutrale Kommandos `TEST UNIT READY`, `INQUIRY` (mini/120 Byte),
  `REQUEST SENSE` (inkl. verschachtelter Sense-Auswertung); SANE-snapscan-
  Provenienz und GPL-Hinweis dokumentiert. **Kein** Firmware-Download,
  **kein** Scan (`docs/scanner_protocol.md`).
- **E-2.4 Diagnoseprogramm `snapscan-diag.exe`:** `--help`, `--list`,
  `--info`, `--driver`, `--open`, `--inquiry`, `--status`, `--test`,
  `--verbose`, `--log`, `--version` (zusätzlich `--device`, `--timeout` zur
  eindeutigen Geräteauswahl). Kommandos nur an eindeutig identifizierte,
  unterstützte Perfection-2480-Geräte; Logs mit Zeitstempel, TX/RX-Hexdump,
  Endpunkt, Zeiten, Win32-/Scanner-Status in `logs/`.
- **E-2.5 Mock-Tests `snapscan-tests` (CTest):** disconnected/falsche IDs/
  open Erfolg+Fehler+AccessDenied/ungültige Antwort/Timeout/Disconnect/
  Partial Transfer/close, Parser und Protokoll-Happy-Paths — ohne Hardware.
- **Lokales Git-Repository** initialisiert und Etappe-2-Stand committet
  (D-008, auf Benutzeranweisung; kein Remote/Push, `build/` ignoriert,
  Firmware wird nie eingecheckt).
- **E-2.6 Dokumentation:** `docs/usb_transport.md`, `docs/scanner_protocol.md`,
  `docs/hardware_test.md`, `docs/driver_strategy.md`; diese `CHANGELOG.md`.
  Treiberentscheidung D-006 (usbscan.sys, kein eigener Kerneltreiber),
  Technikstapel D-007 (C++20/CMake/MSVC) in `DECISIONS.md` festgehalten.

### Geändert

- `AGENTS.md` §2/§3 (Build-Regel automatisch; Ist-Stand C++20/CMake/MSVC),
  `README.md` (Build/Start/Tests), `PROJECT_STATUS.md`, `ROADMAP.md`
  (Etappe 2 → GETESTET), `HANDOVER.md`, `TEST_STATUS.md` (echte Ergebnisse:
  Builds Exit 0, CTest grün Debug+Release, Hardwaremodi Exit 0),
  `docs/architecture.md` (§9 Etappe-2-Umsetzung), `ARCHITECTURE.md` aktualisiert.

### Bekannt offen (keine Änderungen in Etappe 2)

- Firmware `esfw41.bin`-Download, echte Scan-Kommandos (`SET WINDOW`/`SCAN`/
  `READ`) → Etappe 3. Git-Init/Commit, GitHub-Veröffentlichung, Signierung
  und Lizenzklärung bleiben Freigabe-/Folge-Entscheidungen (O-004/O-006/O-007).
