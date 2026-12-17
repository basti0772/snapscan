# TWAIN-Architektur (Etappe 7)

Stand: 2026-12-14 · Entscheidung D-016 · Abgrenzung zu WIA: keine
Weiterleitung von TWAIN auf WIA (kein `wiatwain.ds`-Einsatz, kein
WIA-Aufruf aus der Datenquelle). TWAIN und WIA sind zwei gleichrangige
Verbraucher-Schichten über derselben Scan-Engine (Etappe 4/6).

## Referenzen (offiziell)

| Referenz | Stand | Verwendung |
|---|---|---|
| `third_party/twain/twain.h` | TWAIN 2.4a/2.5-Header (TWAIN Working Group, `third_party/twain/LICENSE.txt`) | Konstanten, Strukturen, `DS_Entry`/`DSM_Entry`-Signaturen |
| `twain-dsm` (Clone `a50f732…`, Releases bis 2.4.3) | `TWAIN_DSM_VS2017.vcxproj` → `TWAINDSM.dll`; offizielles Release 2.4.3 `windows\64\TWAINDSM.dll` | DSM-Referenz/Nachbau für Entwicklungsnachweise; Release 2.4.3 als `twain_64.dll` systeminstalliert (s. `twain_installation.md`) |
| `twain-samples` (Clone `18352fe…`) | `Twain_App_sample01` | DSM-Protokoll (`MSG_OPENDSM`/`DAT_PARENT`, `MSG_GETFIRST` mit `dest=0`), Zustandsführung der App-Seite |
| `twain-specification` (Clone `33f4f5c…`) | TWAIN 2.x | Zustandsmaschine, Capability-/Container-Semantik |

## Schichten

```
TWAIN-App (z. B. NAPS2, IrfanView, eigener Testclient)
        │  DSM_Entry (twain_32.dll / twain_64.dll)  ← System-DSM
        ▼
SnapScanTWAIN32.ds / SnapScanTWAIN64.ds   (DS_Entry, src/twain/)
        │  SnapScanTwainSupport (statisch, in beiden .ds identisch)
        ├─ TwainDataSource   DS-Zustandsmaschine, Scan-Thread, Vorschau-API
        ├─ TwainCapabilities Capability-GET/SET aus zentraler Tabelle
        ├─ TwainTransfer     IMAGEINFO/LAYOUT, MEM/NATIVE/FILE, DIB-Builder
        ├─ TwainTranslation  FIX32-/Einheiten-Umrechnung, Settings→ScanParameters
        ├─ TwainUI           optionale Win32-Oberfläche (ShowUI)
        └─ TwainBackend      RealBackend (ScanEngine) / SimulatedBackend
        ▼
SnapScanScan (ScanEngine) → SnapScanTransport (usbscan.sys) → USB-Gerät
```

- **Kernbibliotheken bleiben TWAIN-frei** (wie bei WIA): `SnapScanCommon`,
  `SnapScanTransport`, `SnapScanProtocol`, `SnapScanFirmware`,
  `SnapScanInitialization`, `SnapScanScan`, `SnapScanImage` kennen TWAIN nicht.
- **`SnapScanTwainSupport`** (STATIC) enthält die gesamte DS-Logik;
  Targets `SnapScanTWAIN` (x86 → `SnapScanTWAIN32.ds`, x64 →
  `SnapScanTWAIN64.ds`) linken sie zusammen mit `DsEntry.cpp`
  (Prozess-Singleton, Ausnahme-Schutz an der Grenze).
- **Keine Qt-Abhängigkeit**, keine neuen Fremdbibliotheken; nur Win32-API
  (`windows.h`, `commctrl` für die UI). Beide Architekturen aus derselben
  Quellbasis (CMake `Win32`/`x64`).

## DS_Entry-Schnittstelle

- Signatur aus dem offiziellen Header:
  `TW_UINT16 TW_CALLINGSTYLE DS_Entry(pTW_IDENTITY pOrigin, TW_UINT32 DG, TW_UINT16 DAT, TW_UINT16 MSG, TW_MEMREF pData)`
  (`TW_CALLINGSTYLE` = `PASCAL`/`__stdcall` bei MSVC).
- Export nur `DS_Entry` (`.def`); verifiziert per `dumpbin /exports` und
  Maschinen-Header (`14C` = x86, `8664` = x64).
- **Keine C++-Exceptions über die Grenze:** `DsEntry.cpp` fängt alles ab
  und liefert `TWRC_FAILURE` + `TWCC_OPERATIONERROR`.
- Identität (`MSG_GET`): Hersteller `SnapScan-Windows`, Familie
  `Epson Perfection 2480 Photo`, Produkt
  `Epson 2480 Photo (SnapScan)` (TW_STR32-Limit von 33 Zeichen;
  längerer Name würde abgeschnitten), Protokoll 2.4,
  Gruppen `DG_CONTROL | DG_IMAGE`, Sprache `TWLG_ENGLISH_USA`/`TWCY_USA`.

## Backend-Trennung (wie bei WIA, D-011)

- **RealBackend:** direkte `ScanEngine` in-process (nie `snapscan-diag.exe`
  als Subprozess). Firmware nur aus
  `%ProgramData%\SnapScan-Windows\Firmware` (`twainFirmwareDirectory()`,
  `ProgramData`-Env, lesend; Admin stellt bereit, Normaluser scannt ohne
  Adminrechte). `allowFirmwareUpload=true`,
  `requireFirmwareReferenceMatch=true`, Timeout 180 s; Transport wird nach
  jedem Scan geschlossen (Live-Befund Etappe 5).
- **SimulatedBackend:** synthetische Bilder (RGB/grau je 8/16 Bit pro Kanal,
  BW 1 Bit gepackt), **nur** explizit per `SNAPSCAN_TWAIN_BACKEND=SIMULATED`
  oder in Tests (`setBackendForTest`). Das RealBackend liefert niemals still
  synthetische Daten; Fehler werden als TWAIN-Condition-Codes gemeldet.
- Fehlerabbildung: Transport-/Gerätefehler → definierte `TWCC_*`
  (`TWCC_CHECKDEVICEONLINE` = 23, `TWCC_OPERATIONERROR` = 5 u. a.);
  Belegung durch andere SnapScan-Komponente → `TWRC_SCANNERLOCKED`/`TWRC_BUSY`
  (s. `device_locking.md`). Fehlerhafte Scans werden **nie** als Erfolg gemeldet.

## Zustände

DS-Zustandsmaschine (3–7) strikt getrennt von der internen
Scanner-Zustandsmaschine (`ScannerInitializer`); ungültige Übergänge →
`TWCC_SEQERROR`. Details: `twain_state_machine.md`.

## Capabilities

Einzige Quelle ist die zentrale Capability-Tabelle (Etappe 6,
`include/snapscan/capabilities.h`); es gibt **keine** zweite TWAIN-Tabelle.
Auflösungen/Farbmodi/Tiefen werden daraus abgeleitet
(`doc/scanner_capabilities.md`). Details: `twain_capabilities.md`.

## Transfer

`MEMORY`, `NATIVE` und `FILE` (BMP) sind vollständig implementiert;
`setup`-Abfragen, `PENDINGXFERS`, `ENDXFER`. Größenrechnung 64-Bit
(`uint64_t`, overflow-geprüft); native DIB auf 8 Bit/Kanal begrenzt
(keine stille 48→24-Reduktion — 16 Bit nur über MEMORY/FILE).
Details: `twain_transfer.md`.

## Prototyp-Testclient

`tools/snapscan-twain-test/main.cpp` → `snapscan-twain-test32.exe` /
`snapscan-twain-test64.exe`: ausschließlich öffentliche TWAIN-APIs über
den DSM (`DSM_Entry` aus `twain_32.dll`/`twain_64.dll` bzw.
`SNAPSCAN_DSM_PATH`). Kein Engine-/USB-/Firmware-Zugriff.
Befehle: `--list`, `--info`, `--scan` (Optionen s. `--help`).
Rückgabecodes: 0 Erfolg, 1 TWAIN-Fehler, 2 DSM fehlt,
3 Argumente ungültig, 4 Timeout.
