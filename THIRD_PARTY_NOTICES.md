# Third-Party Notices — SnapScan-Windows 0.1.0-alpha.1

Stand: 2026-12-17. Diese Hinweise begleiten das Repository und die
unsignierten Alpha-Pakete. Sie ersetzen keine juristische Prüfung; die
Lizenzklärung O-007 (insbesondere die GPL-Arbeitsannahme für die
SANE-Protokollreferenz) ist vor einer Veröffentlichung offen.
Siehe `LICENSE`, `docs/licenses.md` und `DECISIONS.md` (O-007).

## Eigenes Projekt

Der Projektquellcode (C++20 unter `include/`, `src/`, `tools/`, `tests/`,
`driver/` sowie Skripte unter `scripts/` und `driver/`) steht unter der
Arbeitsannahme **GPL-2.0-or-later** (GNU General Public License v2.0 oder
später); der vollständige Text liegt in `LICENSE` bei.

## TWAIN Header (BSD-3-Clause-artige Lizenz)

`third_party/twain/twain.h` stammt aus dem TWAIN-Projekt; die Lizenz liegt
vollständig in `third_party/twain/LICENSE.txt` und wird hier wiedergegeben:

```text
Copyright © 2007 TWAIN Working Group:
  Adobe Systems Incorporated, AnyDoc Software Inc., Eastman Kodak Company,
  Fujitsu Computer Products of America, JFL Peripheral Solutions Inc.,
  Ricoh Corporation, and Xerox Corporation.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
    * Redistributions of source code must retain the above copyright
      notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above copyright
      notice, this list of conditions and the following disclaimer in the
      documentation and/or other materials provided with the distribution.
    * Neither the name of the TWAIN Working Group nor the
      names of its contributors may be used to endorse or promote products
      derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY TWAIN Working Group ``AS IS'' AND ANY
EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL TWAIN Working Group BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## SANE `snapscan`-Backend (Protokollreferenz, keine Codeübernahme)

Das SANE-`snapscan`-Backend (GPL-2.0-or-later) wurde als Protokoll- und
Geräteverhaltensreferenz für den Epson Perfection 2480 studiert
(Firmware-Upload, Scan-Sequenz, Gamma/Kalibrierung, INQUIRY-Felder). Die
Implementierungen in `SnapScanProtocol`, `SnapScanFirmware` und
`SnapScanScan` sind eigenständige Neuimplementierungen; es wurde kein
SANE-Quellcode kopiert. Für eine Veröffentlichung wird vorsorglich von
GPL-2.0-or-later für das Gesamtwerk ausgegangen (Arbeitsannahme, O-007).

## Microsoft Windows-driver-samples (MS-PL, nur studiert)

Das WIA-Sample `wiadriverex` (und zum Vergleich `ProdScan`) aus
`github.com/microsoft/Windows-driver-samples` (Stand `bc62075`, MS-PL)
diente als Schnittstellen-/Strukturvorlage. Es ist **nicht** Bestandteil
dieses Repositories oder der Pakete; es wurde kein Sample-Quellcode
übernommen. Die eigene INF/DLL ist eigenständig formuliert.

## Windows SDK / Systembibliotheken

Header und Importbibliotheken des Windows SDK 10.0.26100.0 (z. B.
`wia*.h`, `wiaservc.lib`, `wiaguid.lib`, `sti.lib`, `uuid.lib`) werden nur
zur Kompilierung verwendet und nicht weitergegeben. Die Pakete linken
statisch gegen die MSVC-Laufzeit (`/MT`) und sonst nur gegen
Windows-Systembibliotheken. `usbscan.sys` ist ein Microsoft-Systemtreiber
und wird nicht mitgeliefert.

## Nicht enthaltene fremde Komponenten

- **Epson-Firmware `esfw41.bin`:** proprietär, nicht im Repository und
  nicht in Release-Paketen; muss vom Administrator rechtmäßig beschafft
  und lokal bereitgestellt werden.
- **Hamrick/VueScan:** bleibt unverändert auf dem System; keine Dateien
  sind Bestandteil dieses Projekts. Wiederherstellung bindet nur die
  vorhandene Hamrick-INF neu.
- **TWAIN-DSM `twain_32.dll`/`twain_64.dll`:** System-/DSM-Komponenten
  werden nicht mitgeliefert; die TWAIN-Zips enthalten nur die eigenen
  `.ds`-Datenquellen.
- **Testwerkzeuge** (Qt 5.15.2, GIMP, NAPS2, IrfanView, `twain_app_sample01`)
  sind keine Projektbestandteile und werden nicht verteilt.
- **Build-/Signierwerkzeuge** (`makecat.exe`, `signtool.exe`, `dumpbin.exe`,
  `pnputil.exe`) werden nur ausgeführt, nicht verteilt.

## Alpha-Hinweis

Die Pakete sind **UNSIGNIERT** und nicht für den produktiven Einsatz als
regulärer Windows-Treiber bestimmt. Eine Installation des WIA-Pakets auf
unverändertem Windows 11 x64 wird voraussichtlich abgelehnt; die Werkzeuge
ändern keine Sicherheits-/Signatur-/Testmodus-Einstellungen und erstellen
keine Zertifikate.
