# Hardwaretest-Protokoll (Etappen 2–4)

Stand: 2026-12-11 · Gerät: Epson Perfection 2480 Photo, USB `VID_04B8&PID_0121`.
**Mock-Ergebnisse sind keine Hardware-Ergebnisse.** In dieser Datei steht
ausschließlich, was tatsächlich an der Hardware gelaufen ist; „nicht
durchgeführt“ ist ein zulässiges Ergebnis.

## Verbindliche Voraussetzungen (vor jedem Hardwarekommando)

1. **VueScan geschlossen** (Prozess `vuescan.exe` nicht laufend) und kein
   parallel laufender Scan. WIA-Dienste nicht parallel anfragen.
2. Gerät **einschaltet**, USB-Kabel angeschlossen, Windows-Status OK
   (vorher lesend prüfen: `Get-PnpDevice -InstanceId "USB\VID_04B8&PID_0121\*"`).
3. Nur **zustandsneutrale** Kommandos: `--list/--info/--driver/--open`
   (keine Scannerkommandos), danach `--status/--inquiry/--test`
   (`TEST UNIT READY`, `INQUIRY`, `REQUEST SENSE`).
   **Verboten in Etappe 2:** Firmware-Download, `SEND DIAGNOSTIC`,
   `SET WINDOW`/`SCAN`/`READ`, Motor/Lampe/EEPROM-Schreibzugriffe,
   vollständiger Scan, Treiberumbindung (Zadig o. ä.), Änderung an
   Signatur-/Sicherheits-/VueScan-Einstellungen.
4. Logs werden unter `logs/` (neben der EXE) bzw. per `--log` geschrieben
   und im Projekt aufbewahrt (keine Secrets darin).
5. Nach den Tests: Gegenprobe, dass VueScan/Gerät unverändert OK ist
   (lesend; VueScan-Start nur, falls der Benutzer zustimmt).

## Durchzuführende Schritte (Reihenfolge)

```
snapscan-diag.exe --version
snapscan-diag.exe --help
snapscan-diag.exe --list --verbose
snapscan-diag.exe --info --verbose
snapscan-diag.exe --driver
snapscan-diag.exe --open --verbose          (Deskriptoren/Pipes, kein Kommando)
snapscan-diag.exe --status --verbose        (TUR + INQUIRY, HWST/Firmware melden)
snapscan-diag.exe --inquiry --verbose       (Mini- + 120-Byte-INQUIRY)
snapscan-diag.exe --test --verbose          (zustandsneutrale Testfolge)
ctest --test-dir <build> -C <cfg>           (Mock, vor Hardware ausführen)
```

Erwartung (Hypothese, kein Ergebnis): `--open` zeigt USB-Deskriptoren und
Bulk-Pipes über `usbscan.sys`; `--status/--inquiry` liefert entweder
INQUIRY-Daten (ggf. mit `HWST & 0x02` ⇒ Firmware für Etappe 3 nötig) oder
einen dokumentierten Fehler (z. B. Zugriff verweigert, weil VueScan/WIA
offen ist, oder Treiberannahme-Abweichung). Beides ist ein gültiges,
ehrlich zu berichtendes Ergebnis — kein Durchwinken.

**Ergebnis 2026-12-11: Erwartung bestätigt.** Alle Modi Exit 0; INQUIRY
`EPSON Scanner1` Rev. `1.14`, HWST `0x00` (Firmware bereits geladen — aus
früherem VueScan-Lauf im Gerät vorhanden; kein Download in Etappe 2),
139-Byte-INQUIRY gültig (Epson-HCFG `0x01`), Pipes OUT `0x02`/IN `0x81`.
TUR meldete nach Kaltstart Aufwärmen (Sense `0x02/0x04/0x01`, ASI1
16→11→6→1→0 s); `waitReady` wartet dies innerhalb des 30-s-Standards ab.
Einmalig: 120 s bis zum Öffnen nach längerer Idle-Zeit (`logs/hw-test.log`),
danach ~90 ms — nicht reproduziert, Ursache ungeklärt (Idle/Wake vermutet).

Optional zur Fehlersuche (nur mit Freigabe): USBPcap/Wireshark-Mitschnitt
(`C:\Program Files\Wireshark\Wireshark.exe` vorhanden; USBPcap-Treiber
wurde **nicht** installiert) und Vergleich mit den TX/RX-Hexdumps im Log.

## Ergebnisprotokoll (ausfüllen, je Lauf eine Kopie/Abschnitt)

```
Datum/Uhrzeit:
Build (Konfiguration, Commit/Datei-Stand):
Tester:in (Mensch/KI):
Gerät: Epson Perfection 2480 Photo, Instanz-ID:
Treiberbindung vor Test (Service/INF/Version):
VueScan-Prozess vorher/nachher:
Befehl + Exit-Code:
Konsolenausgabe (Kurzform):
Logdatei (logs/...):
INQUIRY-Ergebnis (Vendor/Product/Revision/HWST/Firmware erforderlich):
Beobachtung (Bus/Geräusch/Lampe):
Gerät/VueScan nach Test (Status OK?):
Offene Punkte / nächste Etappe-3-Frage:
```

## Bisherige Hardwareläufe

- **2026-12-11 (Etappe 1, Referenz):** VueScan-Vollscan durch Benutzer
  erfolgreich; PnP-Status OK, Bindung Hamrick-INF → `usbscan.sys`
  (siehe `docs/architecture.md`, `TEST_STATUS.md`).

- **2026-12-11 (Etappe 2, KI, Release x64, `logs/hw*.log` + `logs/hw2-*.log`):**
  ```
  Datum/Uhrzeit:        2026-12-11, 20:55–21:03
  Build:                VS2022 BuildTools/MSVC 19.44, CMake 4.4.4, Debug+Release OK, CTest grün
  Tester:in:            KI (automatisch gebaut und ausgeführt)
  Gerät:                Epson Perfection 2480 Photo, USB\VID_04B8&PID_0121\<Instanz>
  Treiberbindung:       Hamrick oem31.inf (USBScanner) -> usbscan.sys, v1.0.0.199 [Fakt: --driver]
  VueScan vorher/nachher: Prozessanzahl 0 / 0; vuescan.exe vorhanden, unverändert
  Befehle + Exit-Codes: --version 0, --help 0, --list 0, --info 0, --driver 0,
                        --open 0, --status 0, --inquiry 0, --test 0 (PASS)
  INQUIRY-Ergebnis:     vendor=EPSON product=EPSON Scanner1 revision=1.14
                        deviceType=0x06 HWST=0x00 HWMI=0x00 HCFG=0xBD
                        pixelsPerLine=2480 bytesPerLine=2480 lines=3516
                        opticalResolution=2400; Firmware erforderlich: NEIN
                        (HWST-Bit klar; 139-Byte-INQUIRY: Epson-HCFG=0x01)
  Beobachtung:          TUR-Aufwärmen per Sense-Countdown bis ~16 s (Kaltstart);
                        Transaktionen sonst im einstelligen ms-Bereich;
                        einmalig 120 s Open-Verzögerung nach Idle (s. o.)
  Gerät/VueScan nachher: PnP Status OK; VueScan-Datei vorhanden, nicht gestartet/geändert
  Offene Punkte:        Kaltstart mit HWST&0x02 + Firmware-Download = Etappe 3;
                        120-s-Öffnung weiter beobachten
  ```
  **Nicht durchgeführt:** vollständiger Scan, Firmware-Download, USBPcap,
  WIA-Livetest, Hardwaretest mit abgestecktem/falschem Gerät (nur Mock).

## Abgrenzung zu Etappe 3

Etappe 2 beweist Transport + zustandsneutrales Protokoll. Firmware-Upload
(`esfw41.bin`, lokal beschaffen, nie im Repo), `SET WINDOW`/`SCAN`/`READ`
und der erste echte Scan sind **Etappe 3+** und werden hier nicht angestoßen.

## Etappe 3 — Hardwareläufe 2026-12-12 (alle tatsächlich ausgeführt)

Voraussetzungen wie oben (VueScan jeweils geschlossen, Prozesszahl 0;
Gerät exklusiv). Details/Ablauf: `docs/initialization.md`,
`docs/firmware.md`; Logs `logs/hw3-*.log`.

### Test A — Firmware bereits geladen (Exit 0)

`--firmware-info` (64000 B, Payload 57024, SHA-256 Referenz, Referenz-
datei ja), `--firmware-status`, `--initialize`, `--lamp-status`,
`--wait-ready`, `--self-test` und `--upload-firmware` (korrekt **kein**
Upload, `Ready`) alle Exit 0. INQUIRY: `EPSON Scanner1`, Rev. `1.14`,
`HWST=0x00`.

### Test B — Kaltstart mit echtem Upload (Exit 0, verifiziert)

Nach vollständigem Trennzyklus (USB+Power ab, ~30 s, Strom an,
USB zuletzt; erfolgte durch Benutzer bestätigt):

```
Datum/Uhrzeit: 2026-12-12, 18:54
Befehl: --firmware-path firmware\esfw41.bin --upload-firmware --timeout 90000
Exit: 0, Dauer 43105 ms, Zustand Ready, Firmware hochgeladen: ja
Vorher (INQUIRY): EPSON Scanner Rev 0110 HWST=0x02 (Bootloader)
Übertragung: SEND 0x87, 57024/57024 Byte in EINER Bulk-Übertragung,
             Fortschritt 0% → 100% (Log hw3-cold-upload5.log)
Nachher (INQUIRY): EPSON Scanner1 Rev 1.14 HWST=0x00 → verifiziert
```

Zwischenbefunde (ehrlich, Logs `hw3-cold-upload*.log`): Die erste
Chunk-Übertragung (18:00, 8192-Byte-Blöcke) meldete GOOD, lud die
Firmware aber nicht (weiter Bootloader) — daraufhin SANE-konforme
Einzelübertragung + Overlapped-I/O + Reopen-Pfad (D-009). Bootloader-
Fallstricke hardware-bewiesen: TUR hängt das Gerät (nur Trennzyklus
half), EP0-Fetches stallten ~120 s, synchrones BulkRead ohne Timeout.

### Test C — Wiederholte Initialisierung (Exit 0)

Zweimal `--initialize` → je `Ready` (~17–20 ms), kein Re-Upload;
`--self-test` PASS; Etappe-2-Regressionsmodi `--version/--list/
--driver/--test/--status` Exit 0 (`logs/hw3-final-*.log`).
`--firmware-status` danach: `FirmwareLoaded` (`HWST & 0x02` klar);
`--lamp-status`: „bereit (TUR OK)“, `--wait-ready`: bereit.

### Test D — VueScan-Kompatibilität (bestanden, Benutzer)

Benutzer führte nach Etappe-3-Betrieb einen VueScan-Referenzscan aus
und meldete **2026-12-12: „VueScan erfolgreich“**. Nachprüfung durch
KI (lesend): PnP-Status des Geräts OK (`Epson Perfection2480`),
VueScan-Prozess danach nicht laufend. VueScan wurde von KI nicht
gestartet/verändert (keine GUI-Automatisierung, keine Treiberänderung).

### Nicht durchgeführt (Etappe 3)

- **Kein eigener Scan** (`SET WINDOW`/`SCAN`/`READ`) — Etappe 4.
- Kein Hardwaretest mit abgestecktem Gerät (nur Mock); kein WIA-Livetest,
  kein USBPcap-Mitschnitt.

## Etappe 4 — Hardwareläufe 2026-12-12 (alle tatsächlich ausgeführt)

Voraussetzungen wie oben (VueScan geschlossen; Vorlage des Benutzers;
Deckel geschlossen). Ablauf/Protokoll: `docs/scan_sequence.md`.
Alle Scans 300 dpi, Farbe, 8 Bit, Flatbed, Gamma 1.8,
Qualitätskalibrierung + Transferraten-Messung an (Standards).
Ausgabedateien liegen lokal in `output/` (git-ignoriert, s.
`.gitignore`); Logs in `logs/hw4-*.log`.

### Test A — Klein-Scan 50×50 mm (Exit 0, Bild geprüft)

```
Befehl: --scan --dpi 300 --mode colour --width 50 --height 50
        --output output\hw4-testA-50x50.bmp --raw-output output\hw4-testA-raw.bin
        --timeout 90000 --log logs\hw4-testA.log
Exit: 0; Firmware war bereits geladen (Initialisierung 42,4 s inkl. Aufwärmen)
Ergebnis: 592x590 px (Gerätegeometrie; rechnerisch 591 Spalten erwartet),
  1062048/1062048 Byte in 2178 ms (487625 Byte/s), BMP 1047894 Byte,
  Schreiben 10 ms; Rohdaten 1062048 Byte mitgespeichert.
Visuell: Vorlage korrekt, Farben natürlich, keine Kanalstreifen.
Auffälligkeit: Abschluss-Warten meldete Timeout-Warnung (Finishing
  30222 ms inkl. 30-s-Wartegrenze), Scan dennoch Completed; Folgescans
  (Test D) schlossen in ~2,7 s ab.
```

### Test B — Voll-A4 210×297 mm (Exit 0, Bild geprüft)

```
Befehl: --scan --dpi 300 --mode colour --width 210 --height 297
        --output output\hw4-testB-A4.bmp --raw-output output\hw4-testB-raw.bin
        --timeout 120000 --log logs\hw4-testB.log
Exit: 0; 2480x3507 px, 26151600/26151600 Byte in 15283 ms
  (1711156 Byte/s), BMP 26092134 Byte, Schreiben 523 ms,
  Scan gesamt 24780 ms (Empfang dominant).
Visuell: A4-Seite vollständig, Text lesbar und **nicht gespiegelt**,
  natürliche Farben, kein Chroma-Versatz sichtbar.
```

### Test C — VueScan-Vergleich (Benutzer, bestanden)

Gleiche Vorlage, VueScan-Scan durch Benutzer gespeichert als
`output\hw4-testC-vuescan.jpg.jpg` (2599748 Byte,
**2480×3507 px**, Trial-Wasserzeichen). Vergleich mit Test B:
identische Maße, gleiche Orientierung (Textstellung), gleiche
Farbstimmung/das gleiche Motiv; keine signifikanten
Geometrie-/Farbkanalfehler in der eigenen BMP. Exakter
Pixelvergleich ist wegen JPEG + Wasserzeichen auf VueScan-Seite
nicht sinnvoll; es wurde keine Abweichung gefunden, die eine
Untersuchung nötig machte.

### Test D — Drei Folgescans (Exit 0)

`--scan` 50×50 mm dreimal hintereinander (`hw4-testD{1,2,3}.bmp/log`):
je 592×590 px, 1062048 Byte in 2164–2179 ms (≈0,49 MB/s),
Gesamtdauer je 6703–6758 ms, Exit 0. Wiederholbarkeit ohne
Neu-Initialisierung/Re-Upload gegeben.

### Test E — Kaltstart mit Auto-Upload (Exit 0)

Nach vollständigem Trennzyklus durch Benutzer (USB+Strom, ~30 s,
Strom dann USB): INQUIRY Bootloader `EPSON Scanner` Rev. `0110`,
`HWST=0x02` (`logs/hw4-testE-state.log`). Anschließend ein
einziger `--scan`-Lauf (50×50 mm): Firmware-Upload 57024/57024
Byte automatisch, Verifikation `EPSON Scanner1` Rev. `1.14`,
`HWST=0x00`, Scan 592×590 px in 2294 ms (462967 Byte/s),
`output\hw4-testE-cold.bmp`, Exit 0 (`logs/hw4-testE.log`).
Kalibrierung Kaltstart 3195 ms; Abschluss-Wait traf wie in Test A
die 30-s-Grenze (Warnung, Bild vollständig).

### Test F — Kontrollierter Abbruch + Folgescan (bestanden)

Automatische Ctrl-C-Zustellung aus dem Harness erwies sich als
unzuverlässig (Prozess ohne eigene Konsole; mehrere Versuche ohne
Signalwirkung — Zwischenläufe bis „25 % empfangen“ ohne
`RELEASE`-Log, danach war ein Trennzyklus nötig, der zugleich
Test E abdeckte). **Maßgeblicher Lauf durch Benutzer**: echtes
Ctrl+C in PowerShell während `ReceivingImage` (`--scan` A4,
`logs/hw4-testF-user.log`): Zustand `Cancelling → Idle`,
`Cancelled: Scan abgebrochen`, 8868480/26151600 Byte empfangen
(zweiter protokollierter Abbruchlauf: 7678080 Byte), **keine**
BMP-Datei (`hw4-testF-user-abort.bmp` existiert nicht).
Anschließender Scan (`hw4-testF-after.bmp`, 50×50 mm) Exit 0:
592×590 px in 3536 ms (300352 Byte/s warm/kalt gemischt), gesamt
9758 ms. Lehre: `RELEASE` läuft nur, wenn der Prozess das Signal
wirklich erhält und zu Ende laufen kann; abgewürgte Prozesse
(Kill/Pipeline-Abbruch) hinterlassen den Scanner pausiert und
nötigen einen Trennzyklus — für Hardwareläufe nie die Ausgabe
abschneiden (immer in Datei umleiten).

### Test G — Finale VueScan-Kompatibilität (bestanden, Benutzer)

Nach allen eigenen Läufen erzeugte der Benutzer in VueScan eine
erfolgreiche **Vorschau** desselben Blatts („Vorschau OK“).
VueScan/Installation/Treiberbindung unverändert; eigene und
VueScan-Nutzung schließen sich weiterhin gegenseitig aus
(exklusives Gerät, VueScan beim eigenen Scan geschlossen).

### Nicht durchgeführt (Etappe 4, ehrlich)

- 2400 dpi, 16 Bit, TPO/ADF/Transparenz: per Validierung abgelehnt
  (Mock-belegt), **hardware-seitig nicht geprüft**.
- Grau-Scan an Hardware: nur Mock (Farbpfad an Hardware belegt).
- TIFF/PNG/JPEG-Ausgabe, WIA/TWAIN, GUI: nicht implementiert.
- Hardwaretest mit abgestecktem Gerät / USBPcap: nur Mock bzw. gar nicht.
- Pixelgenauer VueScan-Vergleich: nicht durchgeführt (JPEG/Wasserzeichen;
  visueller Vergleich s. Test C).

## Etappe 5 — WIA-Live-Hardwaretests (2026-12-12, nicht durchgeführt)

- **Kein Live-Hardwaretest mit dem WIA-Minidriver ausgeführt**:
  Das Paket (`driver/`) ist unsigniert und wurde nicht installiert
  (D-012, `docs/driver_signing.md`); der WIA-Dienst hat die DLL
  dadurch nie geladen. Mock-/Simulationsnachweise stehen in
  `TEST_STATUS.md` (60 Prüfungen) und sind **keine** Hardware-
  Ergebnisse.
- Vorgesehenes Prüfprotokoll A–G (Erkennung, Baum/Properties,
  eigener Client, Windows-Scanner-App, NAPS2, Stabilität/
  Abbruch/Kaltstart, Rollback + VueScan-Check):
  `docs/wia_application_tests.md`. Erst nach tatsächlich
  ausgeführten Läufen wird hier ein Ergebnis eingetragen.
- Hardwarebasis bleibt der Etappe-4-Nachweis (Tests A–G oben);
  Gerätebindung am 2026-12-12 unverändert Hamrick `oem31.inf`
  (per `driver\validate-driver.ps1` belegt).
