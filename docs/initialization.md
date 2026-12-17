# Initialisierung (Etappe 3)

Stand: 2026-12-12 · Bibliothek: `SnapScanInitialization`
(`include/snapscan/initialization.h`, `src/initialization/ScannerInitializer.cpp`).
Zustandsmaschine: `docs/state_machine.md`. Firmware: `docs/firmware.md`.

## Ablauf (INQUIRY-first)

```
öffnen → INQUIRY (120 Byte)
  ├─ HWST & 0x02 gesetzt → FirmwareRequired
  │    ├─ Upload erlaubt?  sonst ehrlicher Fehler (kein Upload)
  │    ├─ Firmware validieren (Referenzgleichheit)
  │    ├─ SEND-Upload (Einzelübertragung) → FirmwareLoaded
  │    ├─ Reconnecting → waitReady → Mini-INQUIRY → INQUIRY (120)
  │    │    └─ ggf. Transport-Reopen (s. u.), dann erneut waitReady
  │    └─ HWST muss klar sein, sonst Fehler
  └─ HWST klar → FirmwareLoaded (kein Upload)
→ WarmingUp: TEST UNIT READY (waitReady mit Sense-Countdown/Timeout)
→ INQUIRY (120, ggf. 139 Byte Epson-HCFG)
→ Ready
```

**Bewusste Abweichung von SANE:** SANE ruft zuerst `wait_ready`
(`TEST UNIT READY`) und dann INQUIRY auf. Am 2480-**Bootloader** hängt
ein TUR jedoch hardware-seitig unbegrenzt und verklemmt das Gerät
(nur vollständiger USB+Power-Trennzyklus hilft; Befund 2026-12-12).
INQUIRY beantwortet der Bootloader dagegen sofort mit `HWST & 0x02`.
Deshalb ist unsere Probe INQUIRY-first; TUR wird erst nach geladener
Firmware bzw. nach dem Upload verwendet. Akzeptierte Produktstrings:
`EPSON Scanner` (Bootloader, Rev. `0110`) und `EPSON Scanner1`
(Firmware läuft, Rev. `1.14`); Hersteller muss `EPSON` sein.

**Bereitschaft ist kein Timer:** `Ready` wird nur aus gültigen
Geräteantworten abgeleitet (`TEST UNIT READY` OK + INQUIRY plausibel).
`waitReady` pollt mit Sense-Wartezeit (ASI1-Countdown) bis zum
Gesamt-Timeout und fährt bei einzelnen Lese-Timeouts fort (SANE-artig),
statt abzubrechen — nach dem Upload-Neustart braucht das Gerät dafür
bis ~43 s (Hardwaretest 2026-12-12).

## Firmware-Status-Abfrage

`--firmware-status` (Diag) bzw. `firmwareStatus()` führt **nur**
INQUIRY (120 Byte) aus — kein TUR, kein Upload — und meldet
`FirmwareRequired`/`FirmwareLoaded` inkl. Vendor/Product/Revision/HWST.

## Reopen nach dem Upload

Das Gerät startet nach erfolgreichem Upload neu; die geöffnete
`usbscan`-Handle kann dadurch ungültig werden (Hardwarebefund:
`BulkRead` Win32 31 an der alten Handle, 2026-12-12 18:00). Deshalb:

1. Nach dem Upload wird zuerst auf derselben Verbindung verifiziert
   (`waitReady` → Mini-INQUIRY → INQUIRY).
2. Schlägt das mit einem **Transportfehler** fehl (nicht bei Busy/Sense),
   schließt `reopenTransport()` den Transport, zählt neu auf, matcht
   dieselbe Instanz (Fallback: VID/PID `04B8:0121`), öffnet erneut und
   setzt das Timeout zurück. Versuche mit 500-ms-Abstand, Budget
   `min(timeout, 60 s)`; Abbruch per Cancel-Flag möglich.
3. Erfolg wird als `transportReopened` im Ergebnis/Diag gemeldet.
   Erst danach entscheidet die erneute Verifikation über `Ready`.

Der erfolgreiche Hardware-Upload um 18:54 brauchte kein Reopen
(das Polling auf derselben Verbindung genügte); der Reopen-Pfad ist
durch Mock-Test (Upload + Transportfehler beim ersten TUR + Wieder-
öffnung → `Ready`) und den Win32-31-Befund abgedeckt.

## Transport-Besonderheiten im Bootloader-Zustand

Hardware-befundet 2026-12-12 (Details `docs/usb_transport.md`):

- **Kein TUR an den Bootloader** (s. o.).
- **EP0-Deskriptor/String-Fetches übersprungen**, wenn der
  usbscan-Deskriptor leer ist bzw. `usLanguageId==0`: Im Bootloader
  stallten diese Fetches ~120 s und vergifteten nachfolgende Bulk-Reads.
  Mit Überspringen: Öffnen + INQUIRY in ~20–30 ms.
- **Leerer (komplett nuller) VID/PID-Deskriptor:** Fallback auf die
  bereits geprüfte PnP-Kandidaten-Identität, **nur** wenn Bulk-Pipes
  OUT `0x02`/IN `0x81` vorhanden sind. Ein nicht-nulliger, abweichender
  Deskriptor lehnt weiterhin ab.
- **Overlapped Bulk-I/O mit echtem Timeout:** `usbscan.sys` ignoriert
  beim synchronen `ReadFile`/`WriteFile` das IOCTL-Timeout, wenn das
  Gerät hängt/neustartet (Prozess hing > 10 min). Bulk-Transfers laufen
  daher overlapped mit `WaitForSingleObject` + `CancelIoEx` nach
  `timeoutMs` (SANE/libusb-artiges Verhalten). Die Handle wird mit
  `FILE_FLAG_OVERLAPPED` geöffnet; usbscan-IOCTLs bleiben davon
  unberührt (`--open` verifiziert).

## Wiederholte Initialisierung / mehrmaliges Öffnen

`initialize()` ist wiederholbar: Ist die Firmware bereits geladen
(`HWST & 0x02` klar), wird nichts hochgeladen und direkt verifiziert.
Hardwaretest C (2026-12-12): wiederholtes `--initialize`/`--self-test`
jeweils `Ready` in ~20 ms, kein Re-Upload (Logs `hw3-final-*.log`).

## Fehler- und Abbruchfälle

- Kein Gerät/nicht geöffnet → `TransportError` (`NotOpen`), Zustand `Error`.
- Nicht unterstütztes INQUIRY (Vendor/Product) → `UnsupportedDevice`.
- Firmware nötig, aber nicht erlaubt/nicht gefunden/Referenzmismatch →
  ehrlicher Fehler, **kein** Versuch mit fremder/ungeprüfter Datei.
- Upload-Transportfehler/unvollständig → Fehler mit Bytezahl (`bytesSent`).
- Inkonsistente Verifikation nach Upload (HWST weiter gesetzt, Busy
  permanent, Timeout, Disconnect) → `Error` bzw. `Busy`, nie `Ready`.
- Abbruch (Ctrl-C / Cancel-Flag) wird an jeder Warte- und
  Übertragungspause geprüft → `Cancelled`, Zustand `Error`.
- Disconnect während Polling/Reopen → begrenzte Wiederholung bis zum
  Budget, dann Fehler mit Ursache im Log; keine Endlosschleife.
