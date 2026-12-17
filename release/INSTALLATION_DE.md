# SnapScan-Windows 0.1.0-alpha.1 - Installationsanleitung (Deutsch)

## Überblick

Entwicklerversion von SnapScan-Windows für den Epson Perfection 2480 Photo.
**Unsignierte Testversion.**

## Firmware von Epson

Setup sucht lokal nach einer passenden Datei. Falls keine vorhanden ist, in Schritt 7 **Von Epson laden** wählen und die [Epson-Bedingungen](https://epson.com/SoftwareLicenseAgreement) prüfen. Nach Zustimmung lädt Setup [epson12204.exe](https://ftp.epson.com/drivers/epson12204.exe) herunter und entpackt nur ModUsd.cab und daraus Esfw41.bin mit Windows tar.exe. Das Epson-Programm wird nie gestartet. Nach SHA-256-Prüfung die Installation mit Firmwareverwaltung abschließen. Für die portable Version steht scripts/get-epson-firmware.ps1 mit -Destination und -AcceptEpsonLicense oder -Package zur Verfügung.

Die Version vom 28.10.2004 (64.000 Byte, 56.993 Byte Nutzdaten, SHA-256 `fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9`) ist **noch nicht am Gerät getestet**. Die bisherige, am Gerät getestete Revision vom 02.04.2004 bleibt gültig. Firmware ist nicht im Release enthalten.

## Voraussetzungen

- Windows 11 x64 (Installer prüft Windows 10 1809+/Windows 11 x64; ARM64/32-Bit
  werden abgelehnt)
- Administratorrechte **nur** für ausgewählte Installationsschritte (UAC)
- Epson Perfection 2480 Photo (USB `VID_04B8&PID_0121`)
- Originalfirmware `esfw41.bin` (nicht im Paket enthalten - siehe `docs/firmware.md`);
  Prüfung: Dateiname `esfw41.bin`, 64000 Byte, SHA-256
  `983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01`

## Pakete und Prüfsummen

- `SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe` - grafischer Installer
  mit angehängter Nutzlast
- `SnapScan-Windows-0.1.0-alpha.1-Portable.zip` - entpackte Nutzlast + Setup
- `SnapScan-Windows-0.1.0-alpha.1-WIA-UNSIGNED.zip`, `-TWAIN-x86.zip`,
  `-TWAIN-x64.zip` - Einzelkomponenten
- `SHA256SUMS.txt` - Prüfsummen zur Integritätskontrolle; **keine digitale
  Signatur**, kein Ersatz für Signierung.

## Grafischer Installer

`SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe` startet einen nativen
Win32-Assistenten (Deutsch/Englisch, 10 Schritte, Manifest `asInvoker`):

1. Begrüßung/Übersicht, 2. Lizenz-/Alpha-Hinweis (Bestätigung erforderlich),
   3. System- und Scannerprüfung (rein lesend), 4. Komponentenauswahl,
   5. Zustimmung zur USB-Bindungsumstellung (falls ausgewählt), 6. Prüfung/
   Zusammenfassung, 7. Firmware-Setup (optional), 8. Installation/Ergebnis,
   9. System-Check-Bericht, 10. Abschluss/Deinstallation.

Wählbare Komponenten (7): WIA-Treiberpaket (x64, unsigniert), TWAIN 32 Bit,
TWAIN 64 Bit, USB-Treiberintegration (setzt WIA voraus und erfordert die
Zustimmung auf Schritt 5), Diagnosewerkzeuge, Firmwareverwaltung,
Dokumentation. Jede Komponente erhält einen eigenen Status; schlägt die
WIA-Installation fehl (erwartet ohne Signatur auf unverändertem Windows 11),
meldet der Installer **keinen** Gesamterfolg. Der Installer ändert **keine**
Sicherheits-/Signatur-/Testmodus-/Zertifikatseinstellungen und erstellt keine
Zertifikate. Administrative Aktionen laufen ausschließlich über explizit per
UAC erhöhte Skriptaufrufe.

CLI-Modi (ohne GUI):

```powershell
Setup-UNSIGNED.exe --version
Setup-UNSIGNED.exe --help
Setup-UNSIGNED.exe --validate-payload [--payload <Verzeichnis>] [--report <datei>]
```

`--validate-payload` prüft die angehängte bzw. angegebene Nutzlast und gibt
`Ergebnis: OK` oder fehlende Dateien aus.

## Skripte (PowerShell, Dry-Run ohne Administrator)

Die Nutzlast (Portable-ZIP bzw. entpackte Setup-Nutzlast) enthält unter
`scripts\`: `install-snapscan.ps1`, `uninstall-snapscan.ps1`,
`update-snapscan.ps1`, `diagnose-snapscan.ps1`, `status-snapscan.ps1`,
`recover-driver.ps1` sowie `snapscan-common.ps1`, außerdem die bisherigen
`install-twain.ps1`/`uninstall-twain.ps1` und `driver\*.ps1`.

- Trockenlauf ohne Änderungen: `powershell -File scripts\install-snapscan.ps1 -DryRun`
- Echte Installation nur mit Administratorrechten **und** `-ConfirmInstall`
  (und nur bei Zustimmung für USB-Bindung: `-ConfirmUsbBinding`).
- Ergebnisformat: `OVERALL|STATUS|DETAIL` und `COMPONENT|NAME|STATUS|DETAIL`;
  Protokolle/Ergebnisse über `-LogPath`/`-ResultPath`.
- OHNE `-ConfirmInstall`/`-ConfirmUninstall` bricht das Skript mit Exit 2 ab.
- `scripts\uninstall-snapscan.ps1`: entfernt nur eigene, im Manifest geführte
  Dateien/Komponenten; fremde Dateien, DSM-Dateien und gespeicherte Scanbilder
  bleiben unangetastet. Firmware, Konfiguration, Diagnoseprotokolle und
  Kalibrierdaten werden auf Wunsch erhalten (Abfragen bzw. `-Keep*`).

### TWAIN (ohne Signatur nutzbar)

Bevorzugt über den Installer oder `install-snapscan.ps1` (Komponenten TWAIN32/
TWAIN64). Alternativ einzeln:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\install-twain.ps1 -ConfirmInstall
```

### WIA (unsigniert)

Das WIA-Treiberpaket ist technisch vollständig, aber **unsigniert**. Windows
11 lehnt die Installation auf unverändertem System ohne gültige Signatur ab.
Das ist ein erwarteter, ehrlich gemeldeter Fehler; der Installer umgeht ihn
nicht. Dokumentiertes manuelles Verfahren für lokale Entwicklungstests siehe
`docs/driver_signing.md` und `docs/driver_installation.md` - der Installer
ändert diese Einstellungen **nicht selbst**.

### USB-Bindung und Wiederherstellung

Vor einer Bindungsumstellung protokollieren die Skripte HWID, Instanz-ID,
bisherigen Treiber samt Version, versuchen ein Backup-Paket und bereiten den
Wiederherstellungsweg vor. Eine bestehende Hamrick/VueScan-Bindung bleibt ohne
ausdrückliche Zustimmung unverändert; Hamrick/VueScan-Pakete werden nie
entfernt oder verändert. Wiederherstellung: `scripts\recover-driver.ps1`
(Wrapper um `driver\restore-driver.ps1`), Vorschau mit `-DryRun`, real nur mit
Administratorrechten und `-ConfirmRestore`.

## Firmware

Die Originalfirmware wird **nicht** mitgeliefert. Der Installer kopiert eine
Auswahl nach `%ProgramData%\SnapScan-Windows\Firmware\` erst nach erfolgreicher
Prüfung (Name, Größe, SHA-256). Alternativ manuell dorthin kopieren
(rechtmäßige Beschaffung über die Epson-Originaltreiber-Installation). Ohne
Firmware kann ein Scan fehlschlagen; die Skripte/Installer warnen klar darauf.

## Verwendung

- **WIA:** Windows-Scanner-App, NAPS2 (WIA-Modus)
- **TWAIN:** NAPS2 (TWAIN-Modus), IrfanView, TWAIN-Sample-Apps
- **Diagnose:** `snapscan-system-check.exe` (rein lesend; `--report <datei>`
  exportiert einen UTF-8-Bericht mit Windows/Architektur/Scanner/HWID/
  Treiber/WIA/TWAIN32/64/Firmware/Laufzeit/Bibliotheken/Rechten/bekannten
  Problemen; `--version`, `--help`) bzw. `snapscan-diag.exe --help`.

## Deinstallation

Über den Installer (Schritt „Deinstallation“) oder
`scripts\uninstall-snapscan.ps1 -ConfirmUninstall`. Abfragen zu Firmware,
Konfiguration, Diagnoseprotokollen und Kalibrierdaten; gespeicherte Scanbilder
werden nie gelöscht.

## License / Lizenz

GPL-2.0-or-later. See LICENSE, THIRD_PARTY_NOTICES.md (O-007).
