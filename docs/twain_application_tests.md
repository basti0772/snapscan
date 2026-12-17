# TWAIN-Anwendungstests (Etappe 7)

Stand: 2026-12-15. Strenge Trennung: **Kompilierung**, **Simulation**
(simuliertes Backend), **DSM-Erkennung** und **Hardwaretest** werden
getrennt ausgewiesen. Nicht Durchgeführtes ist als ausstehend markiert.
**Etappe 7 `GETESTET` abgeschlossen (D-018, 2026-12-15):** Sample-App
x64 unaided bestanden; GIMP-/Acrobat-/x64-Fremd-UI-Nachweise als
akzeptierte Lücken geführt (s. Abschnitt „Sample-App“ u. Tabelle).

## Bereits durchgeführt (2026-12-14)

### Automatisierte Tests (Simulation, keine Hardware)

- `tests/twain_test_main.cpp`, **115 Prüfungen** (Stand 2026-12-14;
  Stand 2026-12-15: **116** mit `TWON_DONTCARE16`-Regressionstest,
  s. Sample-Abschnitt/D-018), x86 und x64,
  Debug und Release, Exit 0 (s. `TEST_STATUS.md` „Etappe 7“;
  inkl. UI-Pfad-Abschnitt Async-Einsammeln ohne DS-Entry):
  Identität, Zustandsmaschine (OPENDS/CLOSEDS-Sequenzfehler),
  Capabilities (GET/GETCURRENT/GETDEFAULT/SET/RESET/QUERYSUPPORT,
  Container, ungültige Werte → `TWCC_BADVALUE`/`TWCC_BADCAP`),
  FIX32-/Einheiten-Umrechnungen, X≠Y- und 16-Bit-NATIVE-Ablehnung,
  MEMORY-/NATIVE-/FILE-Transfer mit simuliertem Backend, Vorschau ≠
  Endbild, Abbruch ohne Bild, STATUSUTF8.
- CTest-Run (x64 Debug+Release) sequenziell: `snapscan-tests` (191) +
  `snapscan-wia-tests` (69) + `snapscan-twain-tests` (115)
  = 100 % bestanden; keine Regression (2026-12-14 erneut verifiziert).
- Nach den UI-Fixes (s. u.) erneut 115/115 je Architektur (Debug+Release);
  Stand 2026-12-15 mit Sample-Fixes **116/116** je Architektur
  (Debug+Release gebaut + Mock-Tests grün, s. Sample-Abschnitt).

### DSM-Erkennung und Installation

- **Installation 2026-12-14 mit Zustimmung ausgeführt**
  (`scripts\install-twain.ps1 -ConfirmInstall`, UAC):
  `SnapScanTWAIN32.ds` → `%SystemRoot%\twain_32\SnapScan\`,
  `SnapScanTWAIN64.ds` → `%SystemRoot%\twain_64\SnapScan\`;
  `validate-twain.ps1` danach OK (Maschine/Export/SHA-256).
  DSM-Dateien und Fremdquellen (VueScan) unverändert.
- **x86:** `snapscan-twain-test32.exe --list` gegen System-DSM
  `twain_32.dll` listet u. a.
  `Epson 2480 Photo (SnapScan) | Epson Perfection 2480 Photo` (Exit 0).
- **x64:** Der offizielle 64-Bit-DSM **2.4.3** ist als
  `C:\WINDOWS\System32\twain_64.dll` systeminstalliert
  (`scripts\install-dsm64.ps1 -ConfirmInstall`, SHA-256
  `F01F4ABB…D08BD0C783`). Ohne `SNAPSCAN_DSM_PATH` listet der
  Testclient gegen den System-DSM „VueScan TWAIN“ **und** unsere DS
  (Exit 0). Frühere Läufe gegen einen nachgebauten DSM per
  `SNAPSCAN_DSM_PATH` bleiben als Entwicklungsnachweis dokumentiert.

### Scans über den DSM (Testclient, nur TWAIN-APIs)

| Test | Ergebnis (2026-12-14) |
|---|---|
| Simuliert x86 MEMORY/NATIVE/FILE (25×25 mm, 300 dpi) | Exit 0; 261.075 B roh bzw. BMP 262.014 B (295×295×24) plausibel |
| Simuliert x64 MEMORY | Exit 0, 261.075 B |
| **Echt x86 MEMORY** (25×25 mm, 300 dpi, RGB8) | **Exit 0**, 296×295 px, 261.960 B (`TWAINDSM`-unabhängig, System-DSM) |
| **Echt x64 NATIVE** (25×25 mm, 300 dpi) | **Exit 0**, BMP 262.014 B, 296×295×24 (DIB via `TWAINDSM.dll` per `SNAPSCAN_DSM_PATH`, Entwicklungsnachweis) |
| **Echt x64 über System-DSM** (25×25 mm, 300 dpi, ohne `SNAPSCAN_DSM_PATH`) | **Exit 0**, IMAGEINFO 296×295, 261.960 B transferiert, `CLOSEDSM rc=0` (System-DSM 2.4.3, 2026-12-14 22:05) |
| **Echt x86 FILE** (25×25 mm, 300 dpi) | **Exit 0**, BMP 262.014 B vom DS-Seitenschreiber |

### UI (Win32-Oberfläche der DS)

- Fenster erscheint über `MSG_ENABLEDS` mit UI (automatisierter
  Smoke-Test per UIAutomation/BM_CLICK gegen simulierte DS):
  Buttons „Vorschau“/„Scannen“/„Abbrechen“ vorhanden.
- **Befund + Fix 1 (Vorschau-Zeichnung):** Der Klick auf „Vorschau“
  löste einen Stack-Überlauf aus (`BITMAPINFO.bmiColors[256]` auf
  1-Eintrag-Struktur, Absturz 0xC0000409 in `SnapScanTWAIN32.ds`).
  Behoben (eigenes Palette-Struct), neu gebaut und am 2026-12-14 um
  20:16 **nachinstalliert** (`.bak-20261214-201630` gesichert).
  **Vorschau-Nachweis mit Fix bestanden** (simuliert, BM_CLICK:
  Status „Vorschau bereit.“, Prozess lebt — kein Absturz).
- **Befund + Fix 2 (UI-Scan):** Derselbe Smoke-Test zeigte danach:
  „Scannen“ meldete „Scan fehlgeschlagen/abgebrochen (TWCC=0)“,
  obwohl der simulierte Scan erfolgreich war, und das Fenster
  schloss nie. Ursache: `hasImage_` wird nur in
  `collectFinishedScan()` gesetzt, das ausschließlich aus
  DS-Entry-Aufrufen läuft — im modalen UI-Pfad blockiert
  `ENABLEDS` aber, bis die UI schließt (Zirkelschluss).
  Behoben: `TwainDataSource::collectFinishedScanIfDone()` wird vom
  UI-Timer vor der Ergebnisprüfung aufgerufen; Regressionstest
  `[UI-Pfad]` in `twain_test_main.cpp` (115 Prüfungen grün).
  Die neu gebaute `.ds` wurde am 2026-12-14 um 20:54 **installiert**
  (`install-twain.ps1 -ConfirmInstall`, Exit 0; Backup
  `.bak-20261214-205448`; `validate-twain.ps1` danach OK,
  SHA-256 Staging==Installation). **UI-Scan-Nachweis bestanden**
  (simuliert x86, BM_CLICK): Vorschau → „Vorschau bereit.“,
  Scannen → Fenster schließt, `ENABLEDS rc=0`, IMAGEINFO
  295×295, 261.075 B transferiert, `CLOSEDSM rc=0`, Prozessende
  ohne Hänger. Zusätzlich simulierte Nicht-UI-Scans mit der
  installierten `.ds`: x86 Exit 0 (261.075 B), x64 über
  nachgebauten DSM (`SNAPSCAN_DSM_PATH`, dsm_020401) Exit 0
  (261.075 B). Der x64-UI-Pfad wurde nicht separat automatisiert
  (gleiche Quellbasis; x86-UI + x64-Transfer belegt).

### Regression und Konkurrenz

- **Regression 2026-12-14:** TWAIN32-echt → TWAIN64-echt →
  TWAIN32-FILE-echt → Diag-Scan (Exit 0, 296×295) → WIA-Scan
  (Exit 0). VueScan-Quelle bleibt im DSM-Listing sichtbar
  (unverändert); ein eigener VueScan-Gegenscan wurde in Etappe 7
  nicht gefahren (GUI, Referenz der Etappen 4/5 unverändert gültig).
- **Konkurrenz TWAIN↔TWAIN:** Zweiter TWAIN-Scan (32 Bit) während
  eines laufenden 64-Bit-Scans → kein Bild (Busy-Pfad, Exit 4);
  der erste Scan lief ungestört weiter und wurde vollständig
  übertragen (600 dpi, 120×120 mm, 24.111.672 B). Siehe
  `docs/device_locking.md`.
- **Konkurrenz WIA→TWAIN:** Der WIA-Parallelstart wurde mit
  `0x8021000A` (Busy) abgewiesen; **aber:** das installierte
  WIA-Paket 0.1.0.40 (ohne Cross-Process-Guard) sandte vorher ein
  INQUIRY, das den laufenden TWAIN-Bulk-Transfer bei ~95 %
  abschnitt (unvollständiges Bild → ehrlicher Fehler, kein
  falscher Erfolg). Der Guard lag im Quellstand vor (vor jedem
  USB-Zugriff); das Paket-Update (.41, Mutex-only) wurde danach
  installiert — blockierte im Konkurrenztest aber **nicht**
  (INQUIRY in TWAIN-Transfer, Abbruch bei ~78 %). Fix: gemeinsame
  Zwei-Ebenen-Sperre (Dateisperre + Mutex), Paket `.42`
  installiert; **Konkurrenztest beide Richtungen bestanden** (s.
  `docs/device_locking.md`).

### IrfanView 4.76 (64 Bit) — getestet 2026-12-14, Fix + Retest bestanden 2026-12-15

- **Installiert:** IrfanView 4.76 (64-bit),
  `C:\Program Files\IrfanView\i_view64.exe` (Korrektur zu früheren
  Einträgen „nicht installiert“). TWAIN-Anbindung über den 32-Bit-Stub
  (`IrfanViewStubClient`); Quellenliste: `Epson 2480 Photo (SnapScan)
  2.4 (32-32)` und `WIA-Epson Perfection2480 1.0 (32-32)` — SnapScan
  wurde explizit ausgewählt.
- **Einzelmodus** („Show acquired image in viewer“): DS-Oberfläche
  geöffnet (300 dpi, RGB 8 Bit, Native DIB, volle Fläche), Scan
  ausgeführt — DS-Backend erfolgreich (Log: 2552×3507 px,
  26.910.840 B, `TwainRealBackend.scan ok`), **IrfanView zeigte aber
  kein Bild** („No file loaded“). Wiederholung mit 50 dpi (424×584)
  ebenso: Backend ok, keine Anzeige.
- **Batch-Modus** („Save acquired images as files“, Ziel Temp-Ordner):
  300 dpi volle Fläche, Backend ok (22:40:45), **keine Datei
  gespeichert** (Ausgabeordner leer), DS-Oberfläche schloss normal.
- **Ursache (Eingangs-Logging der DS, Diagnose-Build):** IrfanView-
  Sequenz `OPENDS → CAPABILITY/SET → ENABLEDS → (UI-Scan) →
  DISABLEDS → CLOSEDS` — **kein** `PENDINGXFERS`, kein
  `PROCESSEVENT`, keine sichtbare Callback-Registrierung. Die DS
  ignorierte `ModalUI=FALSE` und blockierte modal in `ENABLEDS`;
  IrfanView erwartet die sofortige Rückkehr von `ENABLEDS` und
  steuert den Transfer über `PROCESSEVENT`-Polling/Callback
  (`MSG_XFERREADY`). Der erfolgreiche Scan wurde dadurch nie
  abgeholt (bei `DISABLEDS` verworfen).
- **Fix gebaut (Quellstand):** `ENABLEDS` mit `ModalUI=FALSE` zeigt
  die Oberfläche jetzt auf eigenem Thread und kehrt sofort zurück;
  Fertigstellung über `MSG_XFERREADY` (Callback + `PROCESSEVENT`),
  bei UI-Abbruch `MSG_CLOSEDSREQ`; `DISABLEDS`/`CLOSEDS` beenden
  den UI-Thread. Modalpfad (`ModalUI=TRUE`, Testclient) unverändert.
  Release-Builds x86/x64 + Mock-Tests 115/115 je Architektur grün,
  gestagt (`output\twain\Release`).
- **Installation + Retest bestanden (2026-12-15):** Fix-Build per
  `install-twain.ps1 -ConfirmInstall` installiert (UAC Exit 0,
  `validate-twain.ps1` OK, SHA-256 Staging == Installation).
  **Einzelmodus:** Scan (300 dpi, volle Fläche) → IrfanView zeigt
  das Bild (`ScanImage001`, 2552×3507×24). **Batch-Modus:**
  `ScanImage01.jpg` (899.477 B) im Zielordner gespeichert.
  Log-Sequenz jetzt: `ENABLEDS` (sofortige Rückkehr) →
  `PROCESSEVENT`-Polling → `IMAGENATIVEXFER` → `ENDXFER`.
  Zusätzlich Testclient-UI (simuliert, `ModalUI=FALSE`) x86 **und
  x64** je erfolgreich (IMAGEINFO 591×591, 1.047.843 B,
  `CLOSEDSM rc=0`) — modelloser Pfad damit auch für 64 Bit belegt
  (simuliert; echter x64-DS-UI-Scan in Fremd-App nicht gefahren).
  Unabhängiger Verify-Rerun am 2026-12-15 (06:33–06:37) bestätigte
  erneut: Einzelmodus Bildanzeige 2552×3507×24, Batch-Modus
  `ScanImage02.jpg` (902.898 B) im Zielordner; Log je Lauf
  `enableUi` (modellose UI) → `PROCESSEVENT`-Polling → `XFERREADY`
  → `IMAGENATIVEXFER` → `ENDXFER`.
- **Erneuter Retest mit aktuellem Build (`i_view64.exe`,
  2026-12-15 08:35–08:39):** Auch das 64-Bit-Binary routet
  TWAIN über den 32-Bit-Stub-Client (`Plugins\STUB_P~1.EXE`,
  Fenster „IrfanViewStubClient“); die DS-Oberfläche öffnete
  im Stub-Prozess. Echter Scan (300 dpi, volle Fläche,
  2552×3507 px), Log im 32-Bit-DS-Log (`twain32`,
  `originId=185`): `ENABLEDS` → modellose UI →
  `PROCESSEVENT`-Polling → `MSG_XFERREADY` → Transfer →
  `MSG_ENDXFER` → `DISABLEDS`/`CLOSEDS`; IrfanView zeigt
  das Bild (`*ScanImage001`, 2552×3507×24). **Befund:**
  IrfanView64 treibt damit die **32-Bit-DS** (Stub-Host),
  nicht die 64-Bit-DS — ein x64-DS-UI-Scan in dieser
  Fremd-App ist auch mit dem 64-Bit-Binary nicht belegt.

### NAPS2 8.6.1 (portable ZIP) — TWAIN-Test bestanden 2026-12-15 (nach `ENDXFER`-Fix)

- **Bereitstellung:** offizielle portable ZIP
  (`naps2-8.6.1-win-x64.zip`, GitHub-Release, SHA-256
  `62EDD2B2…27AE`) in den Temp-Ordner entpackt — **keine**
  Systeminstallation. Zutreffende Geräte:
  `--driver twain --listdevices` → `Epson 2480 Photo (SnapScan)`,
  Exit 0; `--driver wia --listdevices` →
  `Epson Perfection2480`, Exit 0 (WIA-Scan = Test E,
  `docs/wia_application_tests.md`).
- **Erstlauf TWAIN:** Scan 1×1 Zoll/300 dpi/Farbe über NTwain
  (NAPS2 nutzt die NTwain-Bibliothek): Bild wurde gespeichert,
  NAPS2 meldete danach aber `TWAIN error: SeqError`, Exit 1.
- **Ursache:** Die DS füllte die `TW_PENDINGXFERS`-Struktur bei
  `MSG_ENDXFER` nicht (der `Count`-Wert 1 von `GET` blieb
  stehen → NTwains Transfer-Schleife versuchte ein zweites,
  nicht existierendes Bild, `IMAGEINFO` ohne Bild →
  `TWCC_SEQERROR`) und kannte `MSG_RESET` (Spec-Stepdown
  6→5) nicht; `GET` meldete zudem `EOJ` immer 0. Nur `EOJ=1`
  bei `GET` genügte nicht (Zwischen-Retest weiter
  `SeqError`).
- **Fix:** `ENDXFER` und `RESET` füllen `Count=0`/`EOJ=1`
  zurück; `GET` meldet `EOJ=1`, wenn ein Bild bereitsteht
  (Flachbett: genau ein Bild je Session). Mock-Tests
  weiterhin 115/115 je Architektur (ENDXFER-Prüfung auf
  `Count=0`/`EOJ=1` verstärkt). Release-Builds installiert
  (`validate-twain.ps1` OK, SHA-256 Staging == Installation:
  x86 `9F4EDFA3…DE50`, x64 `7CF52C26…E0FA4`).
- **Retest bestanden:** gleicher NAPS2-TWAIN-Scan Exit 0
  ohne `SeqError` (`naps2-twain3.jpg`, 1.225 B). Regression
  mit dem Fix-Build: Testclient-UI (simuliert, x86) Exit 0
  (591×591, 1.047.843 B, `CLOSEDSM rc=0`); IrfanView-
  Einzelmodus-Retest bestanden (Bild 2552×3507).
- **NAPS2-GUI-UI-Scan bestanden (2026-12-15 08:18–08:23):**
  In der NAPS2-GUI ein Profil „Epson 2480 Photo (SnapScan)“
  mit TWAIN-Treiber und Option **„Scanner-Dialog
  verwenden“** angelegt und über die GUI gescannt. Die
  DS-Oberfläche öffnete im `NAPS2.Worker.exe`-Prozess —
  der Worker ist **x86** (PE-Machine `0x14c`; die NAPS2-GUI
  selbst ist x64), die Session lief also über die
  **32-Bit-DS** (`twain32`-Log): `OPENDS` (echte Hardware)
  → `ENABLEDS` → modellose UI (`ModalUI=FALSE`) →
  `PROCESSEVENT`-Polling → echter Scan 2552×3507 px /
  26.910.840 B → `MSG_XFERREADY` → Transfer →
  `MSG_ENDXFER` → `DISABLEDS`/`CLOSEDS`. Das Bild wurde in
  der NAPS2-GUI angezeigt. **Echter UI-Scan in Fremd-App
  (32-Bit-DS) damit belegt.**
- **Grenze:** Die NAPS2-**Konsole** hat keine Option für die
  Scanner-UI (`--help` geprüft, 2026-12-15); der Konsolen-
  Scan lief UI-los über die NTwain-Session der x64-App.
  Ein echter **x64-DS**-UI-Scan in einer Fremd-App ist
  weiter nicht belegt (GUI-Scan oben: 32-Bit-DS über
  x86-Worker; x64-UI nur simuliert über Testclient, s. o.).

### Offizielle Sample-App `twain_app_sample01` (x64) — bestanden 2026-12-15 (nach zwei DS-Fixes, D-018)

- **Bereitstellung/Build (nur Testwerkzeug, Projekt bleibt Qt-frei):**
  Qt 5.15.2 `win64_msvc2019_64` + `qtscript` (via `aqtinstall` nach
  `C:\Qt\5.15.2\msvc2019_64`) und VS2022-DevShell (`cl` nötig);
  `twain_app_sample01.exe` x64 Release im Temp-Baum gebaut
  (PE `0x8664`), nur Temp-Patches: `LoadDSMLib(const char*)`,
  `CONFIG += warn_off release console`, win64-FreeImage-Libpfad +
  `-luser32 -lgdi32`, `VerifySignature.cpp` in SOURCES.
  Neben der EXE lagen `TWAINDSM.dll` (Kopie der System-`twain_64.dll`,
  vom Sample signaturgeprüft geladen) und `FreeImage.dll`.
  DSM-Liste (`cdsm`/`lds`, Exit 0) zeigte u. a.
  `Epson 2480 Photo (SnapScan) by SnapScan-Windows`.
- **Befund A — `TWON_DONTCARE16`:** Die Sample fordert Caps per
  `MSG_GET` mit `ConType=TWON_DONTCARE16` (`0xFFFF`) an. Unsere DS
  erkannte nur `0` als Wildcard und antwortete auf Enum-/Range-GETs
  mit `TWCC_BADPROTOCOL` (Caps blieben in der Sample leer;
  `startScan` scheiterte). **Fix:** `0xFFFF` (und `0` aus
  Kompatibilität) überall in `queryCapability` als Wildcard;
  Mock-Regressionstest „GET mit TWON_DONTCARE16 -> Enumeration“
  (jetzt **116 Prüfungen** je Architektur).
- **Befund B — Weckruf ohne Callback:** Die Sample registriert
  keinen Callback (`DAT_CALLBACK`/Register nicht unterstützt) und
  blockiert in `GetMessage`; sie pollt `PROCESSEVENT` nur bei
  eingehenden Nachrichten. Nach fertigem Scan blieb sie ohne
  `MSG_XFERREADY`-Poll hängen (DS-Log `msg=257 registered=0`).
  **Fix:** `sendEvent` sendet ohne Callback einen harmlosen
  `WM_NULL`-Thread-Weckruf (`PostThreadMessage`) an den am
  `ENABLEDS` gemerkten App-Thread; ID wird bei
  `OPENDS`/`DISABLEDS`/`CLOSEDS` zurückgesetzt.
- **Retest unaided bestanden (2026-12-15):** Eingabesequenz
  `cdsm → cds2 → caps (Submenüs je mit q) → scan → q` gegen
  System-DSM 2.4.3 + installierte 64-Bit-DS (ohne
  `SNAPSCAN_TWAIN_BACKEND`/`SNAPSCAN_DSM_PATH`, ohne externes
  Wecken): Sample speicherte `FROM_SCANNER_000001M.tif`
  (**2552×3507 px, RGB24, 25.088.886 B**; TIFF-IFD verifiziert:
  Breite 2552, Höhe 3507, 8 Bit, 3 Samples). DS-Log:
  `TwainRealBackend.scan ok` → „App-Thread geweckt (WM_NULL)“.
  Einzige Auffälligkeit: `ICAP_FRAMES`-`TWCC_BADCAP` im
  Sample-Log (von der Sample toleriert; FRAMES wird von der
  DS nicht angeboten — Flachbett, 1 Bild/Session).
- **Regression mit Fix-Build:** Mock-Tests 116/116 je Architektur
  (Debug **und** Release gebaut); Testclient echt x86 **und** x64
  (25×25 mm, 300 dpi, über System-DSM ohne Overrides) je Exit 0
  (261.960 B, `CLOSEDSM rc=0`); `validate-twain.ps1` OK.
  Installierte Hashes (Staging == Installation, 2026-12-15):
  x86 `FD8634C9…E517`, x64 `6535BA9D…B6255C`.
- **Grenze:** Der Sample-Scan ist **UI-los** (`ShowUI=FALSE`);
  er belegt die 64-Bit-DS über den echten DSM in einer fremden
  x64-App, aber keinen x64-DS-UI-Scan in einer Fremd-App
  (weiterhin nur simuliert über Testclient belegt). GIMP- und
  Acrobat-Tests wurden nicht gefahren (s. Tabelle; als
  akzeptierte Lücken per D-018 geschlossen).

## Nicht durchgeführt / nicht verfügbar (ehrlich)

| Test | Status |
|---|---|
| Offizielle Sample-App (`twain-samples`, `twain_app_sample01`) | **bestanden (x64, 2026-12-15, unaided)**: x64-Release-Build (Qt-5.15.2-qmake/VS2022, nur Temp-Patches) gegen System-DSM 2.4.3 + 64-Bit-DS; erst zwei DS-Befunde (`TWON_DONTCARE16`-Wildcard, Thread-Weckruf ohne Callback — s. Sample-Abschnitt/D-018); Retest: `FROM_SCANNER_000001M.tif` 2552×3507 RGB24 (25.088.886 B). UI-los (`ShowUI=FALSE`) — belegt x64-DS in Fremd-App, keinen x64-DS-UI-Scan |
| NAPS2 8.6.1 (portable ZIP, keine Systeminstallation) | **bestanden (TWAIN, 2026-12-15)**: Geräteliste Exit 0; Erstlauf `SeqError` → `ENDXFER`/`RESET`-Fix (s. o.) → Retest Exit 0 ohne Fehler (`naps2-twain3.jpg` 1.225 B). WIA-Seite: Test E bestanden (`docs/wia_application_tests.md`). UI-loser Scan (Konsole ohne Scanner-UI-Option); **GUI-UI-Scan 2026-12-15 bestanden**: Profil „Scanner-Dialog verwenden“, DS-UI im x86-Worker (32-Bit-DS), echtes Bild in NAPS2-GUI angezeigt |
| IrfanView 4.76 (64 Bit) | **bestanden 2026-12-15**: Fix (`ModalUI=FALSE` modellose UI) installiert, Einzel-Scan zeigt Bild (2552×3507×24), Batch-Scan speichert JPG (`ScanImage01.jpg` 899.477 B; Verify-Rerun `ScanImage02.jpg` 902.898 B); Ersttest 2026-12-14 s. o.; **erneuter Retest mit aktuellem Build 2026-12-15 (08:35–08:39) bestanden** — `i_view64` über 32-Bit-Stub-Host → 32-Bit-DS-UI, Bild `*ScanImage001` angezeigt |
| GIMP | **nicht durchgeführt — akzeptierte Lücke (D-018)**: GIMP 3.2.6 installiert (benutzerlokal `…\Programs\GIMP 3\bin\gimp.exe`, 2026-12-15 erneut verifiziert); unter `lib\gimp\3.0\plug-ins` kein TWAIN-Plug-in vorhanden (nur u. a. `wia`) — TWAIN-Scan ohne Zusatz-Plug-in/ältere Version nicht fahrbar. Nicht behauptet. |
| Acrobat | **nicht durchgeführt — akzeptierte Lücke (D-018)**: nicht installiert. Nicht behauptet. |
| UI-Vorschau mit Paletten-Fix (simuliert) | **bestanden 2026-12-14** (nach Neuinstallation 20:16; „Vorschau bereit.“, kein Absturz) |
| UI-Scan mit Collect-Fix (simuliert, x86) | **bestanden 2026-12-14** (nach Neuinstallation 20:54; Fenster schließt, `ENABLEDS rc=0`, 261.075 B, `CLOSEDSM rc=0`); x64-UI (modelloser Pfad, simuliert) über Testclient 2026-12-15 Exit 0 (1.047.843 B); echter **x64-DS**-UI-Scan in Fremd-App nicht gefahren — **akzeptierte Lücke (D-018)** (Fremd-App-UI-Scans in NAPS2-GUI/IrfanView liefen über 32-Bit-DS-Hosts, s. o.; Sample-x64-Scan UI-los) |
| 64-Bit-DSM-Systeminstallation (`twain_64.dll`) | **bestanden 2026-12-14**: offizielles Release 2.4.3 per `scripts\install-dsm64.ps1` systeminstalliert; `--list` + echter x64-Scan ohne `SNAPSCAN_DSM_PATH` Exit 0 |
| VueScan-Gegenscan (GUI) | in Etappe 7 nicht gefahren; Quelle unverändert sichtbar |

## Hinweise

- App-Tests laufen ausschließlich über reguläre TWAIN-APIs
  (Testclient/App über DSM) — kein direkter Engine-/USB-Zugriff.
- Das echte Backend liefert niemals synthetische Bilder; simulierte
  Scans sind über `SNAPSCAN_TWAIN_BACKEND=SIMULATED` jederzeit ehrlich
  markiert (Log + Tests nur explizit).
- VueScan-Referenz bleibt unverändert (eigene `twain_64`-Quelle);
  ein Wechsel der WIA-Treiberbindung für die Regression erfolgt nur
  über den dokumentierten Rollback-Pfad (`docs/driver_rollback.md`).
