# TWAIN-Transfermechanismen (Etappe 7)

Stand: 2026-12-15. Implementiert in `TwainTransfer.cpp`. Alle drei
Mechanismen (`ICAP_XFERMECH`: `TWSX_MEMORY`=2, `TWSX_NATIVE`=0,
`TWSX_FILE`=1) sind vollständig funktionsfähig; die DS meldet nur, was
sie vollständig umsetzt.

## Ablauf

1. App aktiviert die DS (`MSG_ENABLEDS`). Ohne UI startet der Scan im
   Hintergrund-Thread; bei Erfolg → Zustand 6, `MSG_XFERREADY`.
2. App liest `DAT_PENDINGXFERS` (`Count=1`, `EOJ=1` — Flachbett:
   genau ein Bild je Session), `DAT_IMAGEINFO` und
   `DAT_IMAGELAYOUT`, richtet den Transfer ein
   (`DAT_SETUPMEMXFER` bzw. `DAT_SETUPFILEXFER`) und überträgt.
3. `DAT_PENDINGXFERS/MSG_ENDXFER` schließt den Transfer (→ Zustand 4)
   und füllt die Struktur mit dem verbleibenden Stand zurück
   (`Count=0`, `EOJ=1`) — NTwain/NAPS2 liest daraus, dass keine
   weitere Übertragung folgt (2026-12-15 gefixt, s.
   `docs/twain_application_tests.md` NAPS2-Abschnitt);
   `MSG_RESET` (Stepdown 6→5) verwirft offene Transfers
   ebenfalls mit `Count=0`/`EOJ=1`. `MSG_DISABLEDS`
   deaktiviert, `MSG_CLOSEDS` schließt die Quelle.

## DAT_IMAGEINFO / DAT_IMAGELAYOUT

- `ImageWidth`/`ImageLength` in Pixeln (Zielauflösung × Rahmen),
  `SamplesPerPixel` je Modus (RGB 3, Grau/BW 1), `BitsPerSample` je Kanal
  (RGB 3×8/16, Grau 8/16, BW 1), `BitsPerPixel` = Summe,
  `PixelType` aus `ICAP_PIXELTYPE`, `Planar` = FALSE (chunky).
- `XResolution`/`YResolution` als FIX32 in der aktuellen `ICAP_UNITS`.
- `DAT_IMAGELAYOUT` liefert/setzt den Scanrahmen in der aktuellen Einheit
  (Default Zoll, 0/0/8,27/11,69 ≈ 216×297 mm). Umrechnungen mm↔cm↔Zoll↔Pixel
  in `TwainTranslation` (per Test belegt).

## MEMORY (`DAT_IMAGEMEMXFER`)

- Die App stellt einen HGLOBAL-Puffer bereit; die DS schreibt
  `BytesWritten` Bytes Rohdaten (zeilenweise chunky, ohne Padding,
  `Compression=TWCP_NONE`) und gibt bei Vollständigkeit
  `TWRC_XFERDONE` zurück; Zwischenschritte `TWRC_SUCCESS`.
- `DAT_SETUPMEMXFER/MSG_GET` liefert `MinBufSize` (eine Zeile),
  `MaxBufSize` und `Preferred` (größere favorable Größe, gedeckelt);
  alle Größen 64-Bit overflow-geprüft (`uint64_t`).
- Unterstützt 8 und 16 Bit je Kanal (RGB48/Grau16 ohne Reduktion) und
  BW 1 Bit (LSB-first gepackt, Zeilenlänge `(width+7)/8`).

## NATIVE (`DAT_IMAGENATIVEXFER`)

- Liefert ein DIB (`BITMAPINFOHEADER` + Palette bei ≤8 Bit) als
  HGLOBAL, `TWRC_XFERDONE` in einem Schritt.
- Unterstützt nur **8 Bit je Kanal** (RGB24/Grau8 als DIB; BW 1 Bit als
  DIB mit Schwarz/Weiß-Palette). 16 Bit wird über NATIVE ehrlich
  abgelehnt (`buildScanParameters`) statt still reduziert — die App kann
  auf MEMORY wechseln (16 Bit ist dort gelistet).
- DIB-Zeilensprung auf 32-Bit-Grenze aufgefüllt (Windows-DIB-Konvention).

## FILE (`DAT_IMAGEFILEXFER`)

- `DAT_SETUPFILEXFER/MSG_SET` setzt Dateiname + Format `TWFF_BMP`;
  der Scan schreibt eine vollständige BMP-Datei (24/48/1 Bit je nach Modus,
  BMP48/BMP1 aus Etappe 6) und antwortet `TWRC_XFERDONE`.
- Schreibfehler → `TWCC_FILEWRITEERROR` (22), nie Erfolg ohne Datei.

## Größen und Grenzen

- Gesamtgrößen werden 64-Bit gerechnet und gegen die Engine-Grenzen
  geprüft (`planScanSize`, D-014/D-015: Engine/Diag 768 MiB Rohdaten,
  TWAIN-RealBackend wie WIA 2.047 MiB — der maximal mögliche Scan
  RGB8 A4@2400 ≈ 1,72 GB bleibt darunter).
- 32-Bit-Prozess: HGLOBAL-/Adressraumgrenzen bleiben bestehen; große
  MEMORY-Transfers werden in Häppchen (`Preferred`-Blöcken) geliefert,
  NATIVE wird auf das DIB-sichere 8-Bit-Format begrenzt. Übergrößen
  lehnt die Engine vor Allokation ab (definierter Condition-Code).
- Zeilenlängen: RGB8 `width*3`, RGB16 `width*6`, Grau8 `width`,
  Grau16 `width*2`, BW1 `(width+7)/8` — BitOrder/Padding/BytesPerSample
  in `DAT_IMAGEINFO` konsistent dazu.

## Fehlerverhalten

- Abbrechbarer Scan (UI-Abbruch oder `MSG_DISABLEDS` während des Scans):
  kein Bild, `PENDINGXFERS=0`, kein `XFERDONE`.
- Gerätefehler während des Transfers → `TWRC_FAILURE` + passender
  Condition-Code; die App muss nicht mit Abstürzen rechnen.
- `DAT_IMAGEMEMXFER` mit zu kleinem Puffer (`Length=0`) → Fehlercode statt
  Pufferüberlauf (defensiv geprüft).

## Testabdeckung

`tests/twain_test_main.cpp` (simuliertes Backend): MEMORY-Gesamtbytes
exakt (30.000 B bei 100×100 RGB8), NATIVE-DIB-Geometrie/Palette,
FILE-BMP-Erzeugung + Dateiexistenz, PENDINGXFERS-Lebenszyklus,
SETUPMEMXFER-Plausibilität, Abbruch ohne Bild.
