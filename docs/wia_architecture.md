# WIA-Architektur (Etappe 5)

Stand: 2026-12-12. Der WIA-Minidriver macht den seit Etappe 4
hardware-geprüften Scan über die Windows-Imaging-Acquisition (WIA 2.0)
verfügbar. **Wichtig:** Kompilierung und Mock-/Simulations-Tests sind
erfolgt; eine Installation des Treibers und Live-Tests mit dem
WIA-Dienst wurden **nicht** durchgeführt (Signierung/Freigabe offen,
siehe `driver_signing.md`/`driver_installation.md`).

## Komponenten

| Komponente | Datei | Zweck |
|---|---|---|
| `SnapScanWIA.dll` (x64, InprocServer) | `src/wia/WiaMiniDrv.cpp/.h`, `SnapScanWia.def` | COM-Objekt `CSnapScanWiaDriver` (`IStiUSD` + `IWiaMiniDrv`), Item-Baum, Properties, Transfer. Eigener CLSID `{F8C684D3-F81F-4A56-A96C-04C6FD3699E5}`. |
| `SnapScanWiaSupport` (statisch) | `src/wia/WiaTranslation.*`, `BmpTransfer.*`, `WiaServiceLog.*`, `WiaBackend.*` | Reine Übersetzung WIA↔`ScanParameters`, BMP-Schreiben, Dienst-Log, Backends. Keine COM-/Dienst-APIs, ohne Treiber testbar. |
| Echt-Backend | `RealBackend` in `WiaBackend.cpp` | Nutzt die vorhandene `ScanEngine` **in-process** (niemals `snapscan-diag.exe` als Subprozess). |
| Simuliertes Backend | `SimulatedBackend` | Deterministisches Muster, nur bei explizitem `SNAPSCAN_WIA_BACKEND=SIMULATED`. **Kein stiller Fallback**; der Produktionstreiber protokolliert die Simulation lautstark. |
| Testclient | `tools/snapscan-wia-test/main.cpp` → `snapscan-wia-test.exe` | Nur öffentliche WIA-APIs (`IWiaDevMgr2`, `IWiaItem2`/`IWiaPropertyStorage`, `IWiaDataTransfer`). Kein Transport-/Engine-Zugriff. |
| Treiberpaket | `driver/SnapScanWIA.inx`, `driver/*.ps1` | INF (Class=Image, `STI.USBSection` → `usbscan.sys`), Build/Validate/Install/Uninstall/Restore. |

## COM-Schnittstellen

- `IUnknown`/`IClassFactory` (atomare Refcounting, `DllGetClassObject`,
  `DllCanUnloadNow`, `DllRegisterServer`/`DllUnregisterServer` mit
  expliziten Registry-Einträgen unter dem eigenen CLSID).
- `IStiUSD`: `Initialize`/`GetCapabilities`/`GetStatus`/`DeviceReset`
  ehrlich implementiert (Status über Backend-Anwesenheitsprobe);
  Raw-Transfer-Methoden (`RawReadData` u. a.) ehrlich `E_NOTIMPL` —
  WIA-Apps nutzen den Minidriver-Pfad, nicht Raw-I/O.
- `IWiaMiniDrv`: `drvInitializeWia`, `drvUnInitializeWia`,
  `drvInitItemProperties`, `drvValidateItemProperties`,
  `drvReadItemProperties`, `drvWriteItemProperties`,
  `drvAcquireItemData`, `drvLockWiaDevice`, `drvUnLockWiaDevice`,
  `drvGetWiaFormatInfo`, `drvDeviceCommand` (nur Synchronisation),
  `drvGetCapabilities`, `drvDeleteItem`, `drvFreeDrvItemContext`,
  `drvAnalyzeItem`, `drvNotifyPnpEvent`, `drvGetDeviceErrorStr`.
- Keine C++-Ausnahmen über die COM-Grenze: jeder Einstieg ist in
  `try/catch(...)` gehüllt und liefert definierte `WIA_ERROR_*`-Werte.

## Item-Baum

Nur Wurzelgerät (`WIA_CATEGORY_ROOT`) + ein Flatbed-Item
(`WIA_CATEGORY_FLATBED`). Kein ADF, kein Duplex, kein Transparenzadapter,
keine App-generierten Ordner unter dem Flatbed (abgelehnt). Das spiegelt
exakt den in Etappe 4 (D-010) unterstützten Geräteumfang.

## Ablauf eines Scans

```text
WIA-App ──IWiaDataTransfer──► WIA-Dienst (stisvc, LocalService)
                                 │  lädt SnapScanWIA.dll
                                 ▼
                        CSnapScanWiaDriver
                                 │  drvAcquireItemData
                                 ▼
                   WiaTranslation (Properties -> ScanParameters)
                                 │
                                 ▼
              Backend (Real: ScanEngine in-process /
                       Simulated: Nur bei expliziter Umgebung)
                                 │  onImageLine (Zeilen-Callbacks)
                                 ▼
                   BmpTransfer -> IStream (Fortschritt/Abbruch
                   über IWiaMiniDrvTransferCallback::SendMessage)
```

Details: `wia_properties.md` (Parameter), `wia_transfer.md`
(Datenfluss/Fehler), `wia_service_permissions.md` (Pfade/Rechte).

## Property-Initialisierung

Die Properties werden mit einer eigenen, kleinen Builder-Klasse
(`SnapPropertyList` in `WiaMiniDrv.cpp`) über
`wiasSetItemPropNames` + `wiasWritePropLong/Guid/Str` +
`wiasSetItemPropAttribs` an den Dienst gegeben. Die SDK-`wiautil.lib`
wird bewusst **nicht** verwendet: Sie ist mit `wchar_t == unsigned
short` gebaut (Namensmangling passt nicht) und zieht ein unauflösbares
`_vsnprintf` nach sich (Linkfehler) — eigener Builder, gleiche Semantik.

## Referenzen

- Microsoft `wiadriverex` (Windows-driver-samples, Commit `bc62075`,
  MS-PL) als Interface-/Ablaufvorlage studiert — kein Code kopiert;
  Details `licenses.md`.
- Windows SDK 10.0.26100.0: `wiamindr_lh.h`, `wiamdef.h`, `WiaDef.h`,
  `wia_lh.h`, `stiusd.h`/`sti.h`.
- Etappe-4-Engine unverändert wiederverwendet (`docs/scan_engine.md`).
