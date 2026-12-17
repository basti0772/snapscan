# SnapScan für Windows

[Quellcode](https://github.com/basti0772/snapscan) unter GPL-2.0-or-later für den Epson Perfection 2480 Photo. Firmware und lokale Testprotokolle sind nicht enthalten. Die Prüfung der Drittanbieter-Lizenzen ist noch offen.

> Stand: 2026-12-17 · Produktversion **`0.1.0-alpha.1` (UNSIGNIERT,
> O-006/O-007 offen)**. Etappen 0–4
> umgesetzt/getestet (eigenständiger Basis-Scan, Hardwaretests A–G).
> Etappe 5/6 (WIA-Minidriver, Fähigkeiten bis 2400 dpi/16 Bit):
> **live test-signiert** auf diesem Rechner (Bindung `0.1.0.43`/
> `oem45.inf`, D-013/D-014/D-015). Etappe 7 (native TWAIN-Datenquellen
> 32/64 Bit, D-016): umgesetzt, installiert und an Hardware getestet
> (Mock 143 Prüfungen je Architektur nach 8c-Stand; echte 32-/64-Bit-
> Scans über den DSM Exit 0). Etappe 8 (TPU/Film, D-019/D-020/D-021):
> 8a/8b/8c umgesetzt (TWAIN-Lightpath/Filmtype, WIA-Film-Item,
> hostseitige Filmverarbeitung; Core 245/245, WIA 83/83);
> 8c-Pakete 2026-12-16 installiert (WIA `0.1.0.43`/`oem45.inf`).
> **Etappe 9 (9a/9b/9c) abgeschlossen:** zentrale Version/statische
> Laufzeit/QA-Matrix, Win32-Installer (`snapscan-setup.exe`),
> System-Check, Installer-Skripte, Lizenzen/Notices und unsignierte
> Release-Pakete in `release/` (`scripts/package-release.ps1`,
> `SHA256SUMS.txt`); CTest Debug+Release je 6/6. Offen/blockiert:
> GUI-Klickstrecke/echte Systemänderungen (nicht durchgeführt),
> Film-App-Tests und Hardware-Filmscans B–H (kein Halter/Film),
> frische Win11-/VM-Tests, O-006/O-007; unsignierte Alpha.
> Architektur-Details: `docs/architecture.md`,
> `docs/wia_architecture.md`, `docs/twain_architecture.md`

## Zweck des Projekts

Eigenes Windows-11-Programm zum **Erkennen und Scannen mit einem Epson
Perfection 2480 Photo** (USB), als unabhängige Alternative zur proprietären
VueScan-Referenzinstallation (die unverändert erhalten bleibt).

## Zielsetzung

Mindestumfang: Scanner erkennen, einen Basis-Scan auslösen und das Ergebnis
als Datei speichern. Erweiterungen (Einstellungen, Bedienform, ggf. WIA) folgen
in späteren Etappen (`ROADMAP.md`).

## Funktionsumfang (Etappen 4–5, Ist-Stand)

- **Transportbibliothek `SnapScanTransport`** über den vorhandenen Microsoft-
  Treiber `usbscan.sys` (kein eigener Treiber, keine INF, keine Umbindung):
  Aufzählung, Öffnen mit strikter VID/PID-/Bindungsprüfung, Bulk Read/Write
  (Overlapped mit echtem Timeout), Control-Transfers, USB-Deskriptoren,
  Pipe-Konfiguration, Timeouts; Bootloader-Sonderfälle (EP0-Skip).
- **Protokollbibliothek `SnapScanProtocol`** (transportunabhängig, nach
  SANE-snapscan): `TEST UNIT READY`, `INQUIRY` (mini/120/139 Byte),
  `REQUEST SENSE` und Firmware-Upload `SEND 0x87` (Einzelübertragung).
- **Firmwarebibliothek `SnapScanFirmware`:** lokale `esfw41.bin` suchen,
  Struktur/SHA-256/Referenzgleichheit prüfen (`docs/firmware.md`).
- **Initialisierung `SnapScanInitialization`:** Zustandsmaschine mit
  Firmware-Erkennung/-Upload, Reopen nach Neustart, Lampen-/Bereitschaft,
  wiederholter Initialisierung (`docs/initialization.md`,
  `docs/state_machine.md`).
- **Scanbibliothek `SnapScanScan`:** oberflächenunabhängige
  `ScanEngine` (SANE-2480-Sequenz: Warm-up, `RESERVE`/`SET WINDOW`,
  INQUIRY-Geometrie, Gamma, Epson-Kalibrierung, Transferrate,
  `SCAN`, chunked `READ`, `RELEASE`; Callbacks für Zustand/
  Fortschritt/Bildzeilen/Fehler, thread-sicherer Abbruch) —
  `docs/scan_engine.md`, `docs/scan_sequence.md`, `docs/calibration.md`.
- **Bildbibliothek `SnapScanImage`:** planare Rohdaten → interleaved
  RGB/Grau (Chroma-Versatz), abhängigkeitsfreier 24-Bit-BMP-Schreiber
  — `docs/image_format.md`.
- **Diagnoseprogramm `snapscan-diag.exe`** (siehe „Bedienung“),
  jetzt inkl. eigenständigem `--scan`.
- **Mock-Tests** (`snapscan-tests`, CTest, 143 Prüfungen) ohne Hardware.
- **WIA-Minidriver `SnapScanWIA.dll`** (Etappe 5a/5b, **gebaut, nicht
  installiert**): `IStiUSD`/`IWiaMiniDrv`, Root+Flatbed, ehrliche
  Properties (dpi bis 1200 wählbar, optisch 2400 nur Anzeige,
  Farbe/Grau 8 Bit, BMP/MEMORYBMP), BMP-Transfer mit Fortschritt/
  Abbruch über die Etappe-4-Engine in-process; simuliertes Backend
  nur explizit per Umgebungsvariable. Details:
  `docs/wia_architecture.md`, `docs/wia_properties.md`,
  `docs/wia_transfer.md`.
- **WIA-Testclient `snapscan-wia-test.exe`:** nur öffentliche
  WIA-APIs (`--list/--info/--properties/--scan`).
- **TWAIN-Datenquellen `SnapScanTWAIN32.ds`/`SnapScanTWAIN64.ds`**
  (Etappe 7, D-016, **installiert** 2026-12-14; UI-Fixes installiert, UI-Nachweise bestanden): native
  `DS_Entry`-DLLs auf derselben Engine (keine WIA-Weiterleitung),
  Zustandsmaschine 3–7, Capabilities aus der zentralen Tabelle,
  MEMORY/NATIVE/FILE-Transfer, Win32-UI; Testclients
  `snapscan-twain-test32/64.exe` (nur DSM-APIs); Installationsskripte
  unter `scripts/`. Details: `docs/twain_architecture.md`,
  `docs/twain_installation.md`.
- **Treiberpaket `driver/`:** INF/CAT-Staging + Build/Validate/
  Install/Uninstall/Restore-Skripte — **unsigniert**, Installation
  blockiert (D-012; `docs/driver_installation.md`,
  `docs/driver_signing.md`).

**Nicht vorhanden:** Produktionssignatur für WIA (O-006; live läuft
Testsignatur, D-013), TWAIN-App-Tests mit weiteren Fremd-Apps
(Sample/GIMP-Tests offen — Qt 5.15.2 und GIMP 3.2.6 installiert,
GIMP 3.2.6 ohne TWAIN-Plug-in gefunden; IrfanView 4.76:
`ModalUI`-Fix installiert, Einzel+Batch-Retest 2026-12-15 bestanden;
NAPS2 8.6.1 portable TWAIN+WIA 2026-12-15 bestanden — TWAIN nach
`ENDXFER`-Fix, inkl. NAPS2-GUI-UI-Scan (32-Bit-DS über
x86-Worker); Etappe 7), TPO/ADF
(TPU = Etappe 8), TIFF/PNG/JPEG. Abgelehnt wird per Validierung statt
falsch abgebildet. (2400 dpi/Deinterlacer und 16 Bit sind seit
Etappe 6 über Engine/WIA bzw. TWAIN-MEMORY verfügbar.)

## Voraussetzungen

Auf diesem Rechner eingerichtet (2026-12-11, Entscheidungen D-006/D-007;
Qt/GIMP-Testwerkzeuge 2026-12-15 ergänzt):

| Komponente | Stand |
|---|---|
| Windows 11 Pro x64 (Build 26300) | vorhanden |
| Visual Studio 2022 BuildTools 17.14 (MSVC 19.44, x64) | installiert (`--add Microsoft.VisualStudio.Workload.VCTools`) |
| Windows SDK 10.0.26100.0 | installiert (kein WDK nötig) |
| CMake 4.4.4 | installiert (winget; `cmake` liegt im Benutzer-PATH) |
| Python 3.13.17 + pip 26.2.2 | vorhanden (für das Projekt nicht nötig; `aqtinstall` 3.3.0 per `pip --user` nur zur Qt-Bereitstellung genutzt) |
| Qt 5.15.2 (MSVC2019 x64) | nur Test-SDK für `twain-samples` installiert (`C:\Qt\5.15.2\msvc2019_64`); keine Projekt-Abhängigkeit |
| GIMP 3.2.6 | per winget installiert (nur App-Testkandidat; kein TWAIN-Plug-in in 3.2.6 gefunden) |
| Git 2.56.1.windows.2 | vorhanden; **lokales** Repository im Projekt (D-008), kein Remote/Push |

Hardware/Treiber (Etappe 1): Epson Perfection 2480 Photo via USB, gebunden an
Hamrick-INF (`scadrv60.inf`/`oem31.inf`) → Microsoft-`usbscan.sys`;
Vollscan mit VueScan unter Windows 11 erfolgreich (Benutzerangabe).
**Keine** Treiberinstallation wurde verändert. Einzelheiten:
`docs/architecture.md`, `docs/driver_strategy.md`.

## Installation (Alpha, unsigniert)

## Firmware von Epson

Setup sucht lokal nach einer passenden Datei. Falls keine vorhanden ist, in Schritt 7 **Von Epson laden** wählen und die [Epson-Bedingungen](https://epson.com/SoftwareLicenseAgreement) prüfen. Nach Zustimmung lädt Setup [epson12204.exe](https://ftp.epson.com/drivers/epson12204.exe) herunter und entpackt nur ModUsd.cab und daraus Esfw41.bin mit Windows tar.exe. Das Epson-Programm wird nie gestartet. Nach SHA-256-Prüfung die Installation mit Firmwareverwaltung abschließen. Für die portable Version steht scripts/get-epson-firmware.ps1 mit -Destination und -AcceptEpsonLicense oder -Package zur Verfügung.

Die Version vom 28.10.2004 (64.000 Byte, 56.993 Byte Nutzdaten, SHA-256 `fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9`) ist **noch nicht am Gerät getestet**. Die bisherige, am Gerät getestete Revision vom 02.04.2004 bleibt gültig. Firmware ist nicht im Release enthalten.

[Downloads auf GitHub](https://github.com/basti0772/snapscan/releases). Der Alpha-Stand
`0.1.0-alpha.1` wird lokal über `scripts\package-release.ps1` paketiert:
`release\SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe`,
`-Portable.zip`, `-WIA-UNSIGNED.zip`, `-TWAIN-x86.zip`, `-TWAIN-x64.zip`
sowie `SHA256SUMS.txt` (Prüfsummen, keine Signatur). Anleitung:
`release\INSTALLATION_DE.md`/`INSTALLATION_EN.md`, bekannte Probleme:
`release\KNOWN_ISSUES.md`. Alternativ Bau aus den Quellen (siehe unten)
und Start als EXE. Ein **unsignierter** Treiberpaket-Entwurf liegt in
`driver/`; er wird auf unverändertem Windows 11 x64 ohne gültige Signatur
nicht installiert (D-012, `docs/driver_installation.md`) - Installations-/
Signierschritte nur mit ausdrücklicher Freigabe; der Installer meldet
diesen Fehler ehrlich als Komponentenfehler und ändert keine Sicherheits-/
Signatur-/Testmoduseinstellungen. Die Firmware `esfw41.bin` liegt nur
lokal (`firmware\`, git-ignoriert, nie eingecheckt); sie wird nur bei
`HWST & 0x02` und mit expliziter Freigabe ins RAM des Scanners geladen
bzw. vom Installer nach Prüfung (Name, 64000 Byte, SHA-256) nach
`%ProgramData%\SnapScan-Windows\Firmware` kopiert (`docs/firmware.md`).

## Kompilierung

Voraussetzungen s. Tabelle (VS BuildTools + Windows SDK + CMake). Builds
werden automatisch ausgeführt (ohne Rückfrage, Benutzeranweisung 2026-12-11):

```
cmake -S . -B build\Debug   -G "Visual Studio 17 2022" -A x64
cmake --build build\Debug   --config Debug
cmake -S . -B build\Release -G "Visual Studio 17 2022" -A x64
cmake --build build\Release --config Release
```

Ergebnis: `build\<Config>\<Config>\snapscan-diag.exe`,
`snapscan-wia-test.exe`, `SnapScanWIA.dll` und die Testprogramme
`snapscan-tests.exe`/`snapscan-wia-tests.exe` (Bibliotheken:
`SnapScanCommon`, `SnapScanTransport`, `SnapScanProtocol`,
`SnapScanFirmware`, `SnapScanInitialization`, `SnapScanImage`,
`SnapScanScan`, `SnapScanWiaSupport`). Treiberpaket stagen:
`powershell -File driver\build-driver.ps1 -Configuration Release`
(unsigniert; `driver\validate-driver.ps1` prüft nur lesend).

Falls `cmake` nicht im PATH ist (dieser Rechner):
`%USERPROFILE%\AppData\Local\Microsoft\WinGet\Packages\Kitware.CMake_Microsoft.Winget.Source_8wekyb3d8bbwe\cmake-4.4.4-windows-x86_64\bin\cmake.exe`
(analog `ctest.exe` im selben Verzeichnis).

## Tests

```
ctest --test-dir build\Debug   -C Debug   --output-on-failure
ctest --test-dir build\Release -C Release --output-on-failure
```

Details und Hardwaretest-Protokoll: `TEST_STATUS.md`, `docs/hardware_test.md`.

## Bedienung

Vor jedem Hardwaretest **VueScan schließen** und das Gerät exklusiv nutzen.
Logs landen standardmäßig in `logs/` neben der EXE (per `--log <pfad>`
änderbar) mit Zeitstempel, TX/RX-Hexdump, Endpunkt, Bytezahl, Zeiten,
Win32-/Scanner-Status.

```
snapscan-diag.exe --help        Übersicht aller Modi/Optionen + Exit-Codes
snapscan-diag.exe --version
snapscan-diag.exe --list        Epson-Geräte auflisten (kein Öffnen)
snapscan-diag.exe --info        Geräteinformationen (PnP + Treiber)
snapscan-diag.exe --driver      Treiberinformationen
snapscan-diag.exe --open        Gerät öffnen, Deskriptoren/Pipes zeigen (kein SCSI-Kommando)
snapscan-diag.exe --status      TEST UNIT READY + INQUIRY (120/139 Byte, HWST/Firmware melden)
snapscan-diag.exe --inquiry     Mini-INQUIRY + INQUIRY 120/139 Byte
snapscan-diag.exe --test        Zustandsneutrale Testfolge (TUR → INQUIRY → REQUEST SENSE → TUR)
snapscan-diag.exe --firmware-info   Firmware suchen/prüfen (Größe, Payload, SHA-256) - kein Gerätezugriff
snapscan-diag.exe --firmware-status INQUIRY: HWST/Firmwarezustand melden (kein Upload, kein TUR)
snapscan-diag.exe --upload-firmware Initialisieren; Upload NUR bei HWST & 0x02 (explizite Freigabe)
snapscan-diag.exe --initialize  Vollständige Initialisierung inkl. ggf. Upload
snapscan-diag.exe --lamp-status Einmalige Bereitschafts-/Aufwärmabfrage (TUR+Sense)
snapscan-diag.exe --wait-ready  Warten, bis TEST UNIT READY erfolgreich ist
snapscan-diag.exe --self-test   Bestätigte Initialisierung ohne Scan (Upload nur mit --upload-firmware)
snapscan-diag.exe --scan       Eigenständiger Scan (initialisiert automatisch, inkl. ggf. Upload) + BMP schreiben
  --dpi <n>                   Auflösung (Standard 300; 50/75/100/150/200/300/400/600/1200; 2400 abgelehnt)
  --mode <m>                  colour (Standard) | grey
  --source <s>                flatbed (Standard; transparency/tpo/adf abgelehnt)
  --x/--y <mm>                Scanbeginn (Standard 0/0)
  --width/--height <mm>       Scangröße (Standard 210x297 = A4; max. 216x297)
  --output <pfad>             BMP-Ziel (Standard: output\scan-<zeit>.bmp; --format nur bmp)
  --raw-output <pfad>         Zusätzlich planare Rohdaten schreiben (Diagnose)
  --brightness/--contrast <n> Helligkeit -400..400 / Kontrast -100..400 (über Gamma-Tabellen)
  --gamma <g>                 Gamma 0..4 (Standard 1.8)
  --bit-depth <n>             Nur 8 (Standard); 16 abgelehnt
  --no-calibration            Epson-Qualitätskalibrierung überspringen (Standard: an)
  --no-transfer-rate          Transferraten-Messung überspringen (Standard: an)
  --preview                   Preview-Flag im SET WINDOW (Standard: aus)
  --progress / --no-progress  Fortschrittsanzeige an (Standard) / aus
snapscan-diag.exe --firmware-path <pfad>  Pfad zur esfw41.bin (Standard: Suche, s. --firmware-info)
snapscan-diag.exe --verbose     Ausführliche Konsolen-/Logausgabe
snapscan-diag.exe --device <x>  Gerät auswählen (Index, Instanz-ID, VID:PID)
snapscan-diag.exe --timeout <ms> Timeout (Standard 30000, max. 214000)
```

Scanner-Kommandos werden nur an ein **eindeutig identifiziertes**,
unterstütztes Perfection-2480-Gerät mit `usbscan.sys`-Bindung gesendet.
Exit-Codes: `0` OK, `1` Fehler, `2` Verwendung, `3` Gerät nicht gefunden,
`4` mehrdeutig, `5` Zugriff verweigert (z. B. VueScan offen).

Scan-Beispiele (Vorlage bereitlegen, Deckel schließen, VueScan geschlossen;
Ctrl+C bricht kontrolliert ab — danach ist ein Folgescan möglich):

```
snapscan-diag.exe --scan --dpi 300 --mode colour --width 50 --height 50 --output output\test-50x50.bmp
snapscan-diag.exe --scan --dpi 300 --width 210 --height 297 --output output\test-a4.bmp
```

Der Scan läuft auch vom Kaltstart (Bootloader) aus: `--scan`
initialisiert automatisch und lädt die Firmware bei `HWST & 0x02`
nur aus der lokal validierten `firmware\esfw41.bin`. Unvollständige
Scans werden nie als BMP gespeichert (keine Ausgabedatei bei Fehler).

WIA-Testclient (nur öffentliche WIA-APIs; ohne installierten Treiber
meldet `--list` ehrlich 0 Geräte):

```
snapscan-wia-test.exe --list
snapscan-wia-test.exe --info
snapscan-wia-test.exe --properties
snapscan-wia-test.exe --scan --output output\wia-test.bmp
```

## Projektstruktur (Ist-Stand)

```
epsonscanner/
├── AGENTS.md            Verbindliche Regeln für jedes KI-Modell
├── README.md            Diese Datei
├── PROJECT_STATUS.md    Aktueller Entwicklungsstand
├── ROADMAP.md           Entwicklungsetappen mit Abnahmekriterien
├── ARCHITECTURE.md      Verweis auf docs/architecture.md (kanonisch)
├── DECISIONS.md         Technische Entscheidungen + offene Entscheidungen
├── HANDOVER.md          Übergabezustand für den KI-Modellwechsel
├── TEST_STATUS.md       Teststand (Befehle + Ergebnisse)
├── CHANGELOG.md         Änderungsübersicht
├── CMakeLists.txt       C++20-Projekt (MSVC, nur Windows SDK)
├── firmware/            esfw41.bin LOKAL (git-ignoriert, nie einchecken)
├── include/snapscan/    Schnittstellen: log/transport/protocol/firmware/initialization/image/scan.h
├── src/
│   ├── common/          Logger (log.cpp)
│   ├── transport/       UsbscanTransport.cpp (usbscan.sys, Overlapped-I/O)
│   ├── protocol/        SnapScanProtocol.cpp (TUR/INQUIRY/SENSE/SEND + Scan-Kommandos)
│   ├── firmware/        FirmwareManager.cpp (SHA-256, Epson-Validierung)
│   ├── initialization/  ScannerInitializer.cpp (Zustandsmaschine)
│   ├── image/           ImageProcessor.cpp + BmpWriter.cpp (SnapScanImage)
│   ├── scan/            ScanEngine.cpp (SnapScanScan)
│   └── wia/             SnapScanWIA.dll + SnapScanWiaSupport (Etappe 5)
├── tools/snapscan-diag/ snapscan-diag.exe (main.cpp, inkl. --scan)
├── tools/snapscan-wia-test/ snapscan-wia-test.exe (nur WIA-APIs, Etappe 5)
├── driver/              INF-Vorlage + Build/Validate/Install/Uninstall/Restore-Skripte (unsigniert)
├── tests/               Mock-Tests (test_main.cpp 143 + wia_test_main.cpp 60, keine Hardware)
├── logs/                Laufzeit-Logs der Hardwaretests (hw*.log … hw4-*.log)
├── output/              Scanergebnisse LOKAL (git-ignoriert, nie einchecken)
└── docs/
    ├── architecture.md       Hardware/Treiber-Befunde + Architektur (§11 Etappe 4)
    ├── usb_transport.md      Transport-Schicht (Etappen 2–3)
    ├── scanner_protocol.md   SnapScan-Protokoll (Etappen 2–4)
    ├── firmware.md           Firmware-Upload esfw41.bin (Etappe 3)
    ├── initialization.md     Initialisierungsablauf (Etappe 3)
    ├── state_machine.md      Zustandsmaschinen Initialisierung + Scan (Etappen 3–4)
    ├── scan_engine.md        Scan-Engine/Parameter/Callbacks (Etappe 4)
    ├── scan_sequence.md      SANE-2480-Scan-Sequenz komplett (Etappe 4)
    ├── calibration.md        Epson-Kalibrierung (Etappe 4)
    ├── image_format.md       Planare Daten + BMP (Etappe 4)
    ├── wia_integration_plan.md  WIA-Vorbereitung (Plan, Etappe 5/6)
    ├── wia_architecture.md   WIA-Minidriver-Architektur (Etappe 5)
    ├── wia_properties.md     WIA-Properties/Übersetzung (Etappe 5)
    ├── wia_transfer.md       BMP-Transfer/Fehlerabbildung (Etappe 5)
    ├── wia_service_permissions.md  Dienst-Pfade/Rechte/Log (Etappe 5)
    ├── wia_application_tests.md  Live-Testprotokoll A–G (ausstehend)
    ├── driver_installation.md  Treiberpaket/Installation (Etappe 5)
    ├── driver_signing.md     Signierung/Blocker (Etappe 5)
    ├── driver_rollback.md    Deinstallation/Rollback (Etappe 5)
    ├── licenses.md           Lizenzen/Herkunft (Etappe 5)
    ├── driver_strategy.md    Treiberentscheidung (Etappe 2)
    └── hardware_test.md      Hardwaretest-Protokoll (Etappen 2–4, 5 ausstehend)
```

## Verweise

- Aktueller Stand: `PROJECT_STATUS.md`
- Nächste Schritte: `HANDOVER.md` und `ROADMAP.md`
- Regeln für arbeitende KI-Modelle: `AGENTS.md`
