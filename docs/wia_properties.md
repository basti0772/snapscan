# WIA-Properties (Etappe 5, Film-Item Etappe 8c)

Stand: 2026-12-16 (8c, D-021; Treiberpaket `0.1.0.43` gestagt, nicht
installiert — installiert bleibt `0.1.0.42`). Die DATATYPE/COMPRESSION-Angaben sind
live gegen WFS/Paint/eigenen Client abgeglichen
(`wia_application_tests.md`); einzelne ältere Tabellenzeilen
(Einheiten/TYMED) sind noch nicht vollständig nachgezogen.

## Unterstützter Geräteumfang

Epson Perfection 2480 Photo: Flachbett (Auflicht, 216×297 mm) und
Film-Item (Durchlicht/TPU, 55×125 mm, Etappe 8c), Farbe/Grau,
8 Bit/Kanal im WIA-Transfer. 16 Bit bleibt Engine/Diag vorbehalten
(keine stille Reduktion im WIA-Transfer); ADF/Duplex werden mit
definierten Fehlern abgelehnt, nie mit stillschweigenden
Ersatzwerten. Ob die TPU im Gerät vorhanden ist (INQUIRY-HCFG
Bit `0x20`), prüft die Engine erst beim Scan selbst.

## Wurzel-Item (READ)

| Property | Typ | Wert |
|---|---|---|
| `WIA_IPA_ITEM_CATEGORY` | GUID | `WIA_CATEGORY_ROOT` |
| `WIA_IPA_ACCESS_RIGHTS` | Flag | Nom/Ist `WIA_ITEM_READ`, gültig READ\|WRITE\|CAN_BE_DELETED |
| `WIA_DPS_DOCUMENT_HANDLING_CAPABILITIES` | NONE | `FLAT\|FILM_TPA` (8c; ehrlich: kein Feeder/Duplex/Storage) |
| `WIA_DPS_DOCUMENT_HANDLING_STATUS` | NONE | `FLAT_READY\|FILM_TPA_READY` wenn Backend das Gerät sieht, sonst `0` |
| `WIA_DPS_DOCUMENT_HANDLING_SELECT` | Flag (RW) | `FLATBED` (8c unverändert: `FILM_TPA` ist ein Capability-, kein Select-Flag; die Filmquelle ist das Item, s. u.) |
| `WIA_DPS_TRANSPARENCY_CAPABILITIES` | NONE (READ) | `TRANSPARENCY_STATIC_FRAME_SUPPORT` (festes Filmfenster; Auswahl über das Scanrechteck) |
| `WIA_DPS_TRANSPARENCY_STATUS` | NONE (READ) | `LIGHT_SOURCE_READY` bei Gerätepräsenz, sonst `0` |
| `WIA_DPA_FIRMWARE_VERSION` | BSTR | `0.1.0-alpha.1` (Treiber-/Produktversion, zentral aus `SNAPSCAN_PRODUCT_VERSION`) |

## Flatbed-Item

### Scan-Parameter (RW)

| Property | Typbereich | Standard | Engine-Abbildung |
|---|---|---|---|
| `WIA_IPS_XRES` / `WIA_IPS_YRES` | Liste 50/75/100/150/200/300/400/600/1200 | 300 | identisch; `xRes == yRes` erzwungen |
| `WIA_IPS_OPTICAL_XRES/YRES` | NONE (READ) | 2400 | **nur Anzeige** (Hardware-Optik); nicht wählbar, weil die Engine 2400 dpi (Deinterlacer) ablehnt |
| `WIA_IPS_XPOS` / `YPOS` | Range 0 … Max (1/1000 Zoll) | 0 | 1/1000 Zoll → mm |
| `WIA_IPS_XEXTENT` | Range 1 … 8503 | 8503 (≈216 mm) | 1/1000 Zoll → mm |
| `WIA_IPS_YEXTENT` | Range 1 … 11692 | 11692 (≈297 mm) | 1/1000 Zoll → mm |
| `WIA_IPS_MAX_HORIZONTAL_SIZE` / `MAX_VERTICAL_SIZE` | NONE (READ) | 8503 / 11692 | Glasfläche 216 × 297 mm, abgerundet, damit die mm-Rückrechnung nie über der Engine-Validierung liegt |
| `WIA_IPS_CUR_INTENT` | Flag | `WIA_INTENT_IMAGE_TYPE_COLOR` | COLOR → Farbe/24 Bit; GRAYSCALE → Grau/8 Bit; TEXT wird als Grau/8 Bit geliefert (s. `WiaTranslation`) |
| `WIA_IPA_DATATYPE` | Liste {`WIA_DATA_COLOR`, `WIA_DATA_GRAYSCALE`} (RW) | `WIA_DATA_COLOR` | Wird bei Reads aus dem Intent aktualisiert. Ein DATATYPE-Write ohne expliziten Bildtyp-Intent synchronisiert Intent/Tiefe in der Validierung nach (.37, WFS); mit explizitem Intent gewinnt der Intent. LIST ist nötig, weil WFS sonst bei `GetPropertyAttributes` abbricht |
| `WIA_IPA_COMPRESSION` | Liste {`WIA_COMPRESSION_NONE`} (RW) | 0 | Engine liefert unkomprimiertes BMP; WFS schreibt 4107 bei der Formatwahl unbedingt (.37) |
| `WIA_IPA_DEPTH` | Liste {24, 8} (RW) | 24 | muss zum Intent passen (Farbe↔24, Grau↔8), sonst Validierungsfehler |
| `WIA_IPS_PREVIEW` | Liste {FINAL, PREVIEW} (RW) | FINAL | Phasenkennzeichen; Geometrie identisch, Engine scannt mit denselben Parametern |
| `WIA_IPS_SHOW_PREVIEW_CONTROL` | NONE (READ) | `WIA_SHOW_PREVIEW_CONTROL` | Editor zeigt Vorschau-Steuerung |
| `WIA_IPS_BRIGHTNESS` | Range −400 … 400 | 0 | **1:1** Engine-Grenzen (Gamma-Tabellen, D-010) — bewusst keine WIA-übliche −1000…1000-Skalierung |
| `WIA_IPS_CONTRAST` | Range −100 … 400 | 0 | **1:1** Engine-Grenzen |

### Ausgabe-Properties (RW, Auswahl)

| Property | Gültige Werte |
|---|---|
| `WIA_IPA_FORMAT` | `WiaImgFmt_BMP` (Datei), `WiaImgFmt_MEMORYBMP` (Puffer) — sonst nichts |
| `WIA_IPA_TYMED` | `TYMED_FILE` (2), `TYMED_HGLOBAL`/Puffer (1) — passend zum Format |
| `WIA_IPA_FILENAME_EXTENSION` | `BMP` (RW, NONE) |

### Abgeleitete Bildmaße (READ, werden bei jedem Lesen neu berechnet)

| Property | Ableitung |
|---|---|
| `WIA_IPA_CHANNELS_PER_PIXEL` | 3 bzw. 1 |
| `WIA_IPA_BITS_PER_CHANNEL` | 8 |
| `WIA_IPA_PIXELS_PER_LINE` | `XEXTENT/1000 … Zoll × dpi` (gerundet) |
| `WIA_IPA_NUMBER_OF_LINES` | `YEXTENT/1000 … Zoll × dpi` (gerundet) |
| `WIA_IPA_BYTES_PER_LINE` | BMP-Zeilenlänge inkl. Padding auf 4 Byte (`ceil(px×3/4)×4`) |
| `WIA_IPA_ITEM_SIZE` | 54 Byte Kopf + Zeilen × Bytes/Zeile (Datei-BMP) |
| `WIA_IPS_PHOTOMETRIC_INTERP` | `WIA_PHOTO_WHITE_0` |

Die tatsächliche Bildhöhe beim Transfer stammt aus den vom Backend
gelieferten Zeilen (siehe `wia_transfer.md`) — Vorhersage und
Übertragung können daher nie auseinanderlaufen.

## Film-Item (Etappe 8c, D-021)

Zweites Kind der Wurzel (`WIA_CATEGORY_FILM`, SDK-`WiaDef.h`; das
Flatbed-Item bleibt erstes Kind, bestehende App-Reihenfolgen
unverändert). Gleiche Scan-/Ausgabe-Properties wie das
Flatbed-Item, aber mit den Film-Maxima (55×125 mm; `MAX_*_SIZE`,
`PAGE_*`, Rechteck-Ranges) und statt
`WIA_IPS_DOCUMENT_HANDLING_SELECT` (die Quelle ist die
Item-Kategorie selbst):

| Property | Typbereich | Standard | Engine-Abbildung |
|---|---|---|---|
| `WIA_IPS_FILM_SCAN_MODE` | Liste {`WIA_FILM_COLOR_SLIDE` (0), `WIA_FILM_COLOR_NEGATIVE` (1), `WIA_FILM_BW_NEGATIVE` (2)} (RW) | `WIA_FILM_COLOR_SLIDE` | Slide → `PositiveFilm`; Farbnegativ → `ColourNegative` (nur mit Farb-Intent, Engine-Regel); S/W-Negativ → `BWNegative`. Verarbeitung hostseitig (8b), WIA-Apps erhalten das positive Bild |

- Am Flatbed-Item ist `FILM_SCAN_MODE` **nicht** definiert; ein
  Nicht-Slide-Wert dort wird in der Übersetzung ehrlich abgelehnt
  statt ignoriert (`translateSettings`).
- Kein `WIA_DPS_TRANSPARENCY_SELECT`: Eine Positive/Negative-
  Lampenauswahl wird nicht vorgetäuscht (eine TPU-Lampe; der
  Filmtyp steht in `FILM_SCAN_MODE`).
- Begrenzung der WIA-Schicht: Die WIA-Ebene kennt kein
  Epson-HCFG-Byte 138 und bewirbt den 2480-Bereich 55×125 mm; bei
  einem 2580-Gerät mit TPU (55×80 mm) lehnt die Engine einen
  >80 mm hohen Filmscan beim Scanstart ehrlich ab.

## Validierung

`drvValidateItemProperties` folgt dem Sample-Muster
(`wiasCreatePropContext` + `wiasUpdateValidFormat` +
`wiasUpdateScanRect` + `wiasValidateItemProperties`) und prüft
zusätzlich semantisch über dieselbe Übersetzungschicht wie der Scan
(`translateSettings`): dpi-Listenmitgliedschaft, `xRes == yRes`,
Intent/Depth-Kombination, Rechteck innerhalb der Fläche des
jeweiligen Items (Flachbett 216×297 mm bzw. Film 55×125 mm, 8c),
FilmScanMode/Intent-Kombination, Helligkeit/Kontrast-Grenzen. Ungültige Kombinationen werden mit
`WIA_ERROR_INVALID_COMMAND` gemeldet statt still korrigiert. Für
`WIA_IPA_DATATYPE` gilt das ProdScan-Muster: expliziter
Bildtyp-Intent gewinnt; sonst werden Intent (`COLOR`/`GRAYSCALE`)
und Tiefe (24/8) aus dem Datentyp abgeleitet — widersprechen ein
gleichzeitig geschriebener DATATYPE und DEPTH einander, wird
abgelehnt.

Umrechnung: 1/1000 Zoll = 0/1000 mm. `XExtent` wird beim Schreiben
gegen die abgerundete Glasfläche geprüft; Winzig-Überschreitungen
durch Rundung toleriert die Übersetzung um ein Epsilon (0,001 mm).
