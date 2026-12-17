# ROADMAP.md — Entwicklungsetappen

Statuswerte (ausschließlich): `OFFEN` · `IN BEARBEITUNG` · `BLOCKIERT` ·
`ABGESCHLOSSEN` · `GETESTET`

> Vereinbarte Ziele werden nicht eigenmächtig geändert. Änderungen an einer
> Etappe: Grund in `DECISIONS.md` dokumentieren. Etappen 1–2 können Etappen
> 3 ff. noch wesentlich präzisieren — der Feinschnitt erfolgt nach Etappe 1.

---

## Etappe 0 — Bestandsaufnahme und Dokumentationsgrundlage

- **Ziel:** Projektzustand ermitteln und modellunabhängiges Dokumentations-/
  Übergabegerüst schaffen, ohne Quellcode zu verändern.
- **Aufgaben:**
  - [x] Verzeichnis, Quellcode, Doku, Git, Buildsystem, Abhängigkeiten,
        Tests, offene Aufgaben inventarisieren
  - [x] `AGENTS.md`, `README.md`, `PROJECT_STATUS.md`, `ROADMAP.md`,
        `ARCHITECTURE.md`, `DECISIONS.md`, `HANDOVER.md`, `TEST_STATUS.md`
        erstellen
- **Erwartetes Ergebnis:** Vollständige, ehrliche Bestandsaufnahme; neues
  KI-Modell kann allein aus der Dokumentation fortfahren.
- **Abnahmekriterien:** Alle 8 Dateien vorhanden; Fakten/Annahmen/Unge­klärtes
  getrennt; keine funktionale Änderung am (nicht vorhandenen) Quellcode.
- **Status:** ABGESCHLOSSEN (2026-12-11)

## Etappe 1 — Zielklärung und Treiberuntersuchung

- **Ziel:** Zielgerät und tragfähige Treiberarchitektur unter Windows 11
  verbindlich feststellen (Umfang per Benutzer-Vorgabe 2026-12-11: lesende
  Untersuchung statt umfangreicher Hardwarediagnose; keine Änderung an
  Treiberinstallationen, VueScan bleibt Referenz).
- **Aufgaben:**
  - [x] Scanner-Modell/Anschluss klären: Epson Perfection 2480 Photo, USB
        (`VID_04B8&PID_0121`); Vollscan mit VueScan erfolgreich (Benutzerangabe)
  - [x] Installierte USB-/Scannertreiber inventarisieren (nur lesend):
        Hamrick-INF `scadrv60.inf`/`oem31.inf` → `sti.inf` → `usbscan.sys`;
        kein Epson-Treiber, WinUSB vorhanden aber nicht gebunden
  - [x] Prüfen: WinUSB/`usbscan.sys`-Ansprache, Epson-Win11-Verwendbarkeit,
        SANE-SnapScan-Portierungsbestandteile, Microsoft-WIA-Samples, Lizenzen
  - [x] Ziel-Funktionen (Mindestumfang): Gerät erkennen, Basis-Scan, Datei
        speichern (Etappen 3–5); Erweiterungen bleiben Etappe 6
  - [x] Ergebnisse in `PROJECT_STATUS.md`, `docs/architecture.md`,
        `DECISIONS.md` (D-004/D-005), `README.md` eintragen
  - [ ] Programmiersprache/Framework/Buildsystem — **auf Etappe 2 verschoben**
        (O-003 bleibt offen; VS/WDK fehlen derzeit)
  - [ ] Git-Initialisierung (O-004) — **weiterhin offen**, keine Freigabe erteilt
- **Erwartetes Ergebnis:** Gerät und Ist-Bindung bekannt; begründete
  Architektur-Empfehlung; Vertriebsblocker (Signierung/Lizenz/Firmware) benannt.
- **Abnahmekriterien:** Modell + Schnittstelle benannt und per PnP nachgewiesen;
  Empfehlung mit Alternativen in `docs/architecture.md` §6; keine
  Treiberänderung vorgenommen (VueScan unverändert funktionsfähig).
- **Status:** ABGESCHLOSSEN (2026-12-11) — Restpunkte O-003/O-004/O-006/O-007
  nach `DECISIONS.md` übernommen. Abhängigkeit: keine.

## Etappe 2 — Projektgerüst und Buildsystem

- **Ziel:** Lauffähiges Minimalgerüst (Verzeichnisse, Abhängigkeiten,
  Build-/Startbefehl), ohne Scanner-Funktionalität.
- **Aufgaben:**
  - [x] Zuerst Sprache/Buildkette entscheiden (O-003 erledigt, D-007:
        C++20 + CMake 4.4.4 + MSVC 19.44, SDK 10.0.26100, kein WDK nötig)
  - [x] Quellcode-Layout nach `docs/architecture.md` §6 anlegen
        (`include/snapscan/`, `src/common|transport|protocol/`,
        `tools/snapscan-diag/`, `tests/`)
  - [x] Abhängigkeiten minimal festlegen (nur Windows SDK: `setupapi`,
        `cfgmgr32`; keine weiteren Pakete — Versionsstand in `README.md`)
  - [x] Build-/Startbefehl dokumentieren und **ausführen** (Debug+Release
        x64 Exit 0; Befehle in `README.md`)
  - [x] Rauchtest definieren und ausführen (`--version`/`--help` Exit 0;
        CTest-Mocksuite; zustandsneutrale Hardwaremodi `--test` PASS)
- **Erwartetes Ergebnis:** Leere Anwendung startet reproduzierbar.
- **Abnahmekriterien:** Befehl aus `README.md` führt nach `README.md`-Schritten
  zum Start; Ergebnis in `TEST_STATUS.md`. Zusätzlich per Auftrag geprüft:
  43 Mock-Prüfungen grün (Debug+Release), Hardwaremodi Exit 0, kein Scan/
  Firmware-Download, VueScan/Bindung unverändert.
- **Status:** GETESTET (2026-12-11; auf ausdrücklichen Benutzerauftrag
  begonnen, Belege in `TEST_STATUS.md`/`docs/hardware_test.md`).
  Abhängigkeit: Etappe 1 (erfüllt). (Etappe 3 inzwischen GETESTET, s. u.)

## Etappe 3 — Firmware-Status, -Upload und Initialisierung

- **Ziel:** Scanner nach Kaltstart unabhängig initialisieren: Firmware-
  zustand erkennen (`HWST & 0x02`), `esfw41.bin` validiert nur bei
  Bedarf ins RAM laden, Gerät in `Ready` bringen (TUR + INQUIRY) —
  **kein Scan**, kein WIA/TWAIN. (Ersetzt die frühere generische
  Etappe-3-Formulierung „Geräteerkennung“; Erkennung war bereits
  Etappe-2-Stand und bleibt Regressionsschutz.)
- **Aufgaben:**
  - [x] Firmwarezustand per INQUIRY erkennen (Bootloader
        `EPSON Scanner`/`HWST & 0x02` vs. geladen `Scanner1`/`HWST=0x00`)
  - [x] `esfw41.bin` lokal validieren (Größe, Epson-LE16-Länge,
        SHA-256, Referenzgleichheit) — `SnapScanFirmware`, `docs/firmware.md`
  - [x] Upload ins RAM (SANE `SEND 0x87`, Einzelübertragung) nur mit
        Freigabe; Verifikation per TUR + Mini-/Full-INQUIRY;
        Reopen bei stale Handle nach Neustart
  - [x] Zustandsmaschine mit validierten Übergängen, Timeouts,
        Cancel, Lampen-/Aufwärmstatus, wiederholter Initialisierung
        (`docs/state_machine.md`, `docs/initialization.md`)
  - [x] Diag-Modi `--firmware-info/--firmware-status/--upload-firmware/
        --initialize/--lamp-status/--wait-ready/--self-test`
  - [x] Mock-Tests (88 gesamt) + Hardwaretests A–D
- **Erwartetes Ergebnis:** Kaltstart-Scanner wird ohne VueScan
  eigenständig bereit (`Ready`); bereits geladene Firmware wird nicht
  erneut übertragen; Fehler (kein Gerät/falsche Datei/Timeout/Busy/
  Disconnect) enden ehrlich in `Error`, nie in künstlichem `Ready`.
- **Abnahmekriterien:** A (bereits geladen) Exit 0 ohne Upload;
  B (Kaltstart) verifizierter Upload → `HWST=0x00`; C wiederholte
  Initialisierung ohne Re-Upload; D VueScan-Gegenscan durch Benutzer
  erfolgreich — alle in `TEST_STATUS.md`/`docs/hardware_test.md`
  belegt (2026-12-12).
- **Status:** GETESTET (2026-12-12) · Abhängigkeit: Etappe 2 (erfüllt)

## Etappe 4 — Basis-Scan

- **Ziel:** Ein Dokument mit festen Standardeinstellungen scannen und als
  Datei speichern.
- **Aufgaben:**
  - [x] SANE-2480-Sequenz analysiert (Provenienz in
        `docs/scan_sequence.md`); Scan-Engine + Bildmodule gebaut
        (`SnapScanScan`/`SnapScanImage`, `docs/scan_engine.md`)
  - [x] Scan mit festem Profil (Auflösung/Format) auslösen
        (`--scan`, Standard 300 dpi/A4/BMP; Parameter validiert)
  - [x] Ergebnisdatei mit Zeitstempel/Namen im Zielordner ablegen
        (`output/`, git-ignoriert; BMP 24 Bit, `docs/image_format.md`)
  - [x] Abbruch-/Fehlerfälle behandeln (kontrollierter Ctrl-C-Abbruch
        + Folgescan, Test F; Mock-Fehlerfälle s. `TEST_STATUS.md`)
- **Erwartetes Ergebnis:** Lesbare Scan-Datei entsteht reproduzierbar.
- **Abnahmekriterien:** Mindestens ein erfolgreicher Scan (Hardwaretest
  dokumentiert); Fehlerfälle (kein Papier, Gerät aus) führen zu Meldung
  statt Datenverlust/Absturz. Per Benutzerauftrag präzisiert und
  erfüllt: 50×50 mm und A4 bei 300 dpi/Farbe als korrekte BMPs
  (2480×3507 px bei A4), drei Folgescans, Kaltstart mit Auto-Upload,
  VueScan-Vergleich + Abschluss-Check (Tests A–G,
  `docs/hardware_test.md`). Nicht geprüft: 2400 dpi/16 Bit/TPO/ADF
  (abgelehnt), Grau-Scan an Hardware (nur Mock).
- **Status:** GETESTET (2026-12-12) · Abhängigkeit: Etappe 3 (erfüllt).
  **Etappe 4 ohne WIA/TWAIN** — nur Vorbereitung
  (`docs/wia_integration_plan.md`; WIA folgte in Etappe 5).

## Etappe 5 — WIA-2.0-Minidriver für den Perfection 2480

- **Ziel:** Nativer WIA-2.0-Minidriver (Windows 11 x64) auf Basis der
  Etappe-4-Engine: installierbares (signiert zu machendes) Paket,
  korrekte Properties für Root + Flatbed, BMP-Transfer mit
  Fortschritt/Abbruch, eigener WIA-Testclient; danach Live-Tests
  mit Windows-Scanner-App/NAPS2. **Kein TWAIN, keine GUI** (später).
  (Ersetzt die frühere generische Etappe-5-Formulierung
  „Einstellungen vervollständigen“; Begründung D-011.)
- **Teilaufgaben:**
  - [x] **5a** Umgebung/Referenz (MS `wiadriverex`), COM-DLL-Gerüst,
        Item-Baum Root+Flatbed, Properties, simuliertes Backend
        (nur explizit per Umgebungsvariable), erster Build
  - [x] **5b** Echt-Backend über `ScanEngine` in-process, BMP-/
        DIB-Transfer mit Fortschritt/Abbruch, Fehlerabbildung,
        Dienst-Log, `snapscan-wia-test.exe`, automatische Tests
        (60 neue Prüfungen, `TEST_STATUS.md`)
  - [x] **5c (Paket/Skripte)** INF/CAT-Staging, Build/Validate/
        Install/Uninstall/Restore-Skripte mit Freigabe-Schaltern
  - [x] **5c (Live, test-signiert)** Installation + Tests A–G
        (2026-12-13, D-013): A/B/C bestanden, Paint (D) bestanden
        (Vorschau/Scan/Neustart), F bestanden, G bestanden
        (Rollback + VueScan-Gegenprobe erfolgreich); WFS (D) mit
        .37 am 2026-12-14 bestanden (DATATYPE/COMPRESSION als
        ehrliche RW-Listen); Paint-Vorschau/-Vollscan unter .38
        erneut verifiziert; **Test E (NAPS2) 2026-12-15 bestanden**
        (NAPS2 8.6.1 portable ZIP, keine Systeminstallation;
        `Epson Perfection2480` gelistet + Scan Exit 0).
        Paint-Abbruch-Meldung beim Fenster-X ohne Scan bleibt
        Paint-Abbruchverhalten (alle Treiber-Calls `S_OK`);
        Produktions-Signierung (O-006, `docs/driver_signing.md`)
        bleibt Vertriebsblocker, kein Etappe-5-Kriterium
- **Erwartetes Ergebnis:** Scanner erscheint als WIA-Gerät mit
  ehrlichen Flatbed-Properties; Scans über WIA-Apps sind
  geometrisch konsistent zum Etappe-4-BMP.
- **Abnahmekriterien:** 5a/5b per Build + CTest (Debug+Release)
  nachgewiesen; 5c erst nach tatsächlich ausgeführten Live-Tests
  A–G (`docs/wia_application_tests.md`) als GETESTET.
- **Status:** GETESTET (test-signiert, 2026-12-15; 5a/5b
  umgesetzt 2026-12-12; 5c-Live 2026-12-13, D-013; WFS-Nachtrag
  .37 2026-12-14 bestanden; .38-Lebenszyklus sample-konform;
  **Test E (NAPS2) 2026-12-15 bestanden** — A–G vollständig;
  Paint-Abbruch-Meldung ist Paint-Abbruchverhalten;
  Produktions-Signierung O-006 bleibt für den Vertrieb offen)
  · Abhängigkeit: Etappe 4 (GETESTET, Hardwarebelege vorhanden)

## Etappe 6 — Bestätigte Fähigkeiten, Bildqualität, vollständige WIA-Bereitstellung

- **Ziel:** Aus der Etappe-4-Basis (Flatbed, Farbe/Grau 8 Bit, ≤1200 dpi)
  die tatsächlichen Fähigkeiten des Perfection 2480 belegt erschließen:
  Auflösungen, Farbmodi/-tiefen (RGB 24/48, Grau 8/16, Schwarzweiß 1 Bit),
  Bildqualitätsparameter, Vorschau, speichereffiziente Verarbeitung und
  vollständige WIA-Bereitstellung — **ohne TWAIN, ohne Durchlichteinheit**.
  Nicht belegte Werte werden nicht erfunden oder still ersetzt.
- **Teilaufgaben:**
  - [x] **6a** Zentrale Capability-Tabelle (einzige Quelle für Engine,
        WIA, später TWAIN), SANE-/Herstellerquellen je Fähigkeit mit
        Status (Hardware/SANE/Interpolation/bereits getestet),
        `docs/scanner_capabilities.md` + `docs/resolutions.md`,
        Diag-Listings (`--capabilities` u. a.), erste Hardwaretests
        (2026-12-14: Tabelle + Listings + HW klein 300/600/1200/2400)
  - [x] **6b** Modi/Tiefen (Koordinaten-/Kanalmodelle, Byte-Reihenfolge,
        Threshold/Bit-Packing), 2400-dpi-Deinterlacer, Kalibrierung je
        Modus/Tiefe, Helligkeit/Kontrast/Gamma je Kanal, Speichereffizienz
        (Zeilenverarbeitung, Overflow-/Größenprüfungen),
        `docs/color_modes.md`, `docs/image_quality.md`,
        `docs/memory_management.md`, Testmatrix
        `docs/resolution_test_matrix.md`, VueScan-Vergleich
        `docs/vuescan_comparison.md`
        (2026-12-14 umgesetzt; **A4@600, isolierte
        Einzelparameter + übrige dpi-Stufen 50–400
        2026-12-15 nachgeholt**; VueScan-Neuvergleich mit
        definierter Vorlage per **D-017 (2026-12-15) als
        akzeptierte, ehrlich dokumentierte Lücke geschlossen**
        — nicht durchgeführt und nicht behauptet, s.
        `docs/vuescan_comparison.md`)
  - [x] **6c** WIA-Integration aller bestätigten Fähigkeiten (nur
        zuverlässig übertragbare Formate/Größen anbieten),
        Testclient über öffentliche WIA-APIs, Windows-Apps,
        aktualisiertes Treiberpaket (test-signiert, D-013)
        (2026-12-14: 2400 dpi in WIA-Liste aus Capability-Tabelle,
        Paket 0.1.0.39/`oem41.inf` live, WIA-Scans 300/2400 Exit 0;
        48/16/1 Bit bleiben Engine/Diag — Transfer ist 24-Bit-BMP)
- **Erwartetes Ergebnis:** Engine/WIA bieten nur nachweisbar
  implementierte Kombinationen an; nicht unterstützte Punkte sind
  ehrlich dokumentiert statt simuliert.
- **Abnahmekriterien:** Debug+Release-Builds und CTest grün (tatsächlich
  ausgeführt); je Fähigkeit dokumentierter Status; begrenzte
  Hardwaretests (kleine Flächen bei hohen Auflösungen) belegt;
  VueScan-Vergleich mit gleicher Vorlage oder ehrlich als offen
  markiert; kein TWAIN/TPU in Etappe 6.
- **Status:** GETESTET (2026-12-15, D-017; 6a/6b/6c umgesetzt;
  **A4@600, isolierte Einzelparameter + übrige dpi-Stufen
  50–400 2026-12-15 hardware-geprüft**; VueScan-Neuvergleich
  als akzeptierte Lücke dokumentiert, Halftone bleibt
  D-014-Nichtanbietung; nicht unterstützte Punkte ehrlich
  dokumentiert, s. `docs/scanner_capabilities.md`)
  · Abhängigkeit: Etappe 4 (GETESTET), Etappe 5 (GETESTET
  test-signiert, D-013/D-014; O-006 bleibt Vertriebsblocker)

## Etappe 7 — Native TWAIN-Datenquellen (32/64 Bit)

- **Ziel:** Native TWAIN Data Sources (`SnapScanTWAIN32.ds`,
  `SnapScanTWAIN64.ds`) für den Epson Perfection 2480 Photo auf derselben
  Scan-Engine wie WIA — **keine** Weiterleitung auf WIA, keine zweite
  Capability-Tabelle, kein Qt. Beide Architekturen aus derselben
  Quellbasis; vollständige DS-Zustandsmaschine; MEMORY/NATIVE/FILE-
  Transfer; kleine Win32-UI mit Vorschau (optional, DS auch ohne UI
  steuerbar); nur offizielle TWAIN-Referenzen (`twain-dsm`,
  `twain-samples`, `twain-specification`, TWAIN 2.x).
  (Ersetzt die frühere Etappe-7-Formulierung „Testphase und Abnahme“ —
  diese wird Etappe 9; Begründung D-016.)
- **Teilaufgaben:**
  - [x] **7a Grundgerüst:** `DS_Entry` (Export/C≠Maschine je Architektur
        verifiziert), Identität, Zustandsmaschine (3–7), Capabilities
        aus der zentralen Tabelle, Übersetzung (FIX32/Einheiten),
        automatisierte Tests mit simuliertem Backend (115 Prüfungen
        je Architektur, Debug+Release grün)
  - [x] **7b Realbackend/Transfer/Testclient:** RealBackend über
        `ScanEngine` (Firmwarepfad `%ProgramData%` wie WIA, kein
        stiller Simulations-Fallback), MEM/NATIVE/FILE-Transfer,
        `snapscan-twain-test32/64.exe` nur über DSM/APIs,
        DSM-Erkennung x86 (System-DSM) + x64 (nachgebauter DSM) belegt
  - [x] **7c UI/Installation (Code/Skripte):** Win32-UI (Vorschau mit
        Rechteckauswahl, Auflösung/Pixeltyp/Tiefe/Helligkeit/Kontrast/
        Gamma/Threshold, Fortschritt/Abbruch/Fehler), Skripte
        `scripts/build-twain.ps1`, `install-twain.ps1`,
        `uninstall-twain.ps1`, `validate-twain.ps1`;
        Geräteverriegelung (benannter Mutex TWAIN/WIA)
  - [x] **7c Nachweise:** Installation erfolgt (2026-12-14), echte
        32-/64-Bit-Scans über den DSM (MEM/NATIVE/FILE) Exit 0,
        Regression TWAIN→Diag→WIA Exit 0, Konkurrenz TWAIN↔TWAIN
        Busy ok; Vorschau-Fix (Stack-Überlauf) nachinstalliert +
        UI-Vorschau-Nachweis bestanden (simuliert); UI-Scan-Fix
        (Timer sammelte Async-Ergebnis nie ein — behoben +
        Regressionstest) installiert + UI-Scan-Nachweis bestanden
        (simuliert x86); IrfanView 4.76 getestet (DS-Scan ok, App
        empfing nichts; Ursache: `ModalUI=FALSE` ignoriert, DS
        blockierte modal in `ENABLEDS`) — Fix (modellose UI bei
        `ModalUI=FALSE`) **2026-12-15 installiert, Einzel+Batch-
        Retest bestanden** (Einzel: Bild 2552×3507×24; Batch: JPG
        899.477 B, Verify-Rerun 902.898 B; Testclient-UI simuliert
        x86+x64 je Exit 0); **NAPS2 8.6.1 (portable) TWAIN
        2026-12-15 bestanden** (Erstlauf `SeqError`: DS füllte
        `PENDINGXFERS` bei `ENDXFER` nicht/`MSG_RESET` fehlte —
        Fix installiert, Retest Exit 0; UI-loser Konsolen-Scan;
        NAPS2-GUI-UI-Scan + IrfanView64-Retest 2026-12-15
        bestanden, jedoch über 32-Bit-Hosts/32-Bit-DS);
        Konkurrenz WIA↔TWAIN mit Zwei-Ebenen-Sperre (`.42`) in
        beiden Richtungen bestanden (`file=busy` ohne
        USB-Berührung); 64-Bit-DSM 2.4.3 systeminstalliert +
        echter x64-Scan über System-DSM Exit 0;
        **offizielle Sample-App (x64) 2026-12-15 unaided bestanden**
        (TIFF 2552×3507 RGB24; DS-Fixes `TWON_DONTCARE16`-Wildcard
        + Thread-Weckruf ohne Callback, D-018). **Als akzeptierte
        Lücken geschlossen (D-018):** GIMP-TWAIN-Test (3.2.6 ohne
        TWAIN-Plug-in, verifiziert), Acrobat-Test (nicht
        installiert), echter x64-DS-UI-Scan in Fremd-App
        (nur simuliert belegt). Details:
        `docs/twain_application_tests.md`,
        `docs/device_locking.md`
- **Erwartetes Ergebnis:** Scanner erscheint in TWAIN-Apps als
  „Epson Perfection 2480 Photo (SnapScan)“ mit ehrlichen Capabilities
  der zentralen Tabelle; Scans in allen drei Mechanismen; fehlerhafte
  Scans werden nie als Erfolg gemeldet.
- **Abnahmekriterien:** Debug+Release x86/x64 gebaut; automatisierte
  Tests grün; mindestens je ein echter 32-/64-Bit-TWAIN-Scan über den
  DSM (falls Umgebungen verfügbar); App-Kompatibilität dokumentiert;
  nicht durchgeführte Tests ehrlich als ausstehend geführt.
- **Status:** GETESTET (2026-12-15, D-018; 7a/7b/7c umgesetzt,
  installiert und an Hardware nachgewiesen; 116 Mock-Prüfungen je
  Architektur Debug+Release grün; IrfanView/NAPS2/Sample-App-x64
  bestanden; GIMP-/Acrobat-/x64-Fremd-UI-Nachweise als akzeptierte
  Lücken geführt, s. D-018)
  · Abhängigkeit: Etappe 6 (Capability-Tabelle, GETESTET
  2026-12-15), Etappe 5 (Engine-Firmwarepfad)

## Etappe 8 — Durchlichteinheit (TPU) / Filmscan

- **Ziel:** Transparency-Unit des Perfection 2480 (separate
  Beleuchtung/Führung) — **nicht** Teil der Etappe 7. Flatbed bleibt
  vollständig erhalten.
- **8a — Hardware-/TPU-Betrieb:** SANE-snapscan-Befund mit Herkunft
  (Datei/Funktion/Version) dokumentieren; Scan-Quellen in der zentralen
  Capability-Tabelle (Hardware-Quelle vs. Filmtyp getrennt); TPU-Erkennung
  aus der INQUIRY; SET-WINDOW-Umschaltung auf Durchlicht; eigener
  Schwarzpegel-Kalibrierpass; klare Fehler ohne TPU; Diag-Listing/Info;
  simulierte Tests. Läuft (2026-12-15 begonnen).
- **8b — Filmverarbeitung:** Rohdaten immer möglich; Positivfilm,
  Farbnegativ mit Masken-/Basiskorrektur, S/W-Negativ-Invertierung;
  16-Bit-Pipeline ohne 8-Bit-Quantisierung; TIFF für 48-Bit.
  Umgesetzt 2026-12-16 (D-020; synthetisch/Mock-geprüft,
  Hardware-Filmtests B–F ausstehend — kein Halter/Film verfügbar).
- **8c — Windows-Integration:** TWAIN-Quellen/Filmtypen nach offizieller
  Spec, WIA-Eigenschaften/-Baum, UI-Erweiterung, x86/x64-Parität,
  App-/Regressionstests, aktualisierte Pakete. Umgesetzt 2026-12-16
  (D-021; TWAIN 143/143 je Arch., WIA 83/83, Pakete 2026-12-16
  installiert — TWAIN-`.ds` x86/x64 + WIA `0.1.0.43`/`oem45.inf`
  test-signiert, Validierung OK; Schritt 2 (Flachbett-Regression
  TWAIN x86/x64 + WIA mit installierten Paketen) 2026-12-16
  Exit 0; Film-App-Tests auf Zuruf bzw. erst mit Halter/Film).
- **Status:** IN BEARBEITUNG (8a/8b/8c umgesetzt;
  Hardware-Filmtests B–H ausstehend — kein Halter/Film verfügbar)
  · Abhängigkeit: Etappe 7

## Etappe 9 — Testphase und Abnahme

- **Ziel:** Gesamtfunktion gegen die Anforderungen aus Etappe 1 prüfen und
  als ersten funktionsfähigen Stand einfrieren.
  (Frühere Etappe 7, umnummeriert nach D-016.)
- **Aufgaben:**
  - [ ] Alle Tests aus `TEST_STATUS.md` ausführen (automatisch + manuelle
        Hardwaretests)
  - [ ] Bekannte Probleme final in `PROJECT_STATUS.md` bewerten
  - [ ] Versionsnummer vergeben; auf Freigabe hin Git-Commit/Tag
- **Erwartetes Ergebnis:** Dokumentierter, reproduzierbarer Stand 1.0-basiert
  auf den Abnahmekriterien der Etappen 1–5.
- **Abnahmekriterien:** `TEST_STATUS.md` ohne unerklärte Fehlschläge;
  `PROJECT_STATUS.md` nennt letzten verifizierten Stand.
- **Status:** IN BEARBEITUNG (9a+9b+9c am 2026-12-17 abgeschlossen:
  9a Version `0.1.0-alpha.1` zentral inkl. VERSIONINFO, Release statisch
  `/MT`, INF `0.1.0.44` numerisch validiert, Core 245/245/WIA 83/83/
  TWAIN 143/143; 9b Win32-Setup, `snapscan-system-check`, Installer-/
  Uninstall-/Update-/Diagnose-/Status-/Recovery-Skripte, CTest 6/6
  Debug+Release; 9c `LICENSE` (Arbeitsannahme GPL-2.0-or-later),
  `THIRD_PARTY_NOTICES.md`, unsignierte Release-Pakete in `release/`
  inkl. `SHA256SUMS.txt` und real geprüfter Setup-Nutzlast,
  GitHub-Actions-Workflow ohne Veröffentlichung; GUI-Klickstrecke/echte
  Installation nicht durchgeführt; Veröffentlichung blockiert durch
  O-006/O-007, frische Win11-/VM-Tests und Hardware-Filmscans B–H offen)
  · Abhängigkeit: Etappen 2–8
- **9a Build/QA:** ABGESCHLOSSEN (2026-12-17, s. `TEST_STATUS.md`
  „Etappe 9a“); **9b Installer/System-Check/Skripte:** ABGESCHLOSSEN
  (2026-12-17, Dry-Run/CLI/CTest 6/6 je Konfiguration; GUI-Klickstrecke/
  echte Installation nicht durchgeführt, s. `TEST_STATUS.md` Etappe 9b);
  **9c Lizenzen/Release/GitHub-Vorbereitung:** ABGESCHLOSSEN
  (2026-12-17, Release-Pakete gebaut/geprüft, `SHA256SUMS.txt`;
  GitHub-Actions-Workflow vorbereitet, mangels Remote nicht auf GitHub
  ausgeführt; `TEST_STATUS.md` Etappe 9c).
- **Abnahme:** noch nicht vollständig; offene Blocker: keine
  Produktionssignierung (O-006), Lizenzklärung (O-007), Hardware-
  Filmscans B–H, frische Windows-11-/VM-Tests (nicht verfügbar).
