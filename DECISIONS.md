# DECISIONS.md — Technische Entscheidungen

> 2026-12-17 · D-024 ersetzt die Beschränkung aus D-023 für das ausdrücklich freigegebene unsignierte Pre-Release v0.1.0-alpha.1. Setup sucht lokal und lädt nach Zustimmung epson12204.exe. Zwei feste SHA-256/Größen-Paare. Keine Firmware im Paket. Release-Build inkl. TWAIN x86/x64 und WIA, CTest 6/6, alle fünf Paketprüfsummen und vier ZIPs OK. Online-/Offline-Extraktion, Diagnose und DryRun OK. Fehlende Zustimmung und falsches Paket abgelehnt. Oktober-Firmware und GUI nicht am Gerät getestet. O-007 offen. GitHub-Veröffentlichung prüfen.


Format je Eintrag: Datum · Entscheidung · Begründung · Alternativen ·
Auswirkungen. Neue Modelle stellen dokumentierte Entscheidungen nicht ohne
neuen, begründeten Eintrag infrage.

---

## D-001 — 2026-12-11 — Modellunabhängige Projektdokumentation (8 Dateien)

- **Entscheidung:** Verbindliche Arbeits- und Übergaberegeln stehen in
  `AGENTS.md`; Zustand in `PROJECT_STATUS.md`/`HANDOVER.md`; Planung in
  `ROADMAP.md`; Architektur in `ARCHITECTURE.md`; Entscheidungen hier;
  Tests in `TEST_STATUS.md`. Es gibt kein projekteigenes „Chat-Gedächtnis“.
- **Begründung:** KI-Modell/Anbieter muss jederzeit wechselbar sein, ohne
  Entwicklungsstand, Entscheidungen oder Ziele zu verlieren (Vorgabe des
  Benutzers, 2026-12-11).
- **Alternativen:**
  - Nur eine `README.md` — verworfen: Zustand, Planung, Entscheidungen und
    Übergabe vermischen sich und werden unauffindbar.
  - Wissen nur im Chatverlauf/Kontextfenster — verworfen: modellabhängig und
    flüchtig, genau das zu vermeidende Risiko.
  - Externes Wiki/Tool — verworfen: zusätzliche Abhängigkeit, nicht im Repo.
- **Auswirkungen:** Jede Sitzung beginnt mit der Pflichtlektüre in
  `AGENTS.md` §1; Dokumentation wird laufend aktualisiert (`AGENTS.md` §6).
  Aufwand pro Sitzung klein, wenn `HANDOVER.md` kompakt gehalten wird.

## D-002 — 2026-12-11 — Keine funktionalen Änderungen während der Bestandsaufnahme

- **Entscheidung:** Die initiale Bestandsaufnahme verändert keinen Quellcode;
  sie erstellt ausschließlich Dokumentation.
- **Begründung:** Benutzer-Vorgabe für diese Sitzung; außerdem existierte
  kein Quellcode, der hätte verändert werden können (Verzeichnis war leer).
- **Alternativen:** Sofortiges Prototyping — verworfen: ohne Ziel-/Geräte-
  klärung (Etappe 1) wäre jede Implementierung geraten.
- **Auswirkungen:** Code folgt erst ab Etappe 2 nach der Klärung in Etappe 1.

## D-003 — 2026-12-11 — Kein Git-Init/Commit ohne ausdrückliche Freigabe

- **Entscheidung:** Es wurde **kein** Git-Repository angelegt und nichts
  committet. Git-Initialisierung ist offene Entscheidung O-004.
- **Begründung:** Regel „Commits/Push nur nach Freigabe“ (siehe `AGENTS.md` §2);
  eine Freigabe liegt nicht vor.
- **Alternativen:** Sofortiges `git init` — verworfen bis zur Freigabe,
  obwohl ein Git-Client auf dem Rechner vorhanden ist.
- **Auswirkungen:** Bis zur Entscheidung ist die Versionshistorie allein
  dieses Dokumentationsverzeichnis; keine Commit-ID in `HANDOVER.md` möglich.

## D-004 — 2026-12-11 — Geräte- und Treiberlage festgestellt (nur lesend)

- **Entscheidung:** Zielgerät ist der **Epson Perfection 2480 Photo**
  (USB `VID_04B8&PID_0121`). Aktive Bindung: Hamrick-INF `scadrv60.inf`
  (= `oem31.inf`) → `sti.inf` → Microsoft-`usbscan.sys`. Kein WinUSB-Bind,
  kein Epson-Treiber, kein WIA-Microdriver. Vollscan mit VueScan unter
  Windows 11 erfolgreich (Benutzerangabe); Hardware gilt als funktionsfähig.
- **Begründung:** PnP-/`pnputil`-Nachweise (Gerätestatus OK, Dienst `usbscan`,
  Treiberrang, INF-Abschnitt `[USBScanner]`) und Benutzer-Testbericht.
  Nur lesende Diagnosen; keine Treiber-/Signaturänderung, VueScan unberührt.
- **Alternativen:** Epson-Originaltreiber (kein Win11-Paket, nicht installiert)
  und sofortige WinUSB-Umbindung (würde VueScan-Referenz brechen, signierter
  Katalog nötig) wurden verworfen — Begründung in `docs/architecture.md` §2/§6.
- **Auswirkungen:** Etappe 1 abgeschlossen; O-001/O-002 erledigt. SANE-Backend
  **snapscan** ist die Referenz für das Geräteprotokoll (Firmware `esfw41.bin`).

## D-005 — 2026-12-11 — Empfohlene Treiberarchitektur (noch nicht umgesetzt)

- **Entscheidung:** Prototyp als **User-Mode-Anwendung über `usbscan.sys`**
  (USBSCAN-IOCTLs) mit transportunabhängigem Protokollmodul nach
  SnapScan-Vorbild; **kein** eigener Kerneltreiber. WinUSB-INF (signiert) und
  WIA-Minidriver sind spätere, optionale Ausbaustufen — nicht Teil des Prototyps.
  Architekturdatei ist `docs/architecture.md` (die Wurzel-`ARCHITECTURE.md`
  verweist darauf).
- **Begründung:** `usbscan`-Bindung ist nachgewiesen funktionsfähig und braucht
  keine neue Treiberinstallation/Signatur; Protokollmodul bleibt für spätere
  Transportwahl (WinUSB/libusb) austauschbar. WIA-2.0-„Monster“-Samples und
  ProdScan (ADF) sind für den Flachbett-Prototyp überdimensioniert/ungeeignet.
  Details und verworfene Alternativen: `docs/architecture.md` §4–§6.
- **Alternativen:** Eigener KMDF/UMDF-Treiber (Signaturaufwand ohne Mehrwert),
  sofortige WinUSB-Umbindung (bricht Referenz), sofortiger WIA-Minidriver
  (Komplexität ohne Prototyp-Nutzen) — alle verworfen bzw. auf später verschoben.
- **Auswirkungen:** Etappe 2 beginnt erst nach Freigabe und klärt zuerst
  Sprache/Buildkette (O-003); Gerät dabei exklusiv (VueScan nicht parallel
  scannen). Vor GitHub-Veröffentlichung sind Signierung (O-006), Lizenzmodell
  GPL/MS-PL (O-007) und Firmware-Bezug (`esfw41.bin` nur lokal) zu entscheiden.

## D-006 — 2026-12-11 — Transport über `usbscan.sys` umgesetzt (Etappe 2)

- **Entscheidung:** Die Transportbibliothek (`SnapScanTransport`) nutzt die
  vorhandene Hamrick-INF-Bindung an Microsofts `usbscan.sys` (Bulk via
  `ReadFile`/`WriteFile`, Deskriptoren/Pipes/Timeouts/Vendor-Requests via
  USBSCAN-IOCTLs). Kein eigener Kerneltreiber, keine neue INF, keine
  Umbindung; VueScan bleibt unverändert. Fallback-Kriterien (WinUSB mit
  signierter INF) nur bei belegter Ungeeignetheit: `docs/driver_strategy.md`.
- **Begründung:** Ist-Bindung funktionsfähig (VueScan-Vollscan), keine
  Installation/Admin-Maßnahme für den Transport nötig, alles dokumentiert
  ohne WDK nutzbar (lokal nachgebildete ABI-Strukturen). Hardwaretest
  2026-12-11: alle zustandsneutralen Modi Exit 0 (INQUIRY/TUR/SENSE,
  `logs/hw*.log`); Bulk-Pipes OUT `0x02`/IN `0x81`.
- **Alternativen:** WinUSB/libusb (braucht signierte INF/Umbindung, würde
  Referenz brechen), WIA-Microdriver (keiner vorhanden, großer Aufwand),
  Epson-Originaltreiber (kein Win11-Paket), eigener KMDF-Treiber — verworfen
  bzw. spätere Option (Details: `docs/driver_strategy.md`).
- **Auswirkungen:** Etappe 2 transportseitig abgeschlossen/getestet.
  Veröffentlichung bleibt blockiert durch O-006 (Signierung) und O-007
  (GPL-Ableitung aus SANE-snapscan; Firmware nie redistributieren).

## D-007 — 2026-12-11 — C++20 + CMake + MSVC (kein WDK/Qt)

- **Entscheidung:** Technikstapel ist **C++20, CMake 4.4.4, MSVC 19.44**
  (Visual Studio 2022 BuildTools 17.14, VC-Tools x64) mit **Windows SDK
  10.0.26100.0**. Kein WDK nötig (USBSCAN-Strukturen ABI-gleich lokal),
  kein Qt, keine WIA/TWAIN-Abhängigkeit in den Bibliotheken. Builds werden
  **automatisch ohne Rückfrage** ausgeführt (Benutzeranweisung 2026-12-11;
  eingetragen in `AGENTS.md` §2).
- **Begründung:** Win32/SetupAPI/CfgMgr/usbscan-APIs und die C-basierte
  SANE-SnapScan-Logik liegen in C++ am nächsten; CMake-Generator
  „Visual Studio 17 2022“ erzeugt Debug+Release x64 aus einer Quelle.
  O-003 damit erledigt.
- **Alternativen:** Python (kein direkter usbscan-Zugriff ohne Zusatz),
  .NET (nicht installiert), Rust/Go (Toolchain fehlt) — verworfen.
- **Auswirkungen:** Exakte Build-/Testbefehle in `README.md`/`TEST_STATUS.md`.
  Einmalige Entwickler-Installation (VS BuildTools + CMake) war nötig;
  sichtbarer Installer mit UAC war erfolgreich (zwei stille winget-Versuche
  scheiterten mit 1602, einmal veralteter Bootstrapper 5008).

---

## D-008 — 2026-12-11 — Lokales Git-Repository initialisiert (kein Remote)

- **Entscheidung:** Auf ausdrückliche Benutzeranweisung („installiertes git
  nutzen“) wurde ein **lokales** Git-Repository im Projektverzeichnis
  initialisiert und der getestete Etappe-2-Stand als erster Commit gesichert.
  **Kein** Remote, **kein** Push, **keine** GitHub-Veröffentlichung (dafür
  weiterhin keine Freigabe; O-006/O-007 offen). `build/` ist per
  `.gitignore` ausgeschlossen; Firmware (`*.bin`) wird nie eingecheckt.
  D-003 ist damit für die lokale Init-Frage überholt (Begründung dort bleibt
  historisch gültig).
- **Begründung:** Versionshistorie lokal sichern, ohne Zugfolge nach außen;
  Git-Client 2.56.1.windows.2 ist installiert. Die Commit-Autorenidentität
  ist vorerst neutral lokal gesetzt (kein globaler Name/E-Mail vorhanden)
  und kann später per `--amend --reset-author` korrigiert werden.
- **Alternativen:** Weiterhin ohne Repo (verworfen per Benutzeranweisung);
  Remote/GitHub (keine Freigabe, Lizenz-/Signierungsfragen offen).
- **Auswirkungen:** `git log`/`git status` sind ab jetzt nutzbar (siehe
  `HANDOVER.md`); O-004 für das lokale Repo erledigt, Remote-Frage bleibt Teil
  der Veröffentlichungsentscheidung (O-006/O-007).

## D-009 — 2026-12-12 — Firmware-Initialisierung Etappe 3 (INQUIRY-first, SEND-Einzelübertragung, Reopen, Overlapped-I/O)

- **Entscheidung:** Die Initialisierung folgt einer eigenen, transport-
  unabhängigen Zustandsmaschine (`ScannerInitializer`,
  `docs/state_machine.md`) mit INQUIRY-first-Probe (statt SANE
  `wait_ready → inquiry`), validierter `esfw41.bin` (SANE-
  `download_firmware`-Protokoll, `SEND 0x2A`/`0x87`, Payload in
  **einer** Bulk-Übertragung, RAM-only), Reopen der USB-Handle nach
  Upload-Neustart bei Transportfehler sowie EP0-Fetch-Überspringung im
  Bootloader-Zustand und Overlapped-Bulk-I/O mit echtem Timeout.
  Details: `docs/firmware.md`, `docs/initialization.md`.
- **Begründung (Hardwarebefunde 2026-12-12):** TUR an den Bootloader
  hängt unbegrenzt und verklemmt das Gerät (nur USB+Power-Trennzyklus
  hilft); INQUIRY antwortet sofort mit `HWST & 0x02`. Die
  8192-Byte-Chunk-Übertragung meldete GOOD, lud die Firmware aber nicht
  (danach weiter Bootloader); die SANE-Einzelübertragung wurde um
  18:54 verifiziert geladen (`Scanner1`, Rev. `1.14`, `HWST=0x00`).
  EP0-Fetches stallten im Bootloader ~120 s; synchrones `ReadFile`
  ignorierte Timeouts beim Neustart (>10 min Hang) — Overlapped+
  `CancelIoEx` behebt beides (SANE/libusb-artig). Nach Upload-Neustart
  kann die alte Handle ungültig sein (Win32 31) → Reopen-Pfad.
- **Alternativen:** SANE-Reihenfolge unverändert (an Hardware
  widerlegt); Chunk-Upload (verworfen, s. o.); Handle ohne Reopen
  weiterverwenden (verworfen); synchrones I/O mit Shell-Timeouts
  (verworfen: Prozess-Hangs).
- **Auswirkungen:** Etappe 3 hardware-seitig verifiziert (Tests A–D,
  2026-12-12; D = VueScan-Gegenscan durch Benutzer erfolgreich, danach
  PnP OK). Firmware bleibt lokal, nie im Repo; kein Flash-Schreiben,
  keine Treiberänderung.

## D-010 — 2026-12-12 — Basis-Scan Etappe 4 (SANE-Sequenz, planare Rohdaten, begrenzter Parameterumfang)

- **Entscheidung:** Die Scan-Engine (`SnapScanScan`, `ScanEngine`)
  folgt der SANE-snapscan-Sequenz für den Perfection 2480 byte-nah
  (`RESERVE UNIT` → `SET WINDOW` → INQUIRY 139 → Gamma-Download →
  Epson-Kalibrierung → Transferraten-Messung → `SCAN` → chunked
  `READ` → `RELEASE UNIT`; `docs/scan_sequence.md`). Die Rohdaten
  werden als **planar** (R-/G-/B-Ebenen je Zeile, Chroma-Zeilenversatz
  aus INQUIRY Bytes 54/55) behandelt und hostseitig zu interleaved
  RGB entfochten (`SnapScanImage`). Unterstützt sind in Etappe 4 nur
  Flatbed, Farbe/Grau, 8 Bit/Kanal und Auflösungen bis 1200 dpi;
  **abgelehnt** (klare Meldung, kein stiller Fallback) werden
  2400 dpi (2480-Deinterlacer nicht implementiert), 16 Bit,
  Transparency/TPO (zweiter Kalibrierpass) und ADF.
- **Begründung:** SANE-2480-Ablauf und RGBRouter-Organisation sind
  quellbelegt; Helligkeit/Kontrast/Gamma wirken wie in SANE über die
  Gamma-Tabellen (SET-WINDOW-Bytes dort konstant 128), nicht über
  Fensterbytes. Die Hardwaretests A–G (2026-12-12) verifizieren die
  Kette: 50×50 mm und A4 bei 300 dpi als korrekte, nicht gespiegelte
  BMPs ohne signifikante Kanalfehler; VueScan-Vergleich deckungsgleich
  in Geometrie/Orientierung/Farben (nur Trial-Wasserzeichen/JPEG).
- **Alternativen:** Interleaved-Annahme (durch SANE/2480-Daten
  widerlegt — Farbkanäle wären versetzt); 2400 dpi ohne Deinterlacer
  (würde verzerrte Ausgabe erzeugen — verworfen); WIA/TWAIN direkt
  in Etappe 4 (verworfen, nur Vorbereitung per Callbacks, Etappe 5/6).
- **Auswirkungen:** Etappe 4 GETESTET (`TEST_STATUS.md`,
  `docs/hardware_test.md`); BMP ist das Etappe-4-Ausgabiformat,
  planare Rohdaten nur auf ausdrückliche Diagnose (`--raw-output`).
  Keine Treiber-/Signaturänderung; VueScan unverändert funktionsfähig
  (Test G). Lizenzfrage O-007 bleibt vor Veröffentlichung offen
  (SANE-Ableitung = GPL-2.0-or-later-Annahme).

## D-011 — 2026-12-12 — WIA-Minidriver Etappe 5 (Architektur, Backend-Trennung, Firmware-Ablage)

- **Entscheidung:** Etappe 5 ist ein nativer **WIA-2.0-Minidriver**
  (`SnapScanWIA.dll`, x64, `IStiUSD`+`IWiaMiniDrv`, eigener CLSID
  `{F8C684D3-F81F-4A56-A96C-04C6FD3699E5}`) — **kein** TWAIN, keine
  GUI. Item-Baum nur Root + Flatbed; Properties exakt im
  Etappe-4-Umfang (Farbe/Grau, 8 Bit, dpi-Liste bis 1200, optisch
  2400 nur Anzeige, Helligkeit/Kontrast 1:1 in Engine-Grenzen).
  Die `ScanEngine` wird **in-process** genutzt (nie Subprozess).
  Ein simuliertes Backend existiert ausschließlich bei explizitem
  `SNAPSCAN_WIA_BACKEND=SIMULATED` (laut protokolliert, nie stiller
  Fallback). Firmware für den Dienst nur aus
  `%ProgramData%\SnapScan-Windows\Firmware` (Administrator stellt
  bereit, Dienst nur lesend); Logs rotierend (5 MB) in
  `%ProgramData%\SnapScan-Windows\Logs`. Eigener Property-Builder
  statt `wiautil.lib` (Mangling/`_vsnprintf`-Linkfehler, s. u.).
  Details: `docs/wia_architecture.md`, `docs/wia_properties.md`,
  `docs/wia_transfer.md`, `docs/wia_service_permissions.md`.
- **Begründung:** Etappe 4 ist hardware-seitig verifiziert (Tests
  A–G); die Engine ist oberflächenfrei gebaut. WIA als Bedienform
  (O-005-Teilentscheidung) macht den Scanner für Windows-Apps/NAPS2
  nutzbar. Microsoft-`wiadriverex` (MS-PL, Commit `bc62075`) wurde
  als Interface-Referenz studiert, nicht kopiert (`docs/licenses.md`).
  `wiautil.lib` scheiterte am Link (`wchar_t`-Mangling,
  `_vsnprintf`) — der eigene Builder über `wiasSetItemPropNames`/
  `wiasWriteProp*`/`wiasSetItemPropAttribs` ist SDK-konform.
- **Alternativen:** TWAIN jetzt (verworfen, später möglich);
  Subprozess-Start des Diag aus dem Treiber (verworfen: Rechte/
  Fehlertransparenz); Vollkopie des Samples (verworfen: ADF/Feeder-
  Ballast, MS-PL-Abgrenzung); Firmware-Suche relativ zum CWD
  (verworfen: Dienst-Kontext undefiniert).
- **Auswirkungen:** 5a/5b kompiliert + mock-getestet (60 neue
  Prüfungen). Installation/Live-Tests (5c) blockiert durch D-012.

## D-012 — 2026-12-12 — Treiberpaket unsigniert; Installation blockiert (keine Umgehung)

- **Entscheidung:** Das Paket in `driver/` (INF über
  `STI.USBSection` → `usbscan.sys`, CAT per SDK-`makecat.exe`) bleibt
  ausdrücklich **unsigniert**; es wird **nicht** installiert und es
  werden keine Zertifikate erstellt/installiert, keine
  Sicherheitseinstellungen (Secure Boot/Testmodus/Speicherintegrität/
  Signaturerzwingung) geändert und keine Gerätebindung verändert.
  Installationsskripte verlangen Administratorrechte plus
  expliziten Bestätigungs-Schalter und zeigen die Bindung vorher an.
- **Begründung:** Windows 11 x64 verlangt für PnP-Pakete eine
  gültige Microsoft-Signatur (WHQL/Attestation); diese liegt nicht
  vor und ist ein externer Prozess (O-006). Eine Deaktivierung von
  Schutzmechanismen wäre ein Sicherheitsrisiko und ein
  Veröffentlichungs-Blocker zugleich. Die Hamrick/`usbscan.sys`-
  Bindung (VueScan-Referenz) bleibt damit unverändert gültig.
- **Alternativen:** Testsignierung + Testmodus auf dem
  Referenzsystem (verworfen ohne ausdrückliche Freigabe — würde
  Boot-/Sicherheitskonfiguration ändern); Installation trotz
  Ablehnung durch `pnputil` erzwingen (technisch nicht vorgesehen);
  Paket als „installiert“ ausgeben (verworfen: wäre unehrlich).
- **Auswirkungen:** Etappe 5c-Live (Tests A–G) ist BLOCKIERT, bis
  Signierungsweg + Installationsfreigabe vorliegen. Dokumentiert in
  `docs/driver_installation.md`, `docs/driver_signing.md`,
  `docs/driver_rollback.md`, `docs/wia_application_tests.md`.
  **Durch D-013 (2026-12-13) für den Entwicklungsbetrieb auf diesem
  Rechner abgelöst; als Vertriebs-/Produktionsentscheidung bleibt
  D-012 gültig.**

## D-013 — 2026-12-13 — Live-Betrieb test-signiert (Etappe 5c); Produktions-Signierung bleibt offen (O-006)

- **Entscheidung:** Auf ausdrückliche Freigabe des Benutzers hin wird
  der WIA-Minidriver auf diesem Entwicklungsrechner **test-signiert**
  installiert und live gegen den WIA-Dienst getestet (Testmodus +
  Testzertifikat, `DriverVer` 0.1.0.27–0.1.0.38, zuletzt `oem40.inf`).
  Das ist **keine** Produktions-/Vertriebsfreigabe: Ohne
  WHQL-/Attestation-Signatur ist das Paket auf anderen Systemen
  weiterhin nicht installierbar (O-006 bleibt offen). VueScan-
  Referenzinstallation wurde nicht verändert (Gegenprobe unter
  Hamrick-Bindung am 2026-12-13 erfolgreich, Benutzerangabe).
- **Technische Kernbefunde der Live-Phase (jeweils im Dienst-Log
  belegt, Details `TEST_STATUS.md`):**
  - Pixel-Semantik nach Microsoft Learn: `XPOS/YPOS/XEXTENT/YEXTENT`
    in **Pixeln** bei aktueller Auflösung; `MAX_*_SIZE`/`PAGE_*` in
    Tausendstel Zoll. Intent NONE = Farb-Default 24 Bit.
  - `transferScan` passt die Engine-Größe per Crop/Pad exakt auf die
    angekündigte Größe an (nie mehr Bytes als `ITEM_SIZE`).
  - `drvInitializeWia` ohne Zusatz-`AddRef` aufs Root-Item (Sample);
    `drvUnInitializeWia` zerlegte den Item-Baum zunächst bei **jedem**
    Aufruf (`UnlinkItemTree`), behielt aber das `IStiDevice` (Freigabe
    erst bei Aktualisierung/Destruktor) — sonst läuft das folgende
    Unlock ins Leere (`ptr=0`) und Paint meldet beim Schließen einen
    Übertragungsfehler. **Korrektur .38 (2026-12-14):** Sample-konform
    wird der Baum nur noch zerlegt, wenn der Client-Zähler auf 0 fällt
    (Microsoft-Doku „How the Application Releases the WIA Device“,
    ProdScan-Muster: Baum wiederverwenden, erst bei `clients==0`
    zerstören). Die frühere ständige Zerlegung (.30) heilte einen
    Wedge nach geleaktem Testclient-Zähler, war aber nicht die Ursache
    der Paint-X-Meldung (s. u.): Diese tritt unter beiden
    Lebenszyklen auf und ist Paint-Abbruchverhalten.
  - Ein **prozessweit gemeinsames Backend**; der usbscan-Transport
    wird nach jedem Scan geschlossen (verwaiste Handles erzeugten
    `DeviceLocked`/INQUIRY-Timeouts).
  - `drvDeleteItem` liefert wie das MS-Sample `S_OK` (wird beim
    Abbrechen vom Dienst aufgerufen).
  - **Paint-Abbruch-Meldung** („es konnte kein Bild vom Gerät
    übertragen werden“ beim X-Schließen des Scanfensters ohne Scan)
    tritt **ohne jeden Treiber-Fehler/-Transfer** auf: Sämtliche
    Calls liefern `S_OK`, der Abbruch erfolgt ohne weiteren
    Treiber-Call. **Klassifizierung .38 (2026-12-14):** Paint-
    Abbruchverhalten, kein Treiberdefekt — die Meldung zeigt sich
    sowohl mit ständig zerlegtem Baum (.30–.37) als auch mit
    sample-konformer Wiederverwendung (.38, Baum behalten bei
    `clients>0` um 01:00) als auch bei sauberem `clients=0`-Zerlegen
    (07:04). WFS schließt nach Vorschau unter denselben Bedingungen
    fehlerfrei (06:54); Paint-Vorschau/-Vollscan unter .38 verifiziert
    (07:03/07:04, 1880×2586 px). Ein Referenz-WIA-Treiber zum
    Gegenbeweis steht nicht zur Verfügung (Hamrick = kein WIA-Gerät).
  - **WFS behoben (.37, 2026-12-14):** Der „Papierquellen“-Abbruch
    war ein Treiber-Attributfehler. WFS liest `WIA_IPA_DATATYPE`
    (4103) per `GetPropertyAttributes` und akzeptiert nur
    LIST/RANGE; unsere READ/NONE-Definition scheiterte clientseitig
    ohne weiteren Treiber-Call. .37 definiert ehrlich
    `DATATYPE` als RW+LIST `{COLOR,GRAYSCALE}` und
    `WIA_IPA_COMPRESSION` als RW+LIST `{NONE}`; die Validierung
    synchronisiert einen DATATYPE-Write nach Intent/Tiefe (ein
    expliziter Bildtyp-Intent im selben Batch hat Vorrang).
    Danach Vorschau und Vollscans in WFS erfolgreich (Dateien in
    `Dokumente\Scanned Documents`, Dienst-Log mit Transfers
    2550×3507 u. a.).
- **Rollback-Befund:** `restore-driver.ps1` (nur `pnputil
  /add-driver /install`) stellt die Hamrick-Bindung **nicht** wieder
  her, weil unsere INF mit `DriverVer`-Datum 2026 die Hamrick-INF
  (2006) im Ranking schlägt. Wirksames Rollback am 2026-12-13:
  Gerät entfernen (`pnputil /remove-device`), unsere INFs aus dem
  Store löschen, Hamrick installieren, Gerät per USB erneut
  enumerieren lassen. `driver/restore-driver.ps1`/
  `docs/driver_rollback.md` wurden 2026-12-14 entsprechend
  nachgezogen (Skript-Syntax/Guard geprüft, nicht ausgeführt).
- **Alternativen:** Weiterhin nur Mock-Tests (verworfen: Live-
  Verhalten von Dienst/Paint/WFS war die offene Kernfrage);
  sofortige WHQL-Signierung (externer Prozess, O-006, für
  Entwicklungs-Live-Tests nicht erforderlich).
- **Auswirkungen:** Etappe 5 ist live nachgewiesen (eigener Client,
  Paint-Vorschau/Scan, Neustart-Zuverlässigkeit, Abbruch, Kaltstart,
  Rollback+VueScan-Gegenprobe, WFS-Vorschau/Scan (.37)). Offen:
  Paint-Abbruch-Meldung (App-Ebene), Test E (NAPS2 nicht
  installiert), Produktions-Signierung (O-006). Etappe 5 bleibt
  daher `IN BEARBEITUNG`, nicht `GETESTET`.

## D-014 — 2026-12-14 — Etappe 6: zentrale Capability-Tabelle, 2400 dpi auch über WIA, Rohdaten-Obergrenze 768 MiB

- **Entscheidung:** Die Fähigkeitstabelle
  (`include/snapscan/capabilities.h`, `capabilityTable2480()`) ist
  einzige Quelle für Engine-Validierung, WIA-Properties und späteren
  TWAIN. Angeboten werden nur belegte Werte: Auflösungen
  50/75/100/150/200/300/400/600/1200/**2400** dpi (SANE-Liste +
  INQUIRY-Sensor), Colour 8/16 Bit (RGB24/RGB48), Greyscale 8/16 Bit,
  Lineart 1 Bit. **Nicht** angeboten: 800/1600 dpi (keine 2480-Liste),
  4800 dpi als X=Y (nur Micro-Step-Marketing, kein Protokollbeleg),
  X≠Y, Halftone (Dither-Download fehlt), TPO/ADF. 2400 dpi läuft mit
  SANE-Deinterlacer (Offset 4, nur Colour/Grey 8/16 Bit) und wurde
  klein hardware-getestet (RGB24/RGB48). WIA bietet 2400 dpi seit
  Paket **0.1.0.39** an (Liste aus `engineResolutions()`), bleibt
  beim Transfer aber ehrlich bei 24-Bit-BMP (48/16/1 Bit nur
  Engine/Diag, keine stille Reduktion). `ScanOptions::maxRawBytes`
  begrenzt Rohdaten standardmäßig auf **768 MiB** (vor Allokation
  und nach jeder INQUIRY geprüft); Streaming per
  `keepImageInResult=false`.
- **Begründung:** SANE `snapscan`-2480-Zweig (`resolutions_2400`,
  `set_window`-Composition/Tiefen, `calibrate_epson` 16-Bit,
  `create_source_chain`-Deinterlacer) + INQUIRY des realen Geräts +
  Etappe-6-Hardwaretests klein (300/600/1200/2400, alle Tiefen) +
  WIA-Live `.39` (300/2400 dpi Exit 0). Marketing „2400×4800" wird
  nicht als X/Y-Auflösung übernommen.
- **Alternativen:** 2400 weiterhin ablehnen (verworfen nach
  Deinterlacer + HW-Test); 4800 als 4800×4800 anbieten (verworfen:
  unbelegt); WIA-48-Bit-Transfer (verworfen: BMP-Transfer der
  WIA-Schicht ist 24 Bit; ehrliche Nicht-Anbietung statt Reduktion);
  BigTIFF (verworfen: keine geeignete Bibliothek, keine neue
  Abhängigkeit).
- **Auswirkungen:** Etappe 6 (6a/6b/6c) umgesetzt; offen bleiben
  VueScan-Neuvergleich mit definierter Vorlage, isolierte
  Einzelparameter-Bildqualität an Hardware, Halftone, NAPS2 (E),
  Produktions-Signierung (O-006). Etappe 6 bleibt `IN BEARBEITUNG`
  bis diese Punkte erledigt oder als dauerhaft nicht getestet
  akzeptiert sind.

## D-015 — 2026-12-14 — WIA-Rohdaten-Obergrenze auf 2.047 MiB angehoben (A4@2400 möglich)

- **Entscheidung:** Das WIA-RealBackend setzt
  `ScanOptions::maxRawBytes = 2047 MiB` statt des Engine-Defaults
  (768 MiB, `kDefaultMaxRawBytes`). Engine-Default und Diag-
  Schalter `--max-raw-mb` bleiben unverändert. 2.047 MiB liegt
  knapp unter dem WIA-`LONG`-Maximum für `ITEM_SIZE`
  (2.147.483.647 Byte); der maximal mögliche WIA-Scan
  (216×297 mm @2400 dpi, Farbe 8 Bit) braucht ~1,72 GB und bleibt
  darunter. Paket **0.1.0.40** (`oem42.inf`), test-signiert live.
- **Begründung:** Benutzeranweisung 2026-12-14 nach zwei
  nachgewiesenen Ablehnungen eines A4@2400-Vollscans in Paint
  (Log 15:19:39 und 15:41:29: „Geplante Rohdatenmenge
  1.717.861.260 Byte uebersteigt die Grenze (805.306.368)“).
  Die 768-MiB-Grenze war eine Vorsichtsentscheidung aus Etappe 6
  (D-014), kein WIA-Protokollimit. Live-Nachweis `.40`:
  A4@2400 über den Testclient gestartet (`drvAcquireItemData
  width=20409 lines=28062 itemSize=1718180190`, „Scan startet“,
  keine Grenz-Ablehnung mehr), Transfer bis ~10 % gelaufen,
  dann per Test-Abbruch sauber beendet (`0x80210008`); Regression
  300 dpi klein Exit 0. Ein vollständiger 45–50-Minuten-
  A4@2400-Lauf wurde **nicht** gefahren (nicht durchgeführt).
- **Alternativen:** Grenze bei 768 MiB lassen (verworfen:
  Benutzer will Vollbild@2400); Grenze ganz entfernen (verworfen:
  Schutz vor absurden Allokationen im `stisvc` bleibt sinnvoll;
  `LONG`-Maximum ist ohnehin die harte Obergrenze).
- **Auswirkungen:** A4@2400 über WIA startet jetzt; Risiken
  bleiben ehrlich: ~1,72 GB Puffer im WIA-Dienst/in der App,
  Scanzeit ~45–50 Min. bei gemessenen ~600 KB/s, Paint könnte
  bei so großen Bildern an eigene Grenzen stoßen (ungetestet).
  D-014-Satz „768 MiB begrenzt ehrlich“ gilt nur noch für
  Engine/Diag-Default, nicht für WIA.

## D-016 — 2026-12-14 — Etappe 7 ist TWAIN (native Datenquellen); alte Abnahme wird Etappe 9, TPU bleibt Etappe 8

- **Entscheidung:** Die bisherige „Etappe 7 — Testphase und Abnahme“
  wird zur neuen **Etappe 9** verschoben. **Etappe 7** wird die native
  TWAIN-Implementierung (`SnapScanTWAIN32.ds`/`SnapScanTWAIN64.ds` auf
  derselben Scan-Engine wie WIA, ohne Weiterleitung auf WIA);
  **Etappe 8** bleibt die Durchlichteinheit (TPU, weiterhin OFFEN,
  nicht begonnen). Grund: TWAIN war Teil der vereinbarten
  Gesamtzielsetzung (ROADMAP §Etappe-6-Ziel „später TWAIN“,
  O-005-Rest „GUI/TWAIN“); die Abnahme bleibt als eigener Schritt
  erhalten, nur die Nummerierung ändert sich.
- **Architektur:** eigene schlanke Win32-Implementierung auf Basis des
  offiziellen `twain.h` (TWAIN 2.4a/2.5, `third_party/twain/`) statt der
  Qt-basierten Sample-DS; keine Qt-Abhängigkeit, keine neuen
  Bibliotheken. Beide Architekturen aus derselben Quellbasis
  (`SnapScanTwainSupport`, STATIC). Capability-Werte ausschließlich aus
  der zentralen Tabelle (Etappe 6, D-014) — keine zweite Tabelle.
- **Installation:** Die `.ds`-Installation (Admin/UAC) und die
  64-Bit-DSM-Installation (`twain_64.dll`, offizieller DSM-Nachbau aus
  `twain-dsm`) erfolgen nur nach ausdrücklicher Zustimmung; bis dahin
  sind sie als ausstehend dokumentiert. TWAIN läuft als
  Benutzermodus-DLL und braucht keine Treibersignatur; das
  test-signierte WIA-Paket (D-013) und die Produktionsfrage (O-006)
  bleiben unberührt.
- **Alternativen:** Sample-DS kopieren (verworfen: Qt-Abhängigkeit,
  fremde Architektur); TWAIN über WIA leiten (verworfen:
  Architekturvorgabe, doppelte Fehler-/Zustandssemantik);
  nur 64-Bit anbieten (verworfen: 32-Bit-Apps sind ein Hauptziel).
- **Auswirkungen:** Etappe 7 (7a/7b/7c) umgesetzt und mock-getestet
  (104 Prüfungen je Architektur); offen bleiben Installation,
  echte 32-/64-Bit-Scans über den DSM, interaktive UI- und
  App-Tests, Regression und Konkurrenztest. Etappe 7 bleibt
  `IN BEARBEITUNG`, bis diese Nachweise vorliegen.
- **Nachtrag (2026-12-14, Live-Nachweise):** Zustimmung erteilt;
  `.ds` installiert, echte 32-/64-Bit-Scans (MEMORY/NATIVE/FILE)
  über den DSM Exit 0, Regression + Konkurrenz TWAIN↔TWAIN ok.
  Offen bleiben nur: UI-Fix-Neuinstallation (UAC), App-Tests
  (Apps/Qt nicht verfügbar), 64-Bit-DSM-Systeminstallation und
  WIA-Paket `.41` (Mutex-Guard; Live-Befund zur `.40` in
  `docs/device_locking.md`). Etappe 7 bleibt `IN BEARBEITUNG`.
- **Nachtrag 2 (2026-12-14, UI-Fixes):** Paletten-Fix-`.ds` um
  20:16 nachinstalliert, UI-Vorschau-Nachweis bestanden. Zweiter
  UI-Befund (Timer sammelte Async-Ergebnis nie ein → falsches
  „TWCC=0“) behoben (`collectFinishedScanIfDone` + Test, jetzt
  115 Prüfungen je Architektur). Collect-Fix-`.ds` um 20:54
  installiert, UI-Scan-Nachweis bestanden (simuliert x86).
  Offen: App-Tests, 64-Bit-DSM, WIA `.41`.
  Etappe 7 bleibt `IN BEARBEITUNG`.
- **Nachtrag 3 (2026-12-14, Geräte-Sperre):** Paket `.41`
  (Mutex-only-Guard) installiert, blockierte im Live-
  Konkurrenztest nicht (INQUIRY in TWAIN-Transfer, Abbruch ~78 %;
  `Global\`-Namespace zwischen Benutzerprozess und SYSTEM-Dienst
  nicht zuverlässig dieselbe Instanz). Entscheidung: gemeinsame
  Zwei-Ebenen-Sperre (`ScannerLockGuard`: Dateisperre
  `%ProgramData%\SnapScan-Windows\scanner.lock` + benannter Mutex)
  in beiden RealBackends; Regressionstest grün. Paket `.42` +
  TWAIN-`.ds` installiert; Konkurrenztest beide Richtungen
  bestanden (2026-12-14, `file=busy` ohne USB-Berührung,
  laufende Scans vollständig). Etappe 7 bleibt
  `IN BEARBEITUNG` (offen: App-Tests, 64-Bit-DSM).
- **Nachtrag 4 (2026-12-14, 64-Bit-DSM):** Der offizielle TWAIN-DSM
  Release **2.4.3** wurde gestagt (`output\twain\DSM64\twain_64.dll`,
  SHA-256 `F01F4ABB…D08BD0C783`) und per separatem Skript
  `scripts\install-dsm64.ps1 -ConfirmInstall` (UAC) als
  `C:\WINDOWS\System32\twain_64.dll` installiert. Begründung:
  Windows liefert kein `twain_64.dll`; ohne System-DSM können
  64-Bit-TWAIN-Apps keine Quelle laden. Das Skript sichert eine
  vorhandene Datei als `.bak-<Zeitstempel>` und prüft den SHA-256
  nach dem Kopieren; `install-twain.ps1` bleibt davon getrennt und
  ändert keine DSM-Dateien. Nachweis: `validate-twain.ps1` OK;
  ohne `SNAPSCAN_DSM_PATH` `--list` und echter x64-Scan Exit 0.
  Etappe 7 bleibt `IN BEARBEITUNG` (offen: App-Tests).

## D-017 — 2026-12-15 — Etappe 6 abgeschlossen; VueScan-Neuvergleich als akzeptierte Lücke

- **Entscheidung:** Etappe 6 wird auf `GETESTET` gehoben. Der
  VueScan-Neuvergleich mit definierter Vorlage (Text/Foto/
  Grauverlauf/Feinstruktur/Millimeterpapier/Weißfläche bei
  600/1200/2400 dpi, RGB48/Grey16/BW1) wird **nicht** nachgeholt,
  sondern als dauerhaft offene, akzeptierte Lücke geführt.
  Begründung: Es liegt kein definiertes Vorlagen-Set vor; die
  VueScan-GUI ist nicht UIA-automatisierbar und die
  Referenzinstallation darf nicht verändert werden; ein manueller
  Benutzerlauf wurde angeboten und nicht gewählt. Ein Vergleich
  wird weiterhin **nicht** behauptet (`docs/vuescan_comparison.md`).
- **Belege statt dessen (tatsächlich ausgeführt):** zentrale
  Capability-Tabelle (6a), alle Modi/Tiefen + Deinterlacer +
  Kalibrierung + Parameter (6b), A4@600, isolierte
  Einzelparameter (Helligkeit −100, Gamma-Richtungen,
  Lineart-Schwelle, Kontrast-Streuung), alle SANE-dpi-Stufen
  50–2400 klein hardware-geprüft (6b/6c-HW), WIA-Integration
  mit 2400 dpi (6c); Builds x64 Debug+Release Exit 0, CTest
  sequenziell 100 % (Details `TEST_STATUS.md` Etappe 6,
  `docs/resolution_test_matrix.md`).
- **Halftone:** bleibt die dokumentierte D-014-Nichtanbietung
  (`supported=false`, braucht Dither-Matrizen-Download;
  1-Bit-Farbhalftone im Bildmodell nicht abgebildet) — kein
  stiller Ersatz, kein Etappe-6-Blocker mehr.
- **Auswirkungen:** Etappe-6-Abnahmekriterium „VueScan-Vergleich
  mit gleicher Vorlage **oder ehrlich als offen markiert**“ ist
  über die ehrlich-markierte, nun akzeptierte Lücke erfüllt;
  Checkbox 6b ist damit geschlossen. Etappe 5 (GETESTET,
  test-signiert) und O-006 (Produktions-Signierung/Vertrieb)
  bleiben unberührt. Etappe 7 bleibt `IN BEARBEITUNG` (eigene
  offene App-/x64-UI-Punkte).

## D-018 — 2026-12-15 — Etappe 7 abgeschlossen (GETESTET); Sample-Befunde + akzeptierte Restlücken

- **Entscheidung:** Etappe 7 wird auf `GETESTET` gehoben
  (Benutzeranweisung „Etappe 7 abschließen“). Alle Abnahmekriterien
  sind belegt (Debug+Release x86/x64 gebaut, Mock-Tests
  **116/116** je Architektur grün, echte 32-/64-Bit-Scans über den
  DSM, App-Kompatibilität dokumentiert); drei nicht fahrbare
  Nachweise werden als akzeptierte Lücken geführt (s. u.).
- **Befund A — `TWON_DONTCARE16` (0xFFFF):** Die offizielle
  TWAIN-Sample-App fordert Caps per `MSG_GET` mit
  `ConType=TWON_DONTCARE16` (0xFFFF) an. Unsere DS erkannte nur
  `0` als Wildcard und antwortete auf alle Enum-/Range-GETs mit
  `TWCC_BADPROTOCOL` (Live-Befund 2026-12-15). Fix: `0xFFFF`
  (und `0` aus Kompatibilität) überall als Wildcard in
  `queryCapability` akzeptiert + Mock-Regressionstest
  (jetzt 116 Prüfungen je Architektur).
- **Befund B — Weckruf ohne Callback:** Registriert eine App
  keinen Callback (Sample-App: `DAT_CALLBACK` nicht unterstützt,
  sie wartet blockiert in `GetMessage` und pollt `PROCESSEVENT`
  nur bei eingehenden Nachrichten), hängt sie nach fertigem Scan
  ohne `MSG_XFERREADY`-Poll. Fix: `sendEvent` sendet ohne Callback
  einen harmlosen `WM_NULL`-Thread-Weckruf an den am `ENABLEDS`
  gemerkten Anwendungs-Thread; bei `DISABLEDS`/`CLOSEDS`/`OPENDS`
  wird die ID zurückgesetzt. Verhalten mit Callback unverändert.
- **Nachweise 2026-12-15 (tatsächlich ausgeführt):** Offizielle
  Sample-App `twain_app_sample01` (x64 Release, Qt-5.15.2-qmake/
  VS2022, Temp-Patches nur im Temp-Baum) gegen System-DSM 2.4.3 +
  64-Bit-DS: Scan unaided bestanden, `FROM_SCANNER_000001M.tif`
  (2552×3507, RGB24, 25.088.886 B). Regression mit Fix-Build:
  Testclient echt x86+x64 (25×25 mm/300 dpi) je Exit 0;
  `validate-twain.ps1` OK (SHA-256 Staging == Installation:
  x86 `FD8634C9…E517`, x64 `6535BA9D…B6255C`).
- **Akzeptierte Restlücken (nicht durchgeführt, nicht behauptet):**
  GIMP-TWAIN-Test (GIMP 3.2.6 ohne TWAIN-Plug-in — verifiziert
  keine `twain`-Plug-ins vorhanden); Acrobat-Test (nicht
  installiert); echter x64-DS-UI-Scan in fremder 64-Bit-App
  (Fremd-App-UI-Scans liefen über 32-Bit-Hosts; x64-UI nur
  simuliert über Testclient belegt; Sample-Scan oben UI-los).
- **Auswirkungen:** Etappe 8 (TPU) bleibt OFFEN, Etappe 9
  (Abnahme) bleibt OFFEN. O-006 (Produktions-Signierung) bleibt
  Vertriebsblocker für das WIA-Paket; die TWAIN-`.ds` braucht
  keine Signatur.

---

## D-019 — 2026-12-15 — Etappe 8a: TPU-Hardwarequelle nach SANE; Filmverarbeitung erst 8b

- **Entscheidung:** Etappe 8a wird als eigene Teiletappe umgesetzt:
  Scan-Quellen (Flatbed/Transparency/ADF) und Filmtypen
  (PositiveFilm/ColourNegative/BWNegative) gehen in die zentrale
  Capability-Tabelle ein; Hardware-Quelle und Software-Filmtyp
  bleiben strikt getrennt. Transparency wird über INQUIRY-HCFG
  Bit `0x20` erkannt, über SET-WINDOW-Bit `0x08` umgeschaltet und
  mit dem zweiten Kalibrierpass (`READ`/`SEND 0x89`, 128 Zeilen)
  kalibriert — ausschließlich nach SANE-snapscan 1.4.53 Build 53
  (master-HEAD `32c762f9`; Dateien/Funktionen in
  `docs/transparency_unit.md`). Kein Kommando wurde erfunden.
- **Gerätebefund:** `--transparency-info` 2026-12-15 Exit 0:
  HCFG `0xBD` (TPO gesetzt, ADF nicht), Epson-HCFG `0x01` ⇒
  2480-Bereich 55×125 mm. Das belegt die Erkennung, nicht einen
  Filmscan; der Hardware-Filmscan steht mit verfügbarem
  Filmmaterial/Halter aus (`docs/film_scan_test_matrix.md` B–H).
- **Abgrenzung:** 8a liefert Rohdaten/PositiveFilm. Negativ-
  Verarbeitung (Maskenkorrektur, Invertierung, 16-Bit-Pipeline)
  folgt in 8b und wird in 8a ehrlich abgelehnt; TWAIN/WIA-Film
  folgt in 8c. Kein Digital-ICE-Angebot (für den 2480 nicht
  belegt). ADF bleibt abgelehnt. Flatbed-Verhalten unverändert.
- **Status:** Etappe 8 `IN BEARBEITUNG` (8a-Code + Mock-Tests
  224/224 x64 Debug+Release, TWAIN x86/x64 116/116 unverändert;
  Hardware-Filmtests ausstehend).

---

## D-020 — 2026-12-16 — Etappe 8b: Filmverarbeitung hostseitig; Hardware-Filmtests mangels Halter/Film ausstehend

- **Entscheidung:** Die Negativumkehr ist reine Software auf dem
  interleaved Bild (`src/image/FilmProcessor.cpp`): BW-Invertierung,
  Farbnegativ per Basis-Normalisierung
  `out=(base−in)·max/base` mit Auto-Kanten-Median,
  manueller Basis oder ohne Maskenkorrektur; 16 Bit bleibt 16 Bit.
  Rohdaten bleiben immer ausgebbar (`filmProcessing=false`,
  PositiveFilm, planare Rohdaten). `alreadyInverted` verhindert
  Doppel-Invertierung. Keine Farbtreue versprochen (Geräte-Gamma
  wirkt vorher, s. `docs/film_processing.md`). TIFF-Ausgabe
  unkomprimiert (klassisch, ≤4 GiB, kein BigTIFF).
- **Abgrenzung:** Keine automatische Rahmenerkennung und kein
  Scanner-Batch in 8b (manuelle Scanfläche/`cropImage()` sind die
  Auswahl; Auto-Erkennung darf sie nie blockieren). Kein Digital
  ICE (für den 2480 nicht belegt). TWAIN/WIA-Film folgt in 8c;
  die Engine-API (`filmType`, Filmparameter,
  `ScanResult.filmReport`) ist dafür vorbereitet.
- **Belegstatus:** Synthetisch/Mock vollständig geprüft
  (`snapscan-tests` 245/245 x64 Debug+Release, Core-CTest grün,
  TWAIN x86/x64 je 116/116). **Keine Hardware-Filmscans:**
  Benutzerangabe 2026-12-15 — kein Halter/Film verfügbar;
  Hardwaretests B–H bleiben ausstehend
  (`docs/film_scan_test_matrix.md`). Etappe 8 bleibt
  `IN BEARBEITUNG` (8c offen).

---

## D-021 — 2026-12-16 — Etappe 8c: TWAIN-Lightpath/Filmtype und WIA-Film-Item nach offizieller Spec

- **Entscheidung (TWAIN):** `ICAP_LIGHTPATH` (TWAIN 2.4,
  `third_party/twain/twain.h`: `TWLP_REFLECTIVE`/`TWLP_TRANSMISSIVE`)
  bildet die Hardware-Quelle ab (`ScanSource`); `ICAP_FILMTYPE`
  (`TWFM_POSITIVE`/`TWFM_NEGATIVE`) ist eine verlustbehaftete
  Projektion des feineren Engine-`FilmType`: Beim SET entscheidet
  der dann aktuelle Pixeltyp (RGB → `ColourNegative`, sonst →
  `BWNegative`), beim GET werden beide Negativtypen zu `NEGATIVE`.
  Der interne `FilmType` bleibt in der UI/Datenquelle fein erhalten.
  `ICAP_PHYSICALWIDTH/HEIGHT` folgen der gewählten Quelle
  (Flatbed 216×297 mm, Transparency 55×125 mm, zentrale Tabelle);
  ein Lichtpfadwechsel klemmt den Rahmen in die neue Fläche.
  Vorschau läuft als Roh-Grau ohne Filmtyp-Interpretation über die
  volle Quellenfläche (manuelle Auswahl bleibt möglich).
- **Entscheidung (WIA):** Eigenes `WIA_CATEGORY_FILM`-Item
  (SDK-`WiaDef.h`) als zweites Kind der Wurzel (Flatbed bleibt
  erstes Kind, Baum/Reihenfolge für bestehende Apps unverändert)
  mit 55×125 mm und `WIA_IPS_FILM_SCAN_MODE`
  (`WIA_FILM_COLOR_SLIDE`/`_COLOR_NEGATIVE`/`_BW_NEGATIVE`);
  Farbnegativ nur mit Farb-Intent (Engine-Regel), Nicht-Slide am
  Flatbed-Item wird ehrlich abgelehnt statt ignoriert. Wurzel:
  `DOCUMENT_HANDLING_CAPABILITIES` = `FLAT|FILM_TPA` (+ `READY`
  bei Gerätepräsenz), `TRANSPARENCY_CAPABILITIES` =
  `TRANSPARENCY_STATIC_FRAME_SUPPORT`, `TRANSPARENCY_STATUS` =
  `LIGHT_SOURCE_READY` bei Präsenz; `DOCUMENT_HANDLING_SELECT`
  bleibt `FLATBED` (die Filmquelle ist die Item-Kategorie, kein
  Papierquellen-Flag — `FILM_TPA` ist ein Capability-, kein
  Select-Flag in `WiaDef.h`). Kein `DPS_TRANSPARENCY_SELECT`: eine
  Positive/Negative-Lampenauswahl wird nicht vorgetäuscht (eine
  TPU-Lampe; der Filmtyp steht in `FILM_SCAN_MODE`).
- **Abgrenzung:** Flatbed-Verhalten (TWAIN-Defaults, WIA-Baum-
  Reihenfolge/Properties, headless TWAIN) unverändert. Simulierte
  Backends wenden aktive Filmverarbeitung echt an (nie still
  ignoriert; Meldung weist es aus) — Simulationsergebnisse werden
  nie als Hardware-Ergebnisse geführt. Kein Digital ICE. Pakete
  nur gestagt (TWAIN-`.ds` x86/x64, WIA `0.1.0.43`), installiert
  wurde in 8c nichts (Installation nur mit Freigabe).
- **Belegstatus:** TWAIN-Mock 143/143 und WIA 83/83 je
  Debug+Release x64 (TWAIN zusätzlich x86), Core-CTest 3/3 je
  Konfiguration; **keine Hardware-Filmscans** (kein Halter/Film,
  B–H ausstehend). Etappe 8 bleibt `IN BEARBEITUNG` bis zur
  Hardware-Abnahme mit Filmmaterial.

---

## D-022 - 2026-12-17 - Etappe 9c: Lizenz-Arbeitsannahme, Release-Paketierung, GitHub Actions ohne Veröffentlichung

- **Lizenz:** Für Repository und unsignierte Alpha-Pakete gilt als
  **Arbeitsannahme** GPL-2.0-or-later; der vollständige Text liegt in
  `LICENSE`, Drittanbieterhinweise in `THIRD_PARTY_NOTICES.md` und
  `docs/licenses.md`. Die juristische Klärung O-007 (SANE-GPL-Ableitung,
  MS-PL-Nähe) bleibt **offen** und blockiert jede Veröffentlichung.
  Es werden keine Epson-/Hamrick-/VueScan-Dateien redistribuiert.
- **Release-Paketierung:** `scripts/package-release.ps1` baut/verwendet
  Release-Artefakte (Core x64, TWAIN x86/x64, WIA-Staging), erzeugt in
  `release/` das Setup (`...-Setup-UNSIGNED.exe`), Portable-, WIA- und
  TWAIN-ZIPs sowie `SHA256SUMS.txt`. Das Setup trägt die Nutzlast-ZIP
  angehängt (Footer = uint64 Nutzlastgröße + Magic `SNPZIP01`); die
  Paketierung prüft sie anschließend real per `--validate-payload`
  (Entpacken + Pflichtdateien) und verweigert `*.bin`/Firmware in jedem
  Paket. Prüfsummen sind **keine Signatur**; es wird nichts signiert.
  Beim ersten Lauf wurde ein Fehler gefunden und behoben: Nach der
  ZIP-Signaturprüfung fehlten beim Kopieren die ersten vier Bytes
  (`PK..`), weil der Dateizeiger nicht zurückgesetzt wurde. Der
  Setup-Build wurde neu erstellt; die Paketvalidierung deckt diesen
  Fall nun ab.
- **GitHub Actions:** `.github/workflows/build.yml` baut/testet auf
  `windows-latest` (x64 Release, TWAIN x86/x64 inkl. Mock-Tests,
  WIA-Staging, CTest, Paketierung) und lädt die unsignierten Pakete
  ausschließlich als **Workflow-Artefakte** hoch (`permissions:
  contents: read`, kein Release, kein Push, keine Signatur). Der
  Workflow wurde mangels Remote/Veröffentlichung noch nicht auf GitHub
  ausgeführt; lokale Builds/Tests/Paketierung sind der Nachweis.
- **Abgrenzung:** Kein Push, kein öffentliches Release, kein Tag ohne
  ausdrückliche Freigabe; O-006/O-007 bleiben Blocker. Die Alpha-Doku
  (`release/*.md`) beschreibt Installer, System-Check, Skripte,
  Keep-Abfragen und die ehrliche Unsigned-WIA-Ablehnung.

---

## Offene Entscheidungen (noch NICHT getroffen)

| ID | Frage | Optionen / Hinweis | Zu klären in |
|---|---|---|---|
| ~~O-001~~ | ~~Welcher Scanner (Modell, Anschluss, Treiber)?~~ | **Erledigt (D-004):** Epson Perfection 2480 Photo, USB `04B8:0121`, Hamrick-INF → `usbscan.sys` | Etappe 1 ✓ |
| ~~O-002~~ | ~~Welche Ansteuerungs-Schnittstelle?~~ | **Erledigt (D-004/D-005):** Ist: `usbscan.sys`; Prototyp per USBSCAN-IOCTLs, Ziel ggf. WinUSB-INF (signiert) | Etappe 1 ✓ |
| ~~O-003~~ | ~~Sprache, Framework, Buildsystem, Abhängigkeiten?~~ | **Erledigt (D-007):** C++20 + CMake 4.4.4 + MSVC 19.44 (VS2022 BuildTools) + SDK 10.0.26100; kein WDK/Qt | Etappe 2 ✓ |
| ~~O-004~~ | ~~Git-Repository anlegen (und Remote)?~~ | **Lokales Repo erledigt (D-008, 2026-12-11):** `git init` + erster Commit auf Benutzeranweisung; **Remote/GitHub weiterhin ohne Freigabe** (erst nach O-006/O-007) | Etappe 2 ✓ (lokal) |
| O-005 | Bedienform: CLI, GUI oder Bibliothek/Skript? | **Teilentscheidung (D-011):** Etappe 5 = WIA-Minidriver + Konsolen-Testclient; GUI/TWAIN weiterhin offen | Etappe 6 |
| O-006 | Signierungsweg für eigenes INF-Paket? | **Produktions-Blocker (D-012/D-013/D-014):** Entwicklung auf diesem Rechner test-signiert live (0.1.0.39, `oem41.inf`); WHQL/Attestation über Partner Center (EV/Organisation) für Vertrieb/Installation auf fremden Systemen weiterhin nötig — Kosten/Prozess klären | vor Veröffentlichung |
| O-007 | Lizenzmodell bei GitHub-Veröffentlichung? | SnapScan-Ableitung ⇒ voraussichtlich GPL-2.0-or-later; MS-PL (WIA-Samples) getrennt halten; Firmware/Epson-/Hamrick-Dateien nie redistributieren — juristische Prüfung vor Release | vor Veröffentlichung |

## D-023 — Quellcodefreigabe 2026-12-17

Der Benutzer hat die Veröffentlichung auf https://github.com/basti0772/snapscan als unsignierte Alpha unter GPL-2.0-or-later ausdrücklich freigegeben. Diese Entscheidung ersetzt die Sperren O-004, O-006 und O-007 für den Quellcode. Die Prüfung der Drittanbieter-Lizenzen und die Produktionssignierung bleiben offen. Kein Binärrelease. Der öffentliche Branch beginnt ohne lokale Historie und ohne logs/. Der Workflow lädt Binärpakete nur bei manuellem Start hoch.
