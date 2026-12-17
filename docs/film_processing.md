# Filmverarbeitung (Etappe 8b)

Stand: 2026-12-16 · Umsetzung: `src/image/FilmProcessor.cpp`
(`applyFilmProcessing`, `estimateFilmBase`, `cropImage`),
`src/image/TiffWriter.cpp` (`writeTiff`), Engine-Verdrahtung in
`src/scan/ScanEngine.cpp` (Parameter in `include/snapscan/scan.h`),
Diag-Flags in `tools/snapscan-diag/main.cpp`. Die Hardware-Erkennung
und Kalibrierung stehen in `docs/transparency_unit.md` /
`docs/film_calibration.md`; der Teststand in
`docs/film_scan_test_matrix.md`.

## Grundsatz

- Der Filmtyp ist **Software**: Das Gerät bekommt für alle Filmtypen
  dasselbe Transparency-Kommando (SET-WINDOW-Bit `0x08`, Pässe
  `0x82`+`0x89`). Invertierung/Maskenkorrektur laufen hostseitig auf
  dem interleaved Bild nach der Kanalentflechtung (und nach dem
  2400-dpi-Deinterlacer).
- **Rohdaten sind immer ausgebbar:** `PositiveFilm`, oder
  `filmProcessing=false` (Diag `--no-film-processing`), oder
  `--already-inverted` (Diag `--already-inverted`); die planaren
  Rohdaten liefert zusätzlich `keepRawPlanar` (Diag `--raw-output
  <pfad>`).
- **Keine Farbtreue versprochen:** Die Engine hat vor der
  Invertierung bereits die Geräte-Gamma-Tabellen (Helligkeit/
  Kontrast/Gamma je Kanal) angewendet (SANE-Verhalten). Die
  Verarbeitung arbeitet deshalb auf anzeigeorientierten Werten —
  keine Dichtekurve, keine profilierte Farbkorrektur. Für eine
  möglichst lineare Umkehrung sind neutrale Werte sinnvoll
  (`--gamma 1.0 --brightness 0 --contrast 0`); die Engine ändert
  die Gamma-Vorgaben des Aufrufers nicht eigenmächtig.
- Die Tiefe bleibt erhalten: 8 Bit → 8 Bit, 16 Bit → 16 Bit
  (RGB48), 1 Bit (nur BW-Invertierung) → 1 Bit. Keine stille
  48→24-Reduktion.

## Formeln

`max` = 255 (8 Bit) bzw. 65535 (16 Bit), `base_c` = Filmbasis je
Kanal, `in` = Eingabewert, jeweils ganzzahlige Rundung.

| Typ | Mit Basis | Ohne Basis (`--film-mask-correction=none`) |
|---|---|---|
| ColourNegative | `out = clamp((base_c − in) · max / base_c)`; `in ≥ base_c` → 0 | `out = max − in` je Kanal |
| BWNegative | wie oben je (vorhandenem) Kanal | `out = max − in` |

Die unbelichtete Kante (`in = base`) wird damit schwarz — sie ist
unbelichtet wie ein Schattenbereich des Positivs.

## Basisschätzung (Maskenkorrektur)

- **Auto (`auto`, Standard):** `base_c` = Median (oberer Median bei
  gerader Anzahl) aller Pixel eines Randstreifens der Breite
  `clamp(min(Breite,Höhe)/20, 1, min(Breite,Höhe)/2)`. Voraussetzung
  ist, dass die Scanfläche die unbelichtete Filmkante einschließt;
  bei eng ausgeschnittenem Rahmen ist der Wert nur eine Schätzung
  und wird im Bericht (`FilmProcessingReport.baseSource =
  "auto-edge"`, Diag-Ausgabe) als solche ausgewiesen. Median `0`
  (schwarzer Rand) wird ehrlich abgelehnt — dann manuell messen.
- **Manuell (`manual`):** Aufrufer gibt die Basis je Kanal in
  Sample-Einheiten der gewählten Tiefe (1..255 bzw. 1..65535)
  vor (Diag `--film-base <r,g,b>`, z. B. aus einer Kantenmessung
  eines vorherigen Rohscans). Fehlende/Null-Werte werden von der
  Validierung abgelehnt.
- **Aus (`none`):** reine Invertierung, keine Maskenkorrektur.

`alreadyInverted=true` bedeutet: Die Eingabe wurde upstream
(Firmware/Pipeline) bereits invertiert. Die Verarbeitung ist dann
ein **Passthrough** (keine zweite Invertierung, keine
Maskenkorrektur) und berichtet das im `FilmProcessingReport`/Diag.
Der 2480-Pfad dieser Engine invertiert selbst nie vor der
Filmverarbeitung (SANE-`negative` ist im Hardwarepfad ungenutzt,
s. `docs/transparency_unit.md`).

## Rahmen und Batch

- Die **manuelle Auswahl** ist primär die Scanfläche
  (`xMm/yMm/widthMm/heightMm` gegen den TPU-Bereich validiert).
- Zusätzlich schneidet `cropImage()` ein Rechteck aus einem
  größeren Scan (8/16 Bit; 1 Bit gepackt wird abgelehnt) — die
  Bausteine für spätere UI-Rahmenauswahl (8c).
- **Automatische Rahmenerkennung** ist in 8b **nicht**
  implementiert (optional, spätere Etappe); sie blockiert die
  manuelle Auswahl in keinem Fall.
- **Batch** (mehrere Frames eines Streifens): kein
  Scanner-Batch in 8b; Aufrufer können wiederholte Scans oder
  `cropImage()`-Ausschnitte selbst zu einem Batch zusammenstellen.

## TIFF

`writeTiff()` schreibt unkomprimiertes klassisches TIFF
(little-endian, ein Strip): RGB48/Grau16 bleiben 16 Bit, Grau8
8 Bit, 1 Bit gepackt (Photometric WhiteIsZero, weil Bit 1 im
Puffer Weiß bedeutet). Klassisches TIFF endet bei 4 GiB
(Datei-Offsets in 32 Bit) — größere Bilder werden mit Meldung
abgelehnt (kein BigTIFF). BMP48 bleibt als Alternative verfügbar.
Diag: `--format bmp|tiff`.

## Diagnose (Diag)

- `--film-type positive|colour-negative|bw-negative`
- `--negative-conversion bw|colour|off` (Alias, überschreibt
  `--film-type`)
- `--no-film-processing`, `--already-inverted`
- `--film-mask-correction auto|manual|none`, `--film-base r,g,b`
- Nach positivem Scan wird der Bericht (Methode + Basiswerte)
  ausgegeben.

## Belegstatus

- **Mock/synthetisch:** BW-Invertierung, keine Doppel-
  Invertierung, Roh-Passthrough, Farbe mit manueller/automatischer
  Basis (Median mit Ausreißer), 16-Bit-Werterhalt, 1-Bit-
  Invertierung, Rahmen-Ausschnitt, Engine-Mockscan
  Farbnegativ + Rohvariante, TIFF-Strips mit bekannten Pixeln
  (`snapscan-tests` 245/245; s. `TEST_STATUS.md`).
- **Hardware:** keine Filmscans (kein Halter/Film verfügbar,
  Benutzerangabe 2026-12-15). Tests B–H der Matrix bleiben
  ausstehend; die TPU-Erkennung ist hardware-belegt (nur INQUIRY).

## Windows-Integration (8c, D-021)

TWAIN (`ICAP_LIGHTPATH`/`ICAP_FILMTYPE`, DS-UI Quelle/Filmtyp) und
WIA (`WIA_CATEGORY_FILM` + `WIA_IPS_FILM_SCAN_MODE`) speisen
dieselbe Engine-Verarbeitung: aktive Filmverarbeitung läuft mit
Engine-Defaults (Auto-Kanten-Basis); die Roh-Negativausgabe bleibt
Engine-/Diag-API (`--no-film-processing`) vorbehalten — TWAIN-/WIA-
Apps erhalten das positive Bild. Die simulierten Backends beider
Schichten wenden die Verarbeitung auf ihr Testmuster echt an
(als simuliert ausgewiesen, nie als Hardware-Ergebnis geführt).
Details: `docs/twain_capabilities.md`, `docs/wia_properties.md`.
