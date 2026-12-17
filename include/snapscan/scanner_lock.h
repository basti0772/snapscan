#pragma once

// Prozessuebergreifende Scanner-Sperre (Etappe 7, docs/device_locking.md).
// Gemeinsame Implementierung fuer WIA-RealBackend (SYSTEM-Dienst) und
// TWAIN-RealBackend (App-Prozess, 32/64 Bit). Haelt ein Scan die Sperre,
// meldet ein zweiter eigener Scan ehrlich "Busy", statt parallel aufs
// USB-Geraet zuzugreifen (usbscan.sys laesst einen zweiten Oeffner zu).
//
// Warum zwei Ebenen? Der benannte Mutex allein ("Global\...") trug
// live nicht (Befund 2026-12-14, Paket .41): Seine Erzeugung haengt an
// SeCreateGlobalPrivilege/Token und Session-Namespaces. Der interaktive
// Benutzerprozess (TWAIN-App) und der SYSTEM-Dienst (stisvc, Session 0)
// sahen nicht sicher dieselbe Mutex-Instanz; der WIA-Start lief trotz
// Guard in ensureReady/INQUIRY und zerstoerte einen TWAIN-Transfer.
// Die Dateisperre (LockFileEx auf %ProgramData%\...\scanner.lock) ist
// dagegen session- und privilegienunabhaengig. Die Sperre haelt beide
// erfolgreich erworbenen Ebenen fuer die Dauer des Scans; "busy", wenn
// irgendeine Ebene von einem anderen Prozess/einer anderen Instanz
// gehalten wird. Eine Ebene, die nicht erzeugt/geoeffnet werden kann,
// wird uebersprungen (describe() macht das sichtbar); mindestens eine
// gemeinsame Ebene muss auf beiden Seiten greifen.
//
// Alle Versuche sind nicht-blockierend (Timeout 0). Ein abgestuerzter
// Prozess gibt beide Ebenen automatisch frei (Dateisperre faellt mit
// dem Handle; WAIT_ABANDONED zaehlt beim Mutex als erworben).

#include <windows.h>

#include <string>

namespace snapscan {

class ScannerLockGuard {
public:
    ScannerLockGuard();
    ~ScannerLockGuard();

    ScannerLockGuard(const ScannerLockGuard&) = delete;
    ScannerLockGuard& operator=(const ScannerLockGuard&) = delete;

    // true: eine andere eigene Komponente scannt gerade (ehrlich Busy melden).
    [[nodiscard]] bool busy() const { return fileBusy_ || mutexBusy_; }

    // true: keine Ebene erworben und keine belegt (Sperre nicht verfuegbar,
    // z. B. ProgramData nicht schreibbar und kein Mutex erzeugbar). Der
    // Aufrufer darf dann nur mit der USB-Exklusivitaet als Rueckfallebene
    // weitermachen und sollte das protokollieren.
    [[nodiscard]] bool unavailable() const {
        return !busy() && !fileLocked_ && !mutexLocked_;
    }

    // Diagnose fuer Logs/Tests, z. B.:
    // "file=locked mutex=global-locked" / "file=busy mutex=skipped" /
    // "file=unavailable(5) mutex=local-locked".
    [[nodiscard]] std::string describe() const;

private:
    void acquireFile();
    void acquireMutex();
    void releaseFile();
    void releaseMutex();

    HANDLE fileHandle_ = nullptr;
    bool fileLocked_ = false;
    bool fileBusy_ = false;
    DWORD fileError_ = 0;

    HANDLE mutexHandle_ = nullptr;
    bool mutexLocked_ = false;
    bool mutexBusy_ = false;
    bool mutexGlobal_ = false;
    bool mutexSkipped_ = false;
    DWORD mutexError_ = 0;
};

} // namespace snapscan
