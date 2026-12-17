# x86/x64-Kompatibilität (Etappe 7)

Stand: 2026-12-14.

## Grundsatz

Beide Architekturen entstehen aus **derselben Quellbasis**
(`SnapScanTwainSupport` + `DsEntry.cpp`, CMake-Generator `Visual Studio 17
2022` mit `-A Win32` bzw. `-A x64`). Es gibt keine architekturgetrennten
Kopien der DS-Logik.

## Artefakte (Release, verifiziert 2026-12-14)

| Artefakt | Arch. | Maschine | Größe (ca.) |
|---|---|---|---|
| `SnapScanTWAIN32.ds` | x86 | `14C machine` | 358 KB |
| `SnapScanTWAIN64.ds` | x64 | `8664 machine` | 408 KB |
| `snapscan-twain-test32.exe` | x86 | — | 63 KB |
| `snapscan-twain-test64.exe` | x64 | — | 72 KB |
| `snapscan-twain-tests-x86.exe` | x86 | — | 382 KB |
| `snapscan-twain-tests-x64.exe` | x64 | — | 435 KB |

Nachweis: `scripts\validate-twain.ps1` (dumpbin-Maschine + Export
`DS_Entry`) für Staging in beiden Architekturen OK.

## DS_Entry und Calling Convention

- Offizieller Header: `TW_CALLINGSTYLE` = `PASCAL` (`__stdcall`) bei MSVC.
- Exportname ohne Dekorations-Suffixe über `.def` (`DS_Entry`).
- Der DSM lädt die zur Prozessarchitektur passende `.ds` aus
  `%SystemRoot%\twain_32\SnapScan\` bzw. `%SystemRoot%\twain_64\SnapScan\`;
  eine Architektur-Umkehrung ist ausgeschlossen (falsche Maschine wird
  vom DSM ignoriert/nicht geladen).

## 32-Bit-Besonderheiten

- HGLOBAL-Semantik bleibt auf Win32 identisch (`TW_MEMREF`/`TW_HANDLE`
  sind Zeigergrößen der jeweiligen Architektur).
- **Speichergrenzen:** Der 32-Bit-Adressraum begrenzt große Bilder.
  Die DS rechnet alle Größen 64-Bit (`uint64_t`, overflow-geprüft),
  überträgt MEMORY in Blöcken (begrenztes `Preferred`) und begrenzt
  NATIVE auf 8 Bit/Kanal-DIB. Übergrößen lehnt die Engine vor
  Allokation ab (definierter Condition-Code, kein Absturz).
- Die WIA-/Engine-Obergrenze (2.047 MiB Rohdaten, D-015) bleibt auch
  unter x86 wirksam; praktisch begrenzt der Adressraum/der DSM-Puffer
  zusätzlich (ehrlich dokumentiert in `twain_transfer.md`).

## 64-Bit-Besonderheiten

- Auf diesem System ist der offizielle 64-Bit-DSM **Release 2.4.3**
  als `C:\WINDOWS\System32\twain_64.dll` systeminstalliert
  (SHA-256 `F01F4ABB…D08BD0C783`, `scripts\install-dsm64.ps1`).
  Frühere Nachweise gegen einen nachgebauten DSM per
  `SNAPSCAN_DSM_PATH` bleiben Entwicklungsnachweise (s.
  `twain_installation.md`, `twain_application_tests.md`).
- 64-Bit-Apps benötigen den DSM als `twain_64.dll` im System32-Pfad
  (oder anwendungslokale DSM-Bereitstellung durch die App selbst).
  Die DSM-Installation ist ein separater, zustimmungspflichtiger
  Schritt und nicht Teil von `install-twain.ps1`;
  `SNAPSCAN_DSM_PATH` ist nur noch expliziter Test-Override.

## Getestet (2026-12-14)

- Builds Debug+Release je Architektur (Exit 0).
- Automatisierte Tests 115/115 je Architektur (simuliert;
  Stand 2026-12-15: 116/116 mit `TWON_DONTCARE16`-Regression, D-018).
- DSM-`--list` x86 (System-DSM) und x64 (System-DSM 2.4.3,
  ohne `SNAPSCAN_DSM_PATH`): Exit 0. Frühere x64-Läufe gegen einen
  nachgebauten DSM bleiben Entwicklungsnachweis.
- Echte Scans über den DSM nach Installation: x86 MEMORY + FILE,
  x64 NATIVE (je 300 dpi klein) Exit 0; simulierte Scans aller
  Mechanismen Exit 0 (s. `twain_application_tests.md`).
- UI-Fixes (Vorschau-Palette + Scan-Collect) sind in beiden
  Architekturen gebaut und installiert (20:16 bzw. 20:54).
