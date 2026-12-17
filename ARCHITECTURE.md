# ARCHITECTURE.md — Technische Architektur

> **Kanonsich ist seit Etappe 1 (2026-12-11) `docs/architecture.md`.**
> Diese Datei bleibt als Einstieg/Verweis bestehen, damit bestehende
> Verweise (`AGENTS.md`, `README.md` u. a.) nicht brechen. Inhalte nicht hier,
> sondern in `docs/architecture.md` pflegen.

## Kurzstand

- **Zielgerät:** Epson Perfection 2480 Photo (USB `VID_04B8&PID_0121`), unter
  Windows 11 mit VueScan nachweislich funktionsfähig (Vollscan erfolgreich).
- **Ist-Treiberbindung:** Hamrick-INF `scadrv60.inf` (`oem31.inf`) →
  `sti.inf` → Microsoft-Kerneltreiber `usbscan.sys`. Kein WinUSB, kein
  Epson-Treiber, kein WIA-Microdriver in dieser Bindung.
- **Empfehlung (Details + Begründung):** `docs/architecture.md` §6 —
  Prototyp als User-Mode-Anwendung über `usbscan.sys` mit
  transportunabhängigem SnapScan-Protokollmodul; kein eigener Kerneltreiber;
  WinUSB nur mit signierter INF als Vertriebsziel; WIA-Minidriver optional später.
- **Etappe 2:** umgesetzt und **GETESTET** (2026-12-11): C++20/CMake/MSVC,
  Transport über `usbscan.sys`, nur zustandsneutrales Protokoll,
  `snapscan-diag.exe`, Mock-Tests + Hardwaremodi grün (§9 in
  `docs/architecture.md`). Kein Scan/Firmware-Download (Etappe 3 OFFEN).
