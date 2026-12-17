# scanner_capabilities.md — Zentrale Fähigkeitstabelle (Etappe 6a)

Stand: 2026-12-14, aktualisiert 2026-12-16 (dpi-Stufen 50–400 + Einzelparameter hardware-geprüft; Etappe 8a: Scan-Quellen/Filmtypen; Etappe 8b: Filmverarbeitung) · Quelle im Code: `include/snapscan/capabilities.h` +
`src/scan/Capabilities.cpp` (`capabilityTable2480()`). Diese Tabelle ist die
**einzige Quelle**, aus der Engine-Validierung, WIA-Properties und später
TWAIN abgeleitet werden. Keine zweite, hartcodierte Liste (WIA nutzt
`engineResolutions()` aus der Tabelle).

Statuslegende je Fähigkeit: **Doku** (dokumentiert) · **SANE** (im
SnapScan-SANE-Backend belegt, 2480-Zweig) · **Impl.** (in dieser Engine
implementiert) · **Mock** (automatisch getestet, `snapscan-tests`/
`snapscan-wia-tests`, keine Hardware) · **HW** (an der Hardware getestet) ·
**WIA** (über den WIA-Minidriver `.39` nachgewiesen).

## Gerät

- Epson Perfection 2480 Photo, USB `VID_04B8&PID_0121`.
- Optische Auflösung lt. INQUIRY: **2400 dpi Hauptscan (Sensor-X)**.
  Epson-Marketing „2400×4800 dpi": 4800 ist der Subscan (Y) nur mit
  Micro-Step; als gleicher X/Y-Wert im SnapScan-Protokoll **nicht belegt**
  → wird nie als 4800×4800 angeboten (`docs/resolutions.md`).
- Maximale Scanfläche (SANE `x_range_fb`/`y_range_fb`): 216 × 297 mm.
- Quellen: SANE `snapscan-options.c` (`PERFECTION2480`,
  `resolutions_2400`), `snapscan-scsi.c`, `snapscan-sources.c` (lokale
  Analyse-Kopien, Etappe 6); INQUIRY des realen Geräts.

## Auflösungen (gleiches X/Y)

| dpi | SANE 2480 | Impl. | Mock | HW | WIA | Beleg |
|---|---|---|---|---|---|---|
| 50, 75, 100, 150, 200, 400 | ja | ja | ja | **ja** (Etappe 6, 25×25 mm RGB24 klein, 2026-12-15) | ja (Liste) | `resolutions_2400`; `docs/resolution_test_matrix.md` |
| 300 | ja | ja | ja | **ja** (Etappe 4, A4/Farbe; Etappe 6 klein) | **ja** (`.39`, klein) | + HW-Protokoll |
| 600 | ja | ja | ja | **ja** (Etappe 6, 25×25 mm RGB24) | ja (Liste) | `docs/resolution_test_matrix.md` |
| 1200 | ja | ja | ja | **ja** (Etappe 6, 25×25 mm Grey16) | ja (Liste) | s. o. |
| 2400 | ja (`resolutions_2400`) | ja (Deinterlacer) | ja | **ja** (Etappe 6, klein RGB24/RGB48) | **ja** (`.39`, 12×12 mm) | Sensor-X lt. INQUIRY |
| 800, 1600 | **nein** | nein | Ablehnung getestet | nein | nein | nur 1670/3490 bei SANE; kein Protokollbeleg |
| 4800 (X=Y) | nein | nein | Ablehnung getestet | nein | nein | nur Micro-Step-Marketing (Y); kein X/Y-Beleg |

X≠Y wird von der Engine ehrlich abgelehnt (nie still ersetzt). Siehe
`docs/resolutions.md`.

## Modi und Tiefen (Bit je Kanal)

| Modus | SET-WINDOW-Composition | Tiefen | Impl. | Mock | HW | WIA `.39` |
|---|---|---|---|---|---|---|
| Colour (RGB) | `0x05` | 8 (=RGB24), 16 (=RGB48) | ja | ja | **ja** (RGB24 + RGB48 klein) | nur 24 Bit (Transfer = 24-Bit-BMP, ehrliche Grenze) |
| Greyscale | `0x02` | 8, 16 | ja | ja | **ja** (Grey8 + Grey16 klein) | nur 8 Bit |
| Lineart (S/W) | `0x00` | 1 (gepackt) | ja | ja | **ja** (300 dpi, 1 Bit) | nicht angeboten (Transfer 8/24 Bit) |
| Halftone Colour | `0x03` | 1 | **nein** (Dither-Download fehlt) | Ablehnung getestet | nein | nein |
| Halftone Greyscale | `0x01` | 1 | **nein** | Ablehnung getestet | nein | nein |

Details (Kanäle, Byte-Reihenfolge, Threshold, Packing): `docs/color_modes.md`.
Effektive Gerätetiefe wie SANE `set_window()`: Lineart immer 1 Bit, Vorschau
beim 2480 8 Bit, sonst angeforderte 8/16 Bit.

## Parameter

| Parameter | Bereich (SANE) | Implementierung | Mock | HW |
|---|---|---|---|---|
| Helligkeit | −400…+400 % | DTCQ-Gamma-Korrektur (s. `docs/image_quality.md`) | ja | **−100 klar dunkler belegt**; +100 durch Lauf-Streuung nicht isoliert belegbar (2026-12-15) |
| Kontrast | −100…+400 % | wie oben | ja | **Wirkung belegt**: Streuung (Std BGR) −100 < 0 < +400 (2026-12-15, s. `TEST_STATUS.md`) |
| Gamma (global + je Kanal R/G/B) | 0…4 (Default 1.8) | 16-Bit-Gamma-Tabellen (DTCQ `0x95–0x98` bzw. `0xA5–0xA8`) | ja | **Wirkrichtungen belegt** (1.0 heller, 2.6 dunkler; 2026-12-15) |
| Threshold | 0…100 % (Default 50) | SET-WINDOW-Byte `255·%/100`, nur Lineart wirkt | ja | **monoton invertiert belegt** (Schwarzanteil T20 > T50 > T80; 2026-12-15) |

Kanal-Gamma wird gegen die Tabelle validiert; Halftone/ADF werden
abgelehnt (Transparency seit Etappe 8a). Keine stille 48→24-Reduktion: 16-Bit-Ergebnisse bleiben 16 Bit
(BMP48), WIA bietet 48/16 Bit gar nicht erst an.

## Scan-Quellen und Filmtypen (Etappe 8a)

| Quelle | SET-WINDOW-Bit | Max.-Fläche | SANE | Impl. | Mock | HW |
|---|---|---|---|---|---|---|
| Flatbed | `0x00` | 216 × 297 mm | ja | ja | ja | **ja** (Etappe 4/6) |
| Transparency (TPU) | `0x08` | **55 × 125 mm** (2480); 55 × 80 mm falls Epson-HCFG Byte 138 Bit `0x20` (2580-Bereich) | bedingt (HCFG-TPO `0x20`) | ja (Rohdaten + 8b-Filmverarbeitung) | ja (8a/8b) | Erkennung **ja** (2026-12-15, nur INQUIRY); Filmscan ausstehend |
| ADF | `0x10` | — | bedingt (HCFG-ADF `0x40`) | **nein** | Ablehnung getestet | nein |

Erkennung/Umschaltung/Kalibrierung: `docs/transparency_unit.md`,
`docs/film_calibration.md`; Filmverarbeitung:
`docs/film_processing.md`. Filmtypen sind **Software**-Interpretationen
derselben Hardware-Quelle (keine eigenen Geräte-Modi): PositiveFilm
(Rohdaten), ColourNegative und BWNegative (hostseitige
Invertierung/Basiskorrektur seit 8b, Mock-geprüft; Hardware-Film
ausstehend). Auflösungstufen/Tiefen
sind quellenunabhängig dieselbe SANE-Liste (Mock belegt; Hardware-Film
ausstehend). Kein Digital-ICE-Angebot: für den 2480 nicht belegt
(s. `docs/transparency_unit.md`).

## Vorschau

Niedrige Auflösung (WIA `WIA_IPS_PREVIEW` → 50 dpi, 8 Bit erzwungen wie
SANE), gleiche Koordinaten wie Vollscan, reguläre WIA-Nutzung ohne GUI:
**live in Etappe 5 nachgewiesen** (Paint/WFS/eigener Client, `.38`) und
unter `.39` unverändert nutzbar. Engine-seitig Mock-getestet.

## Speicher

Planung + harte Rohdaten-Obergrenze (Engine/Diag-Default 768 MiB; **WIA 2.047 MiB per D-015**) **vor** Allokation,
64-Bit-Checked-Arithmetik, zeilenweise Verarbeitung/Streaming
(`keepImageInResult=false`), BMP-32-Bit-Grenze im Schreiber. Siehe
`docs/memory_management.md`.

## Nicht in Etappe 6 (TWAIN folgte in 7, TPU in 8)

TWAIN (Etappe 7 nachgeholt), Durchlichteinheit/Filmverarbeitung
(Etappe 8a: Erkennung + Rohscan-Pfad Mock-geprüft, Hardware-Filmscan
ausstehend; Negativverarbeitung 8b, TWAIN/WIA-Film 8c), ADF (abgelehnt),
Halftone (Dither-Download nicht implementiert), 800/1600/4800 dpi
als X/Y (nicht belegt), X≠Y (kein Protokollbeleg), WIA-Transfer 48/16 Bit
oder 1 Bit (bewusst nicht angeboten; Engine/Diag unterstützen sie).
