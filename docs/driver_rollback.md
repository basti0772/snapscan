# Rollback / Deinstallation (Etappe 5)

Stand: 2026-12-14. Der Rollback wurde am **2026-12-13 in Test G**
nach dem unten beschriebenen Ablauf erfolgreich durchgeführt
(D-013): Hamrick-Bindung `oem31.inf` wieder aktiv, VueScan-Testscan
erfolgreich; danach wurde der SnapScan-Treiber (.33–.37) auf diesem
Rechner erneut test-signiert installiert (aktuell **0.1.0.38 /
`oem40.inf`**). Hamrick `oem31.inf` bleibt im Treiberstore.

## Warum einfaches Neuinstallieren der Hamrick-INF nicht genügt

`pnputil /add-driver <Hamrick-INF> /install` allein bindet Hamrick
**nicht** zurück: Unsere SnapScan-INF hat `DriverVer=12/…/2026` und
schlägt die Hamrick-INF (21.08.2006) im Treiber-Ranking. Wirksam ist
nur die nachgewiesene Reihenfolge: Geräteinstanz entfernen →
SnapScan-Pakete aus dem Store löschen → Hamrick installieren →
USB neu enumerieren lassen.

## Zielzustand nach Rollback

- Gerät `USB\VID_04B8&PID_0121` wieder mit Hamrick-Treiber gebunden
  (Provider „Hamrick Software“, Service `usbscan`, `oem31.inf`).
- VueScan unverändert start-/scanfähig (Verifikation durch Nutzer,
  wie in Etappe 4 Test G).
- SnapScan-Treiberpakete aus dem Treiberstore entfernt;
  `%ProgramData%\SnapScan-Windows\Firmware` und `Logs` des Dienstes
  bleiben lokal liegen und dürfen vom Administrator bei Bedarf
  gelöscht werden (Firmwaredatei gehört dem Nutzer, nicht dem
  Treiberpaket).

## Automatischer Ablauf (Admin + Bestätigungs-Schalter)

```powershell
# Ersetzt die Hamrick-Bindung wirksam (zeigt Zustand vorher/nachher):
powershell -File driver\restore-driver.ps1 -ConfirmRestore
```

`restore-driver.ps1` führt in dieser Reihenfolge aus:

1. `pnputil /remove-device <USB\VID_04B8&PID_0121-Instanz>` für jede
   matching Geräteinstanz.
2. `pnputil /delete-driver <oem>.inf /force` für **alle**
   SnapScan-Windows-OEM-Pakete im Store (superseded Pakete inklusive;
   gefunden über Provider „SnapScan-Windows“ in den `oem*.inf`).
3. `pnputil /add-driver C:\Windows\INF\<Hamrick-oem>.inf /install`
   (Hamrick-INF wird im Store gesucht, typisch `oem31.inf`).

Danach erscheint das Gerät ggf. erst nach USB-Neuaufnahme wieder
(ab-/anstecken; bei Hänger vollständiger USB+Power-Zyklus ~30 s,
USB zuletzt). VueScan-Dateien werden in keinem Schritt berührt.

`uninstall-driver.ps1` entfernt nur SnapScan-Pakete aus dem Store
und ist **allein kein vollständiger Rollback**, solange das Gerät
noch mit SnapScan gebunden ist; für den vollständigen Rollback
`restore-driver.ps1` verwenden.

## Manuelle Entsprechung (falls das Skript nicht nutzbar ist)

```powershell
pnputil /enum-drivers                              # SnapScan-OEMs finden
Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*'   # Instanz-ID merken
pnputil /remove-device <Instanz-ID>
pnputil /delete-driver oemXX.inf /force            # für jedes SnapScan-OEM
pnputil /add-driver C:\Windows\INF\oem31.inf /install   # Hamrick
Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*'    # erst nach USB neu ggf. sichtbar
```

Exakte OEM-Nummern aus der Ausgabe übernehmen; nur Pakete mit
Provider „SnapScan-Windows“ löschen, **nicht** Hamrick `oem31.inf`.

## Verifikation nach dem Rollback

1. `driver\validate-driver.ps1` ausführen: Bindung muss wieder
   Hamrick/`oem31.inf` zeigen.
2. VueScan starten und einen Testscan (Vorschau oder Kleinbild)
   ausführen — Nutzerbestätigung wie Etappe 4.
3. `snapscan-diag.exe --list` (Etappe-2-Transport) muss das Gerät
   weiterhin finden.

## Was das Rollback tut und nicht tut

- **Tut:** Geräteinstanz entfernen (wird bei USB-Neuaufnahme neu
  erstellt), SnapScan-OEM-Pakete aus dem Store löschen, Hamrick-INF
  stagen/installieren.
- **Nicht:** VueScan-Programmdateien verändern/entfernen,
  Nutzerdateien (Logs/Firmware unter ProgramData) löschen,
  Sicherheitseinstellungen ändern.
- Es entfernt den SnapScan-CLSID nicht aus der Registry, falls
  Reste blieben — die Deinstallation über den Treiberstore räumt
  die INF-Registrierung mit ab; allfällige Reste wären per
  `regsvr32`-Äquivalent manuell zu prüfen (nicht Teil der Skripte).
