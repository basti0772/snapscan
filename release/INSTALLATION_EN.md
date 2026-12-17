# SnapScan-Windows 0.1.0-alpha.1 - Installation Guide (English)

## Overview

Developer version of SnapScan-Windows for the Epson Perfection 2480 Photo.
**Unsigned test build.**

## Epson firmware

Setup searches locally. In step 7, select **Download from Epson** and read the [Epson terms](https://epson.com/SoftwareLicenseAgreement). After consent, Setup downloads epson12204.exe and verifies its SHA-256. Windows tar extracts ModUsd.cab and Esfw41.bin without executing the package. Complete installation with firmware management selected.

The October 2004 revision (64,000 bytes, SHA-256 `fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9`) has not been hardware tested. The April 2004 revision remains supported. Neither file is bundled.

## Requirements

- Windows 11 x64 (installer checks Windows 10 1809+/Windows 11 x64; ARM64/32-bit
  are rejected)
- Administrator rights **only** for selected installation steps (UAC)
- Epson Perfection 2480 Photo (USB `VID_04B8&PID_0121`)
- Original firmware `esfw41.bin` (not included - see `docs/firmware.md`);
  validation: filename `esfw41.bin`, 64000 bytes, SHA-256
  `983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01`

## Packages and checksums

- `SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe` - graphical installer
  with appended payload
- `SnapScan-Windows-0.1.0-alpha.1-Portable.zip` - extracted payload + setup
- `SnapScan-Windows-0.1.0-alpha.1-WIA-UNSIGNED.zip`, `-TWAIN-x86.zip`,
  `-TWAIN-x64.zip` - individual components
- `SHA256SUMS.txt` - checksums for integrity verification only; **not a digital
  signature**.

## Graphical installer

`SnapScan-Windows-0.1.0-alpha.1-Setup-UNSIGNED.exe` starts a native Win32
wizard (German/English, 10 steps, `asInvoker` manifest):

1. Welcome/overview, 2. license/alpha notice (confirmation required),
   3. system and scanner check (read-only), 4. component selection,
   5. consent to USB binding change (if selected), 6. review/summary,
   7. firmware setup (optional), 8. installation/result, 9. system check
   report, 10. finish/uninstall.

Selectable components (7): WIA driver package (x64, unsigned), TWAIN 32-bit,
TWAIN 64-bit, USB driver integration (requires WIA and consent on step 5),
diagnostic tools, firmware management, documentation. Each component reports
its own status; if WIA installation fails (expected without a signature on
unmodified Windows 11), the installer does **not** report overall success. The
installer changes **no** security/signature/test-mode/certificate settings and
creates no certificates. Administrative actions run exclusively through
explicitly UAC-elevated script launches.

CLI modes (without GUI):

```powershell
Setup-UNSIGNED.exe --version
Setup-UNSIGNED.exe --help
Setup-UNSIGNED.exe --validate-payload [--payload <directory>] [--report <file>]
```

## Scripts (PowerShell, dry-run without administrator)

The payload (portable ZIP or extracted setup payload) contains under `scripts\`:
`install-snapscan.ps1`, `uninstall-snapscan.ps1`, `update-snapscan.ps1`,
`diagnose-snapscan.ps1`, `status-snapscan.ps1`, `recover-driver.ps1`, plus
`snapscan-common.ps1` and the existing `install-twain.ps1`/`uninstall-twain.ps1`
and `driver\*.ps1`.

- Dry-run without changes: `powershell -File scripts\install-snapscan.ps1 -DryRun`
- Real installation only with administrator rights **and** `-ConfirmInstall`
  (and USB binding consent: `-ConfirmUsbBinding`).
- Result format: `OVERALL|STATUS|DETAIL` and `COMPONENT|NAME|STATUS|DETAIL`;
  logs/results via `-LogPath`/`-ResultPath`.
- Without `-ConfirmInstall`/`-ConfirmUninstall` scripts abort with exit 2.
- `scripts\uninstall-snapscan.ps1` removes only own manifest-tracked files and
  components; foreign files, DSM files and saved scan images are never deleted.
  Firmware, configuration, diagnostic logs and calibration data are kept on
  request (prompts or `-Keep*`).

### TWAIN (usable unsigned)

Prefer the installer or `install-snapscan.ps1` (TWAIN32/TWAIN64 components).
Alternatively standalone:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\install-twain.ps1 -ConfirmInstall
```

### WIA (unsigned)

The WIA driver package is technically complete but **unsigned**. Windows 11
rejects installation on an unmodified system without a valid signature. This
is an expected, honestly reported failure; the installer does not bypass it.
Documented manual procedure for local development tests: `docs/driver_signing.md`
and `docs/driver_installation.md` - the installer does **not** change these
settings itself.

### USB binding and recovery

Before a binding change the scripts log HWID, instance ID, previous driver and
version, attempt a package backup and prepare recovery. An existing
Hamrick/VueScan binding remains unchanged without explicit consent;
Hamrick/VueScan packages are never removed or modified. Recovery:
`scripts\recover-driver.ps1` (wrapper around `driver\restore-driver.ps1`),
preview with `-DryRun`, real only with administrator rights and
`-ConfirmRestore`.

## Firmware

Original firmware is **not** included. The installer copies a selected file to
`%ProgramData%\SnapScan-Windows\Firmware\` only after successful validation
(name, size, SHA-256). Alternatively copy it there manually (obtain legally via
the Epson original driver installation). Without firmware scanning may fail;
scripts/installer print a clear warning.

## Usage

- **WIA:** Windows Scanner app, NAPS2 (WIA mode)
- **TWAIN:** NAPS2 (TWAIN mode), IrfanView, TWAIN sample apps
- **Diagnostics:** `snapscan-system-check.exe` (read-only; `--report <file>`
  exports a UTF-8 report covering Windows/architecture/scanner/HWID/driver/
  WIA/TWAIN32/64/firmware/runtime/libraries/rights/known issues; `--version`,
  `--help`) or `snapscan-diag.exe --help`.

## Uninstallation

Via the graphical installer (uninstall step) or
`scripts\uninstall-snapscan.ps1 -ConfirmUninstall`. Prompts keep firmware,
configuration, diagnostic logs and calibration data on request; saved scan
images are never deleted.

## License / Lizenz

GPL-2.0-or-later. See LICENSE, THIRD_PARTY_NOTICES.md (O-007).
