# driver/ — SnapScan-WIA-Treiberpaket (Entwurf, unsigniert)

Stand: 2026-12-12 (Etappe 5a/5b). **Kein installierbares Release:**
Das Paket ist unsigniert und wird auf Windows 11 x64 von der
Standardinstallation abgelehnt. Details:
`../docs/driver_installation.md`, `../docs/driver_signing.md`,
`../docs/driver_rollback.md`.

## Inhalt

- `SnapScanWIA.inx` — INF-Vorlage (Class=Image, nur
  `USB\VID_04B8&PID_0121`, `STI.USBSection` → `usbscan.sys`,
  USDClass `{F8C684D3-F81F-4A56-A96C-04C6FD3699E5}`). Provider ist
  ehrlich „SnapScan-Windows“ — **kein** Epson-Treiber.
- `build-driver.ps1` — Staging nach `package\` + CAT (`makecat.exe`);
  optionale Signierung nur mit vorhandenem Zertifikat.
- `validate-driver.ps1` — nur lesende Prüfung + Schau auf die
  aktuelle Bindung.
- `install-driver.ps1` — Admin + `-ConfirmInstall` (zeigt vorher/
  nachher, schreibt Protokoll). **Ohne Freigabe nicht ausführen.**
- `uninstall-driver.ps1` — entfernt den SnapScan-OEM-Treiber.
- `restore-driver.ps1` — wirksamer Rollback auf Hamrick: entfernt
  Geräteinstanz, löscht alle SnapScan-OEM-Pakete aus dem Store und
  installiert die Hamrick-INF (VueScan bleibt unberührt;
  `../docs/driver_rollback.md`).

## Reihenfolge (nach Freigabe/Signierung)

```powershell
powershell -File driver\build-driver.ps1 -Configuration Release
powershell -File driver\validate-driver.ps1
powershell -File driver\install-driver.ps1 -ConfirmInstall   # Admin
build\Release\Release\snapscan-wia-test.exe --list
# Bei Problemen:
powershell -File driver\restore-driver.ps1 -ConfirmRestore   # Admin
```

Die Firmware (`esfw41.bin`) liegt **nicht** im Paket. Der Dienst
erwartet sie unter `%ProgramData%\SnapScan-Windows\Firmware\`
(nur lesend, Administrator stellt sie bereit).
