# Transparency Unit (TPU) — Etappe 8a/8b

Stand: 2026-12-15, aktualisiert 2026-12-16 · Umsetzung: zentrale
Capability-Tabelle (`capabilities.h/.cpp`), `ScanEngine`
(Validierung, SET WINDOW, Kalibrierung), Diag
`--list-sources`/`--transparency-info`. Details zur Kalibrierung:
`docs/film_calibration.md`; zur Filmverarbeitung:
`docs/film_processing.md`; zum Stand der Tests:
`docs/film_scan_test_matrix.md`.

## Herkunft (verbindlich)

Alle TPU-Fakten stammen aus dem **SANE-snapscan-Backend**
(sane-backends, **Version 1.4.53 / Build 53**, master-HEAD
`32c762f94014d4a0b2430e35f6613587aad3196c`, Dateien am 2026-12-15 von
GitLab `raw/master` geladen). Kein Kommando wurde erfunden; es werden
ausschließlich die bereits bestätigten Kommandos benutzt
(INQUIRY/SET WINDOW/READ/SEND/SCAN/RELEASE, s. `docs/scanner_protocol.md`).

| Fakt | SANE-Datei | Funktion/Ort |
|---|---|---|
| HCFG aus INQUIRY-Byte 37 (`INQUIRY_HCFG`) | `snapscan-scsi.c` | `inquiry()` (`pss->hconfig = pss->buf[37]`) |
| `HCFG_TPO 0x20`, `HCFG_ADF 0x40` | `snapscan.c` | Defines (Z. 116–123) |
| „Transparency Adapter“ nur bei HCFG_TPO in der Optionsliste | `snapscan-options.c` | OPT_SOURCE-Initialisierung (`if (ps->hconfig & HCFG_TPO)`) |
| Bereich 2480: 55 × 125 mm | `snapscan-options.c` | `x_range_tpo_2480`/`y_range_tpo_2480` |
| 2580-Umschaltung: Epson-HCFG Byte 138 Bit `0x20` → 55 × 80 mm | `snapscan-options.c` | `init_tpo_range()`, PERFECTION2480-Zweig |
| Umschaltung auf Durchlicht: Operationsmodus-Bit `0x08` | `snapscan-scsi.c` | `set_window()` (`if (source == SRC_TPO) source |= 0x08`) |
| Zweiter Kalibrierpass nur TPO: `READ`/`SEND 0x89`, 128 Zeilen | `snapscan-scsi.c` | `calibrate_epson()`, `READ_CALIBRATION_BLACK 0x89`, `NUM_CALIBRATION_LINES_EPSON_BLACK 128` |

## Technische Festlegungen (8a)

- **Erkennung:** `INQUIRY`-HCFG Bit `0x20` (aus 120- und 139-Byte-,
  übertragbarkeit wie Flatbed). Die Engine prüft die Anwesenheit in der
  INQUIRY-Vorprobe **vor** Warm-up/SET WINDOW und lehnt sonst mit klarer
  Meldung ab („Durchlichteinheit nicht erkannt“) — gearbeitet wird nie
  gegen die falsche Lampe. Es gibt keine gleichzeitigen Lampen-Modi:
  pro Scan genau ein Operationsmodus-Bit (0x08 nur bei Transparency).
- **Bereich:** Validierung gegen die Tabellen-Fläche der Quelle
  (Transparency 55×125 mm); nach SET WINDOW zusätzlich gegen die
  Ist-Werte der 139-Byte-INQUIRY (2580-Bereich 55×80 wird dann wirksam).
  Anders als SANE (still klemmen) lehnt diese Engine ehrlich ab.
- **Auflösungen/Tiefen:** dieselbe SANE-Liste wie Flatbed
  (50–2400 dpi; Colour 8/16, Greyscale 8/16, Lineart 1) — SANE kennt
  keine quellenspezifische Liste. Ob 2400-dpi-Film am Gerät planbar ist,
  ist **hardware-offen** (Mock belegt die reine Geometrieplanung).
  4800 bleibt der Micro-Step-Subscan (kein X/Y-Wert), auch für Film.
- **Filmtyp vs. Quelle:** PositiveFilm/ColourNegative/BWNegative sind
  Software-Interpretationen (Etappe 8b), keine Hardware-Modi. Seit 8b
  invertiert die Engine Negativtypen hostseitig (Basis/Maske,
  `docs/film_processing.md`); Rohdaten bleiben per
  `filmProcessing=false` jederzeit ausgebbar. Das Gerät erhält
  unverändert dasselbe Transparency-Kommando.
- **Staub/Kratzer:** **Kein Digital-ICE/IR-Angebot.** Für den 2480 ist
  eine IR-Quelle im SANE-Befund nicht dokumentiert; ein Hardware-
  Verfahren wird nicht behauptet. Software-Defektentfernung bleibt
  spätere Option (nicht Etappe 8a–c Kern).

## Gerätebefund (dieser Rechner, 2026-12-15)

`snapscan-diag --transparency-info` (nur INQUIRY, kein Scan):
HCFG `0xBD` → TPO-Bit gesetzt, ADF-Bit nicht gesetzt;
Epson-HCFG (Byte 138) `0x01` → 2480-Bereich **55 × 125 mm**.
Exit 0. Das ist ein Erkennungsnachweis, **kein** Filmscan-Nachweis.

## Windows-Integration (8c, D-021)

- **TWAIN:** `ICAP_LIGHTPATH=TWLP_TRANSMISSIVE` schaltet auf die
  TPU um (DS-UI: Quelle „Durchlicht (TPU, Film)“ + Filmtyp-Auswahl);
  die Engine prüft das HCFG-Bit beim Scan und lehnt ohne TPU
  ehrlich ab. `ICAP_PHYSICALWIDTH/HEIGHT` melden dann 55×125 mm.
- **WIA:** `WIA_CATEGORY_FILM`-Item (55×125 mm) mit
  `WIA_IPS_FILM_SCAN_MODE`; Wurzel bewirbt `FILM_TPA` +
  `TRANSPARENCY_STATIC_FRAME_SUPPORT` (Details:
  `docs/wia_properties.md`). Die WIA-Ebene bewirbt den
  2480-Bereich; die echte (ggf. 2580-) Fläche prüft die Engine
  beim Scan nach.
- **Paketstand:** TWAIN-`.ds` (x86/x64) und WIA `0.1.0.43` sind
  8c-Stand und wurden 2026-12-16 **installiert** (TWAIN-`.ds`
  8c-Release; WIA test-signiert, `oem45.inf`; Validierung OK,
  Details `TEST_STATUS.md`/Fallstrick 22). Keine
  Hardware-Filmscans in 8c (kein Halter/Film).

## Offene Hardwarepunkte (8a/8b/8c)

- Echter Filmscan (Dia im Rahmen) inkl. manipulationssicherer
  Lampe/Kalibrierung an der Hardware — abhängig von verfügbarem
  Filmmaterial/Halter (s. Testmatrix).
- Verhalten ohne eingelegten Halter/ohne TPU-Deckel ist **ungeklärt**
  und wird nicht durch Probescans „erforscht“, solange kein Halter
  bereitliegt.
- Konkrete nutzbare Filmfenster-Geometrie (z. B. Dia-Frame 36×24 mm)
  ist eine Anwendereingabe, keine Geräteangabe; die Engine kennt nur
  den SANE-Bereich.
