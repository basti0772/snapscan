# Geräteverriegelung zwischen SnapScan-Komponenten (Etappe 7)

Stand: 2026-12-14. Ziel: Nur eine eigene Komponente steuert den Scanner
gleichzeitig (WIA-Dienst, TWAIN 32/64, Diag); parallele Zugriffe enden
mit einem definierten Busy-Fehler statt mit Gerätekonflikten.

## Mechanismus

- **Gemeinsame Zwei-Ebenen-Sperre** `snapscan::ScannerLockGuard`
  (`include/snapscan/scanner_lock.h`, `src/common/ScannerLock.cpp`):
  1. **Dateisperre** `%ProgramData%\SnapScan-Windows\scanner.lock`
     per `LockFileEx` (exklusiv, `FAIL_IMMEDIATELY`) mit expliziter
     ACL (SYSTEM/Administratoren voll, Benutzer RW; ohne
     Share-Delete). Session- und privilegienunabhängig — sie trägt
     zwischen App-Prozess (TWAIN) und SYSTEM-Dienst (WIA).
  2. **Benannter Mutex** `Global\SnapScanWindowsScannerMutex`
     (Fallback `Local\...`, falls `Global` nicht erzeugbar ist).
  Die Sperre hält beide erworbenen Ebenen für die Dauer des Scans
  und meldet **busy**, wenn irgendeine Ebene von einer anderen
  Instanz gehalten wird; Teilerwerb wird zurückgegeben. Eine Ebene,
  die nicht erzeug-/öffnbar ist, wird übersprungen (im Log sichtbar
  via `describe()`, z. B. `file=locked mutex=global-locked`).
  > **Warum zwei Ebenen (Live-Befund 2026-12-14):** Paket `.41`
  > enthielt nur den Mutex-Guard und blockierte im Konkurrenztest
  > **nicht** (WIA sandte ein INQUIRY in einen laufenden
  > TWAIN-Transfer). `Global\`-Erzeugung/-Instanz hängt an
  > `SeCreateGlobalPrivilege`, Token und Session-Namespace;
  > Benutzerprozess und SYSTEM-Dienst sahen nicht sicher dieselbe
  > Instanz. Die Dateisperre ist der tragende, kontextstabile Teil;
  > der Mutex bleibt als zweite Ebene (z. B. wenn ein Kontext die
  > Datei nicht öffnen kann, der andere aber den Mutex beider sieht).
- **TWAIN-RealBackend** (`src/twain/TwainBackend.cpp`): Try-Acquire
  vor `ensureReady`, gehalten über Vorschau/Scan. Belegt →
  `TWRC_SCANNERLOCKED`/`TWCC_…`-Fehlerpfad (kein stilles Warten).
- **WIA-RealBackend** (`src/wia/WiaBackend.cpp`): dieselbe Sperre,
  Try-Acquire vor `ensureReady` für die gesamte Scan-Funktion;
  belegt → `WiaErrorKind::Busy` („Scanner durch eine andere
  SnapScan-Komponente belegt (z. B. TWAIN)“). Zusätzlich bleibt der
  prozesslokale `scanMutex_` (try-lock) unverändert.
  > Stand: Paket `.42` (`oem44.inf`) und die TWAIN-`.ds` mit
  > dieser Sperre sind am 2026-12-14 installiert; der
  > Konkurrenztest ist in beiden Richtungen bestanden (s. u.).
- **Diag** (`snapscan-diag --scan`): nutzt die Engine direkt ohne den
  benannten Mutex (Entwicklerwerkzeug). Gegenüber TWAIN/WIA greift dann
  die USB-Exklusivität; Fehler werden als Gerätefehler statt „Busy“
  gemeldet. (Verbesserung möglich, bewusst kleiner Eingriff.)

## Zweite Ebene: USB-Transport

**Korrektur zum Live-Befund (2026-12-14):** `usbscan.sys` schützt
nicht zuverlässig vor einem zweiten Öffner aus einem anderen
Prozess — der WIA-Dienst (Paket `.40`) öffnete das Gerät während
eines TWAIN-Transfers erfolgreich und störte ihn per INQUIRY
(s. Teststand). Die frühere Annahme „nur ein Handle“ gilt so nicht;
die benannte Mutex-Sperre ist deshalb die tragende Ebene.
Beide Backends schließen den Transport nach jedem Scan
(Etappe-5-Live-Befund).

## Grenzen (ehrlich)

- Der Mutex wirkt nur zwischen **eigenen** Komponenten, die ihn kennen.
  Externe Programme (VueScan-Referenz, fremde TWAIN-Quellen) werden
  nicht gesperrt; sie können das Gerät blockieren oder selbst
  blockiert werden. Das ist TWAIN-/Windows-üblich (kein System-Lock).
- Innerhalb eines Prozesses (simulierte Backends, Tests) gilt
  zusätzlich der `std::mutex`-Try-Lock des jeweiligen Backends.
- Ein abgestürzter Prozess gibt den Mutex automatisch frei
  (abandoned mutex wird als übernommen behandelt:
  `WAIT_ABANDONED` zählt wie erworben).

## Fehlercodes bei Belegung

| Komponente | Verhalten |
|---|---|
| TWAIN-Apps | `TWRC_SCANNERLOCKED` (11) / Busy-Pfad, `DAT_STATUS` mit Meldung; kein Absturz |
| WIA-Apps | definierter Fehler (`WIA_ERROR_BUSY`-Abbildung über `WiaErrorKind::Busy`) |
| Diag | Transportfehler beim Öffnen (USB-Exklusivität) |

## Teststand (2026-12-14, Hardware)

- **TWAIN↔TWAIN:** Ein laufender 64-Bit-TWAIN-Scan (600 dpi,
  120×120 mm) wurde nicht gestört; ein parallel gestarteter
  32-Bit-TWAIN-Scan ging in den Busy-Pfad (kein Bild, Exit 4) und
  der erste Scan wurde vollständig übertragen (24.111.672 B).
  Der benannte Mutex wirkt also zwischen beiden Architekturen.
- **WIA→TWAIN (installiertes Paket 0.1.0.40):** Der Parallelstart
  wurde mit `0x8021000A` (Busy) abgewiesen; **aber** das WIA-Backend
  der `.40` öffnete das Gerät und sandte ein INQUIRY in den laufenden
  Bulk-Transfer — das Bild wurde bei ~95 % abgeschnitten
  (DS meldete ehrlich einen Übertragungsfehler, kein falscher
  Erfolg). **Offen war:** Paket-Update mit Guard.
- **TWAIN→WIA mit Paket 0.1.0.41 (Mutex-only-Guard), 2026-12-14:
  FEHLGESCHLAGEN.** `.41` um 21:08 installiert (`oem43.inf`,
  DLL-Hash == Paket). Laufender TWAIN-Scan (600 dpi, 120×120 mm) +
  WIA-Parallelstart: WIA-Protokoll zeigt 21:09:23
  `drvAcquireItemData` → `RealBackend.initialize` (INQUIRY über
  `ensureReady`) — der `Global\`-Mutex-Guard blockierte nicht
  (Ursache s. Mechanismus: Namespace/Privileg zwischen
  Benutzer-Session und SYSTEM-Dienst). TWAIN brach bei
  18.998.364/24.247.800 B (~78 %) mit BulkRead-Timeout ehrlich ab;
  kein falscher Erfolg. **Fix:** Zwei-Ebenen-Sperre (s. o.),
  Regressionstest `testScannerLock` grün; Pakete TWAIN-`.ds` +
  WIA `.42` gebaut/gestagt und am 2026-12-14 installiert
  (TWAIN-`.ds` ebenso, UAC Exit 0, `validate-twain.ps1` OK).
  **Konkurrenztest mit Fix bestanden, beide Richtungen:**
  TWAIN-Langscan (600 dpi, 120×120 mm) + WIA-Start → WIA
  `file=busy` ohne INQUIRY (`RealBackend.Mutex`-Warnung 21:53:15),
  TWAIN vollständig (24.111.672 B); WIA-Langscan + TWAIN-Start →
  TWAIN `file=busy` ohne `ensureReady`/INQUIRY (21:54:00, Exit 4,
  kein Bild), WIA vollständig (24.100.390 B, `RealBackend.scan ok`).
- Simulierte Backends sind vom Mutex unberührt (Tests bleiben
  parallelisierbar und deterministisch).
