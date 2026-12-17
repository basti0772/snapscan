# WIA-Integrationsplan (Vorbereitung, keine Implementierung)

Stand: 2026-12-12 · Status: **Planung für Etappe 5/6** — in Etappe 4
wurde **kein** WIA-Code gebaut (keine WIA-Abhängigkeit in den
Bibliotheken, kein Minidriver, keine INF, keine Treiberänderung).

> **Nachtrag Etappe 5 (2026-12-12):** Die WIA-Implementierung ist
> erfolgt (5a/5b) — maßgeblich sind jetzt `docs/wia_architecture.md`,
> `docs/wia_properties.md`, `docs/wia_transfer.md` und
> `docs/driver_installation.md`. Dieser Plan bleibt als
> Entscheidungsgrundlage (Engine-Callbacks, Bauform) historisch
> gültig; Aussagen wie „kein Minidriver“ gelten nur für Etappe 4.

## Was Etappe 4 dafür bereits liefert

Die Scan-Engine (`SnapScanScan`) ist transport- und
oberflächenunabhängig und deckt die Bausteine ab, die ein späterer
WIA- oder sonstiger Frontend-Treiber braucht:

| WIA-Bedarf | Vorhandene Etappe-4-Basis |
|---|---|
| Gerät öffnen/schließen, Bereitschaft | `SnapScanTransport` + `ScannerInitializer` (Firmware-Upload, `Ready`) |
| Fähigkeiten abfragen | `ScannerCapabilities` aus der 139-Byte-INQUIRY (Auflösungen, Geometrie, Chroma) |
| Parameter setzen/prüfen | `ScanParameters` + `validateScanParameters()` (klare Ablehnung nicht unterstützter Werte) |
| Scan auslösen, Daten blockweise abholen | `ScanEngine::scan()` mit `onImageLine`-Callback (interleaved RGB/Grau, je Zeile) und Fortschritt in `ScanProgress` |
| Fortschritt/Zustand/Fehler melden | `onStateChanged`/`onProgress`/`onError`, strukturierte `ScanErrorCode`s, `ScanResult` |
| Abbrechen | Thread-sicheres `cancelFlag` (`std::atomic<bool>`), Zustand `Cancelling`, best-effort `RELEASE UNIT` |

Der Diag (`--scan`) ist ein Referenz-Frontend auf genau dieser
Schnittstelle (Console-Fortschritt, BMP-Ablage) und beweist die
Callback-Kette an Hardware.

## Geplante Abbildung auf WIA (Entwurf)

- WIA-Property-Set (Flachbett-Eigenschaften: horizontale/vertikale
  Auflösung, horizontale/vertikale Ausdehnung in mm bzw. Twips,
  aktuelle Absicht Farbe/Grau, Bit-Tiefe je Kanal, Helligkeit/
  Kontrast) → `ScanParameters`. Die mm-Geometrie der Engine ist
  dafür die natürliche Einheit; Umrechnung auflösungsabhängig
  dokumentieren (300 dpi: 1 mm ≈ 11,81 px; Ist-Werte kommen aus
  dem INQUIRY-Nach-SET-WINDOW, nicht aus der Anforderung).
- Nicht unterstützte WIA-Wünsche (2400 dpi ohne Deinterlacer,
  16 Bit, TPO/ADF, Dia/Transparenz) werden in Etappe 5/6 als
  explizite „unsupported“-Fehler abgebildet, nie still ersetzt.
- Datentransfer: Die Engine puffert aktuell die Rohdaten planar
  (A4 ≈ 26 MB) und liefert verarbeitete Zeilen per Callback. Für
  einen echten WIA-`Transfer`-Strom ist zu entscheiden, ob der
  Callback je Zeile ausreicht oder ein zusätzlicher
  Chunk-Callback während des Empfangs nötig wird (Streaming statt
  Pufferung) — erst in der WIA-Etappe festlegen, nicht vorweg.

## Offene Entscheidungen vor jeder WIA-Implementierung

1. **Form (O-005):** Eigenständiges Programm/Bibliothek weiter
   (CLI ist Stand) oder WIA-Minidriver, damit beliebige
   Windows-Anwendungen scannen können? Die aktuelle
   Hamrick-`usbscan.sys`-Bindung stellt **keinen** WIA-Minidriver
   bereit; ein eigener Minidriver wäre ein separates Paket.
2. **Treiber/Signatur (O-006):** Signierter Katalog nötig
   (Attestation über Partner Center); Testmodus ist keine
   Vertriebslösung. Keine Umbindung des Bestandsgeräts ohne
   ausdrückliche Freigabe (VueScan bleibt Referenz).
3. **Lizenz (O-007):** SANE-Ableitung voraussichtlich
   GPL-2.0-or-later; Microsoft-WIA-Samples sind MS-PL — Komponenten
   getrennt halten, Samples nur als Referenz bzw. unter MS-PL.
   Firmware/Treiberdateien Dritter nie redistribuieren.
4. **Funktionslücken aus Etappe 4:** 2400-dpi-Deinterlacer,
   16 Bit, TPO/ADF und TIFF sind Voraussetzungen bzw. eigene
   Teilaufgaben, bevor sie als WIA-Eigenschaften angeboten werden
   dürfen.

## Empfohlene Reihenfolge

Etappe 5 (Parameter/Fehler vervollständigen, auf der
Callback-Schnittstelle aufsetzen) → Entscheidung O-005 →
ggf. Etappe 6 mit WIA-Minidriver-Prototyp in einem separaten,
signierfähigen Paket; die Engine selbst bleibt unverändert
wiederverwendbar. Bis dahin bleibt `snapscan-diag --scan` der
eigenständige, hardwaregetestete Scanweg ohne VueScan.
