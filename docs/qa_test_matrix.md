# QA- und Abnahmematrix (Etappe 9)

Stand: 2026-12-17 (9a: Build, Version, automatisierte Tests; 9b:
Installer/System-Check/Skripte im Dry-Run umgesetzt; 9c: Lizenzen,
Release-Pakete/SHA-256 real gebaut und geprüft, GitHub-Actions-Workflow
vorbereitet, nicht auf GitHub ausgeführt). Diese Matrix fasst die
geforderten Prüfungen aus Etappe 9 ehrlich zusammen. Grundsatz: **Nicht
durchgeführte Tests werden nicht als bestanden geführt.** Details und
Rohdaten stehen in `TEST_STATUS.md`, `docs/film_scan_test_matrix.md`,
`docs/resolution_test_matrix.md`, `docs/wia_application_tests.md`,
`docs/twain_application_tests.md`, `docs/firmware.md`,
`docs/driver_installation.md` und `docs/driver_rollback.md`.

Legende: **B-A** = automatisiert bestanden; **B-H** = an echter Hardware
bestanden (dokumentiert); **M-B** = nur Mock/simuliert bestanden;
**AUSST** = ausstehend (Grund angegeben); **BLOCK** = durch fehlende
Signatur blockiert; **N-D** = nicht durchgeführt (Grund angegeben).

## 1. Build, Version und Paketinhalte (9a, 2026-12-17)

| Prüfung | Umsetzung | Automatisiert | Hardware/Real | Status | Nachweis |
|---|---|---|---|---|---|
| Release x64 baut (Debug+Release) | CMake/MSVC, VS2022 BuildTools | ja | ja | **B-A** | `build\Release` + `build\Debug`; CTest 3/3 je Konfiguration |
| TWAIN x86/x64 baut (Release) | `scripts\build-twain.ps1 -Configuration Release -RunTests` | ja | ja | **B-A** | x64 143/143, x86 143/143; Staging `output\twain\Release` |
| Release ohne VC++-Redistributable/VS/SDK | MSVC-Runtime statisch (`/MT`); Importprüfung mit dumpbin | ja | ja | **B-A** | Abhängigkeiten nur System-DLLs (SETUPAPI/CFGMGR32/KERNEL32 bzw. WIA/TWAIN-Systemlibs); kein VCRUNTIME/MSVCP |
| Zentrale Produktversion `0.1.0-alpha.1` | `SNAPSCAN_PRODUCT_VERSION` in `CMakeLists.txt`, `include/snapscan/version.h`, VERSIONINFO in DLL/EXE | ja | ja | **B-A** | `snapscan-diag --version` = `0.1.0-alpha.1`; Dateieigenschaften WIA-DLL, TWAIN32/64, Testclients = `0.1.0-alpha.1`; TWAIN-Identität und WIA-Property nutzen denselben Makro-Wert |
| CMake-Projektversion `0.1.0` beibehalten | `project(... VERSION 0.1.0)` | ja | — | **B-A** | CMake akzeptiert keine SemVer-Suffixe in `project(VERSION)` |
| WIA-Paket vollständig | INF + DLL + CAT im Staging; HWID, Klassenguid, STI.USBSection, usbscan-Mapping, Registry, Druck-/Architekturangabe | ja | ja | **B-A** (ohne Signatur) | `driver\build-driver.ps1 -Configuration Release`; `driver\validate-driver.ps1` Exit 0: INF-Inhalte, Exporte, DLL-Version `0.1.0-alpha.1`, numerische `DriverVer 0.1.0.44` |
| INF-Formprüfung | `DriverVer=12/17/2026,0.1.0.44` (numerisch; SemVer wäre ungültig) | ja | — | **B-A** | `validate-driver.ps1` prüft Format und lehnt `alpha` im DriverVer ab |
| INF mit WDK `Inf2Cat`/`infverif` validieren | WDK nicht installiert | — | — | **N-D** | Werkzeuge auf diesem Rechner nicht gefunden; `makecat.exe`/`signtool.exe` aus SDK vorhanden; keine WDK-Installation ohne Freigabe. Form-/Inhaltsprüfung per Skript ersetzt dies nicht vollständig |
| WIA-Paket ohne Signatur/Testzertifikat | Paket wird unsigniert gestagt; keine Zertifikatserstellung/-installation, keine Sicherheitsänderung | ja | ja | **B-A** | `signtool verify` CAT: erwartet nicht vertrauenswürdig; `driver\logs`/Skripte ändern keine Signatur-/Testmodus-Einstellungen |
| Release enthält keine Epson-Firmware | `*.bin` gitignored; Paket enthält nur DLL/INF/CAT | ja | ja | **B-A** | Firmware lokal `firmware\esfw41.bin` (64000 B, SHA-256 `983e09f1...19b01`), nicht in Artefakten |
| TWAIN unabhängig von WIA nutzbar | TWAIN-`.ds` separat; nutzt vorhandenen USB-Pfad (`usbscan.sys`) | ja | ja | **B-H** | Flachbett-Scan TWAIN x86/x64 ohne WIA-Bindung historisch belegt; Installation über `install-twain.ps1` |
| Live-Bindung nach 9a | unverändert `0.1.0.43`/`oem45.inf` (vorheriger test-signierter Stand) | — | ja | **B-A** | `validate-driver.ps1` liest Bindung; neues Staging `0.1.0.44` wurde **nicht** signiert/installiert. `validate-twain.ps1` meldet erwartete SHA-Differenz Staging↔Installation (neuer Versions-Build noch nicht installiert) |

## 2. Automatisierte Tests (9a, 2026-12-17 tatsächlich ausgeführt)

| Suite | Konfiguration | Ergebnis | Status |
|---|---|---|---|
| `snapscan-tests` | x64 Debug + Release | 245/245 | **B-A** |
| `snapscan-wia-tests` | x64 Debug + Release | 83/83 | **B-A** |
| `snapscan-twain-tests` | x64 Debug + Release | 143/143 | **B-A** |
| TWAIN Mock x86 | Release | 143/143 | **B-A** |
| CTest sequenziell (9a-Stand) | x64 Debug + Release | je 3/3 (100 %) | **B-A** |
| CTest inkl. 9b-Tests (`system-check`, `setup-cli`, `installer-dryrun`) | x64 Debug + Release | je 6/6 (100 %) | **B-A** |

Hinweis: CTest wird sequenziell je Konfiguration gefahren (parallele
Debug+Release-Läufe hatten früher zu falschen Fehlschlägen geführt).
TWAIN x86/x64 Debug-Builds wurden in 9a nicht neu gebaut (nur Release
mit neuem Versionsmakro/VERSIONINFO; Quellbasis unverändert zur 8c-Debug-
Prüfung).

## 3. Hardwaretests Flachbett (Bestand, soweit dokumentiert)

| Funktion | Erwartung | Status | Nachweis |
|---|---|---|---|
| Kaltstart + Firmware-Upload | Bootloader erkannt, `esfw41.bin` validiert, Upload verifiziert (`HWST=0x00`) | **B-H** | Etappe 3 Test B/C, `logs/hw3-cold-upload5.log` |
| Vorschau | Vorschau-Scan/WIA-Vorschau ohne Fehler | **B-H** | Etappe 4/5/7 (Testclients, WFS/Paint, TWAIN-UI) |
| A4 Farbe 300 dpi | 2480×3507, RGB24, vollständig, korrekte Orientierung | **B-H** | Etappe 4 Test B (`logs/hw4-testB.log`); WIA/Diag 300 dpi |
| A4 Graustufen | Graustufen-Scan korrekt | **B-H** | Etappe 6/4 Parametertests (Grey8/16, WIA/Diag) |
| A4 Schwarzweiß (1 Bit) | BW-Scan korrekt, 1 Bit | **B-H** | Etappe 6/4 Parametertests (BMP1/BW) |
| Hohe Auflösung Teilfläche | 1200/2400 dpi Teils kann korrekt, keine stillen Kanal-/Tiefenfehler | **B-H** | Etappe 6 isolierte Parameter; WIA-Grenze 2.047 MiB dokumentiert (D-015) |
| 48-Bit Farbe (RGB48) | RGB48-Pipeline/BMP48/TIFF16 ohne 8-Bit-Quantisierung | **B-H** (kleine Fläche) | Etappe 6 Hardware klein 2400 RGB48; synthetisch 245/245 |
| Wiederholte Scans | mehrere Folgescans Exit 0 | **B-H** | Etappe 4/5 Test F |
| Scan-Abbruch | Abbruch ohne Erfolgsdatei, klare Meldung | **B-H** | Etappe 4 Test F, Etappe 5 Test F (Mock + Hardware) |
| USB-Trennung während Scan | ehrlicher Fehler, kein falsches Erfolgsbild | **N-D** | kein dokumentierter realer Trenntest während Bulk und kein separater Mock-Nachweis speziell hierfür im Bestand; nicht als bestanden behaupten |
| USB-Wiederverbindung | Gerät nach erneutem Einstecken wieder nutzbar | **B-H** (Kaltstart/Reconnect indirekt) | Etappe 3/5 Test F, Restore-Test G; exakter „während Scan trennen"-Fall s. o. offen |
| WIA↔TWAIN-Wechsel | kein Konflikt, abwechselnde Scans Exit 0 | **B-H** | Etappe 5/7 Regression TWAIN→Diag→WIA; Konkurrenztest beide Richtungen mit `.42` |
| Gleichzeitiger Zugriff (Konkurrenz) | zweiter Zugriff Busy, laufender Scan ungestört | **B-H** | TWAIN↔TWAIN und WIA↔TWAIN beide Richtungen (Zwei-Ebenen-Sperre, `docs/device_locking.md`) |
| VueScan-Referenz nach Wiederherstellung | Hamrick-Bindung/Rollback, VueScan-Scan ok | **B-H** | Etappe 5 Test G (Benutzerbestätigung 2026-12-13) |
| Bildinspektion (fehlende Zeilen/Streifen/Kanalfehler/Maße/Ausrichtung/abgeschnitten/Tiefe) | visuell/technisch geprüft | **B-H** (Flachbett bis 300/600/2400 klein) | `docs/image_quality.md`, `docs/hardware_test.md`, `TEST_STATUS.md`; keine automatische Pixel-Analyse als Ersatz für Sichtprüfung dokumentiert |

## 4. Hardwaretests Film (Etappe 8)

| Test | Inhalt | Status | Nachweis |
|---|---|---|---|
| A TPU-Erkennung | INQUIRY HCFG erkennt TPU | **B-H** | 2026-12-15 (nur INQUIRY), `TEST_STATUS.md` |
| B Dia/Positivfilm | 300 dpi RGB24 | **AUSST** | kein Halter/Film verfügbar (Benutzerangabe) |
| C S/W-Negativ | Invertierung am Gerät | **AUSST** | Verarbeitung nur M-B (245/245); kein Material |
| D Farbnegativ | Masken-/Basiskorrektur am Gerät | **AUSST** | Verarbeitung nur M-B; kein Material |
| E 48-Bit-TIFF Film | RGB48-TIFF am Gerät | **AUSST** | TIFF-Schreiber nur M-B; kein Material |
| F Quellenwechsel TPU→Flatbed | Hardware-Regression | **AUSST** (Hardware); **M-B** (8a) | kein Film/Halter; Flatbed-Quelle weiter nutzbar |
| G TWAIN/WIA-Film | Film-Item/-Caps in Apps | **AUSST** | 8c Mock belegt (TWAIN 143/143, WIA 83/83); Pakete installiert, Flatbett-Regression bestanden; Film-Live-Lesen/App-Filmtests offen |
| H VueScan-Filmvergleich | definierte Vorlage | **AUSST** | kein Material |

## 5. Anwendungstests (Bestand)

| Anwendung | Version/Arch. | Schnittstelle | Geräteerkennung | Vorschau/Scan | Status | Einschränkung |
|---|---|---|---|---|---|---|
| Windows-Scanner-App/Faxen & Scannen (WFS) | Windows 11 | WIA | ja | Vorschau + Vollscan | **B-H** | Paint-Abbruchmeldung klassifiziert (`docs/wia_application_tests.md`) |
| MS Paint | Windows 11 | WIA | ja | Vorschau + Scan | **B-H** | X-Schließen ohne Scan: generische Meldung, Treiber-Log `S_OK` |
| NAPS2 (WIA) | 8.6.1 portable, x64 | WIA | ja | Scan 1×1 Zoll/300 dpi | **B-H** | Version/Modi nicht vollständig als Matrix getestet |
| NAPS2 (TWAIN) | 8.6.1 portable, x64 + x86-Worker | TWAIN | ja | Konsolen-Scan + GUI-UI-Scan | **B-H** | UI-Scan über 32-Bit-DS; x64-DS-UI in Fremd-App nicht belegt |
| IrfanView 64 | 4.76 (32-Bit-Stub-Host) | TWAIN | ja | UI-Scan Einzel- + Batch-Modus | **B-H** | nutzt 32-Bit-DS; Bildanzeige/Batch JPG bestanden |
| TWAIN Sample Application | `twain_app_sample01`, x64 Build (Qt nur Testwerkzeug) | TWAIN | ja | UI-loser Scan, TIFF 2552×3507 RGB24 | **B-H** | UI-los; GIMP/Acrobat nicht getestet (akzeptierte Lücken D-018) |
| Eigene WIA/TWAIN/Diag-Clients | Projektversion | WIA/TWAIN/USB | ja | Flachbett-Scans x86/x64 + WIA | **B-H** | WIA-Testclient wählt hart Flatbed-Item (Film-Item live nicht auslesbar) |
| Film-App-Tests (NAPS2/IrfanView/Sample/WFS) | — | TWAIN/WIA Film | — | — | **AUSST** | kein Halter/Film; Mock-Verarbeitung belegt |
| Signierungsblockierte App-Tests auf frischem Win11 | — | WIA | — | — | **BLOCK** | unsigned WIA wird von Windows abgelehnt; Installation im Testmodus ist kein Produktionsnachweis |

## 6. Installer, Diagnose, Firmware, Uninstall (9b, Stand 2026-12-17)

| Prüfung | Umsetzung | Automatisiert | Hardware/Real | Status | Nachweis |
|---|---|---|---|---|---|
| Grafischer Installer DE/EN, 10 Schritte | natives Win32 (`tools/snapscan-setup/`), `asInvoker`-Manifest, UAC nur für ausgewählte Admin-Schritte über erhöhtes Skript | Build + CLI-Smoke | manueller GUI-Durchlauf nicht durchgeführt | **B-A** (Build/CLI), **N-D** (GUI-Klickstrecke) | Debug+Release gebaut; `snapscan-setup-cli` prüft `--version`, `--help`, ungültige Argumente (Exit 2); GUI nicht mit Maus/Tastatur auf diesem Rechner durchgeklickt, um keine Live-Änderungen auszulösen |
| Komponentenauswahl (7) + Zustimmung | WIA, TWAIN32/64, USB-Bindung (Zustimmungsschranke `-ConfirmUsbBinding`), Diagnosewerkzeuge, Firmwareverwaltung, Dokumentation; je Komponente eigener Status; kein Gesamt-OK bei WIA-Fehler | ja (Dry-Run) | – | **B-A** (Dry-Run) | `snapscan-installer-dryrun`: Komponenten-SKIP, USB ohne Zustimmung FAIL/Exit 1, mit Zustimmung SKIP/Exit 0, keine Komponente Exit 2, fehlende Datei FAIL |
| Firmware-Setup | Dateiname `esfw41.bin`, 64000 Byte, SHA-256-Referenz; Kopie nach `%ProgramData%\SnapScan-Windows\Firmware`; keine Firmware im Paket | ja (Dry-Run) | reale Kopie nicht durchgeführt | **B-A** (Validierung), **N-D** (reale Kopie) | ungültige Datei → FAIL/SHA-Meldung; gültige lokale `firmware\esfw41.bin` → Dry-Run SKIP; `install-info`/Firmwareordner im Dry-Run nicht angelegt |
| `snapscan-system-check.exe` | reine Leseabfrage: Windows/Architektur/Scanner/HWID/Treiber/WIA/TWAIN32/64/Firmware/Laufzeit/Bibliotheken/Rechte/bekannte Probleme; UTF-8-Bericht via `--report` | ja | ja (Entwicklungsrechner) | **B-A** + **B-H** (lokal) | `snapscan-system-check-smoke`: `--version`, `--help`, Bericht mit 7 Abschnitten und realen Daten, keine Schreibzugriffe; `diagnose-snapscan.ps1` Exit 0 |
| Installationsskript (Master) | `scripts\install-snapscan.ps1`: Dry-Run ohne Admin, real nur mit Admin + `-ConfirmInstall`; Ergebnisformat `OVERALL|...`/`COMPONENT|...` | ja (Dry-Run + Abbruchpfade) | reale Installation nicht durchgeführt | **B-A** (Dry-Run), **N-D** (real) | `installer_dryrun_test.ps1` Debug+Release bestanden; echte Installation ohne `-ConfirmInstall` Exit 2, keine Schreibzugriffe |
| USB-Bindung / Recovery-Vorbereitung | vor Änderung Protokoll (HWID, Instanz, vorheriger Treiber/Version), Backup-Versuch, Wiederherstellungsweg; Hamrick/VueScan-Paket unverändert; Bindung nur mit Zustimmung | teilweise (Dry-Run, Zustimmung) | reale Umstellung nicht durchgeführt | **AUSST** (real), **BLOCK** (Win11-Signatur) | Dry-Run zeigt Zustimmungs-Gate und erwartete Fail-Meldung; echte Bindung bewusst nicht verändert (Live-Bindung `0.1.0.43`/`oem45.inf` bleibt) |
| Uninstall mit Keep-Abfragen | `scripts\uninstall-snapscan.ps1`: nur eigene Manifest-Dateien/Komponenten, fremde Dateien/DSM/Scanbilder bleiben; Firmware/Konfiguration/Logs/Kalibrierung nur auf Wunsch entfernt; `-DryRun` | ja (Dry-Run + Abbruch) | reale Deinstallation nicht durchgeführt | **B-A** (Dry-Run), **N-D** (real) | fremde Datei im Installationsordner bleibt im Dry-Run unberührt; ohne `-ConfirmUninstall` Exit 2; WIA-Entfernung nur SnapScan-OEM-Pakete |
| Update | `scripts\update-snapscan.ps1` erkennt Komponenten/Version, ruft Master-Skript auf, blockiert bei laufenden Prozessen (real), `-DryRun` | ja (Dry-Run) | reale Aktualisierung nicht durchgeführt | **B-A** (Dry-Run), **N-D** (real) | explizite Komponenten Werkzeuge/Doku → OVERALL OK, je SKIP |
| Status | `scripts\status-snapscan.ps1` liest Installation/TWAIN/WIA/Firmware/Hamrick/OEM-Pakete | ja (Aufruf) | ja (lokaler Ist-Zustand) | **B-H** (lokal) | Exit 0; zeigt gebundene Version `0.1.0.43`/`oem45.inf`, TWAIN-DSM/`.ds`, Hamrick `oem31.inf` |
| Treiberwiederherstellung | `scripts\recover-driver.ps1` Wrapper um `driver\restore-driver.ps1`, Vorschau per `-DryRun`, real nur mit Admin + `-ConfirmRestore` | ja (Dry-Run) | reale Wiederherstellung nicht durchgeführt | **B-A** (Vorschau), **N-D** (real) | Dry-Run protokolliert Gerät/Bindung/Hamrick/OEM-Pakete, keine Änderung |
| Keine Sicherheits-/Signaturänderung | Skripte/Installer ändern keine Secure-Boot-/Testmodus-/BitLocker-/Zertifikats-/Signaturerzwingungseinstellungen | ja (Code-/Skriptprüfung) | – | **B-A** | keine derartigen Aufrufe in `tools/`/`scripts/`; Firmware/Unsigned-Warnungen ehrlich |

## 7. Frisches Windows 11 / VM

| Test | Status | Grund |
|---|---|---|
| Frisches Windows 11 x64 ohne VS/SDK/WDK | **AUSST** | keine frische Testumgebung/VM verfügbar; Release-Binaries statisch gelinkt (kein VC++-Redistributable nötig) und mit dumpbin geprüft |
| Fehlende VC++-Runtime | **AUSST** (Systemtest) | siehe oben; statische Laufzeit verhindert Abhängigkeit |
| Fehlende Firmware | **AUSST** (frischer Rechner); System-Check zeigt Zustand | lokaler Rechner hat Firmware |
| Kein Scanner angeschlossen | **AUSST** (frischer Rechner) | lokaler Scanner vorhanden |
| Bestehende Epson-/VueScan-Treiber | **B-H** (Entwicklungsrechner) | Hamrick/VueScan-Bindung und Rollback getestet |
| Komponenteninstallation/Deinstallation/ Wiederherstellung | **AUSST** (frischer Rechner) | lokale Installationspfade werden nur mit `-DryRun`/Tests geprüft, um die produktive Bindung nicht ungefragt zu ändern |
| Unsigned-WIA-Ablehnung mit verständlicher Meldung | **BLOCK** (auf frischem Win11) | Systemrichtlinie verhindert Installation ohne Signatur; Installer darf sie nicht ändern |
| VM-USB-Passthrough | **N-D** | keine VM mit erfolgreichem Passthrough vorhanden; kein fiktiver Nachweis |

## 8. Sicherheit/Signierung (dauerhaft)

| Anforderung | Status | Nachweis/Hinweis |
|---|---|---|
| Keine Änderung an Secure Boot, Testmodus, BitLocker, Speicherintegrität, Code-Integrity, Zertifikatsspeichern oder Signaturerzwingung durch Projektwerkzeuge | **B-A** (Skriptprüfung/Code-Review) | Installer-/Uninstall-Skripte enthalten keine derartigen Aufrufe; manuelle Testmodus-Verfahren nur dokumentiert und ausdrücklich lokal/Dev |
| Keine Testzertifikaterstellung/-installation, keine Fake-Signierung | **B-A** | Build-Skripte signieren nur mit explizit übergebenem Zertifikat; Release-Staging unsigniert |
| Produktionssignierung | **OFFEN** (O-006) | kein Abnahmekriterium für diese Alpha; WIA-Installation auf unverändertem Win11 bleibt erwartungsgemäß blockiert |
| Rechtliche Lizenzklärung | **OFFEN/BLOCKER** (O-007) | GPL-Arbeitsannahme SANE; vor Veröffentlichung juristisch klären; Epson-Firmware nicht enthalten |

## 9. Release-Pakete, Lizenzen, GitHub-Vorbereitung (9c, 2026-12-17)

| Prüfung | Umsetzung | Automatisiert | Hardware/Real | Status | Nachweis |
|---|---|---|---|---|---|
| Lizenz-/Drittanbieterdateien | `LICENSE` (GPL-2.0-or-later als Arbeitsannahme, O-007 offen), `THIRD_PARTY_NOTICES.md`, `docs/licenses.md` | - | Dateiprüfung | **B-A** (Dokumente vorhanden), **OFFEN** (O-007) | Dateien im Repo und in jedem Paket; Veröffentlichung blockiert |
| Release-Paketierung | `scripts/package-release.ps1`: Setup-EXE + angehängte ZIP-Nutzlast, Portable-ZIP, WIA-ZIP, TWAIN-x86/x64-ZIP, `SHA256SUMS.txt` | ja (Skriptlauf) | ja (lokaler Lauf) | **B-A** | Lauf `-SkipBuild` Exit 0; 5 Pakete in `release/`; SHA-256 nachgerechnet alle match |
| Setup-Nutzlastprüfung (angehängte ZIP) | `--validate-payload` entpackt angehängte ZIP und prüft Pflichtdateien | ja | ja | **B-A** | Erstlauf deckte fehlenden Seek nach ZIP-Signaturprüfung auf (erste 4 Bytes fehlten); Fix in `setup_process.cpp`, Debug+Release neu gebaut; zweiter Lauf `Ergebnis: OK` |
| Keine Firmware/fremden Dateien in Paketen | Paketierung verweigert `*.bin`; ZIP-Inhaltsprüfung | ja | ja | **B-A** | Portable 86, WIA 15, TWAIN32 7, TWAIN64 7 Einträge; 0 `.bin`/Firmware |
| Release-Pakete unsigniert / Prüfsummen keine Signatur | keine Signaturaufrufe in Paketierung; `SHA256SUMS.txt` nur Integrität | ja (Code-/Skriptprüfung) | - | **B-A** | Skript enthält keine Signierung; Pakete unsigniert; Doku benennt es |
| GitHub Actions ohne Veröffentlichung | `.github/workflows/build.yml`: Build/Tests/Paketierung, Upload nur Workflow-Artefakt, `contents: read`, kein Release/Push | - | nicht auf GitHub gelaufen | **N-D** (GitHub-Lauf) | Workflow/Issue-Templates angelegt; kein Remote/keine Freigabe; lokale Builds/Tests/Paketierung sind Nachweis |
| Release-Dokumentation | `release/{RELEASE_NOTES,INSTALLATION_DE,INSTALLATION_EN,KNOWN_ISSUES,TEST_REPORT}.md` an 9b/9c angepasst | - | Dateiprüfung | **B-A** | beschreiben Setup, System-Check, Skripte, Keep-Abfragen, Unsigned-WIA-Fehler, Dry-Run-Grenzen |
| Gesamtabnahme/Veröffentlichung | Alpha-Stand einfrierbar, aber Blocker offen | - | - | **OFFEN/BLOCKER** | O-006 Signierung, O-007 Lizenzklärung, Hardware-Filmscans B–H, frische Win11-/VM-Tests, manuelle GUI-/Realinstallationsnachweise; kein Push/Tag ohne Freigabe |
