# Scan-Engine (Etappe 4)

Stand: 2026-12-12 · Bibliothek: `SnapScanScan`
(`include/snapscan/scan.h`, `src/scan/ScanEngine.cpp`), Bildverarbeitung:
`SnapScanImage` (`include/snapscan/image.h`, `src/image/`).
Ablauf im Detail: `docs/scan_sequence.md`; Kalibrierung:
`docs/calibration.md`; Bildformat: `docs/image_format.md`.

## Zweck und Abgrenzung

`ScanEngine` führt einen vollständigen Scan des Epson Perfection 2480
Photo aus und liefert das Ergebnis als interleaved RGB- bzw.
Graustufenbild. Sie ist **unabhängig** von WIA, TWAIN, Console-UI und
Dateiformat: Der Aufrufer übergibt `ScanParameters`, erhält über
`ScanCallbacks` Zustand/Fortschritt/Fehler (und optional fertige
Bildzeilen) und entscheidet selbst über Ablage (z. B. BMP durch den
Diag, später WIA-Transfer). **Kein WIA/TWAIN-, kein GUI-Code** in
Etappe 4; die Callbacks sind die Vorbereitung dafür
(`docs/wia_integration_plan.md`).

Voraussetzung ist ein geöffneter Transport mit geladener Firmware
(über `ScannerInitializer` auf `Ready`). Die Engine prüft das per
INQUIRY (120 Byte) vor jedem Scan selbst nach und sendet ohne
geladene Firmware keine zustandsändernden Kommandos.

## Öffentliche Typen

| Typ | Zweck |
|---|---|
| `ScanParameters` | Alle Scanwünsche an einem Ort (s. u.) |
| `ScannerCapabilities` | Aus der 139-Byte-INQUIRY nach `SET WINDOW` abgeleitete Ist-Werte (Geometrie, Chroma, Auflösung) |
| `validateScanParameters()` | Reine Prüfung ohne Hardwarezugriff |
| `ScanState` / `scanStateName()` | Phasen der Engine (eigene Maschine, getrennt vom Initialisierer) |
| `ScanProgress` | Phase, Bruchteil, Zeilen/Byte empfangen/gesamt, Zeit |
| `ScanCallbacks` | `onStateChanged`, `onProgress`, `onImageLine`, `onError` |
| `ScanOptions` | Warm-up-/Finish-Timeouts, Chunk-Größe, `keepRawPlanar`, `cancelFlag` (`std::atomic<bool>*`, thread-safe) |
| `ScanResult` | Fehler, Ist-Fähigkeiten, Bild, optional Rohdaten, Phasendauern, empfangene/erwartete Bytes, Byte/s |
| `ScanErrorInfo` / `ScanErrorCode` | Strukturierte Fehler: `InvalidParameters`, `UnsupportedParameter`, `ScannerNotReady`, `CalibrationFailed`, `WarmupTimeout`, `ProtocolError`, `TransportDisconnected`, `IncompleteImage`, `WrongLineLength`, `CorruptImageData`, `Cancelled` |

## Parameter (`ScanParameters`)

- Auflösung: `horizontalDpi`/`verticalDpi` (müssen gleich sein —
  SANE nutzt einen `res`-Wert), Quelle: `resolutions_2400`
  (50/75/100/150/200/300/400/600/1200/2400).
- Modus: `Colour` oder `Greyscale`; Bit-Tiefe `bitDepth` (nur 8).
- Quelle: nur `Flatbed` (s. Einschränkungen).
- Geometrie in **Millimetern**: `xMm`, `yMm`, `widthMm`, `heightMm`
  (Umrechnung in Geräteeinheiten wie SANE `set_window()`:
  `pos_factor` 1200 bis 1200 dpi, sonst 2400;
  `(int)(pos_factor * 0.03937 * mm)`, Breite/Länge mind. 75 Einheiten).
  Maximum Flatbed: 216 × 297 mm.
- `brightness` (−400…400 %), `contrast` (−100…400 %), `gamma`
  (0…4, Standard 1,8): wirken wie in SANE über die heruntergeladenen
  Gamma-Tabellen, **nicht** über `SET WINDOW` (dort konstant 128).
- SANE-Standards: `qualityCalibration = true`,
  `measureTransferRate = true`, `preview = false`,
  `highQuality = false` (2480 nutzt in `SET WINDOW` ohnehin `0xC0`).

### Unterstützt / abgelehnt (Etappe 4)

Unterstützt: Flatbed, Farbe/Grau, 8 Bit, 50–1200 dpi, volle
A4-Fläche, Helligkeit/Kontrast/Gamma über Gamma-Tabellen,
Epson-Qualitätskalibrierung, Transferraten-Messung.

Abgelehnt mit `UnsupportedParameter`/`InvalidParameters` (kein
Hardwarezugriff, kein stiller Fallback):

- 2400 dpi (2480-Deinterlacer nicht implementiert — Ausgabe wäre
  geometrisch falsch),
- 16 Bit/Kanal,
- Transparency/TPO (braucht zweiten Schwarzpegel-Kalibrierpass) und ADF,
- Auflösungen außerhalb der Liste, `horizontalDpi != verticalDpi`,
  Scanflächen außerhalb 216 × 297 mm oder negativer Position,
  Helligkeit/Kontrast/Gamma außerhalb der Bereiche.

## Ablauf (Kurzform)

Validierung → INQUIRY-Vorprobe (Firmware geladen?) → begrenztes
Warten auf Bereitschaft → `RESERVE UNIT` → `SET WINDOW` (begrenztes
Busy-Retry) → INQUIRY 139 + Geometrieprüfung → Gamma-Download →
Epson-Kalibrierung → Transferraten-Messung → INQUIRY 139 → `SCAN` →
Bilddaten per `READ` in Chunks empfangen (Mengen-/Längenprüfung) →
planare Daten hostseitig entflochten → `RELEASE UNIT` + begrenztes
Bereitschafts-Warten. Jeder Schritt ist einzeln protokolliert und
zeitlich begrenzt; es gibt keine Endlosschleifen und keine
unbegrenzten Wiederholungen. Details: `docs/scan_sequence.md`.

## Abbruch

Ein gesetztes `cancelFlag` (z. B. Ctrl-C im Diag) wird zwischen
allen Phasen und Chunks geprüft; der Zustand wechselt nach
`Cancelling`, die Engine sendet best-effort `RELEASE UNIT` und geht
nach `Idle` zurück — ein neuer Scan ist danach möglich (Hardwaretest
F). Ein Abbruch nach dem letzten Empfangschunk, aber vor der
Verarbeitung, wird ebenfalls noch beachtet. Es wird **keine**
unvollständige Datei als Erfolg geschrieben (der BMP-Schreiber liegt
außerhalb der Engine; der Diag schreibt nur bei `result.ok`).

## Ergebnisse und Zeiten

`ScanResult` führt je Phase die Dauer (Warm-up, Konfiguration,
Gamma, Kalibrierung, Transferrate, Scan-Start, Empfang,
Verarbeitung, Abschluss, gesamt) plus empfangene/erwartete
Rohbytes und die mittlere Empfangsrate. Erreichte Hardwarewerte
(300 dpi): kleiner Scan ≈ 0,49 MB/s Empfang, A4 ≈ 1,71 MB/s; die
Anteile stehen in `TEST_STATUS.md`/`docs/hardware_test.md`. Die
Engine selbst macht keine Hexdump-Ausgaben von Bilddaten; Rohdaten
bleiben nur mit `keepRawPlanar` (Diagnose `--raw-output`) erhalten.

## Tests

Mock-Tests ohne Hardware decken u. a. ab: ungültige/nicht
unterstützte Parameter, Firmware fehlt, fehlerhafte
Geräteantwort, USB-Disconnect, Warm-up-Timeout, falsche Zeilenlänge,
Kalibrierfehler (Busy), unvollständiges Bild, erfolgreiche
Farb-/Grauscan-Sequenzen (mit und ohne Kalibrierung/
Transferraten-Messung), Abbruch vor Start und während der
Kalibrierung, Wiederholungsscan, Rohdaten-Erhalt
(`tests/test_main.cpp`, 143 Prüfungen gesamt).
