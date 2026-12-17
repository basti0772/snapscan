# color_modes.md — Farbmodi, Tiefen, Kanal- und Byte-Modell (Etappe 6b)

Stand: 2026-12-14 · Quelle: Capability-Tabelle (`ModeCapability` je Modus)
+ `ScanEngine`/`ImageProcessor`. Diag: `--list-modes`, `--list-depths`
(gerätefrei).

## Modi

| Modus (`ScanMode`) | Composition | Kanäle | Tiefen/ Kanal | Bits/Pixel | Status |
|---|---|---|---|---|---|
| Colour | `0x05` | 3 (R,G,B) | 8, 16 | 24 / 48 | impl. + Mock + HW + WIA(24) |
| Greyscale | `0x02` | 1 | 8, 16 | 8 / 16 | impl. + Mock + HW + WIA(8) |
| Lineart | `0x00` | 1 | 1 | 1 (gepackt) | impl. + Mock + HW |
| HalftoneColour | `0x03` | 3 | 1 | 1 je Kanal | SANE-gelistet, **nicht impl.** (Dither-Download) |
| HalftoneGreyscale | `0x01` | 1 | 1 | 1 | SANE-gelistet, **nicht impl.** |

Diag-Alias `grey16` = Greyscale mit Tiefe 16 (kein eigener Engine-Modus).
`bw`/`binary` = Lineart. Halftone-Modi werden im Diag akzeptiert als
Eingabe, aber von der Engine ehrlich abgelehnt (kein stiller Ersatz).

## Effektive Gerätetiefe

Wie SANE `set_window()`: Lineart immer **1 Bit**; Vorschau beim 2480
**8 Bit** (auch bei angeforderten 16 Bit); sonst die angeforderten
8/16 Bit. Die effektive Tiefe steuert SET-WINDOW-BPP, die Wahl der
Gamma-DTCQs und die Kalibrier-Binbreite. Keine stille Reduktion:
Wird >8 Bit angefordert, bleibt das Ergebnis 16 Bit (BMP48 je Kanal);
nichts wird heimlich auf 8 Bit heruntergerechnet.

## Datenstrom vom Gerät und Verarbeitung

- **8 Bit, Colour/Grey:** planare Zeilen (R-Ebene, G-Ebene, B-Ebene je
  Kanal getrennte Zeilenblöcke mit Chroma-Versatzzeilen) → Entflechtung
  zu interleaved RGB bzw. Grau (`processPlanarToInterleaved`/
  `processPlanarRows`).
- **16 Bit:** je Sample **Little Endian (low Byte, high Byte)** —
  SANE `put_int16r`; Verarbeitung hält LE bis zur Ausgabe.
- **1 Bit (Lineart):** gepackt, MSB-zuerst je Byte, Zeile auf ganze
  Bytes aufgefüllt (Padding-Bits werden maskiert). `lineartInvert`
  wendet die SANE-Invertierung an (Default an); BMP1-Palette und
  Bitwert wie SANE. Mock-geprüft inkl. Invert/Maskierung.
- **Deinterlacer (nur 2400 dpi, Colour/Greyscale 8/16 Bit):** Offset 4,
  gerade Spalten; erste 4 Zeilen mit SANE-Fudge (`x==0 → x+1`, sonst
  `x−1`). Für Lineart **nicht** angewendet (SANE `create_source_chain`).
  1-Bit-Eingabe wird vom Deinterlacer abgelehnt (Mock-geprüft).

## Ausgabe (BMP, `writeBmp`-Dispatch nach Tiefe)

- 8 Bit Colour → BMP 24 Bit (BGR-DIB, Zeilen auf 4 Byte gepad(d)et).
- 16 Bit Colour → **BMP48** (48 Bit/Pixel, BGR, LE je Kanal), 16 Bit
  Grau → BMP48 mit dem Grau-Sample in allen drei Kanälen
  (B=G=R=Grauwert; Kopf/BPP/Dateigröße verifiziert, s. Testmatrix).
- 1 Bit → BMP1 mit 2-Einträge-Palette.
- Der Schreiber prüft die 32-Bit-Größengrenze und entfernt bei Fehler
  die Teil-Datei. BMP48/BMP1-Kopf, Bytefolge und Palette sind
  Mock-geprüft (Kopf-Felder, LE-Samples, Padding).

## WIA-Grenze (ehrlich)

Der WIA-Minidriver überträgt ein 24-Bit-BMP (Farbe) bzw. 8-Bit-Grau.
_deshalb_ bietet WIA nur Tiefe 24/8 an (Live `.39`); 48/16/1 Bit bleiben
Engine/Diag vorbehalten und werden über WIA **nicht** still reduziert.
