# resolutions.md — Bestätigte Scanauflösungen des Perfection 2480 (Etappe 6a)

Stand: 2026-12-14 · Datenquelle: zentrale Capability-Tabelle
(`src/scan/Capabilities.cpp`); Diag: `--list-resolutions` (gerätefrei).

## Untersuchte Werte

50, 75, 100, 150, 200, 300, 400, 600, 800, 1200, 1600, 2400, 4800 dpi.

## Befund

- **SANE-gelistet für den 2480** (`resolutions_2400` in
  `snapscan-options.c`): 50, 75, 100, 150, 200, 300, 400, 600, 1200, 2400.
- **800 und 1600 dpi** stehen in keiner 2480-Liste (bei SANE nur für
  1670/3490) — kein Protokollbeleg. Werden von Engine, Diag-Validierung
  und WIA ehrlich **abgelehnt**, nie ersetzt oder interpoliert.
- **4800 dpi**: Epson bewirbt „2400 × 4800 dpi". Belegt ist 2400 dpi als
  Hauptscan (Sensor-X, INQUIRY-Wert `opticalResolution=2400`) und 4800 dpi
  nur als Subscan-Auflösung mit Micro-Step. Als gleicher X/Y-Wert
  („4800×4800") ist der Wert im SnapScan-Protokoll **nicht belegt** und
  wird deshalb **nicht als native optische Auflösung verkauft** und nicht
  angeboten. Es gibt keine Interpolation in dieser Engine.
- **X≠Y**: kein Protokollnachweis für asymmetrische X/Y-Auflösung im
  hier genutzten Pfad → die Engine lehnt X≠Y ab. Im Diag gilt: nur ein
  von `--x-dpi`/`--y-dpi` gesetzt → gilt für beide Achsen; beide gesetzt
  und ungleich → ehrliche Ablehnung durch die Engine.

## Was als „optisch" ausgewiesen wird

Nur 2400 dpi (Hauptscan, INQUIRY). WIA meldet `WIA_IPS_OPTICAL_XRES/YRES
= 2400` (live unter `.39` verifiziert). Alle gelisteten Stufen
(50…2400) sind **native Sensor-Schritte** laut SANE-Liste, keine
Interpolationsergebnisse.

## Hardware-Status (Etappe 6, kleine Flächen)

300 (RGB24 25×25 mm; historisch Etappe 4 auch A4), 600 (RGB24 25×25 mm),
1200 (Grey16 25×25 mm), 2400 (RGB24 25×25 mm, RGB48 12×12 mm) — alle
vollständig übertragen, Geometrie gegen die Geräte-INQUIRY nach
`SET WINDOW` abgeglichen. Übrige Stufen (50–400 außer 300) sind
SANE-belegt + implementiert + Mock-getestet, aber **nicht** einzeln
hardware-geprüft. Details: `docs/resolution_test_matrix.md`.

## Transparency-Quelle (Etappe 8a)

SANE kennt **keine** quellenspezifische Auflösungsliste: Für die
TPU gilt dieselbe 2480-Liste (50–2400 dpi, nur X=Y, 4800 bleibt
Micro-Step). Mock-seitig ist die Geometrieplanung belegt;
hardware-seitig ist kein Film-Scan ausgeführt (Filmmaterial/
Halter offen, `docs/film_scan_test_matrix.md`) — insbesondere ist
2400-dpi-Film **nicht** als hardware-belegt zu führen.

## Deinterlacer bei 2400 dpi

Bei 2400 dpi und Colour/Greyscale 8/16 Bit liefert der Sensor
verschachtelte Spalten; der SANE-Deinterlacer (`create_source_chain`,
2480@2400, Offset 4, erste 4 Zeilen Fudge) ist implementiert und per
Mock + Hardwaretest (RGB24/RGB48 klein) abgedeckt. Lineart ist
ausgenommen (SANE-Verhalten). WIA gibt 2400 dpi seit `.39` frei (Liste aus
`engineResolutions()`). Die Rohdaten-Grenze ist für WIA per D-015
(2026-12-14, `.40`) auf 2.047 MiB angehoben, sodass auch A4@2400
(~1,72 GB) startet (live bis ~10 % Transfer + Abbruch belegt;
Voll-Lauf 45–50 Min. nicht gefahren); Engine/Diag-Default bleibt
768 MiB mit ehrlicher Ablehnung statt Ersatz.
