# memory_management.md — Speichereffiziente Verarbeitung und Größengrenzen (Etappe 6b)

Stand: 2026-12-14 · Implementierung: `Capabilities.cpp`
(`planScanSize`, Checked-Arithmetik), `ScanEngine` (`ScanOptions`),
`ImageProcessor`, `BmpWriter`.

## Planung vor jeder Allokation

`planScanSize()` berechnet **vor** Gerätezugriff und Allokation:

- Pixelmaße aus mm × dpi (kaufmännisch gerundet; die Geräte-INQUIRY
  nach `SET WINDOW` bleibt maßgeblich, Abweichungen um wenige Pixel
  durch SANE-`pos_factor`-Truncation/Geräterundung sind vorgesehen und
  werden validiert).
- Rohdatenmenge (planar vom Gerät inkl. 1-Bit-Packing) und Bildmenge.
- Alle Multiplikationen/Additionen als **64-Bit-Checked-Arithmetik**
  (`checkedMultiply`/`checkedAdd`/`checkedBytesForPixels`); Überlauf →
  `nullopt` → ehrlicher Fehler statt Speicherkorruption.
- **Rohdaten-Obergrenze:** `ScanOptions::maxRawBytes`, Default
  **768 MiB** (`0` = Standard) für Engine/Diag. **Ausnahme WIA
  (D-015, 2026-12-14):** Das RealBackend setzt **2.047 MiB**
  (knapp unter dem `LONG`-Maximum für `ITEM_SIZE`), damit ein
  A4-Vollscan bei 2400 dpi (~1,72 GB) nicht vor Scanstart
  abgelehnt wird; live mit Abbruch nach ~10 % Transfer belegt
  (voller 45–50-Minuten-Lauf nicht gefahren). Geprüft vor der Allokation **und** nach
  jeder INQUIRY mit den tatsächlichen Maßen. Mock-geprüft: Grenze zu
  klein → `UnsupportedParameter` **vor** Gerätezugriff (Mock ohne
  Schreibzugriffe).

## Verarbeitung

- Default: Rohdaten werden zeilenweise zu interleaved/packed Bild
  verarbeitet; das Bild verbleibt im Ergebnis (`ScanResult`).
- **Streaming-Modus:** `keepImageInResult=false` liefert nur
  Callback-Zeilen (Ringpuffer, bei 2400 dpi aus 5 Zeilen für den
  Deinterlacer) — kein vollständiges Bild im Speicher. Mock-geprüft
  (nur Callback-Zeilen, kein Bild im Ergebnis).
- Der Deinterlacer (2400 dpi) arbeitet zeilenbasiert und braucht nur
  den kleinen Ringpuffer, nicht das ganze Bild.

## Formatgrenzen (ehrlich)

- **BMP:** 32-Bit-Größengrenze im Schreiber (`writeBmp`): Zu große
  Ergebnisse werden abgelehnt, die Teil-Datei wird entfernt
  (Mock-geprüft Kopf/Größenpfade). Kein BigTIFF (keine geeignete
  Bibliothek im Projekt; keine neue Abhängigkeit in Etappe 6).
- **WIA:** nur zuverlässig übertragbare Formate/Größen werden
  angeboten — 24-Bit-BMP (Farbe) bzw. 8-Bit-BMP (Grau); `ITEM_SIZE`
  wird exakt angekündigt und nie überschritten (Etappe-5-Mechanik
  unverändert, `.40`). Große Flächen bei 2400 dpi begrenzt für WIA
  die D-015-Obergrenze (2.047 MiB) — A4@2400 (~1,72 GB) startet
  jetzt, mit den bekannten RAM-/Zeitrisiken (45–50 Min.).
- **Diag:** `--max-raw-mb` setzt die Grenze; `--benchmark` scannt
  ohne explizite Maße 50×50 mm statt A4.

## Diskrepanz Planung ↔ Gerät

Die Planung schätzt ohne Chroma-Zusatzzeilen (diese kennt erst die
INQUIRY nach `SET WINDOW`); danach wird mit den echten Maßen erneut
geprüft. Erweiterte Geometrie-Validierung
(`validateActualGeometry`) vergleicht Ist- gegen Soll-Maße.
