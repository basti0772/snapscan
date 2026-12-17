# WIA-Anwendungstests (Etappe 5c)

Stand: 2026-12-15. Die Tests wurden am **2026-12-13 test-signiert**
(Entwicklungsrechner, Benutzer-Freigabe, D-013) tatsächlich
ausgeführt; der WFS-Nachtrag folgte am **2026-12-14 mit 0.1.0.37**,
Paint-Nachtrag und Lebenszyklus-Korrektur am **2026-12-14 mit
0.1.0.38** (zuletzt aktiv `oem40.inf`)
— **nicht** mit einer Produktions-/WHQL-Signierung (O-006 bleibt
offen). Ergebnisse je Test s. Tabelle unten und in
`TEST_STATUS.md` (Abschnitt „Etappe 5 Live“). Dienst-Logs:
`C:\ProgramData\SnapScan-Windows\Logs\wia-2026-12-13.log` und
`wia-2026-12-14.log`.

## Voraussetzungen

- Regulär installierter, signierter SnapScan-WIA-Treiber
  (Bindung per `validate-driver.ps1` sichtbar).
- Firmware unter `%ProgramData%\SnapScan-Windows\Firmware\esfw41.bin`.
- Vorlage bereit, Deckel geschlossen; VueScan **geschlossen**,
  solange nur der neue Treiber getestet wird.
- Werkzeuge: `snapscan-wia-test.exe`, Windows-Scanner-App („Windows
  Faxen und Scannen“ bzw. Scanner-App), NAPS2 (falls vorhanden).

## Tests A–G

| Test | Vorgehen | Erwartetes Ergebnis |
|---|---|---|
| **A Erkennung** | `snapscan-wia-test.exe --list` | Gerät wird als WIA-Gerät gelistet (Hersteller/Beschreibung/ID plausibel, PnP-ID `USB\VID_04B8&PID_0121`). |
| **B Baum/Properties** | `--info` und `--properties`; danach Windows-Scanner-App: Gerät auswählen, Einstellungen öffnen | Root + Flatbed sichtbar; Liste in `wia_properties.md` (dpi-Liste ohne 2400, optisch 2400, 8503×11692 max, BMP-Formate) deckungsgleich; keine ADF/Duplex-Optionen. |
| **C Eigener Client** | `--scan --output output\wia-a.bmp` (50×50 mm), dann A4 `--dpi 300 --width-mm 210 --height-mm 297 --output output\wia-a4.bmp` | BMPs entstehen; Maße/Pixel zum Diag-Scan aus Etappe 4 passend (50 mm ≈ 592 px, A4 2480×3507); Fortschrittsausgabe sichtbar; Exit 0. |
| **D Windows-App** | Scan über die Windows-Scanner-App (300 dpi, Farbe) | Scan gelingt, Bild nicht gespiegelt/kanalvertauscht; App zeigt keine Treiberfehler. |
| **E NAPS2** | Scan über NAPS2 (falls installiert; Profil 300 dpi Farbe) | Wie D; falls NAPS2 nicht vorhanden: „nicht durchgeführt“ eintragen statt streichen. |
| **F Stabilität** | 3 Folgescans; ein Abbruch per `--simulate-cancel-ms 1000` bzw. App-Abbruch; USB abstecken/wieder einstecken; Scanner aus-/einschalten (Kaltstart) | Folgescans Exit 0; Abbruch ohne Erfolgdatei und mit Fehlermeldung; nach Kaltstart lädt der Dienst die Firmware selbst (Log) und scannt wieder. |
| **G Rollback** | `restore-driver.ps1 -ConfirmRestore` (entfernt Geräteinstanz, löscht SnapScan-OEMs, installiert Hamrick), anschließend VueScan-Testsan (Nutzer) | Bindung wieder Hamrick/oem31; VueScan scannt; `snapscan-diag --list` findet das Gerät. |

## Ergebnisse 2026-12-13/14 (test-signierte Installation zuletzt 0.1.0.38, `oem40.inf`)

| Test | Ergebnis |
|---|---|
| **A** | bestanden (`--list`/`--info` Exit 0) |
| **B** | bestanden (Root+Flatbed; Paint-Sequenzen fehlerfrei) |
| **C** | bestanden (50×50 mm 590×590 px; A4 2550×3507 px, Exit 0) |
| **D Paint** | bestanden (Vorschau/Scan/Neustart erfolgreich; unter .38 erneut verifiziert: Vorschau 425×584 + Vollscan 1880×2586 px am 2026-12-14 07:03/07:04). Einschränkung: X-Schließen ohne Scan → Paint-Meldung „es konnte kein Bild vom Gerät übertragen werden“ ohne Treiber-Transfer/-Fehler im Log — als Paint-Abbruchverhalten klassifiziert (.38: Meldung mit behaltenem Baum bei `clients>0` um 01:00 **und** mit sauberem `clients=0`-Zerlegen um 07:04; alle Calls `S_OK`. WFS schließt nach Vorschau fehlerfrei.) |
| **D WFS** | **bestanden (.37, 2026-12-14)** — Vorschau und Vollscans erfolgreich; Ablage `%USERPROFILE%\Documents\Scanned Documents\Bild*.jpg` (WFS legt dort ab, nicht unter `Bilder`). Frühere .31–.36-Fehlerursache: `WIA_IPA_DATATYPE` READ/NONE statt LIST/RANGE (WFS-`GetPropertyAttributes`); .37 definiert `DATATYPE` RW+LIST `{COLOR,GRAYSCALE}` und `WIA_IPA_COMPRESSION` RW+LIST `{NONE}` |
| **E NAPS2** | **bestanden (2026-12-15)** — NAPS2 8.6.1 als portable ZIP (GitHub-Release, SHA-256 `62EDD2B2…27AE`, keine Systeminstallation) in den Temp-Ordner entpackt: `NAPS2.Console.exe --driver wia --listdevices` listet `Epson Perfection2480` (Exit 0); Scan 1×1 Zoll/300 dpi/Farbe Exit 0 (`naps2-wia.jpg`, 1.560 B). TWAIN-Seite desselben Laufs: s. `docs/twain_application_tests.md` (nach `ENDXFER`-Fix bestanden) |
| **F** | bestanden (Folgescans, Abbruch ohne Datei, Kaltstart-Upload; ggf. `CM_PROB_FAILED_START` nach Installzyklen → USB+Power-Zyklus) |
| **G** | bestanden (Hamrick `oem31.inf` wieder gebunden, VueScan-Testscan erfolgreich; danach .33–.38 reinstalliert). Hinweis: Reines Hamrick-`/add-driver /install` genügt wegen des DriverVer-Datums-Rankings nicht; wirksam ist Gerät entfernen → SnapScan-OEMs löschen → Hamrick installieren. `restore-driver.ps1`/`driver_rollback.md` wurden 2026-12-14 auf diesen Ablauf nachgezogen (s. D-013) |

Produktions-Signierung (WHQL/Attestation, O-006) bleibt vor einer
Veröffentlichung/Installation auf fremden Systemen erforderlich.

## Fehlerbilder, auf die zu achten ist

- Gerät fehlt in WIA, ist aber in PnP sichtbar → INF/Bindung oder
  Dienstproblem (Log unter `%ProgramData%\SnapScan-Windows\Logs`).
- `Offline`/`DeviceLocked` → Einhaltung der Exklusivität prüfen
  (VueScan/Diag geschlossen?).
- `FirmwareMissing` → Ablage/Lesbarkeit unter
  `%ProgramData%\SnapScan-Windows\Firmware` prüfen (kein Repo-Pfad).
- Falsche Maße → `XEXTENT`-Übersetzung gegen `wia_properties.md`
  abgleichen; BMP-Kopf mit Diag-Ergebnis vergleichen.

## Protokollierung

Jeder Testlauf vermerkt: Datum, Befehl/App, Exit/Ergebnis, Logpfad,
Bildpfade (lokal, git-ignoriert). Erst danach darf Etappe 5 in
`ROADMAP.md`/`TEST_STATUS.md` auf `GETESTET` gesetzt werden.
