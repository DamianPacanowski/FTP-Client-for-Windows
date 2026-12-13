# FTP Client for Windows

![Version](https://img.shields.io/badge/version-1.0.45-blue)
![Platform](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011-blue)
![Language](https://img.shields.io/badge/language-C%2B%2B17-orange)
![Protocols](https://img.shields.io/badge/protocols-FTP%20%7C%20FTPS%20%7C%20SFTP-green)

A lightweight, native Windows desktop file transfer client written in C++ using the Win32 API.

Designed with a focus on performance, modular architecture, minimal dependencies, precise diagnostics and efficient file management.

**Current version: 1.0.45**

## Supported Protocols

| Protocol | Default port | Security |
|---|---:|---|
| FTP | 21 | Unencrypted |
| Explicit FTPS | 21 | SSL/TLS |
| Implicit FTPS | 990 | SSL/TLS |
| SFTP | 22 | SSH |

SFTP support was introduced in version 1.0.45.

## Features

### Connection Management

- FTP, FTPS and SFTP connections.
- Multiple connection profiles.
- Automatic restoration of the last local working directory for each profile.
- Passive FTP data connections with EPSV/PASV fallback.
- Automatic detection of SFTP-capable curl installations.
- SSH password and private key authentication.
- SHA-256 SSH host key verification.

### File Management

- Dual-pane local and remote file manager.
- Dynamically resizable application window and panels.
- Multiple file and directory selection.
- Recursive file and directory uploads.
- Recursive file and directory downloads.
- Local and remote file and directory deletion.
- Local file and directory creation.
- Remote directory creation.
- File overwrite confirmation.
- Local file opening using default Windows applications.
- Remote CHMOD permission management.
- FTP permission metadata preservation using NTFS alternate data streams.
- Context menus and keyboard shortcuts.
- Progress monitoring and operation cancellation.

### Performance

- Single initial remote listing phase for Upload, Download and Delete.
- In-memory directory snapshots.
- In-memory updates following acknowledged server modifications.
- Grouped transfer operations.
- Grouped directory listing requests.
- Reduced redundant network communication.
- Separation of directory listing, comparison, transfer and finalization stages.

## Performance Benchmark

Comparison between versions 1.0.38 and 1.0.44 using the same test scenario containing 35 files, 14 directories and 407,129 bytes.

| Operation | v1.0.38 | v1.0.44 | Time reduction |
|---|---:|---:|---:|
| Upload | 151.041650 s | 57.968424 s | 61.62% |
| Download | 22.888434 s | 21.672334 s | 5.31% |
| Delete | 45.936307 s | 27.569665 s | 39.98% |
| **Total** | **219.866391 s** | **107.210423 s** | **51.24%** |

The optimization reduced the combined operation time by more than half.

Version 1.0.45 retains the optimized operation execution trees introduced in version 1.0.44.

These results represent a specific benchmark scenario. Actual performance depends on network latency, server configuration, file sizes and directory structure.

## Diagnostics and Measurements

- Centralized diagnostic logging.
- Function execution tracing.
- Execution tree reconstruction using unique function and parent identifiers.
- ENTER, EXIT and DATA diagnostic records.
- Microsecond-resolution timing.
- Transfer speed measurements in Mb/s.
- Deletion speed measurements in B/s.
- Separate listing, transfer and server mutation measurements.
- Confirmed transfer progress and interval statistics.
- Detailed curl timing diagnostics where supported.
- Full diagnostic log export to UTF-8 text files.

## Software Architecture

The project uses a modular architecture with clearly separated responsibilities.

| Module | Responsibility |
|---|---|
| AppState | Application and session state |
| OperationModule | Operation coordination and execution trees |
| Connection | Server connection management |
| CurlModule | Protocol communication and process execution |
| Listing | Directory listing and snapshot management |
| Security | Authentication and permission management |
| UploadModule | Upload mechanisms |
| DownloadModule | Download mechanisms |
| DeleteModule | Deletion mechanisms |
| CompareModule | File and directory comparisons |
| CommitModule | Local file finalization |
| Measurement | Operation and transfer measurements |
| RateModel | Performance calculations |
| Settings | Configuration, profiles and languages |
| Interface | Native Windows user interface |
| Display | Data presentation |

The same operation execution trees are shared across supported protocols.

## Multilingual System

The client includes a dynamic multilingual resource system.

- Automatic Windows display language detection.
- English fallback.
- Manual language selection.
- Persistent language preferences.
- External editable UTF-8 language files.
- Embedded language resources.
- Automatic restoration of missing language files.
- Version-based language updates.
- Regional language identifiers.
- Translation support without C++ source modifications.

### Available Languages

| Language | Client | Installer |
|---|---|---|
| English | Yes | Yes |
| Polish | Yes | Yes |

## Download and Installation

Download the latest available installer from the [Releases](https://github.com/DamianPacanowski/FTP-Client-for-Windows/releases) section.

1. Download `FTP_Setup.exe`.
2. Run the installer.
3. Confirm the installation.
4. Launch FTP Client using the desktop shortcut.

The standalone installer supports:

- Installation without administrator privileges.
- Automatic application directory creation.
- Desktop shortcut creation.
- Application version detection.
- Upgrades and reinstallations.
- Downgrades with confirmation and warning.
- Preservation of existing connection profiles and settings.
- Independent multilingual resources.

## System Requirements

- Windows 10 or Windows 11.
- A compatible `curl.exe` installation.
- No additional GUI frameworks.
- No separately distributed GUI runtime required.
- NTFS for local CHMOD metadata storage.

FTP and FTPS use the Windows curl utility.

SFTP requires curl 7.80 or newer with a compatible SSH backend and SHA-256 host key verification support.

An additional curl build may be required for SFTP connections.

Official curl builds for Windows are available at [curl.se/windows](https://curl.se/windows/).

## Connecting to an SFTP Server

1. Select **SFTP (SSH)** as the connection protocol.
2. Enter the server hostname, port and username.
3. Enter the account password or private key passphrase.
4. Click Connect.
5. Select a trusted SFTP-capable curl executable if requested.
6. Enter the trusted SHA-256 server host key fingerprint.
7. Select password or private key authentication.

Obtain the server fingerprint independently from your server administrator.

The SFTP session starts at the server-visible root directory. Access depends on the server configuration and account permissions.

SFTP is a file transfer protocol over SSH, not an interactive SSH terminal.

## Building from Source

### Requirements

- Code::Blocks.
- MinGW / GNU GCC toolchain.
- C++17 support for the client.
- Windows resource compiler.

### Building the Client

1. Clone or download this repository.
2. Open `FTP.cbp` in Code::Blocks.
3. Select the Release build target.
4. Select Build → Rebuild.

Output:

`bin/Release/FTP.exe`

When adding or modifying embedded translations, run `generate_languages.cmd` before rebuilding the client.

### Building the Installer

1. Build the client using the Release target.
2. Open `Installer/FTP_Setup.cbp`.
3. Select the Release build target.
4. Select Build → Rebuild.

Output:

`Installer/bin/Release/FTP_Setup.exe`

The installer embeds the compiled client, language resources and shared application version information.

### Version Management

The client and installer share version information defined in `ftp_version.h`.

Language resources have independent version and compatibility information.

## Security

- FTP transmits credentials and data without encryption.
- FTPS supports encrypted communication and TLS certificate verification.
- SFTP uses encrypted SSH communication and SHA-256 host key verification.
- SFTP passwords, private key passphrases, key paths and host fingerprints are not persisted in connection profiles.
- Stored FTP/FTPS passwords use reversible obfuscation, not secure credential encryption.
- Authentication arguments passed to curl may be visible to local processes with sufficient permissions.

Never publish connection profiles, passwords, private keys or sensitive diagnostic logs.

## Testing

The `tests/` directory contains portable automated tests covering:

- Transfer calculations and measurements.
- Download and upload pipelines.
- Directory snapshot management.
- Deletion coordination.
- Application lifecycle.
- Language initialization.
- Diagnostic logging.
- FTP, FTPS and SFTP protocol integration.

Version 1.0.45 development verification included 15,744 portable test checks and local protocol integration tests.

**SFTP testing status:** local protocol tests passed. Native Windows integration and production server compatibility testing remain pending.

## Community Translations

New translations can be contributed using the existing UTF-8 language files.

Client translations:

`languages/`

Installer translations:

`Installer/languages/`

Copy an existing language file, translate its values, preserve all required keys and placeholders, and use the appropriate language identifier as the filename.

## Development & AI Collaboration

This project is developed by **Damian Pacanowski** in collaboration with **ChatGPT (OpenAI)**.

The development process combines human-directed architectural decisions with AI-assisted programming, code analysis, debugging, testing and performance optimization.

Development methodology:

**Analysis → Direction → Implementation → Measurement → Verification**

## Contributions

Feedback, bug reports, performance improvements and translations are welcome.

Please use the GitHub Issues and Pull Requests sections.

## Release History

### Version 1.0.45

- Added SFTP support.
- Added SSH authentication and host key verification.
- Extended protocol communication and diagnostics.
- Retained the optimized operation execution trees.

### Version 1.0.44

- Eliminated repeated remote directory listings during recursive deletion.
- Updated the remote file panel directly from the operation snapshot.

### Version 1.0.43

- Eliminated repeated remote directory listings during uploads.
- Introduced in-memory updates of remote directory contents.

### Versions 1.0.3–1.0.42

- Modular architecture development.
- Recursive file operations.
- Transfer optimization.
- CHMOD metadata handling.
- Detailed execution tracing.
- Diagnostic log export.
- High-resolution performance measurements.

### Versions 1.0.0–1.0.2

- Initial native Windows FTP and FTPS client.
- Connection profiles.
- Dynamic multilingual system.
- Standalone installer and application updates.

For available public releases, see the [GitHub Releases](https://github.com/DamianPacanowski/FTP-Client-for-Windows/releases) page.
