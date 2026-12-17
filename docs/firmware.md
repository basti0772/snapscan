# Firmware (Epson Perfection 2480 Photo) — Etappe 3

Stand: 2026-12-12 · Bibliothek: `SnapScanFirmware`
(`include/snapscan/firmware.h`, `src/firmware/FirmwareManager.cpp`),
Protokoll: `SnapScanProtocol::sendFirmware()` in
`src/protocol/SnapScanProtocol.cpp`.

## Warum überhaupt ein Firmware-Upload?

Der Perfection 2480 enthält nach einem Kaltstart nur seinen **Bootloader**
(`EPSON Scanner`, Rev. `0110`, `HWST & 0x02` gesetzt). Die eigentliche
Betriebs-Firmware liegt im **flüchtigen RAM** und geht beim Ausschalten
verloren. Sie wird bei Bedarf per `SEND`-Kommando in den RAM geladen —
genau wie VueScan und der SANE-snapscan-Treiber. Nach dem Laden meldet
das Gerät `EPSON Scanner1`, Rev. `1.14`, `HWST=0x00`.

**Niemals** wird in Flash/EEPROM oder sonstigen persistenten Speicher
geschrieben; nach dem Ausschalten ist die Firmware wieder weg.

## Firmware von Epson

Setup sucht lokal nach einer passenden Datei. Falls keine vorhanden ist, in Schritt 7 **Von Epson laden** wählen und die [Epson-Bedingungen](https://epson.com/SoftwareLicenseAgreement) prüfen. Nach Zustimmung lädt Setup [epson12204.exe](https://ftp.epson.com/drivers/epson12204.exe) herunter und entpackt nur ModUsd.cab und daraus Esfw41.bin mit Windows tar.exe. Das Epson-Programm wird nie gestartet. Nach SHA-256-Prüfung die Installation mit Firmwareverwaltung abschließen. Für die portable Version steht scripts/get-epson-firmware.ps1 mit -Destination und -AcceptEpsonLicense oder -Package zur Verfügung.

Die Version vom 28.10.2004 (64.000 Byte, 56.993 Byte Nutzdaten, SHA-256 `fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9`) ist **noch nicht am Gerät getestet**. Die bisherige, am Gerät getestete Revision vom 02.04.2004 bleibt gültig. Firmware ist nicht im Release enthalten.

## Die lokale Datei `esfw41.bin`

- Original-Epson-Firmware für den Perfection 2480, **lokal beschafft**,
  unverändert, **nicht redistribuierbar** — `.gitignore` schließt `*.bin`
  aus; die Datei wird nie eingecheckt und nie verteilt.
- Lokaler Ablageort im Projekt: `firmware\esfw41.bin` (git-ignoriert).
- Referenzwerte (Validierung, in `firmware.h` als Konstanten):

  | Eigenschaft | Wert |
  |---|---|
  | Dateigröße | 64000 Byte |
  | Payloadlänge | 57024 Byte (LE16 im Info-Block bei Dateigröße−0x64, Offset 63900: `C0 DE`) |
  | SHA-256 (gesamt, klein) | `983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01` |

- Suche (`FirmwareManager::findFirmware`): expliziter Pfad
  (`--firmware-path`) → `SNAPSCAN_FIRMWARE` → Suchverzeichnisse →
  `firmware\` → Arbeitsverzeichnis → `%ProgramFiles%\Epson`,
  `%ProgramFiles%\VueScan`. Ein explizit angegebener, fehlender Pfad wird
  **nicht** still durch einen anderen ersetzt.

## Validierung vor jedem Upload

`FirmwareManager` prüft (eigene SHA-256-Implementierung, keine externe
Abhängigkeit):

1. Datei vorhanden und lesbar;
2. Größe plausibel, Payloadlänge aus dem Epson-Info-Block ≠ 0 und
   ≤ Dateigröße;
3. SHA-256 über die gesamte Datei;
4. **Referenzgleichheit mit einer der beiden Revisionen** (Größe + Payloadlänge + SHA-256) — für echte
   Hardware-Uploads verbindlich (`requireFirmwareReferenceMatch`, im Diag
   Standard). Strukturell gültig ≠ freigegeben: Eine abweichende Datei
   wird als `ReferenceMismatch` abgelehnt.
5. Nur für Mock-Tests synthetischer Dateien ist die Referenzprüfung
   abschaltbar (`requireReferenceMatch=false` im Testkontext).

Die Payload sind die ersten 57024 Byte der Datei, unverändert.

## Übertragungsprotokoll (SANE-konform)

Quelle: SANE-snapscan `download_firmware()` (`snapscan-scsi.c`) und
`usb_cmd()` (`snapscan-usb.c`):

1. **Kommando:** 10-Byte-`SEND` (Opcode `0x2A`), Byte 2 = `0x87`,
   Bytes 6–8 = Payloadlänge **big-endian** (24 Bit).
   Konkret gesendet: `2A 00 87 00 00 00 00 DE C0 00`.
2. **Statusblock** (8 Byte) nach dem Kommando lesen
   (Transaktionsstatus `0xF8` = WRITE erwartet).
3. **Payload in EINER Bulk-Übertragung** wie SANE `usb_write()`
   (ein Schreibvorgang der gesamten Länge), nicht in 8192-Byte-Chunks.
   Fortschritt/Abbruch sind nur vor/nach der Übertragung möglich
   (Übertragung dauert < 1 s).
4. **Abschlussstatus** lesen (2-s-Timeout wie SANE); fehlt er, wird das
   zunächst akzeptiert (`firmwareResponseMissing`), die Verifikation
   erfolgt danach zwingend über `TEST UNIT READY` + INQUIRY.
   Guter Abschlussstatus: `0xFB` (COMPLETED/GOOD).

### Hardware-Befund zur Chunk-Frage (2026-12-12)

- **18:00 (Chunk-Version, 8192 Byte):** Alle 57024 Byte übertragen,
  Abschlussstatus `FB 00…` (GOOD) empfangen — danach meldete das Gerät
  aber weiterhin Bootloader/`HWST=0x02` (Prüfung 18:18, Logs
  `hw3-cold-upload4.log`, `hw3-after-upload-status.log`). Die übertragene
  Firmware startete offenbar nicht.
- **18:54 (Einzelübertragung wie SANE):** Nach vollständigem
  Trennzyklus (USB+Power, ~30 s, USB zuletzt) verifiziert geladen:
  `EPSON Scanner1`, Rev. `1.14`, `HWST=0x00`, Zustand `Ready`
  (Log `logs/hw3-cold-upload5.log`, Dauer 43,1 s inkl. Bereitschafts-
  Polling nach dem Neustart).

Korrelation ist kein Beweis für die alleinige Ursache, aber die
Einzelübertragung ist die SANE-referierte Form und hardware-seitig
verifiziert erfolgreich; die Chunk-Variante wurde verworfen.

## Sicherheit / Freigabe

- Upload nur mit ausdrücklicher Freigabe: Diag-Modi `--upload-firmware`
  bzw. `--initialize` (explizit aufgerufen); `--self-test` lädt **nicht**
  ohne `--upload-firmware`. Intern: `allowFirmwareUpload`.
- Kein experimentelles Wiederholen bei unklarer Protokollsemantik;
  vor dem Upload wird die Datei vollständig validiert (s. o.).
- Geloggt werden Dateiname, Größe, SHA-256, übertragene Bytes/Fortschritt
  und Statusantworten — nicht die Firmware als Ganzes (die
  Transport-Hexdumps der IO-Schicht zeigen Payload-Ausschnitte).
- VueScan-Referenzinstallation und Treiberbindung bleiben unverändert;
  VueScan muss während des Uploads geschlossen sein (exklusiver Zugriff).
