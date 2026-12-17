# SnapScan-Windows 0.1.0-alpha.1 - Known Issues

Diese Liste führt bekannte Einschränkungen und offene Punkte der
Entwicklerversion `0.1.0-alpha.1` (UNSIGNIERT).

## Blockierend / sicherheitsrelevant

- **WIA-Treiber unsigniert:** Windows 11 x64 lehnt die Installation des
  WIA-Pakets ohne gültige Signatur ab (Test-/Produktionssignierung ist
  ausdrücklich nicht Teil dieser Etappe). Der Installer kennzeichnet das
  Paket als unsigniert, meldet den Fehler je Komponente (kein Gesamterfolg)
  und verändert **keine** Sicherheitsfunktionen (Secure Boot, Testmodus,
  BitLocker, Speicherintegrität, Code-Integrität, Zertifikatsspeicher,
  Signaturerzwingung). Er erstellt/installiert keine Zertifikate.
- **Firmware nicht enthalten:** `esfw41.bin` (Epson, proprietär) ist nicht
  Teil des Pakets. Ohne rechtmäßig beschaffte Originalfirmware unter
  `%ProgramData%\SnapScan-Windows\Firmware\esfw41.bin` (64000 Byte, SHA-256 der getesteten Version
  `983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01`)
  kann ein Scan fehlschlagen; die Werkzeuge warnen klar darauf.

## Firmware von Epson

Setup sucht lokal nach einer passenden Datei. Falls keine vorhanden ist, in Schritt 7 **Von Epson laden** wählen und die [Epson-Bedingungen](https://epson.com/SoftwareLicenseAgreement) prüfen. Nach Zustimmung lädt Setup [epson12204.exe](https://ftp.epson.com/drivers/epson12204.exe) herunter und entpackt nur ModUsd.cab und daraus Esfw41.bin mit Windows tar.exe. Das Epson-Programm wird nie gestartet. Nach SHA-256-Prüfung die Installation mit Firmwareverwaltung abschließen. Für die portable Version steht scripts/get-epson-firmware.ps1 mit -Destination und -AcceptEpsonLicense oder -Package zur Verfügung.

Die Version vom 28.10.2004 (64.000 Byte, 56.993 Byte Nutzdaten, SHA-256 `fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9`) ist **noch nicht am Gerät getestet**. Die bisherige, am Gerät getestete Revision vom 02.04.2004 bleibt gültig. Firmware ist nicht im Release enthalten.

## Funktionale Einschränkungen

- **Film-/Durchlicht-Hardwaretests (B-H) ausstehend:** Kein Halter/Film
  verfügbar; keine Hardware-Filmscans. Die Filmverarbeitung ist synthetisch/
  Mock geprüft.
- **Fremd-App-Filmtests ausstehend:** keine NAPS2/IrfanView-Filmtests mit den
  8c-Paketen.
- **WIA-Film-Item live nicht mit Testclient ausgelesen:** Der vorhandene
  `snapscan-wia-test.exe --properties` wählt das Flatbed-Item; Mock-Ebene
  belegt den Film-Baum.
- **Keine Treibersignierung / kein WHQL** (nicht Teil dieser Etappe).
- **800/1600/4800 dpi und X×Y** werden ehrlich abgelehnt (zentrale Tabelle).
- **Digital ICE / Hardware-IR** nicht angeboten (für den 2480 nicht belegt).
- **Klassisches TIFF ≤ 4 GiB** (kein BigTIFF); größere Bilder werden abgelehnt.

## Installer / QA (Etappe 9b/9c, Stand 2026-12-17)

- **GUI-Klickstrecke nicht durchgeführt:** Der grafische Assistent wurde
  gebaut und per CLI-Smoke (`--version`, `--help`, ungültige Argumente,
  `--validate-payload`) geprüft, aber nicht mit Maus/Tastatur durchgeklickt,
  um die live gebundene Umgebung nicht ungefragt zu verändern.
- **Echte Systemänderungen nicht durchgeführt:** Installation,
  Deinstallation, Update, Treiberwiederherstellung und reale Firmware-Kopie
  wurden nur im Dry-Run/Abbruchpfad getestet (plus Build/CLI/CTest). Die
  Live-Bindung bleibt `0.1.0.43`/`oem45.inf` (test-signiert), TWAIN-`.ds`
  bleiben der 8c-Build.
- **Windows-Signaturblockade real:** Auf unverändertem Windows 11 scheitert
  die WIA-Installation erwartungsgemäß; das ist kein Installer-Defekt.
- **`Inf2Cat`/`infverif` nicht ausgeführt:** WDK nicht installiert (ohne
  Freigabe); INF-Prüfung nur per eigenem Skript/`makecat`.
- **Frische Windows-11-/VM-Tests ausstehend:** keine frische Testumgebung/VM
  mit USB-Passthrough verfügbar.
- **Kein Epson-Firmware-/Hamrick-/DSM-Inhalt in Paketen:** Paketierung prüft
  auf `*.bin`; SHA-256-Prüfsummen sind keine Signatur.

## Offene Lizenzfragen

- **O-007:** GPL-Einordnung der SANE-abgeleiteten Teile und MS-PL-Nähe des
  WIA-Samples sind juristisch noch zu klären. Die
  Arbeitsannahme GPL-2.0-or-later steht in `LICENSE`; Drittanbieter in
  `THIRD_PARTY_NOTICES.md`. Keine Epson-Firmware/Hamrick/VueScan-Dateien
  dürfen je Teil einer Veröffentlichung sein.

## Weitere offene Punkte

- **O-006:** Reguläre Treibersignierung (späterer Schritt).
