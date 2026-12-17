# Bildformat und -verarbeitung (Etappe 4)

Stand: 2026-12-12 · Umsetzung: `SnapScanImage`
(`src/image/ImageProcessor.cpp`, `src/image/BmpWriter.cpp`,
Schnittstelle `include/snapscan/image.h`).

## Rohe Gerätedaten (planar)

Nach `SET WINDOW` meldet die 139-Byte-INQUIRY die Geometrie:
`pixelsPerLine` (BE16 @42), `bytesPerLine` (BE16 @44; 2480
zusätzlich Byte 132 ≪ 16), `lines` (@46), optische Auflösung (@48,
2480: 2400). Die Daten kommen **nicht** interleaved, sondern
kanalweise (SANE `RGBRouter` in `snapscan-sources.c`): Je
Rohzeile stehen erst alle R-Werte (8 Bit: `bytesPerLine/3` Byte),
dann G, dann B. Die Kanäle sind physisch um Zeilen versetzt
(INQUIRY Bytes 54/55, **Vorzeichen-Betrag**-Kodierung:
`byte & 0x80 ? −(byte & 0x7F) : byte`):

```
minDiff = min(blueToRed, greenToRed, 0)
offsetR = −minDiff; offsetG = greenToRed − minDiff; offsetB = blueToRed − minDiff
chromaLines = max(offsetR, offsetG, offsetB)
Ausgabezeilen = INQUIRY-lines − chromaLines
Erwartete Rohbytes = bytesPerLine × (lines + chromaLines)
```

Hardwarebeleg 300 dpi Farbe: ChromaOffsets R0/G1/B2,
`chromaLines = 8` (klein wie A4). Grau nutzt den G-Versatz.
Der 2480-Deinterlacer (nur 2400 dpi, gerade Spalten um 4 Zeilen
versetzt) ist in Etappe 4 **nicht** implementiert; 2400 dpi wird
daher abgelehnt statt falsch abgebildet.

## Hostseitige Verarbeitung (minimal)

Einzige Verarbeitung ist `processPlanarToInterleaved()`:
Kanalentflechtung + Chroma-Zeilenversatz — Ausgabepixel (x, y),
Kanal `ch` aus Rohzeile `y + chromaOffset[ch]`, Byteoffset
`ch × (bytesPerLine/3)`; Farbe wird zu RGB-Tripeln interleaved,
Grau zu einem Wert je Pixel (G-Ebene). **Keine** Enhancement-,
Schärfe- oder Farbkorrekturschritte, **keine** Spiegelung/Kippung:
Die Ausgabereihenfolge ist die Scanreihenfolge (oben → unten).
Die BMP-Datei speichert bottom-up; ein BMP-Viewer zeigt das Bild
damit in korrekter Orientierung (Hardwarebeleg: Text im A4-Scan
lesbar, nicht gespiegelt; Test A/B/C).

Plausibilitätsprüfungen vor der Verarbeitung: Geometrie > 0,
`bytesPerLine == pixelsPerLine × channels × (bitDepth/8)`,
Rohdatenlänge exakt `rawBytesTotal()` — sonst
`WrongLineLength`/`CorruptImageData`, kein Bild.

## BMP-Ausgabe (24 Bit, ohne Abhängigkeiten)

`writeBmp24()` schreibt eine Windows-BMP-Datei:

- 54-Byte-Kopf (`BITMAPFILEHEADER` + `BITMAPINFOHEADER`):
  Dateigröße, Datenoffset 54, Breite/Höhe (positiv = bottom-up),
  1 Ebene, **24 Bit**, Kompression 0 (BI_RGB), Bildgröße,
  Auflösung als PelsPerMeter (`dpi / 0.0254`, gerundet).
- Pixeldaten: je Zeile BGR statt RGB (BMP-Ordnung), Zeilen von
  unten nach oben, jede Zeile auf 4 Byte aufgefüllt (Nullbytes).
- Graustufen werden als R=G=B in 24 Bit geschrieben (ein
  einheitliches Format für alle Etappe-4-Scans).
- Bei jedem Schreibfehler wird eine bereits angelegte Datei
  wieder entfernt — eine unvollständige Datei sieht nie wie ein
  Erfolg aus. Der Schreiber ist von USB/Transport vollständig
  getrennt (nur `ImageBuffer` + Pfad + dpi).

Beispiele (300 dpi): 50×50 mm → 592×590 px (Rundung durch
Gerätegeometrie: 592 statt rechnerisch 591 Spalten; Höhe 590
Ausgabezeilen nach Chroma), BMP 1.047.894 Byte; A4 → 2480×3507 px,
BMP 26.092.134 Byte.

## Rohdiagnose

Mit `--raw-output <pfad>` (Diag) bzw. `keepRawPlanar` (Engine)
können die planaren Gerätedaten unverändert mitgeschrieben werden
(nur Diagnose, kein Anzeigeformat). Standardmäßig werden sie
verworfen und **keine** Bild-Hexdumps geloggt.

## Nicht implementiert (Etappe 4)

TIFF/PNG/JPEG-Schreiber (nur BMP, `--format bmp`), 16 Bit/Kanal,
2400-dpi-Deinterlacing, automatische Bildverbesserung. Dateien in
`output/` sind git-ignoriert (groß); die Pfade der Belege stehen in
`TEST_STATUS.md`/`docs/hardware_test.md`.
