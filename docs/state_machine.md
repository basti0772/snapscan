# Zustandsmaschinen: Scannerinitialisierung (Etappe 3) + Scan-Engine (Etappe 4)

Stand: 2026-12-12 · Klassen: `ScannerInitializer` / `ScannerState`
(`include/snapscan/initialization.h`), Übergangslogik
`transitionAllowed()` in `src/initialization/ScannerInitializer.cpp`.
Jeder Übergang wird validiert und mit Grund geloggt
(`[StateMachine] Alt -> Neu (Grund)`); ungültige Übergänge werden
abgelehnt (interner Fehlerpfad, kein stilles Setzen von `Ready`).

## Zustände

| Zustand | Bedeutung |
|---|---|
| `Disconnected` | Kein offenes Gerät (Startzustand). |
| `DeviceDetected` | Kandidat gefunden/geöffnet identifiziert (2480, usbscan). |
| `TransportOpen` | Transport geöffnet, noch keine Scannerprobe. |
| `FirmwareStatusUnknown` | Nächste Probe soll den Firmwarezustand klären. |
| `FirmwareRequired` | INQUIRY: `HWST & 0x02` gesetzt (Bootloader). |
| `FirmwareUploading` | `SEND`-Upload läuft. |
| `FirmwareLoaded` | Firmware geladen bzw. Upload abgeschlossen/verifiziert. |
| `Reconnecting` | Gerät startet nach Upload neu; Neu-Probe (ggf. Reopen). |
| `Initializing` | INQUIRY-/Verifikationssequenz läuft. |
| `WarmingUp` | Lampe/Aufwärmen: TUR-Bereitschaft wird abgewartet. |
| `Ready` | TUR OK + INQUIRY plausibel — erst hier erfolgreich. |
| `Busy` | Gerät meldet Busy/Not-ready (Sense) während Wartephase. |
| `Error` | Terminaler Fehler (oder `Disconnected`); von jedem Zustand erreichbar. |

## Erlaubte Übergänge (außer `→ Error`/`→ Disconnected` von überall)

| Von | Nach |
|---|---|
| `Disconnected` | `DeviceDetected`, `TransportOpen` |
| `DeviceDetected` | `TransportOpen`, `FirmwareStatusUnknown` |
| `TransportOpen` | `FirmwareStatusUnknown`, `Initializing` |
| `FirmwareStatusUnknown` | `FirmwareRequired`, `FirmwareLoaded`, `Initializing` |
| `FirmwareRequired` | `FirmwareUploading` |
| `FirmwareUploading` | `FirmwareLoaded`, `Reconnecting` |
| `FirmwareLoaded` | `Reconnecting`, `Initializing`, `WarmingUp`, `Ready`, `FirmwareStatusUnknown` |
| `Reconnecting` | `FirmwareStatusUnknown`, `Initializing`, `WarmingUp`, `Ready` |
| `Initializing` | `WarmingUp`, `Ready`, `Busy`, `FirmwareRequired`, `FirmwareLoaded` |
| `WarmingUp` | `Ready`, `Busy` |
| `Busy` | `WarmingUp`, `Initializing`, `Ready`, `FirmwareStatusUnknown` |
| `Ready` | `Initializing`, `WarmingUp`, `FirmwareStatusUnknown` |
| `Error` | `DeviceDetected`, `TransportOpen`, `FirmwareStatusUnknown`, `Initializing` |

Selbstübergang (`from == to`) ist immer erlaubt (Status bleibt, nur Log).
Ein Neustart einer Initialisierung aus `Ready`/`Error` ist damit
ausdrücklich vorgesehen (wiederholte Initialisierung, Test C).

## Typische Pfade

- **Firmware schon geladen (Test A):**
  `Disconnected → DeviceDetected → TransportOpen →
  FirmwareStatusUnknown → Initializing → FirmwareLoaded →
  WarmingUp → Ready` (~20 ms an Hardware, 2026-12-12).
- **Kaltstart-Upload (Test B):**
  `… → FirmwareRequired → FirmwareUploading → FirmwareLoaded →
  Reconnecting → FirmwareStatusUnknown → FirmwareLoaded →
  WarmingUp → Ready` (43,1 s an Hardware; Wartezeit = erneutes
  Hochfahren + TUR-Polling, kein künstliches Warten).
- **Busy/Aufwärmen:** `Initializing/WarmingUp → Busy → WarmingUp → Ready`;
  bei Permanent-Busy endet die Sequenz mit Timeout-Fehler (`Error`),
 nie mit `Ready` nur aufgrund abgelaufener Zeit.
- **Abbruch/Fehler:** jeder Zustand `→ Error` mit Meldung + Ursache
  (Transport, Protokoll, Validierung, Timeout, Cancel).

## Invarianten

1. `Ready` nur nach erfolgreichem TUR **und** plausibler INQUIRY in
   derselben Initialisierung — nie aus abgelaufener Zeit.
2. `FirmwareUploading` nur aus `FirmwareRequired` und nur mit
   validierter Referenz-Firmware und expliziter Freigabe.
3. Kein Übergang darf einen Firmware-Upload überspringen oder einen
   unbekannten Zustand als geladen werten (`HWST & 0x02` muss für
   `FirmwareLoaded` nach einem Upload per INQUIRY widerlegt sein).
4. Alle Warte-/Pollschleifen sind timeout- und cancel-begrenzt.

## Scan-Engine-Zustände (Etappe 4, getrennt vom Initialisierer)

Die `ScanEngine` (`include/snapscan/scan.h`) führt eine **eigene**
Maschine (`ScanState`, `transitionTo()` validiert, jeder Wechsel
geloggt + per `onStateChanged` gemeldet). Voraussetzung ist
`Ready` des Initialisierers; die Engine selbst sendet keine
Firmware-Kommandos.

| Zustand | Bedeutung |
|---|---|
| `Idle` | Bereit für einen Scan (Start und nach Abbruch) |
| `WarmingUp` | Lampen-/Bereitschaftsprüfung (begrenztes `waitReady`) |
| `ConfiguringScan` | `RESERVE`/`SET WINDOW`/INQUIRY/Gamma |
| `Calibrating` | Epson-Kalibrierung (48 Zeilen, `docs/calibration.md`) |
| `ScanStarting` | Transferraten-Messung, INQUIRY, `SCAN` |
| `ReceivingImage` | Bilddaten per `READ` empfangen (kein separates `Scanning` im Ist-Ablauf; `Scanning` ist als Zustand vorhanden, wird vom Standardpfad nicht durchlaufen) |
| `ProcessingImage` | Planar → interleaved (hostseitig) |
| `ScanFinishing` | `RELEASE UNIT` + Bereitschafts-Warten |
| `Completed` | Erfolg; von hier ist ein Folgescan möglich |
| `Cancelling` | Abbruchpfad: `RELEASE` best effort → `Idle` |
| `Error` | Fehlerpfad mit `ScanErrorCode` |

Erlaubte Übergänge (Auszug aus `ScanEngine.cpp`): `Idle →
WarmingUp/ConfiguringScan`; `WarmingUp → ConfiguringScan`;
`ConfiguringScan → Calibrating/ScanStarting`; `Calibrating →
ScanStarting`; `ScanStarting → ReceivingImage`;
`ReceivingImage → ProcessingImage`; `ProcessingImage →
ScanFinishing`; `ScanFinishing → Completed`; `Completed/Error →
Idle/WarmingUp/ConfiguringScan` (Wiederholungsscan). `Cancelling`
ist aus **jeder** Phase erreichbar. Fehler werden über `failNow` in
`Error` überführt; ein bereits empfangenes Teilbild wird nie als
Erfolg zurückgegeben. Alle Wartephasen sind timeout-begrenzt
(Engine-Standard: Warm-up 60 s, Finish 30 s; Diag `--timeout`).

Typische Pfade: Erfolg `Idle → WarmingUp → ConfiguringScan →
Calibrating → ScanStarting → ReceivingImage → ProcessingImage →
ScanFinishing → Completed`; Abbruch (Test F) `…ReceivingImage →
Cancelling → Idle` (erneuter Scan danach erfolgreich).
Invarianten: kein `SCAN` ohne `SET WINDOW` + INQUIRY-Geometrie;
kein `Completed` bei unvollständigen Daten; `Cancelling` hebt
`Completed` nie nachträglich auf.
