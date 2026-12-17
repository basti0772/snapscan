# docs/architecture.md — Treiberarchitektur Epson Perfection 2480 Photo

Stand: 2026-12-11 (Etappe 1 + Etappe-2-Umsetzung, §9)
Status: **Empfehlung umgesetzt (Etappe 2, GETESTET).** Keine Änderung an
Treiberinstallationen; VueScan bleibt als Referenzinstallation unverändert
erhalten. §§1–8 beschreiben den Etappe-1-Befund (historisch), §9 den
Etappe-2-Stand.

Kennzeichnung: **[Fakt]** = an diesem Rechner beobachtet · **[Quelle]** =
externer Beleg · **[Schluss]** = begründete Folgerung, nicht direkt beobachtet.

## 1. Hardware und aktuelle Treiberbindung [Fakt]

| Aspekt | Befund |
|---|---|
| Gerät | Epson Perfection 2480 Photo, erkannt als „Epson Perfection2480“ (Bus-Name: „EPSON Scanner“), Status OK, Present=True |
| USB-ID | `USB\VID_04B8&PID_0121\<Instanz>`, Hardware-ID `USB\VID_04B8&PID_0121&REV_0110`, Klasse Image `{6BDD1FC6-810F-11D0-BEC7-08002BE2092F}` |
| Anschluss | USB an Root-Hub (xHCI), `Port_#0005.Hub_#0002` |
| Aktiver Treiber | Hamrick Software, veröffentlicht als `oem31.inf` (Original `scadrv60.inf`), Version 1.0.0.199 / 21.08.2006, INF-Abschnitt `USBScanner`, Signierer Hamrick Software, bestbewerteter Treiber (Rang `00FF0001`) |
| Kernel-Treiber (Service) | `usbscan` → Microsoft `usbscan.sys` 10.0.26100.9974, signiert (Microsoft Windows), Ablage `DriverStore\FileRepository\sti.inf_amd64_312bafb486f400d1\usbscan.sys`, Startart Demand |
| VueScan | Programm „VueScan x64“ 9.8.60.07, `C:\Program Files\VueScan\vuescan.exe` (einzige Datei im Programmordner) |
| WIA-Dienst | `StiSvc` vorhanden, StartTyp Automatic, zum Diagnosezeitpunkt **Stopped** (wurde von uns nicht gestartet) |
| Betriebssystem | Windows 11 Pro, 64-Bit, Build 26300 |

**Treiberkette (Ist):**

```
Epson Perfection 2480 (USB VID_04B8 PID_0121)
  └─ Hamrick-INF scadrv60.inf (= oem31.inf), [USBScanner]:
       Include=sti.inf, Needs=STI.USBSection, SubClass=StillImage
  └─ Microsoft sti.inf → Kopie usbscan.sys, Dienst "usbscan" (Kernel)
  └─ vuescan.exe (Hamrick) spricht über diese Bindung mit dem Gerät
```

Wichtig: Das Hamrick-Paket enthält **nur** `scadrv60.inf/.cat/.PNF` —
`[SourceDisksFiles]` ist leer, es gibt **keine** eigene Treiberdll.
**[Schluss]** VueScan nutzt also den mitgelieferten Microsoft-Transport
`usbscan.sys` und implementiert das Scanner-Protokoll in der Anwendung
selbst (über die von `usbscan.sys` angebotenen USBSCAN-IOCTLs,
siehe §3). Ein eigenes Kernel-Treiberbinary von Hamrick ist nicht vorhanden.

## 2. Untersuchungsfragen im Einzelnen

### 2.1 Welche USB-Treiber sind aktuell installiert?

- Für den Scanner: ausschließlich die Kette in §1 (**Hamrick-INF +
  Microsoft `usbscan.sys`**). Kein Epson-Treiber im DriverStore gefunden
  (`pnputil /enum-drivers`: kein Anbieter „Epson“; keine
  `epson|esia|e2scan`-Ablageordner). **[Fakt]**
- Microsoft-`winusb.inf`/`winusb.sys` (10.0.26100.10248, Microsoft-signiert)
  ist im Treiberablage vorhanden, aber für dieses Gerät **nicht aktiv**. **[Fakt]**
- Hinweis zur Pfadordnung: `usbscan.sys` liegt **nicht** unter
  `System32\drivers`, sondern nur in der DriverStore-Ablage (§1). **[Fakt]**

### 2.2 Welchen Systemtreiber verwendet VueScan?

**`usbscan.sys` von Microsoft**, gebunden durch Hamricks INF
`scadrv60.inf` (veröffentlicht `oem31.inf`), Abschnitt `USBScanner`
(Diagnose über DEVPKEY `Service`, `DriverInfPath`, `DriverProvider`,
`pnputil /enum-devices /drivers`). **[Fakt]** Kein Hamrick-Kerneltreiber,
kein WinUSB. Die Aussage „Anwendung spricht über USBSCAN-IOCTLs“ ist
**[Schluss]** aus der INF-Struktur (kein Bus-Trace durchgeführt).

### 2.3 WinUSB oder usbscan.sys?

- **Aktuell: `usbscan.sys`** (Geräte-Service `usbscan`). **[Fakt]**
- **WinUSB wäre möglich, aber nur nach Umbindung** des Geräts: eigener INF
  mit `Include=winusb.inf`/`Needs=WINUSB.NT` + `DeviceInterfaceGUIDs`,
  danach Ansprache per SetupDi + WinUSB-API. Microsoft verlangt dafür einen
  **signierten Katalog** des Treiberpakets **[Quelle: Microsoft Learn,
  „WinUSB Installation for Developers“]**. Die Umbindung würde die
  VueScan-Referenzinstallation zerstören und wurde daher **nicht** gemacht.
- `usbscan.sys` bietet eine dokumentierte Nutzerschnittstelle
  (`usbscan.h`: `IOCTL_READ_REGISTERS`, `IOCTL_SEND_USB_REQUEST`,
  `IOCTL_GET_PIPE_CONFIGURATION`, `IOCTL_SET_TIMEOUT` u. a. über
  `FILE_DEVICE_USB_SCAN`). Damit kann eine reine User-Mode-Anwendung Bulk-/
  Control-Transfers an das bereits gebundene Gerät senden, **ohne** einen
  neuen Treiber zu installieren. **[Quelle: WDK-Header `usbscan.h`]**

### 2.4 Sind Epson-Originaltreiber unter Windows 11 verwendbar?

- Auf diesem Rechner ist **kein** Epson-Treiber installiert. **[Fakt]**
- In der Recherche (Epson-Support, Stand 2026-12-11) wurde **kein offizielles
  Windows-11-Treiberpaket** für die Perfection 2480 Photo gefunden; die
  offiziellen OS-Zuordnungen nennen zuletzt Windows 7 (64-Bit)/Vista/XP
  (Epson AU/Supportseiten). **[Quelle]** Auf Drittseiten kursierende
  „Windows-10“-Pakete sind **nicht** als offiziell verifiziert zu betrachten
  und werden nicht empfohlen.
- **Folgerung:** Der Epson-Originaltreiber ist keine tragfähige Basis für ein
  natives Windows-11-Projekt. Er wird weder installiert noch als Referenz für
  Code verwendet. Die von Epson stammende Firmwaredatei `esfw41.bin`
  (siehe §4) bleibt davon getrennt zu betrachten (nur lokal, s. §6).

### 2.5 Hardware-Hinweise

Der vollständige Scan mit VueScan unter Windows 11 war erfolgreich;
Aufwärmprobleme der Lampe sind nach Benutzerangabe kein Hindernis mehr.
**[Benutzerangabe 2026-12-11]** Daraus folgt: Hardware grundsätzlich
funktionsfähig; es ist **keine** umfangreiche Hardwarediagnose nötig.
Eine WIA-Live-Aufzählung wurde nicht durchgeführt (StiSvc nicht gestartet).

## 3. SANE-SnapScan-Backend: benötigte Bestandteile für eine Windows-Portierung

Der Perfection 2480 (USB `04b8:0121`, Status „Good“) wird vom SANE-Backend
**snapscan** unterstützt und benötigt die Firmware `esfw41.bin` **[Quelle:
sane-project.org Backends-Liste; snapscan.sourceforge.net]**.
Quellbeleg (Dateikopf/`#include`s in `snapscan.c`, sane-backends 1.4.x):
GPL-2.0-or-later (siehe §6).

| Bestandteil (SANE) | Für Windows-Port nötig? | Bemerkung |
|---|---|---|
| `snapscan.h` (Geräte-/Modelltabelle, **`PERFECTION2480`-Sonderfälle**) | **Ja (Konzept)** | 2480-Sonderfälle: Kalibrierzeilenlänge = `Res/2 × 8.5`, doppelte Puffergröße, Gamma-Tabelle **zweimal** senden, Ring-Buffer-Lese­größe = Vielfaches der Zeilenlänge < `0xfff0` |
| `snapscan.c` (Kern: open/close, `wait_scanner_ready`, `send_diagnostic`, `inquiry`/`mini_inquiry`, `download_firmware`, Gamma/Halftone, Scan-Ablauf) | **Ja (Kernlogik)** | Transport­unabhängige Protokoll­logik; SANE-Typen/Threading (`sanei_thread`, Reader-Prozess) sind zu ersetzen |
| `snapscan-scsi.c/.h` (SCSI-ähnliche Kommandos: `send`, `scsi_read`, Inquiry-Daten) | **Ja** | Das Epson-Protokoll läuft über SCSI-artige Kommandos über USB-Bulk — Kommandoschicht übernehmen, Transport darunter austauschen |
| `snapscan-usb.c` (Linux-USB/libusb-Transport, Shared-Memory) | **Zu ersetzen** | Einziger echt plattform­spezifischer Teil → Adapter auf `usbscan`-IOCTLs (Prototyp) bzw. WinUSB (Ziel). Das ist der Haupt-Portierungs­aufwand |
| `snapscan-options.c` | **Ja (Mapping)** | Optionsdefinitionen (Auflösung, Modus, Geometrie, Quellen inkl. Transparency/TPU beim „Photo“-Modell, Vorschau) auf ein eigenes Parameter­modell abbilden |
| `snapscan-sources.c` | **Teilweise** | Nur Basisquelle (Flachbett) für Prototyp; TPU/Transparency erst später |
| `snapscan.conf` (`firmware …`-Zeile) | **Ja (Konzept)** | Ersetzt durch lokalen Konfigurations-/Einstellungspfad für `esfw41.bin` |
| Firmware `esfw41.bin` (Epson, nicht frei) | **Ja, aber nur lokal** | Wird beim Start hochgeladen, wenn das Hardware-Statusbit (`hwst & 0x02`) es verlangt; danach erneut Inquiry (Modell-ID kann wechseln). **Niemals ins Repository.** |
| SANE-Framework (`sanei_*`, `sane_*`-API), SCSI-Transport, Linux-Threads | Nein | Nicht portieren; durch Windows-Mittel (eigene Threads/Datei-IO) ersetzen |

**Firmware-Hinweis [Quelle]:** Für die Transparenz-Einheit wird Firmware
> Version 1.16 (28.10.2004) genannt; `esfw41.bin` stammt aus der
Epson-Windows-Installation. Herkunft auf diesem Rechner wurde für Etappe 1
**nicht** geprüft (kein Epson-Treiber installiert) — für Etappe 2 lokal
beschaffen und **außerhalb** des Repos ablegen.

## 4. Microsoft-WIA-Treiberbeispiele: Eignung

Alle Beispiele: `microsoft/Windows-driver-samples`, Ordner `wia/`
(Voraussetzung Visual Studio + WDK — auf diesem Rechner derzeit **nicht**
installiert **[Fakt]**).

| Beispiel | Inhalt | Eignung für 2480 |
|---|---|---|
| `wia/microdrv` (`testmcro`) | Klassischer WIA-Microdriver (Item-Baum, INF `.inx`), Testtreiber | **Gut als Referenz** für STI/`usbscan`-Registrierung und IOCTL-Nutzung, falls später ein WIA-Treiber gewünscht ist; schlicht und datiert |
| `wia/wiadriverex` | WIA-2.0-„Monster“-Treiber: `usd` (Stream-Transfer-Minidriver), `segfilter`, `imgfilter`, `uiext2`, `errhandler` | **Nur teilweise**: `usd`-Gerüst ist der moderne Weg zu einem echten WIA-2.0-Treiber; Filter/Extensions für Flachbett-Prototyp überflüssig und komplex |
| `wia/ProdScan` | Production-Scanning (ADF/Einzug) | **Nicht geeignet** — 2480 ist ein Flachbettgerät ohne ADF |
| `wia/inc`, `copywia.cmd`, `wia.sln` | Gemeinsame Header/Build | Nur Hilfsmittel |

**Folgerung:** Für die ersten Prototyp-Etappen ist **kein** WIA-Treiber nötig
(User-Mode-App genügt). WIA wird erst relevant, wenn das Ziel „erscheint in
Windows-Scan-Apps“ lautet — dann `microdrv` als Vorlage, nicht `ProdScan`.

## 5. Lizenz- und Signaturbedingungen für eine spätere GitHub-Veröffentlichung

Keine Rechtsberatung — Arbeitsstand für die Projektplanung, vor Veröffentlichung
prüfen:

| Komponente | Lizenz / Bedingung | Konsequenz für GitHub |
|---|---|---|
| SANE-SnapScan-Code | **GPL-2.0-or-later** (Dateikopf geprüft) + SANE-Library-Linking-Exception (nur fürs Linken der SANE-Lib, nicht automatisch für kopierten Backend-Code) | Code, der SnapScan portiert/abgeleitet ist, voraussichtlich **GPL-2.0-or-later** veröffentlichen, Quellen offenlegen, Notices behalten. Saubere Alternative: Protokoll neu implementieren (Clean-Room) — Herkunft dokumentieren |
| Microsoft WIA-Samples | **MS-PL** (LICENSE im Repo geprüft) | Quellweitergabe nur unter MS-PL mit Lizenztext; Binärweitergabe nur unter MS-PL-konformer Lizenz; keine Markennutzung. **MS-PL + GPL mischen ist rechtlich heikel → Komponenten getrennt halten oder Samples nur als Referenz lesen** |
| Firmware `esfw41.bin`, Epson-Treiber | Epson-proprietär, nicht frei | **Nie committen/verteilen.** Nutzer stellt Datei lokal bereit; Repo enthält nur Pfadkonfiguration/Anleitung |
| Hamrick INF (`oem31.inf`/`scadrv60.cat`), VueScan | Proprietär (Hamrick Software) | Nur als Diagnose-Referenz, **nicht** redistributieren oder kopieren |
| `usbscan.sys` / `winusb.sys` | Microsoft-OS-Komponenten, inbox | Werden **nicht** mitverteilt. Eigene INF-Kataloge brauchen eine **signierte .cat**: Microsoft verlangt „signed catalog file“ für WinUSB-Pakete **[Quelle]**; für öffentliche Verteilung faktisch Attestation-Signierung über Partner Center (EV-Zertifikat/Organisation) — Kosten-/Prozesshürde |
| WinUSB-/SetupDi-API, `usbscan.h` | Windows SDK/WDK-Nutzung | API-Nutzung unproblematisch; Header stammen aus dem (nicht redistributierten) SDK |

**Kernprobleme für GitHub:** (1) GPL-Frage der Protokollportierung,
(2) MS-PL-Trennung bei WIA-Samples, (3) Firmware nie einchecken,
(4) **Treiber-Signatur** — ein öffentliches INF-Paket ohne Attestation-Signierung
installiert sich auf Windows 11 x64 nicht regulär. Testsignierung/Testmodus wird
in diesem Projekt **nicht** als Vertriebslösung empfohlen.

## 6. Empfehlung: Treiberarchitektur (begründet)

### 6.1 Zielbild (Schichten, transportunabhängig)

```
[Bedienung: CLI/App — später evtl. WIA-Frontend]
        │
[Scan-Parameter & Ablauf]  (snapscan-options/-sources-Konzept)
        │
[2480-Protokollschicht]    (Inquiry, Firmware-Upload, Gamma×2,
        │                   Kalibrierung, SCSI-artige Kommandos)
[Transport-Adapter]  ── austauschbar ──
   a) usbscan-IOCTLs (Prototyp/Ist-Bindung)   b) WinUSB (Ziel, eigene INF)
```

### 6.2 Empfohlener Weg

1. **Prototyp (Etappen 2–4): reine User-Mode-Anwendung über `usbscan.sys`.**
   Begründung: Diese Bindung ist auf dem Rechner nachweislich eingerichtet und
   funktionsfähig (VueScan-Referenz, Vollscan erfolgreich), sie erfordert
   **keinen** neuen Treiber, kein INF, keine Signatur­änderung und lässt die
   Referenzinstallation intakt. Das Gerät ist dabei exklusiv belegt —
   VueScan darf parallel nicht scannen (Schutzregel für Etappe 3/4).
2. **Protokollschicht transportunabhängig bauen** (SnapScan-Kommando­logik
   nach §3, ohne Linux-Transport/shared-memory). Nur der Adapter in §6.1
   spricht mit Windows. Sprache/Werkzeugkette dafür ist erst in Etappe 2 zu
   entscheiden (C/C++ liegt wegen WinUSB/`usbscan`/SetupDi-APIs und der
   C-basierten SnapScan-Logik am nächsten; VS+WDK fehlen derzeit).
3. **Kein eigener Kernel-Treiber (KMDF/UMDF).** Überdimensioniert:
   `usbscan.sys`/`winusb.sys` decken den Transport bereits ab; ein eigener
   Kerneltreiber brächte WHQL-/Attestation-Pflichten ohne Funktionsgewinn.
4. **WIA-Minidriver erst als optionale Phase 2**, falls „in Windows-Apps
   scannen“ ein Ziel wird — Vorlage `wia/microdrv`, nicht `ProdScan`.
   Die aktuelle VueScan-Bindung stellt **keinen** WIA-Minidriver bereit
   **[Fakt: keine DLL im INF-Paket]** — WIA ist also kein Abkürzungspfad.
5. **Vertriebsentscheidung (INF-Bindung + Signierung + Lizenz) vor GitHub:**
   zwischen (a) `usbscan`-gebundener INF analog §1 und (b) WinUSB-INF mit
   `DeviceInterfaceGUIDs` — beide erst mit signiertem Katalog regulär
   installierbar. Bis zur Klärung bleibt das Projekt ein lokaler Prototyp;
   Firmware wird nur lokal referenziert.

### 6.3 Verworfene Alternativen

- **Epson-Originaltreiber wiederverwenden:** kein Win11-Paket, nicht installiert. §2.4
- **Sofort WinUSB-Umbindung:** würde VueScan-Referenz brechen, signierter Katalog nötig. §2.3
- **Sofort WIA-2.0-Monsterdriver:** Komplexität (Filter/Extensions) ohne Prototyp-Nutzen. §4
- **Eigener Kerneltreiber:** Signatur-/Wartungsaufwand ohne Mehrwert. §6.2.3

## 7. Offene Punkte für den Beginn von Etappe 2 (nicht begonnen)

- O-003: Sprache/Buildkette entscheiden; VS/WDK ggf. beschaffen (derzeit nur Python vorhanden).
- `esfw41.bin` lokal beschaffen (außerhalb des Repos) und Pfad/Verfügbarkeit prüfen.
- Prototyp-Schutzregel umsetzen: vor jedem Hardwarezugriff VueScan geschlossen halten; Gerät exklusiv.
- Transport-Adapter zuerst nur mit Lese-/Identifikations­operationen testen (Inquiry), kein Schreiben ohne Plan.
- Signatur-/Lizenzkonzept (O-006/O-007 in `DECISIONS.md`) vor jeder Veröffentlichung; Git-Frage O-004 bleibt offen.

## 8. Quellen / Nachweise dieses Dokuments

Lokale Diagnosen (nur lesend, 2026-12-11): `Get-PnpDevice` (VID_04B8),
`Get-PnpDeviceProperty` (DEVPKEY DriverInfPath/Service/Provider/Version),
`pnputil /enum-devices /drivers`, `pnputil /enum-drivers`,
`sc qc usbscan`, Registrierung `Services\usbscan`,
Inhaltlichkeit `oem31.inf` (Zeile 457/3973, `[USBScanner]`), `sti.inf`
(`STI.USBSection`), AuthiCode-Signaturen von `usbscan.sys` (DriverStore) und
`winusb.sys` (System32).

Extern: sane-project.org (Backends-Liste: Perfection 2480, `esfw41.bin`) ·
snapscan.sourceforge.net (Gerätetabelle PID/Firmware) · sane-backends
 `snapscan.c` (GitLab, GPL-2.0-or-later, Include-Struktur) ·
Microsoft Learn „WinUSB Installation for Developers“ (signierter Katalog) ·
WDK-Header `usbscan.h` (USBSCAN-IOCTLs) · microsoft/Windows-driver-samples
`wia/README.md` + Verzeichnisse `microdrv`/`wiadriverex`/`ProdScan`, LICENSE
(MS-PL) · Epson-Supportseiten Perfection 2480 Photo (OS-Zuordnung, kein
Win11-Paket gefunden).

## 9. Etappe-2-Umsetzung (2026-12-11, GETESTET)

Die Empfehlung aus §6 ist umgesetzt: C++20/CMake/MSVC-Projekt
(`SnapScanWindows` 0.1.0) mit `SnapScanTransport` über die vorhandene
`usbscan.sys`-Bindung (SetupAPI/CfgMgr-Aufzählung,
`IOCTL_GET_DEVICE_DESCRIPTOR`/`GET_USB_DESCRIPTOR`/`SEND_USB_REQUEST`/
`GET_PIPE_CONFIGURATION`/`SET_TIMEOUT`, Bulk via `ReadFile`/`WriteFile`;
ABI-Strukturen lokal, kein WDK), transportunabhängigem `SnapScanProtocol`
(nur zustandsneutrale Kommandos TUR/INQUIRY/REQUEST SENSE nach
SANE-snapscan), `snapscan-diag.exe` und 43 Mock-Prüfungen (CTest
Debug+Release grün). Hardwaretest zustandsneutral (VueScan geschlossen):
alle Diag-Modi Exit 0; INQUIRY `EPSON Scanner1` Rev. 1.14, HWST `0x00`
(Firmware geladen), 139-Byte-INQUIRY gültig, Pipes OUT `0x02`/IN `0x81`;
TUR-Aufwärmen bis ~16 s per Sense-Countdown abgewartet (Details:
`docs/usb_transport.md`, `docs/scanner_protocol.md`,
`docs/driver_strategy.md`, `docs/hardware_test.md`, `TEST_STATUS.md`).
**Kein** Scan, **kein** Firmware-Download — Etappe 3 (OFFEN).

## 10. Etappe-3-Erweiterung (2026-12-12, GETESTET, Tests A–D bestanden)

Zusätzlich zu §9 (unverändert gültig): Bibliotheken
`SnapScanFirmware` (Validierung der lokalen `esfw41.bin`: Größe,
Epson-LE16-Payloadlänge, SHA-256, Referenzgleichheit) und
`SnapScanInitialization` (transportunabhängige Zustandsmaschine,
INQUIRY-first, `docs/initialization.md`/`docs/state_machine.md`);
`SnapScanProtocol::sendFirmware()` (SANE-`SEND 0x87`,
Einzelübertragung, RAM-only — `docs/firmware.md`). Transport-Härtung
am Bootloader: EP0-Fetch-Überspringung bei leerem Deskriptor,
PnP-Fallback nur bei Null-Deskriptor + vorhandenen Bulk-Pipes,
Overlapped-Bulk-I/O mit `CancelIoEx`-Timeout (D-009). Diag um
`--firmware-info/--firmware-path/--upload-firmware/--firmware-status/
--initialize/--lamp-status/--wait-ready/--self-test` erweitert
(Etappe-2-Modi unverändert). Hardware 2026-12-12: Kaltstart-Upload
verifiziert (`Scanner1`/`1.14`/`HWST 0x00`), wiederholte
Initialisierung ohne Re-Upload, Etappe-2-Regressionsmodi OK.
**Kein Scan, kein WIA/TWAIN** — Etappe 4. Test D (VueScan-Gegenscan)
**bestanden**: Benutzer meldete 2026-12-12 „VueScan erfolgreich“ nach
Etappe-3-Betrieb; PnP-Status danach OK, VueScan-Prozess geschlossen
(nachgeprüft).

## 11. Etappe-4-Erweiterung (2026-12-12, GETESTET, Tests A–G bestanden)

Zusätzlich zu §§9–10: Bibliotheken `SnapScanScan` (`ScanEngine`,
`ScanParameters`/`ScannerCapabilities`/`ScanCallbacks`, SANE-Sequenz
`docs/scan_sequence.md`, Kalibrierung `docs/calibration.md`) und
`SnapScanImage` (planare Entflechtung mit Chroma-Versatz,
abhängigkeitsfreier 24-Bit-BMP-Schreiber, `docs/image_format.md`);
`SnapScanProtocol` um `RESERVE`/`RELEASE UNIT`, `SET WINDOW`,
`SCAN`, `READ` (Bild/Transferzeit/Kalibrierung) und `SEND`
(Gamma/Kalibrierung) sowie INQUIRY-Chroma-Felder erweitert. Der Diag
führt Scans jetzt eigenständig aus (`--scan`, alle Etappe-2/3-Modi
unverändert; Auto-Initialisierung inkl. Firmware-Upload bei
`HWST & 0x02`). **Kein WIA/TWAIN, keine GUI, keine Treiberänderung** —
nur Vorbereitung über Callbacks (`docs/wia_integration_plan.md`,
Entscheidung D-010).

Bausteine des Zielbilds (§6.1): Transport `usbscan.sys` (unverändert),
Protokollschicht transportunabhängig, Scan-Schicht oberflächenfrei;
Dateiausgabe (BMP) ist Diag-Sache, nicht Engine/Transport. Hardware
2026-12-12: 50×50 mm@300 dpi (592×590 px) und A4@300 dpi
(2480×3507 px) als korrekte BMPs (Text lesbar, nicht gespiegelt,
keine signifikanten Kanalfehler), drei Folgescans, Kaltstart mit
Auto-Upload, kontrollierter Ctrl-C-Abbruch mit Folgescan,
VueScan-Vergleich (deckungsgleich in Geometrie/Orientierung/Farben;
nur Trial-Wasserzeichen/JPEG) und finaler VueScan-Check bestanden
(`docs/hardware_test.md`, `TEST_STATUS.md`). Offene Grenzen:
2400 dpi (Deinterlacer), 16 Bit, TPO/ADF, TIFF — per Validierung
abgelehnt statt falsch abgebildet.

## 12. Etappe-5-Erweiterung (2026-12-12, IN BEARBEITUNG — 5a/5b umgesetzt, 5c blockiert)

Zusätzlich zu §§9–11: WIA-2.0-Minidriver `SnapScanWIA.dll`
(`IStiUSD`/`IWiaMiniDrv`, eigener CLSID, Item-Baum nur Root +
Flatbed) über der unveränderten Etappe-4-`ScanEngine`;
`SnapScanWiaSupport` (reine Parameterübersetzung, BMP-Transfer,
Dienst-Log mit Rotation unter `%ProgramData%\SnapScan-Windows\Logs`,
Backends echt/simuliert); Testclient `snapscan-wia-test.exe` (nur
öffentliche WIA-APIs); Treiberpaket-Entwurf in `driver/` (INF über
`STI.USBSection` → `usbscan.sys`, Build/Validate/Install/
Uninstall/Restore-Skripte). Firmware für den Dienst ausschließlich
aus `%ProgramData%\SnapScan-Windows\Firmware` (kein CWD/Profil),
vom Administrator bereitgestellt; das Paket enthält keine Firmware.
**Keine Installation/Signierung erfolgt** (5c blockiert durch
fehlende WHQL/Attestation-Signatur und Freigabe, `DECISIONS.md`
D-011/D-012, `docs/driver_signing.md`). Mock-/Simulations-Tests
(60 neue Prüfungen) grün; Live-Tests A–G stehen aus
(`docs/wia_architecture.md`, `docs/wia_properties.md`,
`docs/wia_transfer.md`, `docs/wia_application_tests.md`).
(Nachtrag: 5c-Live wurde später test-signiert durchgeführt, D-013;
Etappe 6 = Fähigkeiten bis 2400 dpi/16 Bit, D-014/D-015.)

## 13. Etappe-7-Erweiterung (2026-12-14, IN BEARBEITUNG — TWAIN-Code umgesetzt, D-016)

Zusätzlich zu §§9–12: native TWAIN-Datenquellen
`SnapScanTWAIN32.ds`/`SnapScanTWAIN64.ds` (`DS_Entry`) über derselben
Etappe-4-`ScanEngine` wie WIA — **keine** Weiterleitung auf WIA,
keine zweite Capability-Tabelle (Werte aus Etappe 6/D-014),
kein Qt. `SnapScanTwainSupport` (statisch, beide Architekturen):
DS-Zustandsmaschine 3–7, Übersetzung FIX32/Einheiten, Transfer
MEMORY/NATIVE/FILE, optionale Win32-UI, RealBackend (Firmware aus
`%ProgramData%\SnapScan-Windows\Firmware`) / SimulatedBackend (nur
explizit). Testclients nur über DSM-APIs; Installation per
`scripts/install-twain.ps1` (Admin+Bestätigung, DSM-Dateien von
diesem Skript unangetastet) — **2026-12-14 ausgeführt** (beide `.ds`
installiert; Paletten-Fix nachinstalliert + UI-Vorschau-Nachweis
bestanden, Collect-Fix installiert + UI-Scan-Nachweis bestanden;
64-Bit-DSM **2.4.3** per `scripts\install-dsm64.ps1` als
`System32\twain_64.dll` systeminstalliert und echter x64-Scan
ohne `SNAPSCAN_DSM_PATH` verifiziert). Echte 32-/64-Bit-Scans über
den DSM Exit 0. 115 Mock-Prüfungen
je Architektur grün. Details: `docs/twain_architecture.md`,
`docs/twain_state_machine.md`, `docs/twain_capabilities.md`,
`docs/twain_transfer.md`, `docs/twain_ui.md`,
`docs/twain_installation.md`, `docs/twain_application_tests.md`,
`docs/x86_x64_compatibility.md`, `docs/device_locking.md`.
