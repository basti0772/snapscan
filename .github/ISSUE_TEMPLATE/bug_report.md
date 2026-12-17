---
name: Fehlerbericht / Bug report
about: Fehler bei Build, Installer, Diagnose, TWAIN/WIA oder Scan melden
title: "[Bug] "
labels: bug
assignees: ''
---

## Umgebung

- Windows-Version/Build (z. B. Windows 11 x64 Build 26300):
- Scanner: Epson Perfection 2480 Photo? Ja/Nein:
- Aktive Treiberbindung (Anbieter/INF/Version, z. B. aus `snapscan-system-check.exe`):
- SnapScan-Version: `0.1.0-alpha.1` (UNSIGNED)
- Build/Installationsweg (Release-ZIP, Setup, Quellbuild):

## Fehlerbeschreibung

Was ist passiert? Was wurde erwartet?

## Schritte zur Reproduktion

1.
2.
3.

## Diagnosebericht

Bitte `release\`-Bericht von `snapscan-system-check.exe --report <datei>` anhängen
(keine Firmware, keine Zertifikate/Passwörter und keine persönlichen Daten
veröffentlichen). Bei Installer-/Skriptfehlern die Result-Datei
(`OVERALL|...`/`COMPONENT|...`) beilegen.

## Hinweise

- Unsignierte WIA-Installation auf unverändertem Windows 11: bekannte
  Signaturblockade (siehe `KNOWN_ISSUES.md`), kein Fehler des Installers.
- Keine Tests/Ergebnisse behaupten, die nicht tatsächlich ausgeführt wurden.
