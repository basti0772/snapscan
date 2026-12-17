#include "snapscan/scanner_lock.h"

#include <Aclapi.h>

#include <vector>

namespace snapscan {
namespace {

std::wstring lockFileDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = ::GetEnvironmentVariableW(L"ProgramData", buffer, MAX_PATH);
    std::wstring root = (length > 0 && length < MAX_PATH) ? buffer : L"C:\\ProgramData";
    return root + L"\\SnapScan-Windows";
}

// SID fuer wohlbekannte Gruppen (Users/System/Administratoren).
bool wellKnownSid(WELL_KNOWN_SID_TYPE type, std::vector<BYTE>& buffer, PSID& sid) {
    DWORD size = 0;
    if (::CreateWellKnownSid(type, nullptr, nullptr, &size) == FALSE && size == 0) {
        return false;
    }
    buffer.assign(size, 0);
    if (::CreateWellKnownSid(type, nullptr, buffer.data(), &size) == FALSE) {
        return false;
    }
    sid = buffer.data();
    return true;
}

} // namespace

ScannerLockGuard::ScannerLockGuard() {
    acquireFile();
    if (fileBusy_) {
        mutexSkipped_ = true;
        return; // busy: Mutex gar nicht erst versuchen, nichts halten
    }
    acquireMutex();
    if (mutexBusy_) {
        releaseFile(); // Teilerwerb zurueckgeben (kein Halten auf Vorrat)
    }
}

ScannerLockGuard::~ScannerLockGuard() {
    releaseFile();
    releaseMutex();
}

std::string ScannerLockGuard::describe() const {
    std::string text = "file=";
    if (fileLocked_) {
        text += "locked";
    } else if (fileBusy_) {
        text += "busy";
    } else {
        text += "unavailable(" + std::to_string(fileError_) + ")";
    }
    text += " mutex=";
    if (mutexLocked_) {
        text += mutexGlobal_ ? "global-locked" : "local-locked";
    } else if (mutexBusy_) {
        text += mutexGlobal_ ? "global-busy" : "local-busy";
    } else if (mutexSkipped_) {
        text += "skipped";
    } else {
        text += "unavailable(" + std::to_string(mutexError_) + ")";
    }
    return text;
}

void ScannerLockGuard::acquireFile() {
    const std::wstring directory = lockFileDirectory();
    const std::wstring path = directory + L"\\scanner.lock";
    // Verzeichnis bei Bedarf anlegen (Fehler ignorieren: CreateFile entscheidet).
    ::CreateDirectoryW(directory.c_str(), nullptr);

    // Explizite ACL, damit der Ersteller (ggf. SYSTEM-Dienst) der
    // Gegenseite (interaktiver Benutzer / umgekehrt) den Zugriff
    // nicht versperrt: SYSTEM/Administratoren voll, Benutzer RW
    // (RW genuegt fuer LockFileEx und macht die Datei zur Sperre).
    std::vector<BYTE> usersSid, systemSid, adminsSid;
    PSID users = nullptr;
    PSID system = nullptr;
    PSID admins = nullptr;
    PACL acl = nullptr;
    SECURITY_DESCRIPTOR descriptor;
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), nullptr, FALSE};
    bool useDescriptor = false;
    if (wellKnownSid(WinBuiltinUsersSid, usersSid, users) &&
        wellKnownSid(WinLocalSystemSid, systemSid, system) &&
        wellKnownSid(WinBuiltinAdministratorsSid, adminsSid, admins)) {
        EXPLICIT_ACCESSW entries[3] = {};
        entries[0].grfAccessPermissions = GENERIC_READ | GENERIC_WRITE;
        entries[0].grfAccessMode = SET_ACCESS;
        entries[0].grfInheritance = NO_INHERITANCE;
        entries[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        entries[0].Trustee.TrusteeType = TRUSTEE_IS_GROUP;
        entries[0].Trustee.ptstrName = reinterpret_cast<LPWSTR>(users);
        entries[1].grfAccessPermissions = GENERIC_ALL;
        entries[1].grfAccessMode = SET_ACCESS;
        entries[1].grfInheritance = NO_INHERITANCE;
        entries[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        entries[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        entries[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(system);
        entries[2].grfAccessPermissions = GENERIC_ALL;
        entries[2].grfAccessMode = SET_ACCESS;
        entries[2].grfInheritance = NO_INHERITANCE;
        entries[2].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        entries[2].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        entries[2].Trustee.ptstrName = reinterpret_cast<LPWSTR>(admins);
        if (::SetEntriesInAclW(3, entries, nullptr, &acl) == ERROR_SUCCESS &&
            ::InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) != FALSE &&
            ::SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE) != FALSE) {
            attributes.lpSecurityDescriptor = &descriptor;
            useDescriptor = true;
        }
    }

    HANDLE handle = useDescriptor
        ? ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)
        : ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD error = ::GetLastError();
    if ((handle == nullptr || handle == INVALID_HANDLE_VALUE) && useDescriptor &&
        error == ERROR_ACCESS_DENIED) {
        // Bestehende Datei mit restriktiver ACL: ohne explizite SD erneut versuchen.
        handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        error = ::GetLastError();
    }
    if (acl != nullptr) {
        ::LocalFree(acl);
    }
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
        fileError_ = error;
        return;
    }

    OVERLAPPED overlapped{};
    const BOOL locked = ::LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
                                     0, 1, 0, &overlapped);
    if (locked == FALSE) {
        fileError_ = ::GetLastError();
        fileBusy_ = fileError_ == ERROR_LOCK_VIOLATION;
        ::CloseHandle(handle);
        return;
    }
    fileHandle_ = handle;
    fileLocked_ = true;
}

void ScannerLockGuard::acquireMutex() {
    HANDLE handle = ::CreateMutexW(nullptr, FALSE, L"Global\\SnapScanWindowsScannerMutex");
    mutexGlobal_ = handle != nullptr;
    if (handle == nullptr) {
        // Kein Global-Zugriff (Privileg/Token): Local als Teilschutz
        // (gleiche Session); die Dateisperre traegt sessionuebergreifend.
        handle = ::CreateMutexW(nullptr, FALSE, L"Local\\SnapScanWindowsScannerMutex");
        mutexGlobal_ = false;
    }
    if (handle == nullptr) {
        mutexError_ = ::GetLastError();
        return;
    }
    const DWORD wait = ::WaitForSingleObject(handle, 0);
    if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
        mutexHandle_ = handle;
        mutexLocked_ = true;
    } else if (wait == WAIT_TIMEOUT) {
        mutexBusy_ = true;
        ::CloseHandle(handle);
    } else {
        mutexError_ = ::GetLastError();
        ::CloseHandle(handle);
    }
}

void ScannerLockGuard::releaseFile() {
    if (fileHandle_ != nullptr) {
        if (fileLocked_) {
            OVERLAPPED overlapped{};
            ::UnlockFileEx(fileHandle_, 0, 1, 0, &overlapped);
            fileLocked_ = false;
        }
        ::CloseHandle(fileHandle_);
        fileHandle_ = nullptr;
    }
}

void ScannerLockGuard::releaseMutex() {
    if (mutexHandle_ != nullptr) {
        if (mutexLocked_) {
            ::ReleaseMutex(mutexHandle_);
            mutexLocked_ = false;
        }
        ::CloseHandle(mutexHandle_);
        mutexHandle_ = nullptr;
    }
}

} // namespace snapscan
