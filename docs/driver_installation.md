# Treiberinstallation (Etappe 5)

Stand: 2026-12-12. **Keine Installation wurde ausgeführt.** Das Paket
ist unsigniert; auf Windows 11 x64 wird die Installation ohne gültige
Signatur abgelehnt (`driver_signing.md`). Die folgenden Schritte sind
das vorgesehene, freigabe-pflichtige Verfahren — kein Automatismus.
Skripte laufen niemals von selbst und verlangen explizite
Bestätigungs-Schalter.

## Paketinhalt (`driver/`)

| Datei | Inhalt |
|---|---|
| `SnapScanWIA.inx` | INF-Vorlage: Class=Image (`{6BDD1FC6-810F-11D0-BEC7-08002BE2092F}`), Hardware-ID `USB\VID_04B8&PID_0121`, `Include=sti.inf`/`STI.USBSection` (→ `usbscan.sys`), eigener USDClass-CLSID `{F8C684D3-F81F-4A56-A96C-04C6FD3699E5}`, `CatalogFile=SnapScanWIA.cat`. Ehrlicher Provider: „SnapScan-Windows“ — wird **nicht** als Epson-Treiber ausgegeben. |
| `build-driver.ps1` | Staging nach `driver\package\` (DLL + INF), CAT per `makecat.exe` (SDK), optional Signierung mit **vorhandenem** Zertifikat. Erstellt nie Zertifikate, ändert keine Sicherheitseinstellungen. |
| `validate-driver.ps1` | Nur lesend: Paketdateien, INF-Pflichtinhalte, DLL-Exporte, CAT-Signaturstatus, aktuelle PnP-Bindung. |
| `install-driver.ps1` | Admin + `-ConfirmInstall`: zeigt Bindung vorher/nachher, schreibt Protokoll nach `driver\logs\install-<Zeit>.txt`, dann `pnputil /add-driver /install`. |
| `uninstall-driver.ps1` | Admin + `-ConfirmUninstall`: entfernt den SnapScan-OEM-Treiber aus dem Store. |
| `restore-driver.ps1` | Admin + `-ConfirmRestore`: wirksamer Rollback — entfernt die Geräteinstanz, löscht alle SnapScan-Windows-OEM-Pakete aus dem Store und installiert danach die vorhandene Hamrick-INF (`oem*.inf` mit `VID_04B8&PID_0121`); reines `/add-driver /install` genügt wegen des DriverVer-Datums-Rankings nicht (s. `driver_rollback.md`) — VueScan-Installation bleibt unberührt. |

## Voraussetzungen vor einer Installation

1. **Benutzerfreigabe** für Installation/Umbindung (keine stillschweigende
   Änderung der aktuellen Hamrick/`usbscan.sys`-Bindung).
2. Gültige Treibersignatur (WHQL/Attestation) — oder bewusste
   Entwicklungs-Entscheidung mit dokumentierten Folgen
   (`driver_signing.md`). **Kein** Deaktivieren von Secure Boot,
   Testmodus oder Speicherintegrität durch dieses Projekt.
3. Firmware als Administrator nach
   `%ProgramData%\SnapScan-Windows\Firmware\esfw41.bin` kopiert
   (Datei stammt aus der lokalen, bereits validierten Ablage;
   sie wird nie mitgeliefert).
4. VueScan geschlossen; Scanner eingeschaltet und per USB verbunden.

## Verfahren (nach Freigabe/Signierung)

```powershell
# 1) Bibliotheken/DLL bauen (README.md), dann Paket stagen:
powershell -File driver\build-driver.ps1 -Configuration Release
# 2) Nur lesend pruefen (inkl. aktueller Bindung):
powershell -File driver\validate-driver.ps1
# 3) Als Administrator, erst nach Anzeige der Vorher-Bindung:
powershell -File driver\install-driver.ps1 -ConfirmInstall
# 4) Verifikation (siehe wia_application_tests.md A-C):
build\Release\Release\snapscan-wia-test.exe --list
build\Release\Release\snapscan-wia-test.exe --info
build\Release\Release\snapscan-wia-test.exe --scan --output output\wia-test.bmp
# 5) Bei Problemen: Rueckfall
powershell -File driver\restore-driver.ps1 -ConfirmRestore
```

## Was die Installation ändert (und was nicht)

- Ändert: PnP-Bindung von `USB\VID_04B8&PID_0121` auf die
  SnapScan-INF (gleiche `usbscan.sys`-Basis über `STI.USBSection`),
  Registrierung des eigenen CLSID, Kopie der DLL in den
  Treiberstore (`%13%`).
- Ändert **nicht**: VueScan-Programmdateien, Hamrick-INF im Store,
  Windows-Sicherheitseinstellungen, Firmwaredateien, Dienstkonto.
- Die DLL wird vom WIA-Dienst geladen; Scans laufen in-process über
  die Etappe-4-Engine. `snapscan-diag.exe` wird nie als Subprozess
  gestartet.

## Aktueller Zustand (ehrlich)

- Staging gebaut und validiert (2026-12-12): INF/DLL/CAT vorhanden,
  DLL-Exporte geprüft, CAT **unsigniert** → Installation auf diesem
  System würde von Windows abgelehnt.
- Gerätebindung unverändert Hamrick `oem31.inf` (per
  `validate-driver.ps1` belegt).
- Installer/Deinstaller sind geschrieben, aber ohne Freigabe und
  Signatur **nicht ausgeführt**.
