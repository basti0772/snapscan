# image_quality.md — Bildqualität, Kalibrierung, Korrekturen (Etappe 6b)

Stand: 2026-12-14 · Implementierung: `ScanEngine` (Gamma-Download,
`calibrateEpson`), Capability-Tabelle (`ParameterRanges`).

## Grundprinzip: Hardware/Firmware statt Software-Nachkorrektur

Alle Korrekturen laufen **vor** dem Scan über die Geräte-Firmware
(Send-Gamma-Tabellen + SET-WINDOW-Parameter), wie bei SANE. Es gibt
**keine** nachträgliche Software-Bildkorrektur und keine
Doppelkorrektur. Neutralwerte sind **veränderungsfrei**: Default-Gamma
1.8, Helligkeit/Kontrast 0, Threshold 50 %.

## Parameter (Bereiche aus der Capability-Tabelle, SANE-belegt)

| Parameter | Bereich | Wirkung | Umsetzung |
|---|---|---|---|
| Helligkeit | −400…+400 % | Gamma-Kurvenversatz | firmware Gamma-Tabelle (SANE-GAMMA-Formel) |
| Kontrast | −100…+400 % | Gamma-Steigung | firmware Gamma-Tabelle |
| Gamma global | >0…4.0 (Default 1.8) | Exponent | 16-Bit-Tabelle (`buildGammaTable16Bytes`) |
| Gamma je Kanal (R/G/B) | >0…4.0 | je Kanal-Exponent | getrennte Kanal-Tabellen; Validierung gegen Tabelle |
| Threshold | 0…100 % (Default 50) | Lineart-Schwelle | SET-WINDOW-Byte `255·%/100` (trunciert, SANE-konform); nur Lineart wirksam, Byte wird wie bei SANE immer gesendet |

Gamma-DTCQs: 8 Bit Gray/Red/Green/Blue14 = `0x95/0x96/0x97/0x98`;
16 Bit `*_14_16BIT` = `0xA5/0xA6/0xA7/0xA8` (SANE `snapscan.h`).
Die Engine wählt die DTCQs nach effektiver Gerätetiefe
(`docs/color_modes.md`) und lädt alle vier Tabellen (Grey + R/G/B).
Ungültige Kombinationen (z. B. Kanal-Gamma außerhalb, Threshold
außerhalb, Halftone) werden **abgelehnt**, nicht ersetzt (Mock-geprüft).

## Kalibrierung je Scan

Pro Scan läuft die Epson-Kalibrierung (48 Zeilen) mit der effektiven
Tiefe: 16-Bit-Modus liest 2 Byte je Bin (LE low,high), Binsumme /48 und
/64 wie SANE `calibrate_epson`, Rücksendung als 8-Bit-Differenzen.
Damit werden Weiß-/Dunkelreferenz, Shading und Verstärkung/Offset je
Modus/Tiefe frisch vom Gerät übernommen — **keine** Pauschalkorrektur
ohne Nachweis und keine Wiederverwendung über inkompatible Parameter
hinweg (Kalibrierung ist Teil jedes Scanablaufs, Phasen im Diag/Test
sichtbar: `Calibrating` vor `ScanStarting`).

## Geprüft / nicht geprüft (ehrlich)

- **Mock-geprüft:** Gamma16-Tabellenwerte, DTCQ-Auswahl 8/16 Bit,
  Kanal-Gamma, Threshold-Byte, Kalibrierung 16-Bit-Bins, Validierung
  aller Grenzen (191 Engine-Prüfungen gesamt).
- **Hardware-geprüft (Etappe 6):** vollständige Scans in den Modi
  RGB24/RGB48/Grey8/Grey16/BW1 mit Neutralparametern — Transfer,
  Geometrie-Abgleich gegen Geräte-INQUIRY und BMP-Köpfe belegt
  (`docs/resolution_test_matrix.md`).
- **Isoliert hardware-geprüft (2026-12-15, nachgeholt):** Diag-Scans
  100×100 mm/300 dpi, gleiche Vorlage im Glas, alle Exit 0,
  Pixelstatistik in `TEST_STATUS.md` (Etappe 6): Helligkeit −100
  klar dunkler, Gamma 1.0/2.6 wirkrichtig, Lineart-Schwelle
  monoton invertiert (Schwarzanteil 86,5 % → 60,0 % bei
  T20 → T80); Helligkeit +100 durch Lauf-zu-Lauf-Streuung
  nicht isoliert belegbar.
- **Nicht geprüft:** RGB-Versatz/Streifen/Orientierung/
  Geometrie-Verzerrung mit definierter Testvorlage
  (Millimeterpapier/Grauverlauf) — die Scans der Etappe 6
  liefen ohne definierte Testvorlage (Deckel/weiße Fläche bzw.
  Flugblatt), ihr Nachweis ist Protokoll/Vollständigkeit,
  **kein** geometrisches Bildqualitätsurteil.
  Ein VueScan-Vergleich mit gleicher Vorlage liegt nur aus Etappe 4
  (300 dpi, visuell deckungsgleich) vor; Neu-Vergleich für die
  Etappe-6-Modi ist **offen** (`docs/vuescan_comparison.md`).

## Aufwärmung

Beobachtet 2026-12-14: erster Scanversuch nach Idle scheiterte mit
„Scanner wurde innerhalb des Timeouts nicht bereit" (30 s); danach
`--status` erfolgreich (Aufwärmphase) und alle Folgescans ohne Befund.
Die Engine wartet die Bereitschaft wie gehabt ab; Empfehlung für
Hardwaretests bleibt `--timeout 120000`.
