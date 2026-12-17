# Treiberstrategie (Entscheidung Etappe 2)

Stand: 2026-12-11 · Grundlage: `docs/architecture.md` (Etappe 1), D-004/D-005.
Diese Datei ist die kompakte, verbindliche Etappe-2-Fassung; bei Widerspruch
gilt `DECISIONS.md`.

## Entscheidung

**User-Mode über den vorhandenen Microsoft-Treiber `usbscan.sys`. Kein eigener
Kerneltreiber, keine neue INF, keine Umbindung des Geräts.**

| Option | Bewertung für Windows 11 / dieses Gerät | Entscheidung |
|---|---|---|
| **`usbscan.sys` über Hamrick-INF** (`oem31.inf`/`scadrv60.inf` → `sti.inf`) | Ist-Bindung, funktionsfähig (VueScan-Vollscan, Benutzerangabe). Bulk via `ReadFile`/`WriteFile`, Deskriptoren/Pipes/Timeouts/Vendor-Requests via USBSCAN-IOCTLs — alles dokumentiert, ohne WDK nutzbar. Keine Signatur-/Installationsänderung, VueScan bleibt nutzbar. | **Gewählt (Etappe 2)** |
| **WinUSB** (inbox `winusb.sys` vorhanden) | Technisch flexibel (libusb-kompatibel), braucht aber eigene INF **mit signiertem Katalog** (Attestation/WHQL). Umbindung würde die VueScan-Referenz brechen (Zadig o. ä. verboten). | Spätere Option (Etappe 3+/Vertrieb), nur mit Freigabe + Signierungsweg (O-006) |
| **libusb** | User-Mode-Bibliothek, setzt faktisch WinUSB (oder einen Filtertreiber) voraus; Lizenz beachten (LGPL). Kein Vorteil gegenüber `usbscan.sys` für Etappe 2. | Nicht gewählt |
| **WIA** (`StiSvc` + Microdriver) | Aktuelle Bindung hat **keinen** WIA-Microdriver (INF ohne DLL); ein eigener UMDF/WIA-Microdriver (MS-PL-Samples `microdrv`/`wiadriverex` sind Test-/ADF-Beispiele) wäre großer Aufwand ohne Prototyp-Nutzen und würde Bibliotheks-GPL-Code in eine MS-PL-Umgebung mischen. | Spätere Option, nicht Etappe 2 |
| **Epson-Originaltreiber** | Kein offizielles Windows-11-Paket gefunden, keiner installiert. | Verworfene Option |
| **Eigener Kerneltreiber (KMDF/WDK)** | Signierung/HWV-Abhängigkeit ohne Mehrwert; `usbscan.sys` deckt Bulk+Control bereits ab. | Verworfene Option |

## Konsequenzen

- **Keine Installation/Admin-Maßnahme** für den Transport nötig (außer der
  einmaligen Entwickler-Toolchain CMake/MSVC). Keine Änderung an
  Secure Boot, Treibersignatur-Erzwingung, Testmodus oder VueScan.
- Installierbarkeit für Dritte ist dagegen **später** zu lösen: Ein eigenes
  INF-Paket (falls je nötig) braucht signierten Katalog — öffentlicher Weg
  ist die Attestation-Signierung über das Partner Center (EV/Organisations-
  Zertifikat). Testsignierung ist keine Vertriebslösung (O-006).
- **Lizenzen:** Protokoll-Logik nach SANE snapscan ⇒ GPL-2.0-or-later
  (Sonderklausel für ausführbare Programme ≠ Bibliotheks-Freigabe). Firmware
  `esfw41.bin`, Epson-/Hamrick-Dateien niemals redistributieren. Jede
  Veröffentlichung braucht vorherige Klärung (O-007).
- **Exklusivität:** Während Hardwaretests muss VueScan geschlossen sein
  (kein Parallel-Scan). Scheitert `open()` mit Zugriff verweigert, ist das
  ein erwarteter, ehrlich zu meldender Zustand (Exit-Code 5 im Diag).

## Fallback-Kriterien (wann die Strategie zu überprüfen ist)

1. Hardwaretest zeigt, dass `usbscan.sys` Transaktionen des 2480 nicht
   annimmt (Logs/USBPcap als Beleg) → WinUSB-Weg mit signierter INF als
   Etappe-3-Entscheidung neu bewerten (D-005 bleibt bis dahin maßgeblich).
2. Vertriebsziel erfordert installationsfreie/x64-ARM64-Unterstützung →
   Signierungsweg (O-006) vorziehen.
3. WIA-Integration wird expliziter Teil des Ziels (Etappe 6) → Microdriver
   als Zusatz, nicht als Ersatz des Transportmoduls.

Bis zu einem solchen belegten Fall bleibt `usbscan.sys` der einzige
Transport von Etappe 2.
