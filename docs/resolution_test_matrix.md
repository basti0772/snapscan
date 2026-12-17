# resolution_test_matrix.md — Begrenzte Hardwaretests Etappe 6 (2026-12-14)

Alle Läufe mit `snapscan-diag.exe` (Debug), `--timeout 120000`, VueScan
geschlossen, Gerät exklusiv. Hinweis: Der erste Scanversuch nach
Idle-Zeit scheiterte mit 30-s-Bereitschafts-Timeout; nach
`--status` (Aufwärmphase) liefen alle folgenden Läufe fehlerfrei.
Die Scans hatten **keine definierte Testvorlage** (kein Text/Foto/
Millimeterpapier) — nachgewiesen sind vollständiger Transfer,
Geometrie-Abgleich gegen die Geräte-INQUIRY nach `SET WINDOW` und
BMP-Kopf/-Größe, **kein** inhaltliches Bildqualitätsurteil.

## Engine/Diag (direkt, ohne WIA)

| # | dpi | Modus/Tiefe | Fläche | Ergebnis (Ist-Maße) | Rohdaten | Ausgang |
|---|---|---|---|---|---|---|
| 1 | 300 | Colour 8 (RGB24) | 25×25 mm | BMP 24 bpp, Kopf plausibel | vollständig | OK (Referenz) |
| 2 | 300 | Lineart 1 (BW1) | 25×25 mm | 304×295 px, BMP1, 38 B/Zeile | 11210/11210 B | OK |
| 3 | 600 | Colour 8 (RGB24) | 25×25 mm | 592×590 px, BMP24 | 1076256/1076256 B | OK |
| 4 | 1200 | Greyscale 16 | 25×25 mm | 1184×1181 px, **BMP48** (Grau in R=G=B) | 2796608/2796608 B | OK |
| 5 | 2400 | Colour 8 (RGB24) | 25×25 mm | 2364×2366 px, BMP24, Deinterlacer aktiv | 17233560/17233560 B (28 s) | OK |
| 6 | 2400 | Colour 16 (RGB48) | 12×12 mm | 1136×1137 px, BMP48 | 8186016/8186016 B (14,5 s) | OK |
| 7 | 300 | Greyscale 8 | 25×25 mm | 296×295 px, BMP24 | 87320/87320 B | OK |
| 8 | 50 | Colour 8 (RGB24) | 25×25 mm | 52×49 px, BMP24 | 7800/7800 B | OK (2026-12-15) |
| 9 | 75 | Colour 8 (RGB24) | 25×25 mm | 76×73 px, BMP24 | 17100/17100 B | OK (2026-12-15) |
| 10 | 100 | Colour 8 (RGB24) | 25×25 mm | 100×98 px, BMP24 | 30300/30300 B | OK (2026-12-15) |
| 11 | 150 | Colour 8 (RGB24) | 25×25 mm | 148×147 px, BMP24 | 67044/67044 B | OK (2026-12-15) |
| 12 | 200 | Colour 8 (RGB24) | 25×25 mm | 196×196 px, BMP24 | 118188/118188 B | OK (2026-12-15) |
| 13 | 400 | Colour 8 (RGB24) | 25×25 mm | 396×393 px, BMP24 | 479952/479952 B | OK (2026-12-15) |

BMP-Kopfprüfung (Python, alle Dateien): Signatur `BM`, Dateigröße =
Kopf-Feld, Offset 54 (BW1: 62 inkl. Palette), bpp 24/48/1 wie erwartet.
A4 bei 300/600 dpi über die Engine: **bereits in Etappe 4** belegt
(A4@300: 2480×3507 px); **A4@600-Wiederholung 2026-12-15
nachgeholt:** Diag-Scan 210×297 mm/600 dpi/Farbe Exit 0
(4960×7015 px, 104.621.280 B Rohdaten, 37,9 s Gesamtdauer;
`TEST_STATUS.md` Etappe 6).

## WIA (Treiber 0.1.0.39, `oem41.inf`, test-signiert)

| Test | Ergebnis |
|---|---|
| Installation `.39` (eleviert, Benutzer-UAC) | OK, PnP OK, `stisvc` neu gestartet, Log `logs/hw6-install.log` |
| `--properties` | `OPTICAL_XRES/YRES = 2400`, X/Y-Resolution-Default 300, PREVIEW 0 |
| `snapscan-wia-test --scan --dpi 300`, 25×25 mm | **Exit 0**, `wia300.bmp` 262014 B (gleiche Größe wie Diag-Referenz) |
| `snapscan-wia-test --scan --dpi 2400`, 12×12 mm | **Exit 0** (Wiederholung), `wia2400.bmp` 3852254 B, BMP24, 1133×1133 px, Transfer-Status `0x00000000` |

Anmerkung: Der erste 2400-WIA-Lauf beendete den Client-Prozess mit
Exit 1 **nach** vollständigem Transfer und gespeicherter, gültiger
BMP (3852254 B); die Wiederholung desselben Laufs beendete mit
Exit 0. Als Client-/Shutdown-Artefakt geführt (bekanntes
Testclient-UnInitialize-Thema aus Etappe 5), nicht als
Treiber-Transferfehler — Datei und Dienst-Transferstatus waren im
ersten Lauf vollständig und korrekt.

## Capability-Flags

`hardwareTested` in der Tabelle für alle SANE-Stufen
(50/75/100/150/200/300/400/600/1200/2400 dpi) sowie
`hardwareTestedDepths` für Colour {8,16}, Greyscale {8,16},
Lineart {1} — gesetzt (300/600/1200/2400 am 2026-12-14,
50/75/100/150/200/400 am 2026-12-15 klein nachgeholt, je
Exit 0; BMP-Köpfe der Nachhol-Läufe per Python-Parser
valide). Nicht hardware-getestet bleiben nur unbelegte
Stufen (800/1600/4800 als X=Y) — von der Engine abgelehnt.
