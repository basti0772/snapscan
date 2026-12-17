# Lizenzen und Herkunft (Etappe 5, aktualisiert Etappe 9c)

Stand: 2026-12-17. Dieses Projekt ist **nicht veröffentlicht**;
kein Remote, kein Push (D-008). Die folgende Übersicht ist die
Arbeitsgrundlage für eine spätere Veröffentlichung (O-007) und
ersetzt keine juristische Prüfung. Die Lizenzklärung O-007 ist
**weiterhin offen** und blockiert jede Veröffentlichung.

## Eigener Code (dieses Repository)

C++20-Quellcode unter `include/`, `src/`, `tools/`, `tests/` und
`driver/` sowie Skripte/Ressourcen wurden für dieses Projekt geschrieben.
Als **Arbeitsannahme** (nicht rechtsverbindlich geklärt) gilt
**GPL-2.0-or-later**: Der vollständige Lizenztext liegt in `LICENSE` bei,
die Drittanbieterhinweise in `THIRD_PARTY_NOTICES.md`. Vor einer
Veröffentlichung muss die Einordnung juristisch bestätigt werden
(O-007); bis dahin keine Weitergabe/Veröffentlichung.

## SANE `snapscan`-Backend (GPL)

- **Gelesen/studiert:** Das SnapScan-Backend des SANE-Projekts
  (GPL-2.0-or-later) diente als Protokollreferenz für den
  Perfection 2480 (Firmware-Upload, Scan-Sequenz, Gamma/Kalibrierung,
  INQUIRY-Felder). Die Implementierungen in `SnapScanProtocol`,
  `SnapScanFirmware`, `SnapScanScan` sind eigenständige
  Neuimplementierungen nach dokumentiertem Geräteverhalten; es wurde
  kein SANE-Quellcode kopiert.
- **Annahme (zu prüfen):** Aus einer GPL-Ableitung folgend ist für
  das Gesamtwerk — jedenfalls für die aus dem SANE-Verhalten
  abgeleiteten Teile — von **GPL-2.0-or-later** auszugehen, wenn
  veröffentlicht wird. Diese Einordnung ist Arbeitsannahme, kein
  Rechtsrat. Vor jeder Veröffentlichung juristisch klären (O-007).

## Microsoft Windows-driver-samples (MS-PL)

- **Gelesen/studiert:** Das WIA-Sample `wiadriverex` (und zum
  Vergleich `ProdScan`) aus `github.com/microsoft/Windows-driver-samples`,
  lokaler Sparse-Clone `bc62075`, Lizenz MS-PL. Genutzt wurden die
  dokumentierten Schnittstellenmuster (Item-Baum, Property-Init,
  Transfer-Callback) als Vorlage für die eigene Implementierung.
- **Nicht enthalten:** Kein Sample-Quellcode wurde in dieses
  Repository oder in die DLL übernommen. Die INF ist an der
  Sample-INF orientiert (Struktur), aber eigenständig formuliert.
- MS-PL erlaubt Nutzung mit den dortigen Bedingungen; für eine
  Veröffentlichung ist die Trennung (eigenes Werk vs. Sample-Nähe)
  zu dokumentieren/beizubehalten.

## TWAIN Header (`third_party/twain/`)

`third_party/twain/twain.h` stammt aus dem TWAIN-Projekt und steht unter
einer BSD-3-Clause-artigen Lizenz (Volltext in
`third_party/twain/LICENSE.txt` und in `THIRD_PARTY_NOTICES.md`).
Die Header-Datei wird zur Kompilierung von TWAIN-Datenquellen und
Testclient verwendet; die Lizenzbedingungen (Copyright-Hinweis,
Haftungsausschluss, keine Namensnutzung) werden in den Paketen über
`THIRD_PARTY_NOTICES.md` weitergegeben.

## Windows SDK (Microsoft, proprietär lizenziert)

Headers und Importbibliotheken (`wia*.h`, `wiaservc.lib`, `wiaguid.lib`,
`sti.lib`, `uuid.lib` …) stammen aus dem Windows SDK 10.0.26100.0 und
werden nur zur Kompilierung genutzt. Sie sind **nicht** Teil des
Repositories und werden nicht weitergegeben. Die erzeugte DLL linkt
sie nur gegen Systembibliotheken. Die Release-Binaries nutzen die
MSVC-Laufzeit statisch (`/MT`); keine VC++-Redistributable nötig.

## Firmware und fremde Treiber (niemals redistribuieren)

- `esfw41.bin` (Epson, proprietär): nur lokal vorhanden,
  git-ignoriert, **nie** einchecken, mitschicken oder im Paket
  enthalten. Der Dienst erwartet eine vom Administrator bereitgelegte
  Kopie unter `%ProgramData%\SnapScan-Windows\Firmware`. Die
  Release-Paketierung prüft, dass keine `*.bin`-Datei enthalten ist.
- Hamrick-INF/VueScan: bleiben unverändert auf dem System; keine
  Dateien davon sind Teil dieses Projekts. Der Rollback bindet nur
  die bereits vorhandene INF neu.
- `usbscan.sys`: Microsoft-Systemtreiber, von der INF per
  `STI.USBSection` referenziert, nicht mitgeliefert.
- TWAIN-DSM (`twain_32.dll`/`twain_64.dll`): System-/DSM-Komponente,
  nicht in den TWAIN-Zips enthalten; diese enthalten nur die eigenen
  `.ds`-Datenquellen.

## Werkzeuge ohne Codeübernahme

`signtool.exe`/`makecat.exe` (SDK), `pnputil.exe` (Windows) und
`dumpbin.exe` (MSVC) werden nur ausgeführt, nicht verteilt. Qt 5.15.2,
GIMP, NAPS2 und IrfanView sind reine Testwerkzeuge und keine
Projektabhängigkeiten.

## Veröffentlichungs-Checkliste (O-007, Stand 2026-12-17)

1. GPL-Einordnung der SANE-abgeleiteten Teile juristisch bestätigen
   (**offen**; Arbeitsannahme GPL-2.0-or-later in `LICENSE`).
2. MS-PL-Nähe des Samples sauber getrennt halten (keine Übernahmen).
3. Firmware/Hamrick/Epson-Dateien aus jeder Veröffentlichung fernhalten
   (Paketierung prüft `*.bin`).
4. Signierung (O-006) klären, bevor ein Treiberpaket verteilt wird.
5. TWAIN-Header-Lizenz in jedem Paket mitführen (`THIRD_PARTY_NOTICES.md`).
