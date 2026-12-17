# Film-Scan-Testmatrix (Etappe 8)

Stand: 2026-12-16 (8b/8c synthetisch abgeschlossen, D-020/D-021; Benutzerangabe
2026-12-15: kein Halter/Film verfügbar) · Hardwaretests nur, soweit
Filmmaterial/Halter verfügbar sind. Simulierte Ergebnisse werden
**nie** als Hardware-Ergebnisse geführt.

## Hardwaretests A–H

| Test | Inhalt | Voraussetzung | Status 2026-12-15 |
|---|---|---|---|
| A | TPU-Erkennung (`--transparency-info`, nur INQUIRY) | Gerät | **bestanden**: HCFG `0xBD`, TPO-Bit gesetzt, Epson-HCFG `0x01` ⇒ 55×125 mm, Exit 0 |
| B | Dia/Positivfilm klein (z. B. 36×24 mm, 300 dpi RGB24) | Dia + Halter/Deckel | **ausstehend** — kein Halter/Film verfügbar (Benutzerangabe 2026-12-15) |
| C | S/W-Negativ (Invertierung) | S/W-Negativ + Halter | ausstehend (Verarbeitung 8b synthetisch belegt; Hardware fehlt) |
| D | Farbnegativ (Maskenkorrektur) | Farbnegativ + Halter | ausstehend (Verarbeitung 8b synthetisch belegt; Hardware fehlt) |
| E | 48-Bit-TIFF (RGB48, 1200 dpi klein) | Dia + TIFF-Schreiber | ausstehend (TIFF-Schreiber synthetisch belegt; Hardware fehlt) |
| F | Quellenwechsel TPU → Flatbed (Regression) | Gerät (+ ggf. Dia) | Mock-belegt (8a); Hardware ausstehend |
| G | TWAIN 32/64 + WIA mit Filmquelle | 8c-Implementierung + Installation + Halter/Film | **Mock-belegt (8c, D-021):** TWAIN 143/143 je Arch., WIA 83/83 (Übersetzung + simulierte Inversion); Hardware/App-Filmtest ausstehend (Pakete 2026-12-16 installiert; Schritt-2-Flachbett-Regression TWAIN x86/x64 + WIA Exit 0; WIA-Film-Item live mangels Client-Auswahl nicht ausgelesen; kein Halter/Film) |
| H | VueScan-Vergleich mit definierter Vorlage | Dia + VueScan (Referenz unverändert) | ausstehend |

## Simulierte Tests (Mock, keine Hardware)

Etappe 8a (`snapscan-tests`, Debug+Release x64): Tabellenquellen/
Filmtypen, HCFG-Erkennung inkl. 2580-Bereichsumschaltung, quellen-
bezogene Validierung, fehlende TPU (Ablehnung vor SET WINDOW),
vollständiger TPO-Mockscan (SET-WINDOW-Bit `0x08`, Pässe
`0x82`+`0x89`, Bild aus INQUIRY-Geometrie), Rückkehr zu Flatbed.

Etappe 8b (2026-12-16, `snapscan-tests` **245/245** x64
Debug+Release, Core-CTest 3/3 grün): BW-Invertierung,
keine Doppel-Invertierung (`alreadyInverted`), Roh-Passthrough,
Farbnegativ mit manueller/automatischer Basis (Rand-Median mit
Ausreißer), ohne-Maske-Modus, 16-Bit-Werterhalt (32768-Fall),
1-Bit-Invertierung, `cropImage()`-Rahmen, Engine-Mockscans
Farbnegativ + Rohvariante, TIFF RGB48/Grau mit bekannten Pixeln.
TWAIN-Mock x86/x64 Debug+Release je **116/116** (Staging gebaut,
nicht installiert).

Etappe 8c (2026-12-16): TWAIN-Mock **143/143** je Architektur/
Konfiguration (LIGHTPATH/FILMTYPE, PHYSICALWIDTH je Quelle,
Transparency-Mapping, Negativ-auf-Flachbett-Ablehnung, simulierte
Filmverarbeitung); `snapscan-wia-tests` **83/83** (FilmItem/
FILM_SCAN_MODE-Übersetzung, Flächen 55×125 mm, simulierte
Inversion); Core **245/245**, CTest 3/3 je Konfiguration. Pakete
2026-12-16 installiert (TWAIN-`.ds` x86/x64, WIA `0.1.0.43`/
`oem45.inf`, Validierung OK) — keine Hardware-/App-Filmtests
(kein Halter/Film).

## Offen / ungeklärt

- Filmhalter, TPU-Deckel und Testmaterial: Benutzerangabe
  2026-12-15 — **kein Halter/Film verfügbar**. Ohne diese Punkte
  bleiben B–H ausstehend; keine leeren Probescans.
- Verhalten ohne Halter/Deckel: **ungeklärt**, wird nicht erraten.
- 2400-dpi-Film und konkrete Dia-Fenstergeometrie: hardware-offen
  (nur SANE-Bereich bekannt).
