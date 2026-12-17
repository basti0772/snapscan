# TWAIN-Capabilities (Etappe 7, Film-Caps Etappe 8c)

Stand: 2026-12-16 (8c, D-021). Einzige Quelle der Werte ist die zentrale
Capability-Tabelle (Etappe 6, D-014; `include/snapscan/capabilities.h`).
Die TWAIN-Schicht (`TwainCapabilities.cpp`, `TwainCapabilitiesSet.cpp`)
leitet alle Werte daraus ab — keine zweite Tabelle, keine erfundenen
oder still ersetzten Werte.

## Unterstützte Capabilities (`CAP_SUPPORTEDCAPS`)

`CAP_SUPPORTEDCAPS`, `CAP_XFERCOUNT`, `CAP_UICONTROLLABLE`,
`CAP_DEVICEONLINE`, `CAP_FEEDERENABLED`,
`ICAP_XRESOLUTION`, `ICAP_YRESOLUTION`, `ICAP_XNATIVERESOLUTION`,
`ICAP_YNATIVERESOLUTION`, `ICAP_UNITS`, `ICAP_PHYSICALWIDTH`,
`ICAP_PHYSICALHEIGHT`, `ICAP_SUPPORTEDSIZES`, `ICAP_PIXELTYPE`,
`ICAP_BITDEPTH`, `ICAP_BITORDER`, `ICAP_PIXELFLAVOR`, `ICAP_PLANARCHUNKY`,
`ICAP_BRIGHTNESS`, `ICAP_CONTRAST`, `ICAP_GAMMA`, `ICAP_THRESHOLD`,
`ICAP_XFERMECH`, `ICAP_COMPRESSION`, `ICAP_IMAGEFILEFORMAT`,
`ICAP_LIGHTPATH`, `ICAP_FILMTYPE` (8c).

## Operationen und Container

- Nachrichten: `MSG_GET` (unterstützte Werte), `MSG_GETCURRENT`,
  `MSG_GETDEFAULT`, `MSG_SET`, `MSG_RESET`, `MSG_QUERYSUPPORT`.
- Container: `TW_ONEVALUE`, `TW_ARRAY`, `TW_ENUMERATION`, `TW_RANGE`
  (je nach Capability, `TWTY_UINT16`/`TWTY_FIX32`/`TWTY_BOOL`).
- Ungültiger Wert → `TWRC_FAILURE` + `TWCC_BADVALUE` (10);
  unbekannte Capability → `TWCC_BADCAP` (6).
- Defaults (`MSG_GETDEFAULT` bleibt auch nach `MSG_SET` stabil):
  Pixeltyp RGB, XFERMECH MEMORY, 300 dpi (X=Y), Einheiten Zoll,
  Übertragungsanzahl 1, Helligkeit/Kontrast 0, Gamma 1,8.

## Auflösungen

- Werte aus der Tabelle: 50, 75, 100, 150, 200, 300, 400, 600, 1200,
  2400 dpi (X und Y). `ICAP_XNATIVERESOLUTION`/`ICAP_YNATIVERESOLUTION`
  = 2400 (optisches Maximum, SANE/Hersteller).
- 800/1600/4800 dpi werden **ehrlich abgelehnt** (`TWCC_BADVALUE`) —
  nicht gelistet, nicht interpoliert. 4800 dpi wird nicht als X=Y
  angeboten (Etappe 6).
- X und Y dürfen sequenziell gesetzt werden (Apps setzen typischerweise
  erst X, dann Y); der X=Y-Abgleich erfolgt beim Scanstart über
  `buildScanParameters`/Engine-Validierung. Ungleiche X≠Y ist nicht
  belegt unterstützt und wird beim Scanstart ehrlich abgelehnt.

## Pixeltyp und Tiefe

| Modus | `ICAP_PIXELTYPE` | Tiefe je Kanal (`ICAP_BITDEPTH`) | Kanäle |
|---|---|---|---|
| Farbe | `TWPT_RGB` (2) | 8 / 16 (16 nur MEMORY/FILE) | 3 |
| Grau | `TWPT_GRAY` (1) | 8 / 16 (16 nur MEMORY/FILE) | 1 |
| S/W | `TWPT_BW` (0) | fest 1 | 1 |

- Graustufen-Tiefe `supportedBitDepths(pixelType, xferMech)`:
  NATIVE bietet nur 8 Bit/Kanal (DIB-Standard) — dadurch gibt es **keine
  stille 48→24-Reduktion**: Wer 16 Bit mit NATIVE anfordert, bekommt einen
  Fehler statt eines reduzierten Bildes.
- `ICAP_BITORDER` = `TWBO_LSBFIRST` (BW-Packing der Engine),
  `ICAP_PIXELFLAVOR` = `TWPF_CHUNKY`, `ICAP_PLANARCHUNKY` = `TWPC_CHUNKY`.
- Kein Feeder (kein ADF): `CAP_FEEDERENABLED` ist gelistet und meldet
  immer FALSE; `TRUE` setzen wird abgelehnt. Kein Duplex.

## Quelle und Filmtyp (Etappe 8c, D-021)

- `ICAP_LIGHTPATH` (Enumeration `TWLP_REFLECTIVE` = Flachbett /
  `TWLP_TRANSMISSIVE` = TPU-Durchlicht; Konstanten aus der offiziellen
  `twain.h` 2.4) → Hardware-`ScanSource`. Default `REFLECTIVE`.
  SET klemmt den Scanrahmen in die neue Quellenfläche.
- `ICAP_FILMTYPE` kennt nur `TWFM_POSITIVE`/`TWFM_NEGATIVE`
  (verlustbehaftete Projektion des feineren Engine-`FilmType`):
  Beim SET entscheidet der dann aktuelle Pixeltyp (RGB →
  `ColourNegative`, sonst → `BWNegative`); beim GET liefern beide
  Negativtypen `NEGATIVE`. Der interne `FilmType` (UI-Auswahl,
  3 Stufen) bleibt erhalten. Filmverarbeitung läuft über die
  Engine (8b, `docs/film_processing.md`); Rohdaten bleiben über
  PositiveFilm/Engine-API möglich, TWAIN-Apps erhalten das
  positive Bild.
- Negativ-Filmtyp auf dem Flachbett wird beim Scanstart ehrlich
  abgelehnt (Engine-Validierung); unbekannte Werte →
  `TWCC_BADVALUE`.
- Vorschau (`runPreview`) läuft quellenabhängig als Roh-Grau ohne
  Filmtyp-Interpretation (volle Quellenfläche; manuelle Auswahl
  bleibt möglich).

## Maße und Einheiten

- `ICAP_UNITS` Default `TWUN_INCHES`; `TWUN_CENTIMETERS`, `TWUN_MILLIMETERS`,
  `TWUN_PIXELS` werden in `DAT_IMAGELAYOUT`/`ICAP_PHYSICALWIDTH|HEIGHT`
  korrekt umgerechnet (mm-Basis je nach Quelle, s. u.).
- `ICAP_PHYSICALWIDTH/HEIGHT` folgen der gewählten Quelle
  (8c): Flachbett 216 × 297 mm, Transparency (TPU 2480)
  55 × 125 mm (`sourceMaxAreaMm`, zentrale Tabelle) — in der
  jeweils aktuellen Einheit gemeldet.
- `ICAP_SUPPORTEDSIZES` meldet `TWSS_NONE` (freies Rechteck via
  `DAT_IMAGELAYOUT`), da kein ADF existiert.
- `TwainTranslation` rechnet FIX32↔`double` und mm/cm/Zoll/Pixel;
  negative FIX32-Werte werden spec-konform (Zweierkomplement) kodiert
  (per Test belegt, z. B. −400,0).

## Bildparameter

- `ICAP_BRIGHTNESS` −400…400, `ICAP_CONTRAST` −100…400 (Engine-Grenzen,
  1:1 wie WIA), `ICAP_GAMMA` 0,01…4,00 (je Kanal firmwarebasiert),
  `ICAP_THRESHOLD` 0…100 (nur für S/W wirksam). Bereichsüberschreitung →
  `TWCC_BADVALUE`.
- `ICAP_COMPRESSION` fest `TWCP_NONE`; `ICAP_IMAGEFILEFORMAT` meldet
  `TWFF_BMP` (FILE-Transfer schreibt BMP).
- `CAP_XFERCOUNT` = 1 (einzelne Flatbed-Scans), `CAP_UICONTROLLABLE` = TRUE
  (eigene Oberfläche vorhanden), `CAP_DEVICEONLINE` spiegelt die
  Backend-Erreichbarkeit (FALSE ohne Gerät → App zeigt ehrlich „offline“).

## Testabdeckung

`tests/twain_test_main.cpp`: SUPPORTEDCAPS als ARRAY, QUERYSUPPORT-Bits
(SET/GET/RESET), GETDEFAULT-Stabilität, ungültige Werte
(`TWCC_BADVALUE`/`TWCC_BADCAP`), 800-dpi-Ablehnung, sequenzielles
X/Y-Setzen, Brightness-Bereich + RESET, Feeder-FALSE-Verhalten,
FIX32/Einheiten-Umrechnungen, X≠Y- und 16-Bit-NATIVE-Ablehnung beim
Scanstart (`buildScanParameters`); 8c zusätzlich:
LIGHTPATH/FILMTYPE GET/SET/RESET/QUERYSUPPORT, Filmtyp-Projektion,
quellenabhängige PHYSICALWIDTH, Transparency-Parameter-Mapping,
Negativ-auf-Flachbett-Ablehnung, simulierte Filmverarbeitung
(143 Prüfungen je Architektur/Konfiguration, Stand 2026-12-16).
