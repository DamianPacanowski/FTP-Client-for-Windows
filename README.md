# FTP / FTPS Client for Windows

**Current version: 1.0.2**

A lightweight, open-source, native Windows desktop FTP and FTPS client written in C++ using the Win32 API.

Designed to provide a simple and efficient file management experience without additional GUI frameworks or third-party DLLs. FTP operations are performed using the Windows `curl.exe` utility.

## Features

### Connection Management

- Standard FTP support.
- Explicit and Implicit FTPS (SSL/TLS) support.
- Multiple connection profiles.
- Automatic memory of the last local working directory for each connection profile.
- Automatic restoration of the remembered local directory upon connection.

### File Management

- Dual-pane file manager for local and remote directories.
- Dynamically resizable application window and file panels.
- File uploads and downloads.
- Local file opening using default Windows applications.
- Local file and directory creation.
- Remote directory creation.
- Local and remote file deletion.
- Context menus and keyboard shortcuts.
- Automatic directory refresh after file operations.
- Operation and error log.

### Dynamic Multilingual System

- Automatic detection of the Windows display language.
- English fallback for unsupported languages.
- Manual language selection.
- Persistent user language preferences.
- External, editable UTF-8 language files.
- Automatic embedding of all available language files during compilation.
- Automatic restoration of missing language files.
- Version-based language file updates.
- Support for regional language identifiers.
- New translations can be added without modifying the C++ source code.

### Standalone Installer

- Single executable installer.
- Installation without administrator privileges.
- Automatic application directory creation.
- Automatic desktop shortcut creation.
- Application version detection and comparison.
- Upgrade and reinstallation support.
- Downgrade support with confirmation and warning.
- Preservation of existing connection profiles and settings.
- Independent dynamic multilingual system.
- Automatic Windows display language detection.

### Version Management

- Shared version configuration for the client and installer.
- Embedded Windows executable version information.
- Independent language file versioning.
- Automatic synchronization of embedded and external language resources.

## Download and Installation

1. Open the **Releases** section of this repository.
2. Download the latest `FTP_Setup.exe`.
3. Run the installer and confirm the installation.
4. Launch FTP Client using the desktop shortcut.

The application automatically creates and manages its language files and configuration files.

Existing installations can be updated by running a newer installer.

## System Requirements

- Windows 10 or Windows 11 with `curl.exe` available.
- No additional GUI frameworks required.
- No separately distributed third-party DLLs required.
- No administrator privileges required for the default installation.

## Building from Source

### FTP Client

1. Clone or download this repository.
2. Open `FTP.cbp` in Code::Blocks.
3. Select the **Release** build target.
4. Select **Build → Rebuild**.

The compiled application will be available at:

`bin/Release/FTP.exe`

### Installer

1. Build the FTP Client first.
2. Open `Installer/FTP_Setup.cbp` in Code::Blocks.
3. Select the **Release** build target.
4. Select **Build → Rebuild**.

The installer automatically embeds the compiled FTP Client, available installer translations and shared version information.

The compiled installer will be available at:

`Installer/bin/Release/FTP_Setup.exe`

## Available Languages

| Language | Client | Installer |
|---|---|---|
| English | Yes | Yes |
| Polish | Yes | Yes |

## Community Translations

The project supports dynamic multilingual resources.

Anyone can contribute a new translation without modifying the C++ source code.

Client translations are located in:

`languages/`

Installer translations are located in:

`Installer/languages/`

To create a new translation, copy an existing `.lang` file, translate its values, preserve all required keys and use the appropriate language identifier as the filename.

All available language files are automatically embedded during a project rebuild.

## Security

FTPS supports encrypted communication and server certificate verification.

Connection profiles currently use basic password obfuscation rather than secure credential encryption. Standard FTP does not encrypt transmitted credentials or data.

## Development

This is an actively developed open-source project.

Contributions are welcome, including:

- New features.
- Bug fixes.
- Performance improvements.
- Security improvements.
- Interface improvements.
- New translations.

Please use the GitHub Issues and Pull Requests sections to contribute.

## Release History

### Version 1.0.2
- Dynamic multilingual system for both the client and installer.
- Automatic Windows display language detection.
- Automatic embedding of available translations.
- Application upgrade, reinstallation and downgrade support.
- Successful upgrade from version 1.0.1 to 1.0.2 verified.

### Version 1.0.1
- Automatic local working directory memory for individual connection profiles.
- Backward compatibility with existing connection profiles.

### Version 1.0.0
- Initial stable application version.
- FTP and FTPS support.
- Dynamic graphical interface.
- Connection profiles.
- Multilingual resources.
- Application and language file version management.
- Standalone installer.

1. Enter your **Host**, **Port**, **Protocol** (`FTP` or `FTPS`), **Login**, and **Password** (or select a saved profile).
2. *(Optional)* Click **Zapisz profil** to store the credentials locally in `profiles.ini`.
3. Click **Polacz** to connect to the server.
4. Double-click folders to navigate, select files to transfer using **Wyslij >>** or **<< Pobierz**, or right-click inside either pane for
5. additional file operations.

### Development & AI Collaboration

This project is developed by Damian Pacanowski in collaboration with ChatGPT (OpenAI).

Human-directed development combined with AI-assisted programming, architectural design, code analysis, debugging, testing, and performance optimization.
