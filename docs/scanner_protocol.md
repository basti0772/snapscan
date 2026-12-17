# SnapScan-Protokoll (Epson Perfection 2480 Photo) — Etappen 2–4

Stand: 2026-12-12 · Bibliothek: `SnapScanProtocol` (`src/protocol/SnapScanProtocol.cpp`),
Schnittstelle: `include/snapscan/protocol.h`. Transportunabhängig (nur
`IScannerTransport`), daher vollständig mit Mock-Transport testbar.

## Herkunft und Lizenz (verbindlich zu beachten)

Die Kommandostruktur ist **nicht geraten**, sondern aus dem SANE-Backend
**snapscan** abgeleitet (GPL-2.0-or-later, mit SANE-Sonderklausel für
ausführbare Programme):

| SANE-Datei (sane-backends, master) | Übernommene Logik |
|---|---|
| `backend/snapscan-scsi.c` (`mini_inquiry`, `inquiry`, `test_unit_ready`, `wait_scanner_ready`, `sense_handler`; Commit `bfa69c26`, 2022-03-08) | Kommando-Bytes, Inquiry-Offsets, HWST-Auswertung, Sense-Auswertung |
| `backend/snapscan-usb.c` (`usb_cmd`, `usb_read_status`, `usb_cmdlen`) | Transaktionsrahmen: Kommando schreiben → 8-Byte-Status → ggf. Daten → Abschlussstatus |
| `backend/snapscan-usb.h` | `STATUS_MASK=0x3e`, `GOOD=0x00`, `CHECK_CONDITION=0x01`, `BUSY=0x04`, `TRANSACTION_WRITE=0xf8`, `TRANSACTION_READ=0xf9`, `TRANSACTION_COMPLETED=0xfb` |
| `backend/snapscan.h` | `USB_PRODUCT_PERFECTION2480=0x0121` (USB `04B8:0121`), Modell-/Firmware-Zuordnung (`esfw41.bin`) |

Konsequenz: Code, der diese Logik wörtlich/portiert enthält, unterliegt der
GPL-2.0-or-later. **Vor jeder Veröffentlichung/GitHub-Einstellung ist die
Lizenzfrage (O-007) zu klären** — Etappe 2 enthält keine Veröffentlichung.
Die Firmware `esfw41.bin` ist nicht redistribuierbar; sie wird seit
Etappe 3 nur lokal, validiert und nur ins flüchtige RAM übertragen
(`docs/firmware.md`), nie eingecheckt oder verteilt.

## Transaktionsrahmen (USB)

Für jedes Kommando gilt (wie `usb_cmd` in SANE):

1. Kommando-Bytes per Bulk-OUT schreiben (6 Byte bei
   `TEST UNIT READY`/`INQUIRY`/`REQUEST SENSE`; **10-Byte-Kommandos**
   (`RESERVE`/`RELEASE UNIT`, `SET WINDOW`, `SCAN`, `READ`, `SEND`)
   seit Etappe 3 (Firmware) bzw. Etappe 4 (Scan) mit Nutzlast bzw.
   Antwortblock im selben Rahmen — Details `docs/scan_sequence.md`).
2. 8-Byte-Statusblock per Bulk-IN lesen: Byte 0 = Transaktionsstatus
   (`0xf8`/`0xf9`/`0xfb`), Byte 1 Bits `0x3e >> 1` = SCSI-Status
   (`0x00` GOOD, `0x01` CHECK CONDITION, `0x04` BUSY).
3. Nur wenn der Scanner es erwartet: Nutzlast schreiben (`0xf8`) bzw.
   Antwortdaten lesen (`0xf9`, bei uns schrittweise bis zur erwarteten
   Länge — `usbscan.sys` darf kurze Reads liefern), danach erneut Status.
4. Abschluss: letzter Transaktionsstatus muss `0xfb` (COMPLETED) sein,
   sonst `InvalidResponse`.
5. Bei CHECK CONDITION wird — wie in SANE (`usb_read_status` →
   `usb_request_sense`) — **verschachtelt** ein `REQUEST SENSE` ausgeführt
   und ausgewertet; bei `REQUEST SENSE` selbst wird nicht rekursiv
   abgebrochen. Sense-Key `0x02` (Not ready, typisch Aufwärmen mit
   ASC/ASCQ `0x04/0x01`, Byte 18 = Restsekunden) wird als `Busy` gemeldet,
   Hardware-Fehler-Sense (`0x04`/`0x05`/`0x0b`) als `CheckCondition`/
   `ScannerError` mit Sense-Angaben in der Fehlermeldung.

Strikter als SANE: Ein Sense-Block ohne Bit 7 in Byte 0 oder mit <20 Byte
gilt bei uns als ungültig (`InvalidResponse`); SANE ignoriert ihn im
`sense_handler` (`return GOOD`). Diese Abweichung ist dokumentiert und in
Mocks getestet.

## In Etappe 2 implementierte, zustandsneutrale Kommandos

| Kommando | Opcode | Sendepfad | Zweck / Auswertung |
|---|---|---|---|
| `TEST UNIT READY` | `0x00` | 6 Byte `00 00 00 00 00 00`, kein Datenblock | Bereitschaft; Abschluss-Status `0xfb` erwartet. `waitReady()` pollt bis zum Gesamt-Timeout (Standard 30 s) und wartet die Sense-Wartezeit (Byte 18) voll ab — Hardwaretest 2026-12-11: Countdown 16→11→6→1→0 s nach Kaltstart (`logs/hw-status-long.log`). |
| `INQUIRY` (mini) | `0x12` | 6 Byte, Allokation 36 | Hersteller (Bytes 8–14), Modell (16–31), wie SANE `mini_inquiry`. |
| `INQUIRY` | `0x12` | 6 Byte, Allokation 36–139 (Diag: 120, dann 139 falls Firmware geladen) | Wie SANE `inquiry` (120 Byte vor Firmware; 139-Byte-**Lese**anfrage bei bereits geladener Firmware ist umgesetzt — der Firmware-**Download** bleibt Etappe 3). Parser: Vendor 8/7, Produkt 16/16, Revision 32/4, HCFG 37, **HWST 40**, HWMI 41, Pixels/Byte-per-Line 42/44 (MSB 132 bei 2480), Lines 46, opt. Auflösung 48, Epson-HCFG 138 (nur 139-Byte-Antwort). Hardwaretest 2026-12-11: HWST `0x00`, Epson-HCFG `0x01`. |
| `REQUEST SENSE` | `0x03` | 6 Byte, Allokation 20 | Nur als verschachtelte Fehlerauswertung und auf expliziten `--test`-Schritt. Felder: Key (Byte 2, Low-Nibble), ASC 12, ASCQ 13, ASI1 18, ASI2 19. |

**Firmware-Status:** `HWST & 0x02` gesetzt ⇒ Firmware muss geladen werden
(SANE: `pss->hwst & 0x02` → `download_firmware`). `firmwareLoaded` wird
für den USB-Pfad als „`!(HWST & 0x02)`“ gemeldet (SANE-Definition).
Upload nur mit expliziter Freigabe und validierter Referenzdatei
(`docs/firmware.md`): 10-Byte-`SEND 0x2A`, Byte 2 `0x87`, Länge
Bytes 6–8 BE, Payload in **einer** Bulk-Übertragung, Abschlussstatus
mit 2-s-Timeout (fehlender Status wird erst durch die nachfolgende
TUR/INQUIRY-Verifikation akzeptiert). Hardwareverifikation
2026-12-12 18:54: `EPSON Scanner1`, Rev. `1.14`, `HWST=0x00`.

**Ablauf an der Hardware** (vgl. SANE-`snapscan.c` open):
SANE: `waitReady` → (SANE: `send_diagnostic`, USB = No-op) → `inquiry(120)` →
ggf. Firmware-Download → `waitReady` → `miniInquiry` → `inquiry(139)`.
**Abweichung Etappe 3 (hardware-begründet, D-009):** INQUIRY-first statt
TUR-first, weil TUR an den Bootloader hängt; Details und Reihenfolge:
`docs/initialization.md`. Unser zustandsneutrales `--test` (Etappe 2)
bleibt unverändert und meldet HWST ehrlich.

## In Etappe 4 implementierte Scan-Kommandos

Sequenz und Deskriptor-Details: `docs/scan_sequence.md`; hier die
Protokolloberfläche (`SnapScanProtocol`, alle über den
Transaktionsrahmen oben):

| Kommando | Opcode | Zweck / Auswertung |
|---|---|---|
| `RESERVE UNIT` / `RELEASE UNIT` | `0x16` / `0x17` | Gerät für den Scan reservieren bzw. am Ende (auch im Abbruchpfad, best effort) freigeben |
| `SET WINDOW` | `0x24` | 10-Byte-CDB (Transferlänge 56 BE24 Bytes 6–8) + 56-Byte-Fensterdeskriptor (`WindowDescriptor`, Serialisierung `buildSetWindowTransfer()`, SANE `prepare_set_window`); Busy-Retry liegt in der Engine |
| `SCAN` | `0x1B` | Scan nach Fenster/Gamma/Kalibrierung starten |
| `READ` (Bild/Kalibrierung/Transferzeit) | `0x28` | CDB-Byte 2 = Datenart (`0x00` Bild, `0x80` Transferzeit, `0x82` Epson-Kalibrierung weiß, `0x89` Epson-Kalibrierung schwarz/TPO, 8a), Byte 5 (0 Bild / 1 Transferzeit-2480 / 48 bzw. 128 Kalibrierung), BE24-Transfersoll Bytes 6–8; Antwort wird bis zur Soll-Länge vervollständigt |
| `SEND` (Tabellen) | `0x2A` | Byte 2 = DTC (Gamma `0x03`, Kalibrierdaten `0x82`/`0x89`), Byte 5 = Qualifier, BE-Länge Bytes 6–8, dann Payload — gleicher Rahmen wie Firmware-`SEND 0x87` |
| `SET WINDOW`-Operationsmodus | `0x08`-Bit | Transparency: Durchlicht-Lampe (SANE `set_window()`, `SRC_TPO`); Flatbed ohne dieses Bit (Etappe 8a, `docs/transparency_unit.md`) |

**INQUIRY-Erweiterung (Etappe 4):** Chroma-Felder aus Bytes 54/55
sign-magnitude-dekodiert (`greenToRedDiff`/`blueToRedDiff`,
`chromaOffset[3]`, `chromaLines`), Scan-Speed-Feld Byte 51 und
`millisecondsPerLine` (Bytes 51–53 wie SANE); Geometrie maßgeblich
ist die 139-Byte-INQUIRY **nach** `SET WINDOW` (Details
`docs/image_format.md`). Hardwarebeleg 300 dpi: `pixelsPerLine`
592/2480, `bytesPerLine` 1776/7440, Chroma R0/G1/B2.

## Ausdrücklich NICHT implementiert / nicht gesendet

- ~~Firmware-Download (`SEND` 0x2a mit Firmware-Flag)~~ — **seit
  Etappe 3 implementiert** (s. o., `sendFirmware()` mit Fortschritts-/
  Cancel-Callback, nur nach Validierung + Freigabe)
- `SEND DIAGNOSTIC` (0x1d): Selbsttest ist zustandsändernd; SANE-USB-Pfad
  überspringt ihn ebenfalls (`usb_cmd` gibt sofort GOOD zurück)
- `GET DATA BUFFER STATUS` (0x34): nicht verwendet (Mengen aus INQUIRY)
- Halftone-Matrizen-`SEND` (kein Halftone-Modus): Parameter werden
  abgelehnt statt gesendet (s. `docs/scan_engine.md`). Der
  TPO-Schwarzpegel-Kalibrierpass (`READ`/`SEND 0x89`) ist seit
  Etappe 8a implementiert (nur Transparency; Mock-belegt).
- **Kein Motor-, Lampen-, Flash-/EEPROM-Schreibkommando**, keine
  undokumentierten Kommandos; Lampensteuerung bleibt Geräte-intern

Die Längenfunktion `commandLengthForOpcode` kennt diese Opcodes, um
unerwartete/falsche Kommando-Längen als `InvalidArgument` abzulehnen.

## Fehler-Mapping

`ProtocolError` führt: Protokollstatus, Transportstatus, Win32-Code,
Scanner-Statusbyte, Transaktionsstatus, Operation, Meldung (inkl.
Sense-Angaben bei CHECK CONDITION). Transport-Timeout → `Timeout`;
kurze Übertragung/unerwarteter Status → `InvalidResponse`; Gerät getrennt
→ `TransportError` mit `DeviceGone`; nicht geöffnet → `TransportError`
mit `NotOpen`. Geräteprüfung (VID/PID, usbscan-Bindung, Eindeutigkeit)
erfolgt **vor** dem Protokoll im Diag/Transport — die Protokollschicht
sendet nie an ungeprüfte Geräte.

## Testabdeckung (Mock, keine Hardware)

Parser (OK/Firmware-Bit/zu kurz/nicht druckbar/Sense ungültig),
Happy-Paths (TUR, Mini-/Full-INQUIRY), Timeout, Disconnect, Partial
Write/Read, ungültiger Abschlussstatus, CHECK-CONDITION→SENSE→Busy,
BUSY, waitReady-Retry, close→NotOpen (`tests/test_main.cpp`, CTest).
Etappe 3 ergänzt (88 Prüfungen gesamt): Firmware-Validierung
(synthetisch, Längenfeld falsch/fehlt-Referenz), Upload-Erfolg,
unvollständiger Upload, Upload+Reopen nach Transportfehler,
fehlender Firmwaredatei, kein Upload ohne Freigabe, Lampenstatus,
Cancel, wiederholte Initialisierung, Disconnect/Timeout/Busy.
Etappe 4 ergänzt (143 Prüfungen gesamt): `SET WINDOW`-Transferbytes,
`SCAN`/`RESERVE`/`RELEASE`/`READ`-Länge-0/`SEND` über Mock,
vollständige Engine-Sequenzen (Farbe/Grau, Kalibrierung,
Transferraten-Messung, Abbruch, Wiederholung, Fehlerfälle) sowie
planare Verarbeitung und BMP-Erzeugung.
Alle Bytes in Tests sind synthetisch; Hardware-Ergebnisse stehen nur in
`docs/hardware_test.md`/`TEST_STATUS.md`.
