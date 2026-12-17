# SnapScan-Windows 0.1.0-alpha.1 - Test Report

Stand: 2026-12-17 (tatsächlich ausgeführte Läufe; nichts erfunden).
Detailquellen: `TEST_STATUS.md`, `docs/qa_test_matrix.md`,
`docs/film_scan_test_matrix.md`.

## A4-Farbscans über WIA am 2026-12-17

Der Epson Perfection 2480 Photo hat unter Windows 11 x64 im Testmodus mit dem lokal testsignierten WIA-Treiber 0.1.0.44 drei A4-Scans abgeschlossen. Das WIA-Testprogramm aus dem Portable-Paket der Alpha forderte jeweils 210 × 297 mm ab der linken oberen Ecke des Flachbetts an. Die Reihenfolge entsprach der Tabelle.

| Auflösung | Pixel (B × H) | BMP in Byte | Laufzeit | Ergebnis |
|---|---:|---:|---:|---|
| 150 dpi | 1240 × 1753 | 6.521.214 | 81,6 s | Bestanden |
| 300 dpi | 2480 × 3507 | 26.092.134 | 23,7 s | Bestanden |
| 600 dpi | 4960 × 7015 | 104.383.254 | 37,4 s | Bestanden |

Die Laufzeit umfasst den gesamten Aufruf einschließlich Initialisierung und Speichern. Beim ersten Durchlauf vergingen rund 43 Sekunden bis zur Bereitschaft. Die Zeiten sind Einzelmessungen.

Bei allen drei Scans meldete WIA `0x00000000` und der Testclient Exit-Code 0. Die unkomprimierten 24-Bit-BMPs hatten die erwartete Dateilänge inklusive Zeilenfüllung. Der Client rundet die Pixelzahl pro Achse ab (Millimeter × dpi / 25,4). Die Prüfung umfasste auch die Auflösung im BMP-Header, unterschiedliche Bildzeilen und Farbkanäle. Farbtreue und optische Detailauflösung wurden nicht bewertet. Die Bilddateien bleiben lokal.

Zum Wiederholen im entpackten Portable-Paket mit installiertem WIA-Treiber für jede Auflösung einen eigenen Dateinamen wählen.

```powershell
foreach ($dpi in 150, 300, 600) {
    .\tools\snapscan-wia-test.exe --scan --device SnapScan --dpi $dpi --x-mm 0 --y-mm 0 --width-mm 210 --height-mm 297 --output "A4-$dpi.bmp"
}
```

## Hardwaretest des Release-Builds unter Windows 11 x64 (2026-12-17)

Das Portable-Archiv aus dem [GitHub-Release](https://github.com/basti0772/snapscan/releases/tag/v0.1.0-alpha.1) wurde gegen SHA256SUMS.txt geprüft. Vor dem Update bestand WIA 0.1.0.43 den Farbscan. Für 0.1.0.44 wurden DLL und Katalog einer lokalen Kopie mit dem vorhandenen Testzertifikat signiert. Windows lief im Testmodus. Nach der Installation per PnPUtil entsprach der SHA-256-Wert der registrierten DLL dem der signierten Kopie. WIA hat die DLL neu geladen.

| Test am Perfection 2480 Photo | BMP | Befund |
|---|---|---|
| WIA 0.1.0.44, Farbe, 150 dpi | 295 × 295 | Transfer erfolgreich, Farbkanäle unterschiedlich |
| WIA 0.1.0.44, Grau, 300 dpi | 590 × 590 | Transfer erfolgreich, drei identische Kanäle im 24-Bit-BMP |
| Portable, Farbe, 150 dpi | 296 × 295 | Direktscan erfolgreich |

Alle drei Tests erfassten 50 × 50 mm. Die BMP-Längen stimmten mit den Bildmaßen überein. WIA passt die Zeilen und Spalten an die angeforderte Größe an. Firmware 1.14 war bereits im RAM. Dieser Test umfasst weder Firmware-Upload nach Kaltstart noch Vollfläche oder Installationsassistent. Die folgenden älteren Ergebnisse beziehen sich auf die jeweils genannte Version.

## Automatisierte Tests (tatsächlich ausgeführt)

| Suite | Konfiguration | Ergebnis |
|---|---|---|
| `snapscan-tests` (Core: Transport/Protokoll/Firmware/Engine/Bild/TIFF) | x64 Debug | 245/245 |
| `snapscan-tests` | x64 Release | 245/245 |
| `snapscan-wia-tests` (WIA-Übersetzung + simuliertes Backend) | x64 Debug | 83/83 |
| `snapscan-wia-tests` | x64 Release | 83/83 |
| `snapscan-twain-tests` (TWAIN-Zustandsmaschine/Caps/Transfer, simuliert) | x64 Debug + Release | 143/143 |
| CTest (sequenziell: bisherige Suiten + `snapscan-system-check-smoke`, `snapscan-setup-cli`, `snapscan-installer-dryrun`) | x64 Debug / Release | je 6/6 (100 %) |

TWAIN x86/x64: Builds ×2 und Mock-Tests je 143/143 (Release 2026-12-17 in 9a
erneut; Debug-Builds in 9a nicht neu gebaut, Quellbasis unverändert zur
8c-Debug-Prüfung).

## Installer / System-Check / Skripte (Etappe 9b, tatsächlich ausgeführt)

- `snapscan-setup.exe`: Build Debug+Release; CLI-Smoke `--version` (0.1.0-alpha.1),
  `--help`, ungültiges Argument → Exit 2; `--validate-payload` auf gestagter
  Nutzlast → Exit 0/`Ergebnis: OK`; `--report` schreibt Bericht.
- `snapscan-system-check.exe`: Build Debug+Release; Rauchtest `--version`,
  `--help`, `--report` mit 7 Abschnitten und realen Daten; rein lesend.
- `scripts\install-snapscan.ps1` (Dry-Run/Abbruchpfade): Master OK mit
  Komponenten-SKIPs, keine Schreibzugriffe; USB-Bindung ohne Zustimmung →
  FAIL/Exit 1, mit Zustimmung → SKIP/Exit 0; ungültige Firmware (64000 Nullbytes)
  → FAIL/SHA-Meldung; gültige lokale Firmware → Dry-Run SKIP; keine Komponente
  → Exit 2; real ohne `-ConfirmInstall` → Exit 2; fehlende Quelldatei → FAIL.
- `scripts\uninstall-snapscan.ps1`: Dry-Run OK, fremde Datei im Installations-
  ordner bleibt unberührt; ohne `-ConfirmUninstall` → Exit 2.
- `scripts\update-snapscan.ps1`: Dry-Run explizite Komponenten → OVERALL OK.
- `scripts\diagnose-snapscan.ps1`: Exit 0, Bericht geschrieben (71 Zeilen).
- `scripts\status-snapscan.ps1`: Exit 0, zeigt Live-Bindung `0.1.0.43`/
  `oem45.inf`, TWAIN-DSM/`.ds`, Hamrick `oem31.inf`/SnapScan-OEM-Pakete.
- `scripts\recover-driver.ps1 -DryRun`: Vorschau protokolliert Gerät/Bindung/
  Hamrick/OEM-Pakete, keine Änderung.
- PowerShell-Parserprüfung aller 12 Skripte: 0 Fehler; Skripte ASCII-only.
- Release-Paketierung (`scripts\package-release.ps1`): siehe Laufprotokoll in
  `TEST_STATUS.md` (Etappe 9c); Setup-Nutzlastprüfung, SHA-256-Listen und
  Prüfung auf verbotene `*.bin`-Dateien werden dabei tatsächlich ausgeführt.

## Hardwaretests (Epson Perfection 2480 Photo, USB `VID_04B8&PID_0121`)

Tatsächlich durchgeführt (laut `TEST_STATUS.md`):

- Kaltstart/Firmware-Upload, Flachbett-Scans 300/600/1200/2400 dpi,
  RGB24/RGB48, Grey8/Grey16, BW1, A4@600, isolierte Einzelparameter,
  dpi-Stufen 50-400, Vorschau/Vollscan, Abbruch, Kaltstart/Wiederanschluss,
  Konkurrenz WIA↔TWAIN (Busy), VueScan-Referenz unverändert.
- TWAIN echte Scans über System-DSM (x86/x64), 2026-12-16 Regression
  (300 dpi 25×25 mm) Exit 0; WIA-Scan gegen `0.1.0-alpha.1` Exit 0.
- TPU-Erkennung per INQUIRY (`--transparency-info`): HCFG `0xBD` (TPO gesetzt),
  Epson-HCFG `0x01` → 55×125 mm, Exit 0.

**Nicht durchgeführt / ausstehend:**

- Hardware-Filmscans B-H (kein Halter/Film verfügbar).
- Fremd-App-Tests (NAPS2/IrfanView/Sample) mit 8c-Paketen.
- GUI-Klickstrecke des Installers; echte Installation/Deinstallation/Update/
  Treiberwiederherstellung; reale Firmware-Kopie (nur Dry-Run/CLI/CTest).
- Tests auf frischer Windows-11-Installation (ohne VS/SDK/WDK), VM-Durchreichung.
- Echte WIA-Installation des unsignierten Pakets auf unverändertem Windows:
  **erwarteter Fehlschlag** wegen fehlender Signatur (Paket technisch
  vollständig geprüft; Installer darf Sicherheitseinstellungen nicht ändern).
- `Inf2Cat`/`infverif` (WDK nicht installiert).

## Bewertung

- Implementiert + automatisiert getestet: Kern, WIA/TWAIN-Logik, Filmverarbeitung,
  Installer-CLI/Nutzlastprüfung, System-Check, Skript-Dry-Runs.
- An realer Hardware getestet + erfolgreich: Flachbett-Scanpfade (s. o.).
- Durch fehlende Signierung blockiert: WIA-Installation auf unverändertem Windows
  (wird ehrlich als Fehler gemeldet, kein Gesamterfolg).
- Nicht getestet: Filmscans mit Hardware, Fremd-Apps mit Filmmaterial, GUI-
  Klickstrecke, Systemänderungen über den Installer, Frischsystem/VM.
