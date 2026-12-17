# TWAIN-Installation (Etappe 7c)

Stand: 2026-12-14. Die `.ds`-Dateien sind Benutzermodus-DLLs mit
Sondernamen; ihre Installation kopiert sie in die TWAIN-Ordner des DSM.
Das erfordert Administratorrechte (UAC). **Die Erstinstallation wurde
2026-12-14 mit ausdrücklicher Zustimmung ausgeführt** (beide `.ds`
installiert, `validate-twain.ps1` OK). Die korrigierte
Vorschau-Paletten-Fix-`.ds` wurde am 2026-12-14 um 20:16
nachinstalliert (vorherige Version als `.bak-20261214-201630`
gesichert; SHA-256-Staging==Installation damals belegt,
`validate-twain.ps1` OK). Am selben Abend wurde ein zweiter
UI-Befund behoben (Async-Ergebnis im UI-Timer nicht eingesammelt,
`collectFinishedScanIfDone`); die neu gebaute `.ds` wurde am
2026-12-14 um 20:54 nachinstalliert (vorherige Version als
`.bak-20261214-205448` gesichert) und der UI-Scan-Nachweis danach
bestanden (simuliert; `validate-twain.ps1` OK, SHA-256
Staging==Installation).

## Artefakte

| Datei | Architektur | Maschine |
|---|---|---|
| `SnapScanTWAIN32.ds` | x86 | `14C` |
| `SnapScanTWAIN64.ds` | x64 | `8664` |
| `snapscan-twain-test32.exe` | x86-Testclient | — |
| `snapscan-twain-test64.exe` | x64-Testclient | — |

Build (beide Architekturen aus einer Quellbasis, installiert nichts):

```powershell
powershell -File scripts\build-twain.ps1                # Release
powershell -File scripts\build-twain.ps1 -Configuration Debug -RunTests
```

Ergebnis: `output\twain\<Configuration>\` (git-ignoriert). Die Skripte
prüfen Exporte (`DS_Entry`) und Maschinen-IDs der gebauten Dateien
(`scripts\validate-twain.ps1`).

## Installation (Admin, explizite Bestätigung)

```powershell
# PowerShell als Administrator:
powershell -File scripts\install-twain.ps1 -ConfirmInstall
```

Kopiert (vorhandene SnapScan-Dateien werden vorher als
`.bak-<Zeitstempel>` gesichert):

```
output\twain\Release\SnapScanTWAIN32.ds → %SystemRoot%\twain_32\SnapScan\
output\twain\Release\SnapScanTWAIN64.ds → %SystemRoot%\twain_64\SnapScan\
```

- **Unangetastet bleiben durch `install-twain.ps1`:** die DSM-Dateien
  `twain_32.dll`/`twain_64.dll` und alle fremden Datenquellen
  (z. B. `wiatwain.ds`, `VueScan.ds`). Dieses Skript überschreibt
  niemals DSM-Dateien; dafür gibt es das getrennte
  `scripts\install-dsm64.ps1` (s. u.).
- Keine Änderung an Secure Boot, Testmodus, Speicherintegrität,
  BitLocker, Treibersignaturprüfung oder Zertifikatsspeichern.
  Die `.ds` ist eine normale Benutzermodus-DLL (kein Kernel-Treiber) —
  sie braucht **keine** Signatur. (Das WIA-Paket bleibt davon getrennt
  test-signiert, D-013; Produktionssignierung O-006 betrifft nur WIA.)

## 64-Bit-DSM (Systemzustand auf diesem Rechner)

- Vorhanden: `C:\Windows\twain_32.dll` (32-Bit-DSM, v1.7.1.3),
  `C:\Windows\twain_32\wiatwain.ds`, `VueScan.ds` (64-Bit in `twain_64\`).
- **Installiert am 2026-12-14:** offizieller TWAIN-DSM **Release 2.4.3**
  als `C:\WINDOWS\System32\twain_64.dll` (Dateiversion 2.4.3.0,
  203.120 B, SHA-256
  `F01F4ABB051C38DDDA4169F93E0878FD00D57FB3D95F472B497208D08BD0C783`).
  Windows liefert kein `twain_64.dll` mit; ohne diese Datei können
  64-Bit-Apps keine TWAIN-Quelle öffnen. Installation per
  `scripts\install-dsm64.ps1 -ConfirmInstall` (Admin/UAC), Staging
  `output\twain\DSM64\twain_64.dll` aus
  `dsm_020403\windows\64\TWAINDSM.dll`. Eine vorhandene
  Systemdatei würde das Skript als `.bak-<Zeitstempel>` sichern;
  hier fehlte sie vorher. Der 32-Bit-DSM und alle Datenquellen
  blieben unverändert.
- **Nachweis:** `scripts\validate-twain.ps1` meldet den 64-Bit-DSM
  OK (keine Warnung mehr). Ohne gesetzte `SNAPSCAN_DSM_PATH` nutzt
  der x64-Testclient `C:\WINDOWS\System32\twain_64.dll`: `--list`
  Exit 0 (VueScan + SnapScan) und echter x64-Scan (25×25 mm,
  300 dpi) Exit 0, 261.960 B, `CLOSEDSM rc=0`.
  `SNAPSCAN_DSM_PATH` bleibt ein expliziter Test-Override auf eine
  andere DSM-Kopie (z. B. zum A/B-Vergleich), wird aber nicht mehr
  benötigt. Frühere Nachweise gegen einen selbst gebauten DSM aus
  `twain-dsm` (per `SNAPSCAN_DSM_PATH`, ohne Installation) bleiben
  als Entwicklungsnachweis in `TEST_STATUS.md` dokumentiert.
- **Rücknahme (Admin):** `System32\twain_64.dll` löschen oder ein
  vorhandenes `.bak-<Zeitstempel>`-Backup zurückkopieren. Keine
  Änderung an Secure Boot, Testmodus oder Signaturprüfungen.

## Deinstallation

```powershell
# PowerShell als Administrator:
powershell -File scripts\uninstall-twain.ps1 -ConfirmUninstall
```

Löscht nur `SnapScanTWAIN32.ds`/`SnapScanTWAIN64.ds` in den SnapScan-
Unterordnern. DSM-Dateien und Fremdquellen bleiben unverändert.

## Prüfung

```powershell
powershell -File scripts\validate-twain.ps1   # nur lesend
```

Prüft Staging und Installation (Maschine, Export `DS_Entry`,
SHA-256 Staging == Installation) und meldet DSM-Vorhandensein.
Exit ≠ 0 bei FAILs (z. B. „nicht installiert“ — kein Fehler des Builds).

## Firmware

Wie bei WIA: `%ProgramData%\SnapScan-Windows\Firmware` (von einem Admin
bereitgestellte `esfw41.bin`); der normale Scan braucht keine
Adminrechte und lädt die Firmware bei Bedarf aus dem RAM-only-Pfad.
Das Installationspaket enthält **keine** Firmware (nicht
redistribuierbar, s. `docs/licenses.md`).
