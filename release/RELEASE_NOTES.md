# SnapScan-Windows 0.1.0-alpha.1 - Release Notes

## Version

**Unsignierte Alpha für Tests.**

## Firmware von Epson

Setup sucht lokal nach einer passenden Datei. Falls keine vorhanden ist, in Schritt 7 **Von Epson laden** wählen und die [Epson-Bedingungen](https://epson.com/SoftwareLicenseAgreement) prüfen. Nach Zustimmung lädt Setup [epson12204.exe](https://ftp.epson.com/drivers/epson12204.exe) herunter und entpackt nur ModUsd.cab und daraus Esfw41.bin mit Windows tar.exe. Das Epson-Programm wird nie gestartet. Nach SHA-256-Prüfung die Installation mit Firmwareverwaltung abschließen. Für die portable Version steht scripts/get-epson-firmware.ps1 mit -Destination und -AcceptEpsonLicense oder -Package zur Verfügung.

Die Version vom 28.10.2004 (64.000 Byte, 56.993 Byte Nutzdaten, SHA-256 `fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9`) ist **noch nicht am Gerät getestet**. Die bisherige, am Gerät getestete Revision vom 02.04.2004 bleibt gültig. Firmware ist nicht im Release enthalten.

## Status

- Etappen 1-8 umgesetzt (Transport, Protokoll, Firmware, Initialisierung,
  Scan-Engine, zentrale Capability-Tabelle, WIA-Minidriver, native
  TWAIN-Datenquellen x86/x64, Durchlichteinheit/TPU + Filmverarbeitung).
- Etappe 9a/9b umgesetzt: zentrale Produktversion, statische Release-Laufzeit
  (`/MT`), grafischer Win32-Installer (`snapscan-setup.exe`, DE/EN,
  10 Schritte, 7 Komponenten, `asInvoker`), `snapscan-system-check.exe`,
  Skripte für Installation/Deinstallation/Update/Diagnose/Status/
  Treiberwiederherstellung.
- **Keine Treibersignierung:** Das WIA-Paket ist technisch vollständig,
  wird von unverändertem Windows 11 x64 aber ohne gültige Signatur
  abgelehnt. Dies wird im Installer/Skript ehrlich als Fehler gemeldet
  (kein Gesamterfolg). TWAIN-`.ds` sind Benutzermodus-DLLs und ohne
  Signatur nutzbar. Der Installer ändert **keine** Secure-Boot-/
  Testmodus-/BitLocker-/Integritäts-/Zertifikats-/Signaturerzwingungs-
  Einstellungen.

## Pakete in `release/`

| Datei | Inhalt |
|---|---|
| `SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe` | Grafischer Installer mit angehängter ZIP-Nutzlast; Selbstprüfung per `--validate-payload` |
| `SnapScan-Windows-0.1.0-alpha.1-Portable.zip` | Entpackte Nutzlast (Skripte, WIA-Staging, TWAIN-Staging, Werkzeuge, Doku, Lizenzen) + Setup-EXE |
| `SnapScan-Windows-0.1.0-alpha.1-WIA-UNSIGNED.zip` | Unsigniertes WIA-Paket (INF/DLL/CAT) + Skripte/Doku/Lizenzen |
| `SnapScan-Windows-0.1.0-alpha.1-TWAIN-x86.zip` | `SnapScanTWAIN32.ds` + Testclient + Doku/Lizenzen |
| `SnapScan-Windows-0.1.0-alpha.1-TWAIN-x64.zip` | `SnapScanTWAIN64.ds` + Testclient + Doku/Lizenzen |
| `SHA256SUMS.txt` | SHA-256-Prüfsummen der Pakete (**keine digitale Signatur**) |

**Nicht enthalten:** Epson-Firmware (`esfw41.bin`), Hamrick/VueScan-Dateien,
TWAIN-DSM (`twain_32.dll`/`twain_64.dll`), Microsoft-Samples, Epson-Treiber.

## Was funktioniert (synthetisch/Mock und, soweit verfügbar, Hardware)

- Flachbett-Scans (WIA, TWAIN 32/64, Diag) - hardwaregetestet, zuletzt
  Regression 2026-12-16 (TWAIN x86/x64 + WIA je Exit 0, 300 dpi 25×25 mm).
- Auflösungen der zentralen Tabelle: 50-2400 dpi (800/1600/4800/X×Y ehrlich
  abgelehnt); Farbe 8/16 Bit, Grau 8/16 Bit, Schwarzweiß 1 Bit; 2400-Deinterlacer;
  Gamma/Threshold firmwarebasiert.
- TWAIN/WIA-Film-Erweiterung (Etappe 8c): `ICAP_LIGHTPATH`/`ICAP_FILMTYPE`,
  `WIA_CATEGORY_FILM` + `WIA_IPS_FILM_SCAN_MODE`; Filmverarbeitung hostseitig
  (Etappe 8b); 16-Bit-TIFF-Ausgabe über Diag (`--format tiff`), klassisch ≤4 GiB.
- Installer/System-Check/Skripte: Build, CLI-Smoke, Dry-Run und CTest
  Debug+Release je 6/6 bestanden; echte Installation/Deinstallation/Update/
  Wiederherstellung und GUI-Klickstrecke **nicht** durchgeführt (siehe
  `KNOWN_ISSUES.md` und `TEST_REPORT.md`).

## Bekannte Einschränkungen (siehe KNOWN_ISSUES.md)

- WIA-Treiber unsigniert (Windows lehnt Installation ohne Signatur ab).
- Hardware-Filmscans B-H nicht durchgeführt (kein Halter/Film verfügbar).
- Keine Fremd-App-Filmtests mit 8c-Paketen; keine frische Win11-/VM-Tests.
- Epson-Firmware nicht im Paket; manuell bereitstellen und per Installer/
  Skript validieren lassen.
- Manuelle GUI-Klickstrecke und reale Systemänderungen nicht geprüft.

## Lizenz

Projektlizenz-Arbeitsannahme GPL-2.0-or-later in `LICENSE`; Drittanbieter
in `THIRD_PARTY_NOTICES.md`. Die juristische Klärung (O-007) ist offen.
