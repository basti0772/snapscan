# Scan-Sequenz Perfection 2480 (Etappe 4)

Stand: 2026-12-12 · Umsetzung: `ScanEngine` (`src/scan/ScanEngine.cpp`)
auf `SnapScanProtocol` (`src/protocol/SnapScanProtocol.cpp`).
Provenienz: SANE-snapscan (GPL-2.0-or-later, s. Lizenzhinweis in
`docs/scanner_protocol.md`). Kein Kommando wurde geraten; nicht
belegte Schritte sind als solche markiert.

## Herkunft (SANE-Dateien/-Funktionen)

| Schritt | SANE-Quelle |
|---|---|
| Gesamtablauf `sane_snapscan_start` | `snapscan.c` (`wait_scanner_ready` → `reserve_unit` → `set_window` → `inquiry` → Gamma → Halftone (no-op ohne Halftone) → `calibrate` → `measure_transfer_rate` → `inquiry` → `scan`) |
| `prepare_set_window` / `set_window` | `snapscan-scsi.c` (Fenster-Deskriptor, Busy-Retry) |
| `inquiry` (Geometrie/Chroma) | `snapscan-scsi.c` (Offsets 42/44/46/48, Chroma 54/55) |
| Gamma-Tabellen | `snapscan.c` `gamma_n()` + `download_gamma_tables` |
| Epson-Kalibrierung | `snapscan-scsi.c` `calibrate_epson` (`docs/calibration.md`) |
| Transferraten-Messung | `snapscan.c` `measure_transfer_rate` |
| `scan`, `scsi_read`, `send` | `snapscan-scsi.c` (READ-Typen, SEND-Rahmen) |
| Planare Daten / Chroma-Routing | `snapscan-sources.c` (RGBRouter) |

## Geräte-intern vs. Host-seitig

Geräte-intern (Firmware): Fenster ausführen, Lampe/Sensor steuern,
Kalibrierzeilen liefern, Scannen, Bilddaten im Ringpuffer
bereitstellen. Host-seitig (diese Engine): Parameterwahl/-prüfung,
Gamma-Tabellen berechnen und laden, Kalibrierdaten auswerten und
als Differenzen zurücksenden, Transferrate messen, Rohdaten in
Chunks lesen, **planare → interleaved RGB-Umwandlung**,
BMP-Schreiben (Diag, nicht Engine/Transport).

## Sequenz

Voraussetzung: Transport offen, Firmware geladen (Initializer
`Ready`), VueScan geschlossen (Gerät exklusiv).

| # | Schritt | Kommando / Daten | Erwartung & Fehlerpfad |
|---|---|---|---|
| 1 | Parameter validieren | — (hostseitig) | Ungültig/nicht unterstützt → Abbruch **vor** jedem Gerätekommando |
| 2 | Vorprobe | `INQUIRY` 120 Byte | Firmware fehlt (`HWST & 0x02`) oder falscher Anbieter → `ScannerNotReady`/Protokollfehler, kein `SCAN` |
| 3 | Aufwärmen abwarten | `TEST UNIT READY` (begrenzt, Sense-Wartezeit) | Timeout → `WarmupTimeout`; kein Endlos-Polling |
| 4 | Reservieren | `RESERVE UNIT` `0x16` | Fehler → Abbruch (danach kein `RELEASE`-Zwang) |
| 5 | Fenster setzen | `SET WINDOW` `0x24`, 10-Byte-CDB + 56-Byte-Payload (Transferlänge 56 BE24 in Bytes 6–8) | `DEVICE BUSY` → begrenztes erneutes Warten + Retry (wie SANE `set_window`); sonst Abbruch |
| 6 | Ist-Geometrie | `INQUIRY` 139 Byte | Maßgeblich für die Host-Seite: `pixelsPerLine` (BE16 @42), `bytesPerLine` (BE16 @44, 2480: + Byte 132 ≪ 16), `lines` (@46), opt. Auflösung (@48) und Chroma (@54/55). Leere Geometrie → `CorruptImageData` |
| 7 | Gamma laden | `SEND` `0x2A`, DTC Gamma `0x03`, Qualifier je Kanal (2480, 14-Bit-Sensor: `0x96`/`0x97`/`0x98`), 16384 Einträge × 1 Byte bei 8-Bit-Scan | Fehler → Abbruch |
| 8 | Kalibrieren (optional, Standard an) | `READ`-Typ `0x82` (48 Zeilen) + `SEND` `0x82` (Differenzen) | `docs/calibration.md`; Busy/Fehlmenge → `CalibrationFailed` |
| 9 | Transferrate messen (optional, Standard an) | `READ`-Typ `0x80` (`TRANSTIME`), 2480: Byte 5 = 1, erwartete Menge `floor(0xFFF0 / bytesPerLine) × bytesPerLine`, danach zwei Reads mit 0 | Nur Messung/Discard; Fehler → Abbruch vor `SCAN` |
| 10 | Nochmals INQUIRY | `INQUIRY` 139 Byte | Geometrie **erneut** maßgeblich (wie SANE vor `scan`) |
| 11 | Scan starten | `SCAN` `0x1B` | Fehler → Abbruch |
| 12 | Bild empfangen | `READ` `0x28`, Typ `0x00`, Byte 5 = 0, BE24-Länge; Chunk = größeres Zeilenvielfaches ≤ 64512 Byte (SANE `phys_buf_sz`-Modell) | Erwartet: `bytesPerLine × (lines + chroma)` Byte. Fehlmenge/Timeout → `IncompleteImage`; falsche Zeilenlänge → `WrongLineLength` |
| 13 | Verarbeitung | — (hostseitig) | Planar → interleaved RGB/Grau mit Chroma-Versatz (`docs/image_format.md`) |
| 14 | Abschluss | `RELEASE UNIT` `0x17` + begrenztes Bereitschafts-Warten | Best effort; Fehler/Abbruch führen nach `Cancelling → Idle` bzw. `Error`, nie zu Teil-Erfolg |

Halftone-Matrizen (SANE nur bei Halftone-Modus) und der zweite
TPO-Kalibrierpass werden in Etappe 4 nicht gesendet; Lineart ist
kein CLI-Modus (nur Colour/Grey).

## `SET WINDOW`-Deskriptor (2480, Flatbed)

56-Byte-Transfer, Deskriptor ab Offset 18 (Längenbyte 48 @16):
Window-ID 0; X-/Y-Auflösung BE16 (+2/+4); TLX/TLY BE32 (+6/+10);
Breite/Länge BE32 (+14/+18) — alle aus mm mit `pos_factor`
1200 (≤1200 dpi) bzw. 2400 (>1200 dpi), Faktor `0.03937`,
Truncation, Breite/Länge ≥ 75; Helligkeit +22 = 128 (konstant,
SANE); Schwelle +23; Kontrast +24 = 128 (konstant); Komposition
+25 (Farbe RGB `0x05`, Grau `0x02`, Lineart `0x00`/`0x01`);
Bits/Pixel +26; Kompression +32 = 0; DebugMode +40 = 2;
Gamma-Nr. +41 = 1 (außer Lineart); OperationMode +42
(2480: `0xC0` — Preview-Bit `0x80` aus, HighQuality-Bit `0x40` an;
TPO wäre `0x08`, wird abgelehnt); Undercolor +43…45 = `0xFF`.

## READ-Rahmung

`READ`/`SEND` nutzen den bestehenden Snapshot-Transaktionsrahmen
(`performCommand`): CDB(10) schreiben → Status `0xF8`/`0xF9` →
Nutzlast → Abschluss `0xFB`; CHECK CONDITION wird verschachtelt per
`REQUEST SENSE` ausgewertet. Leseergebnisse werden bis zur
erwarteten Länge vervollständigt (kurze `usbscan`-Reads sind
normal); ein 0-Byte-Chunk/Timeout im Bildstrom wird als
`IncompleteImage` gemeldet statt endlos zu warten.

## Hardware-Beleg (2026-12-12)

Die Sequenz wurde an der Hardware in dieser Reihenfolge ausgeführt
(Logs `logs/hw4-testA.log` … `hw4-testF-after.log`): Konfiguration
(SET WINDOW + INQUIRY) 31–48 ms, Gamma 18–97 ms, Kalibrierung
≈1,7–2,0 s (Kaltstart 3,2 s), Transferraten-Messung 14–38 ms,
Empfang 50×50 mm ≈2,17 s (1.062.048 Byte), A4 ≈15,28 s
(26.151.600 Byte). Bilder: `output/hw4-testA-50x50.bmp`,
`output/hw4-testB-A4.bmp` (Details: `docs/hardware_test.md`).
Beobachtete Auffälligkeit: In Test A und E schlug das
Abschluss-Warten auf Bereitschaft in den 30-s-Timeout (Warnung),
danach meldete die Engine dennoch `Completed`; alle Folgescans
schlossen in ≈2,7 s ab. Das Ergebnisbild war jeweils vollständig —
als offener Beobachtungspunkt in `PROJECT_STATUS.md` vermerkt.
