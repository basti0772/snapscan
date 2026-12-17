# Kalibrierung Epson Perfection 2480 (Etappe 4; TPO-Pass Etappe 8a)

Stand: 2026-12-12, aktualisiert 2026-12-15 · Umsetzung: `ScanEngine::calibrateEpson()`
(`src/scan/ScanEngine.cpp`). Quelle: SANE `calibrate_epson`
(`snapscan-scsi.c`), aufgerufen aus `sane_snapscan_start`, wenn
Qualitätskalibrierung an ist (SANE-Standard `TRUE`) und das Gerät
ein Epson-USB-Modell ist. Der **erste (Weißpegel-)Pass** wird für
Flatbed ausgeführt; der zweite Pass (Schwarzpegel, `READ`/`SEND`-Typ
`0x89`, 128 Zeilen) läuft seit Etappe 8a **nur bei Transparency**
(Muster: `docs/film_calibration.md`; Mock-belegt, Hardware-Filmscan
ausstehend).

## Ablauf (2480, Flatbed, Qualitätskalibrierung an)

1. Kalibriergeometrie ableiten:
   `pixelsPerLine = actualRes × 17/4` (2480: `actualRes` = 2400 →
   10200 Bildpunkte/Zeile), unabhängig von der Scan-Auflösung.
2. `numBins = pixelsPerLine × 3` bei Farbe (×2 nur ab
   `actualRes` ohne Farbe; Grau bei 300 dpi: ×1). 8-Bit-Scan:
   1 Byte je Bin.
3. **48 Zeilen** lesen: `READ` `0x28`, Typ `0x82`, Byte 5 = 48
   (konstant), BE24-Länge Bytes 6–8. Gelesen wird in Blöcken von
   `loopInc = (pixelsPerLine × 12) / (numBins × bytesPerBin)`
   Zeilen (8-Bit-Farbe: 4 Zeilen/READ = 122400 Byte; Grau: 12).
   Die exakte erwartete Bytezahl ist Pflicht — Fehlmengen sind ein
   Fehler (`CalibrationFailed`), kein „Weiter geht schon“.
4. **Akkumulation zeilenweise** (wichtig, SANE-konform): Für jede
   gelesene Zeile werden ihre `numBins` Werte in die Bins addiert
   (`bins[k] += lineData[k]`), nicht flach über den ganzen Chunk.
   (Ein früherer Mock-Absturz 2026-12-12 belegte die Notwendigkeit
   dieser Verschachtelung.)
5. Mittelwerte: Summe ÷ 48 (16-Bit-Variante zusätzlich ÷ 64 mit
   LE-`uint16`-Werten — in Etappe 4 nicht implementiert, da
   16-Bit-Scans abgelehnt werden).
6. **Differenzen zurücksenden**: `SEND` `0x2A`, DTC `0x82`,
   Byte 5 = 0; je Kanal aufeinanderfolgende Differenzen
   (`bins[k] − bins[k−1]`, kanalweise interleaved R/G/B-Tripel),
   Länge auf das nächste Vielfache von 256 gerundet. Bei
   300-dpi-Farbe sind das 30600 → 30720 Byte (im Hardware-Log
   bestätigt: „30720 Byte gesendet“).
7. Jeder Teilschritt ist begrenzt und einzeln geloggt; es gibt
   keine Endlos-Kalibrierung und keine Wiederholung ohne neuen
   Scan. Fortschritt wird je READ-Block gemeldet
   (0…100 % über 48 Zeilen).

## Optionen und Fehler

- Abschaltbar über `ScanParameters::qualityCalibration` bzw.
  Diag `--no-calibration` (Standard: an, wie SANE). Auch ohne
  Kalibrierung laufen Mock-Scans erfolgreich durch (getestet).
- Geräte-`BUSY`/Fehlstatus oder falsche Bytezahl →
  `CalibrationFailed`; der Scan wird **nicht** gestartet und keine
  Datei geschrieben.
- Hardwarezeiten (300 dpi): ≈1,7–2,0 s warm, ≈3,2 s im Kaltstart
  (Test E); 12 Fortschrittsmeldungen (4 Zeilen je READ bei Farbe).

## Abgrenzung

Nicht-Epson-Pfad von SANE (`calibration_line_length`,
`actualRes/2 × 8,5` je Kanal) wird für den 2480 nicht benötigt.
Der TPO-Schwarzpass ist seit Etappe 8a implementiert (nur
Transparency, Mock-belegt; `docs/film_calibration.md`).
Ob die Kalibrierung bei jedem Scan erneut nötig ist oder das Gerät
Werte behält, ist **ungeklärt** — die Engine folgt SANE und
kalibriert vor jedem Scan (Standard), was an Hardware reproduzierbar
funktioniert hat.
