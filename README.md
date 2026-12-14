# FTP / FTPS / SFTP Client for Windows

**Current version: 1.0.50**

A native Windows desktop file transfer client written in C++17 using the Win32 API, GDI and GDI+. It uses `curl.exe` for file transfers and does not require Qt or another external GUI framework.

## Features

- FTP, FTPS (TLS) and SFTP (SSH).
- Dual-pane local and remote file management, uploads, downloads and recursive directory operations.
- Connection profiles, remembered local directories, context menus and keyboard shortcuts.
- Remote CHMOD management and permission metadata synchronization for supported filesystems and servers.
- Metal and Native interface themes, selectable without restarting the application. Metal is the default for new settings.
- Integrated metallic title bar with application icon, version, theme and language selectors, and window controls.
- Matching vertical and horizontal Metal scrollbars in the local and remote file lists and operation console, retaining native scrolling behavior.
- Responsive main window while waiting for a connection attempt, including server timeouts.
- Switchable diagnostics: a minimalist operation log by default, detailed function tracing and protocol diagnostics when enabled.
- Transfer measurements, operation summaries and full log export.
- English and Polish language resources, automatic language detection and persistent language preferences.
- Standalone Windows installer with upgrade and reinstallation support.

## Download and installation

Download the available `FTP_Setup.exe` from [Releases](https://github.com/DamianPacanowski/FTP-Client-for-Windows/releases), then run the installer. Close the client before updating. The installer preserves existing connection profiles, settings and language files; the client may update its language resources on startup.

## Requirements

- Windows 10 or Windows 11 with `curl.exe` available.
- SFTP requires a trusted curl build with SSH/SFTP support, version 7.80 or newer. The client can select an alternative executable if the Windows curl does not support SFTP. Obtain a suitable build from [curl for Windows](https://curl.se/windows/); do not replace the system executable.
- For building: Code::Blocks with MinGW/GNU GCC and C++17 support. GDI+ is a Windows component, not a separately installed GUI framework.

## Building from source

### Client

1. Clone or extract this repository.
2. Open `FTP.cbp` in Code::Blocks and select **Release**.
3. Run **Build → Rebuild**.

Output: `bin/Release/FTP.exe`.

The project includes `ui/Theme.cpp` for both Debug and Release, with `gdiplus` already configured. No manual additions to the linker configuration are needed. The client resource script embeds `FTP.manifest`, which declares Windows compatibility for layered child windows used by the Metal scrollbars.

### Installer

1. Build the client in Release first.
2. Open `Installer/FTP_Setup.cbp` and select **Release**.
3. Run **Build → Rebuild**.

Output: `Installer/bin/Release/FTP_Setup.exe`.

The installer embeds the compiled client and uses the shared `ftp_version.h` for its version information. When preparing a release, rebuild the installer after rebuilding the client.

## Architecture

| Directory | Responsibility |
|---|---|
| `core/` | Connection, curl transport, listing, comparison, security, settings, measurements and operation coordination |
| `operations/` | Upload, download and delete mechanisms |
| `ui/` | Native controls, display and theme rendering |
| `languages/` | Client language resources |
| `Installer/` | Independent installer project and its language resources |
| `tests/` | Portable C++ tests, adapter tests and local protocol fixtures |

Recursive operations obtain the required remote directory snapshot before mutation and use confirmed results to update the in-memory view. This is not a transactional server snapshot; concurrent external changes may invalidate the information. CHMOD comparison uses the collected metadata, and network commands are executed separately.

## Diagnostics and performance

The **Diagnostics** checkbox is off by default. In this mode, the console retains operation starts, preparation, final measurements, summaries and errors without detailed per-file and per-command traces. Enable Diagnostics for detailed analysis and export the log from the console context menu. The choice is saved in `settings.ini`.

During development, a real FTPS test of 35 files and 14 directories (407,129 bytes) measured the following complete download/delete/upload cycle:

| Version | Total time |
|---|---:|
| 1.0.38 | 219.866391 s |
| 1.0.47 (Diagnostics OFF) | 91.307682 s |

This represents a 58.47% reduction for these observed runs, not a guaranteed speedup. Network conditions differ between runs. This benchmark predates the visual and connection-interface changes in 1.0.48–1.0.50; it is not a new benchmark of 1.0.50.

## Languages

Client and installer include English and Polish. The client supports editable UTF-8 `.lang` files and versioned embedded resources. To add a translation, copy an existing language file, preserve its keys and placeholders, and translate its values. Run the corresponding `generate_languages.cmd` to regenerate the language resource list before rebuilding; the installer project also runs its generator before compilation.

## Security notes

- Standard FTP does not encrypt credentials or file contents. Prefer FTPS or SFTP.
- FTPS uses curl's TLS verification. SFTP requires a trusted SHA-256 host-key fingerprint obtained independently from the server administrator.
- SFTP supports password and private-key authentication; the password field is the passphrase in private-key mode. Supported key formats depend on the curl SSH backend.
- Stored FTP/FTPS profile passwords use reversible hexadecimal encoding, not secure credential encryption. SFTP passwords are not stored in profiles.
- Diagnostic logs can include server addresses, file paths and operational metadata. Review them before sharing publicly.
- SFTP has been exercised in local protocol tests during development; validation on the intended production hosting server remains pending.

## Release history

### 1.0.50
- Kept the main window responsive while waiting for curl during connection attempts, including timeouts.
- Prevented re-entrant connection commands and restored controls after the connection attempt finishes.
- Preserved Metal panel colors during connection attempts and corrected native frame repainting.
- Introduced Metal scrollbars in the local file list, remote file list and operation console, using independent layered child windows to avoid native hover repainting.
- Preserved native scrolling behavior and the Native theme.
- Added the Windows compatibility manifest and connection UI / scrollbar regression tests.
- Left connection validation, timeout values, AUTO/PASV fallback and transfer logic unchanged. Closing the window during a connection attempt is deferred until that attempt finishes; it does not cancel the attempt.

### 1.0.49
- Integrated Metal title bar with logo and version on the left, theme and language selectors and window controls on the right.
- Refined frame, logo size and buffered rendering of window buttons.
- Preserved the native Windows title bar in Native mode.

### 1.0.48
- Introduced Metal and Native interface themes and saved theme selection.
- Added GDI+ rendering and the Theme module.

### 1.0.47
- Added persistent Diagnostics ON/OFF selection.
- Reduced console output in OFF mode and unified operation summaries.
- Preserved detailed logs and console export in ON mode.

### 1.0.46
- Moved CHMOD comparison into CompareModule and grouped remote permission commands.

### 1.0.45
- Added SFTP support, SSH host-key verification and support for a separate SFTP-capable curl executable.
- Retained common upload, download and delete operation trees.

### 1.0.2
- Dynamic multilingual system for the client and installer.
- Upgrade, reinstallation and downgrade support.

### 1.0.1
- Remembered local directory for individual connection profiles.

### 1.0.0
- Initial stable FTP/FTPS client and standalone installer.

### Development & AI Collaboration

This project is developed by Damian Pacanowski in collaboration with ChatGPT (OpenAI).

Human-directed development combined with AI-assisted programming, architectural design, code analysis, debugging, testing, and performance optimization.
