# vuescan_comparison.md — Vergleich mit VueScan (Etappe 6b)

Stand: 2026-12-14, Entscheidung 2026-12-15 (D-017): Der
Etappe-6-VueScan-Neuvergleich wurde **nicht** durchgeführt und
wird als akzeptierte, dauerhaft offene Lücke geführt; Etappe 6
ist deshalb auf `GETESTET` gehoben (alle übrigen Kriterien belegt).

## Bereits vorhanden (Etappe 4)

- **Etappe 4, Test C/G:** VueScan-Vergleich bei 300 dpi/Farbe war
  **deckungsgleich** (bis auf VueScan-Trial-Wasserzeichen und
  JPEG-Kompression in der Referenz); VueScan-Vorschau durch Benutzer
  OK, finaler VueScan-Check nach Etappe-4-Betrieb OK (Details:
  `docs/hardware_test.md`, `TEST_STATUS.md`).
- **Etappe 5:** Rollback+VueScan-Gegenprobe erfolgreich (Benutzer).

## Etappe-6-Stand: akzeptierte Lücke (D-017, 2026-12-15)

Für die neuen Fähigkeiten (600/1200/2400 dpi, RGB48, Grey16, BW1)
lag **keine definierte Testvorlage** vor (kein Text/Foto/Grauverlauf/
Feinstruktur/Millimeterpapier/Weißfläche als Vorlage-Set). Per
Entscheidung D-017 wird dieser Vergleich nicht nachgeholt:

- **Nicht durchgeführt:** ein VueScan-Vergleich mit gleicher Vorlage
  für die Etappe-6-Modi/Auflösungen. Ein solcher Vergleich wird
  **nicht** behauptet.
- Die Hardwaretests der Etappe 6 belegen Protokoll, vollständigen
  Transfer, Geometrie und BMP-Köpfe — **kein** Urteil über
  Farbtreue, Schärfe, RGB-Versatz oder Geometrieverzerrung.
- Die Lücke ist als **akzeptiert** markiert (kein offener
  Arbeitsauftrag mehr); die Tabelle unten bleibt als Nachweis
  dessen, was nicht verglichen wurde.

## Nicht durchgeführte Vergleichsliste (akzeptierte Lücke)

| Vorlage | Vergleich bei | Status |
|---|---|---|
| Text | 300 dpi RGB24 | Etappe 4: vorhanden (visuell) |
| Foto | 300/600 dpi RGB24 | offen |
| Grauverlauf | 300 dpi Grey8/Grey16 | offen |
| Feinstruktur | 1200/2400 dpi RGB24 | offen |
| Millimeterpapier | 600/1200 dpi (Geometrie) | offen |
| Weißfläche | Grey16/RGB48 (Rauschen/Offset) | offen |

VueScan-Referenzinstallation bleibt unverändert und wurde durch
Etappe 6 nicht angetastet (nur Rollback-fähiger eigener Treiber
`.39` aktiv, Hamrick-INF `oem31.inf` bleibt im Store).
