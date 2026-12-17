# USB-Transport (Etappe 2)

Stand: 2026-12-11 · Bibliothek: `SnapScanTransport` (`src/transport/UsbscanTransport.cpp`),
Schnittstelle: `include/snapscan/transport.h` (`IScannerTransport`).

## Grundsatz

Die Transport-Schicht ist **vollständig unabhängig von WIA, TWAIN und GUI**. Sie
kennt nur USB-Geräte, Endpunkte, Pipes und Windows-Fehler. Das SnapScan-Protokoll
(`SnapScanProtocol`) hängt ausschließlich von dieser Schnittstelle ab und kann
mit einem Mock-Transport getestet werden (siehe `tests/test_main.cpp`).

## Gewählter Transport: Microsoft `usbscan.sys` (kein eigener Treiber)

- Der Scanner ist bereits über die Hamrick-INF (`oem31.inf`/`scadrv60.inf`) an
  Microsofts `usbscan.sys` gebunden (Etappe 1, `docs/architecture.md`). Die
  Bibliothek nutzt exakt diese vorhandene Bindung: **keine** neue INF, **kein**
  Kerneltreiber, keine Signatur, keine Änderung an VueScan.
- Bulk-Daten laufen über `ReadFile`/`WriteFile` auf dem Geräte-Handle
  (offizielles `usbscan.sys`-Modell: der Treiber wählt die Pipe; die
  Endpunktadresse im API-Parameter dient nur der Protokollierung/Anforderung,
  Standard `0x81` IN / `0x01` OUT).
- Control-/Descriptor-Zugriff läuft über `DeviceIoControl` mit den
  öffentlichen USBSCAN-IOCTLs aus `usbscan.h` (Identifier gegen den
  Microsoft-Header verifiziert, 2026-12-11):

  | IOCTL | Code (`FILE_DEVICE_USB_SCAN=0x8000`, Index `0x0800`) | Zweck hier |
  |---|---|---|
  | `IOCTL_GET_DEVICE_DESCRIPTOR` | Index+6 | VID/PID/bcdDevice/Language (`DEVICE_DESCRIPTOR`) |
  | `IOCTL_GET_USB_DESCRIPTOR` | Index+8 | Geräte-Deskriptor (18 Byte) und String-Deskriptoren (`USBSCAN_GET_DESCRIPTOR`) |
  | `IOCTL_SEND_USB_REQUEST` | Index+9 | Control-Transfers (`IO_BLOCK_EX`: uOffset=wValue, uIndex=wIndex, bRequest, Richtung) |
  | `IOCTL_GET_PIPE_CONFIGURATION` | Index+10 | Pipes/Endpunkte (`USBSCAN_PIPE_CONFIGURATION`, max. 8) |
  | `IOCTL_SET_TIMEOUT` | Index+11 | `USBSCAN_TIMEOUT` (Read/Write/Event), max. 214 s |

  Die Strukturen werden ABI-gleich nachgebildet (`#pragma pack(8)`), damit für
  die User-Mode-Bibliothek **KEIN WDK** nötig ist; nur Windows SDK + `setupapi.lib`
  + `cfgmgr32.lib`.

## Schnittstelle

```cpp
class IScannerTransport {
  virtual std::vector<DeviceCandidate> enumerateDevices() = 0;
  virtual TransportResult open(const DeviceCandidate&) = 0;
  virtual void close() = 0;
  virtual bool isOpen() const = 0;
  virtual TransportResult bulkRead(std::span<std::uint8_t>, std::size_t&, std::uint8_t ep = 0x81) = 0;
  virtual TransportResult bulkWrite(std::span<const std::uint8_t>, std::size_t&, std::uint8_t ep = 0x01) = 0;
  virtual TransportResult controlTransfer(const ControlTransferRequest&, std::size_t&) = 0;
  virtual DeviceInfo getDeviceInfo() const = 0;
  virtual TransportError getLastError() const = 0;
  virtual void setTimeout(std::uint32_t milliseconds) = 0;
  virtual std::uint32_t getTimeout() const = 0;
  virtual std::string transportName() const = 0;
  virtual void setLogger(Logger*) = 0;
};
std::unique_ptr<IScannerTransport> createUsbscanTransport();
```

Fehler werden strukturiert zurückgegeben (`TransportResult`/`TransportError`
mit `TransportStatus`, Win32-Code, Meldung, Bytezahl, Dauer) — keine Exceptions
über die API-Grenze, keine stillen Teil-Erfolge: kurze Schreibvorgänge werden
als `ShortTransfer` gemeldet.

## Aufzählung (ohne Öffnen, ohne Scannerkommandos)

`enumerateDevices()` nutzt SetupAPI (`SetupDiGetClassDevs` mit Enumerator `USB`,
`DIGCF_ALLCLASSES`) plus Configuration Manager (`CM_Get_Device_IDW`,
`CM_Get_DevNode_Status`, DEVPKEYs). Geführt werden alle Epson-Geräte
(`VID_04B8`); pro Kandidat:

- VID/PID (aus Hardware-ID geparst), Hersteller-/Produktname, Seriennummer (PnP),
  Instanz-ID, Hardware-/kompatible IDs, Geräte-Status/-Probleme
- Treiber: Anbieter, Beschreibung, Version, Datum (`DEVPKEY_Device_DriverDate`),
  veröffentlichte INF, INF-Abschnitt, Kernel-Service — jeweils `nicht verfügbar`,
  wenn die/kann die Eigenschaft nicht gelesen werden kann (Explizit-Markierung
  statt leerer Ratewerte)
- Geräte-Schnittstellenpfade beider relevanter Klassen, Image (`usbscan.sys`/STI,
  `GUID_DEVINTERFACE_IMAGE`) **vor** generischem USB (`GUID_DEVINTERFACE_USB_DEVICE`)
- USB-Deskriptor-Daten (Klasse/Subklasse/Protokoll, Konfigurationen, String-
  Deskriptoren) und Endpunkte/Pipes werden **erst nach `open()`** per IOCTL
  ergänzt (`getDeviceInfo()`); vor dem Öffnen entsprechend „nicht verfügbar“.
- `recognized2480` (VID/PID), `usbscanBound` (Service `usbscan`),
  `supportedScanner` (2480 **und** usbscan-gebunden) plus `supportReason`.

## Öffnen: strikte Geräteprüfung vor jedem Zugriff

`open()` lehnt jeden Kandidaten ab, der nicht `isSupportedEpson2480()` erfüllt
(2480 erkannt + Service `usbscan`), und zwar **vor** `CreateFile`. Nach dem
Öffnen einer Schnittstelle wird die Eignung per `IOCTL_GET_DEVICE_DESCRIPTOR`
gegen VID/PID `04B8:0121` verifiziert; passt es nicht, wird das Handle wieder
geschlossen und die nächste Schnittstelle versucht. `AccessDenied`/
`SharingViolation` werden als eigener Status (`AccessDenied`, z. B. Win32=5)
gemeldet — typisch, wenn VueScan oder ein WIA-Dienst das Gerät hält.

## Zeitverhalten

- Standard-Timeout 30 000 ms wie SANE (diag per `--timeout` änderbar, 1…214 000 ms;
  `IOCTL_SET_TIMEOUT`-Limit 214 s). Ergebnisse enthalten die gemessene Dauer.
- Win32-Fehler werden gemappt: `ERROR_SEM_TIMEOUT`/`ERROR_IO_PENDING`/
  `ERROR_OPERATION_ABORTED` → `Timeout`; `ERROR_DEVICE_NOT_CONNECTED`/
  `ERROR_NO_SUCH_DEVICE` → `DeviceGone`; `ERROR_ACCESS_DENIED`/
  `ERROR_SHARING_VIOLATION` → `AccessDenied`; `ERROR_INVALID_PARAMETER` →
  `InvalidArgument`.

## Logging

Über den optionalen `Logger` (`SnapScanCommon`): Zeitstempel (lokal), relative
ms seit Start, TX/RX, Operation, Endpunkt, Bytezahl, Antwortzeit, Timeout,
Win32-Code, Hexdump (auf 256 Byte gekürzt, mit Hinweis). Ziel: USBPcap-Vergleiche
in späteren Hardwaretests (`docs/hardware_test.md`).

## Bekannte Grenzen (Etappe 2, ehrlich)

- `bulkRead` über `usbscan.sys` kann **weniger** Bytes liefern als angefordert
  (Pipe-/Packet-Verhalten). Die Protokollschicht liest daher schrittweise nach,
  bis die erwartete Länge erreicht ist — siehe `SnapScanProtocol`.
- Ob der Hamrick/usbscan-Pfad die SnapScan-Transaktionen des 2480 exakt wie
  unter Linux (libusb) annimmt, ist erst der Hardwaretest in `docs/hardware_test.md`.
  Abweichungen (z. B. Treiber-Pufferung, zusätzlicher Statusblock) müssen dort
  aus den Logs offengelegt werden; der Mock ersetzt keinen Hardwaretest.
- `controlTransfer` für Standard-Deskriptoren ist zugunsten der eigenen
  Descriptor-IOCTLs nicht der Hauptweg; `IOCTL_SEND_USB_REQUEST` wird für
  Vendor-/Class-Requests bereitgestellt.
