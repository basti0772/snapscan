# Filmkalibrierung (Transparency) — Etappe 8a

Stand: 2026-12-15 · Umsetzung: `ScanEngine::calibrateEpson()`
(`src/scan/ScanEngine.cpp`), aufgerufen wie bisher nur bei
`qualityCalibration=true` (SANE-Standard). Quelle: SANE
`calibrate_epson()` (`snapscan-scsi.c`, snapscan 1.4.53 Build 53,
master-HEAD `32c762f9`), dieselbe Herkunft wie
`docs/transparency_unit.md`.

## Ablauf bei Transparency

Zwei Pässe mit identischer Bin-Geometrie (`pixelsPerLine =
actualRes × 17/4`, Kanalfaktor wie Flatbed), nacheinander:

1. **Weißpegel-Pass (immer, auch Flatbed):** `READ 0x28` Typ `0x82`,
   Byte 5 = 48 Zeilen, Mittelung je Bin, Rücksendung `SEND 0x2A`
   DTC `0x82` als Differenzen (Details: `docs/calibration.md`).
2. **Schwarzpegel-Pass (nur Transparency):** `READ 0x28` Typ `0x89`,
   Byte 5 = 128 Zeilen (`NUM_CALIBRATION_LINES_EPSON_BLACK`),
   Mittelung je Bin (÷128; 16-Bit zusätzlich ÷64 wie SANE),
   Rücksendung `SEND 0x2A` DTC `0x89` — SANE sendet mit demselben
   `dtc` zurück (`pss->buf[2] = dtc`), diese Engine ebenso.

Flatbed führt weiterhin nur Pass 1 aus. Die Flatbed-Kalibrierung wird
**niemals** für Transparency wiederverwendet: Ohne Pass 2 (oder mit
`--no-calibration`) ist das Ergebnis ein unkalibrierter Rohscan, was
Diag/Engine ehrlich protokollieren — eine stillschweigende
Wiederverwendung des Flatbed-Passes als „Filmkalibrierung“ gibt es nicht.

## Begrenzung

- Feste Zeilenzahlen (48/128), exakte Bytezahl je READ ist Pflicht;
  Fehlmengen/`BUSY` → `CalibrationFailed`, der Scan startet nicht.
- Keine Wiederholungs-/Warm-up-Schleifen über die bestehenden
  begrenzten Phasen (TUR-`waitReady` mit Timeout, SET-WINDOW-Retry
  wie Flatbed) hinaus. Abbruch (`cancelFlag`) wird je Pass geprüft.
- Fortschritt: kumuliert über beide Pässe (0…176 Zeilen).

## Belegstatus

- Mock: vollständiger TPO-Scan mit 12 Weiß-READs (61200 Byte bei
  1200-dpi-Optik) + 32 Schwarz-READs, `SEND 0x82`/`0x89` im
  Schreibstrom geprüft (`snapscan-tests`, Etappe 8a).
- Hardware: **nicht** belegt — ein echter Filmscan mit Pass 2 steht
  aus (Filmmaterial/Halter nötig, s. `docs/film_scan_test_matrix.md`).
  Die INQUIRY-Erkennung der TPU ist hardware-belegt (2026-12-15).
