#include "Modules.h"

bool lastWindowMaximized = false;

std::vector<FtpProfile> profiles;

int connectedProfileIndex = -1;

// Set only after successful connection.
bool profilesWritable = true;

TCHAR currentLocalPath[MAX_PATH];

std::vector<LanguageFile> languageFiles;

extern const char* const RequiredLanguageKeys[] = {
    "column.date",
    "column.chmod",
    "log.chmod_invalid",
    "log.chmod_local_failed",
    "log.chmod_local_ok",
    "log.chmod_remote_failed",
    "log.chmod_remote_ok",
    "log.chmod_lookup_failed",
    "log.chmod_preserve_failed",
    "log.chmod_synced",
    "log.chmod_refresh_failed",
    "dialog.confirm_local_batch",
    "dialog.confirm_remote_batch",
    "type.unsupported",
    "log.remote_listing_unsafe",
    "column.name",
    "column.size",
    "column.type",
    "curl.error.access",
    "curl.error.connect",
    "curl.error.dns",
    "curl.error.io",
    "curl.error.network",
    "curl.error.not_found",
    "curl.error.other", "curl.error.stage",
    "curl.error.partial",
    "curl.error.timeout",
    "curl.error.tls",
    "curl.error.ssh",
    "default.file",
    "default.folder",
    "default.host",
    "default.port",
    "dialog.confirm_delete",
    "dialog.confirm_local",
    "dialog.confirm_remote",
    "dialog.new_file",
    "dialog.new_file_prompt",
    "dialog.new_folder",
    "dialog.new_folder_prompt",
    "dialog.overwrite",
    "dialog.overwrite_title",
    "dialog.remote_folder",
    "dialog.remote_folder_prompt",
    "edit.copy",
    "edit.cut",
    "edit.delete",
    "edit.paste",
    "edit.select_all",
    "edit.undo",
    "format.local_date",
    "format.remote_date",
    "format.size",
    "language.name",
    "log.already_connected",
    "log.connect_failed",
    "log.connect_first",
    "log.connect_ftp",
    "log.data_mode_auto",
    "log.data_mode_retry",
    "log.data_mode_pasv",
    "log.connect_trace",
    "log.connect_ftps",
    "log.connected",
    "log.create_file_failed",
    "log.curl_failed",
    "log.disconnected",
    "log.download_failed",
    "log.download_folder",
    "log.download_ok",
    "log.downloading",
    "download.progress_title",
    "operation.progress_wait",
    "operation.progress_total",
    "operation.progress_overall",
    "operation.progress_scanning",
    "log.operation_scan_failed",
    "log.operation_tree_changed",
    "operation.progress_speed",
    "operation.progress_speed_interval",
    "operation.progress_speed_average",
    "operation.progress_upload_bytes",
    "operation.progress_bytes",
    "transfer.interval_values",
    "transfer.total_values",
    "log.transfer_interval",
    "log.transfer_total",
    "log.transfer_total_partial",
    "log.transfer_size_unknown",
    "log.transfer_measure_incomplete",
    "log.transfer_size_changed",
    "operation.progress_rate",
    "operation.rate_items_unit",
    "operation.rate_checkpoint",
    "operation.progress_rate_final",
    "operation.progress_delete_interval_empty",
    "operation.progress_delete_interval",
    "operation.progress_confirmed_bytes",
    "operation.progress_confirmed_items",
    "log.delete_confirmed_interval",
    "delete.confirmed_interval_values",
    "log.delete_confirmed_total",
    "log.delete_confirmed_partial",
    "delete.confirmed_total_values",
    "log.delete_rate",
    "delete.rate_values",
    "upload.progress_title",
    "delete.progress_title",
    "operation.stop",
    "operation.progress_stopping",
    "upload.progress_counts",
    "delete.progress_counts",
    "log.preparing",
    "log.operation_stage",
    "log.operation_result",
    "log.sftp_operation_result",
    "log.operation_summary",
    "log.operation_timing",
    "operation.timing_values",
    "log.operation_stopped",
    "log.operation_progress_failed",
    "log.chmod_compare",
    "chmod.compare_before",
    "chmod.compare_after",
    "log.chmod_unchanged",
    "log.listing_batch_fallback",
    "download.progress_counts",
    "download.progress_wait",
    "download.progress_stage",
    "operation.progress_commands",
    "download.progress_canceling",
    "download.overwrite_all",
    "log.download_cancelled",
    "log.download_progress_failed",
    "log.download_summary",
    "log.download_batch_fallback",
    "log.download_cwd_fallback",
    "log.download_timing",
    "download.timing_values",
    "log.invalid_connection",
    "log.invalid_name",
    "log.lang_missing",
    "log.lang_save_failed",
    "log.window_save_failed",
    "log.language_changed",
    "log.local_delete_failed",
    "log.local_deleted",
    "log.local_file_created",
    "log.local_folder_created",
    "log.local_folder_failed",
    "log.move_failed",
    "log.open_failed",
    "log.opened",
    "log.profile_deleted",
    "log.profile_host",
    "log.profile_saved",
    "log.profile_select",
    "log.profile_write_failed",
    "log.profile_local_unavailable",
    "log.ready",
    "log.remote_delete_failed",
    "log.remote_deleted",
    "log.remote_deleting",
    "log.remote_folder_created",
    "log.remote_folder_failed",
    "log.select_download",
    "log.select_local_delete",
    "log.select_remote_delete",
    "log.select_upload",
    "log.temp_failed",
    "log.upload_failed",
    "log.upload_folder",
    "log.upload_ok",
    "log.uploading",
    "menu.delete",
    "menu.new_file",
    "menu.new_folder",
    "menu.open",
    "menu.remote_delete",
    "menu.remote_folder",
    "month.apr",
    "month.aug",
    "month.dec",
    "month.feb",
    "month.jan",
    "month.jul",
    "month.jun",
    "month.mar",
    "month.may",
    "month.nov",
    "month.oct",
    "month.sep",
    "protocol.ftp",
    "protocol.ftps",
    "protocol.sftp",
    "log.connect_sftp",
    "log.sftp_backend",
    "log.sftp_pin_invalid",
    "sftp.backend_title",
    "sftp.host_title",
    "sftp.host_prompt",
    "sftp.auth_prompt",
    "sftp.auth_title",
    "sftp.key_title",
    "system.close",
    "system.maximize",
    "system.minimize",
    "system.move",
    "system.restore",
    "system.size",
    "type.file",
    "type.folder",
    "type.parent",
    "ui.cancel",
    "ui.connect",
    "ui.connection",
    "ui.console",
    "ui.delete",
    "ui.disconnect",
    "ui.download",
    "ui.host",
    "ui.language",
    "settings.theme",
    "settings.theme_save_failed",
    "ui.local",
    "ui.local_path",
    "ui.login",
    "ui.no",
    "ui.ok",
    "ui.password",
    "ui.port",
    "ui.remote",
    "ui.remote_path",
    "ui.save",
    "ui.upload",
    "ui.yes",
    "window.title",
    "language.code",
    "language.version",
    "language.schema",
    "window.version_title",
    "log.lang_created",
    "log.lang_updated",
    "log.lang_restored",
    "log.lang_builtin_fallback",
    "log.lang_incompatible",
    "log.lang_resource_missing",
    "download.phase_listing",
    "download.phase_prepare",
    "download.phase_transfer",
    "download.phase_compare",
    "download.phase_done",
    "log.download_phase",
    "log.download_manifest",
    "download.manifest_values",
    "download.progress_received_bytes",
    "download.progress_received_files",
    "download.progress_payload",
    "download.progress_compare",
    "log.download_payload_interval",
    "log.download_payload_total",
    "log.download_payload_partial",
    "log.download_compare_failed",
    "log.download_size_mismatch",
    "download.size_mismatch",
    "log.download_tree_mismatch",
    "log.download_phases",
    "download.phase_values",
};

extern const size_t RequiredLanguageKeyCount = sizeof(RequiredLanguageKeys)/sizeof(RequiredLanguageKeys[0]);

Text activeLanguageFile;

Text AppDirectory()
{
    FTP_TRACE();
    TCHAR path[MAX_PATH] = {};
    DWORD n = GetModuleFileName(NULL, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return _T(".\\");
    TCHAR* slash = _tcsrchr(path, _T('\\'));
    if (slash) *(slash + 1) = 0;
    return path;
}

Text SettingsPath()
{
    FTP_TRACE();
    return AppDirectory() + _T("settings.ini");
}

// Read before the first startup trace; missing setting means off.
void LoadDiagnosticSettings()
{
    SetOperationDiagnosticsEnabled(GetPrivateProfileInt(_T("Diagnostics"), _T("Enabled"), 0, SettingsPath().c_str()) == 1);
}
bool SaveDiagnosticSettings(bool enabled)
{
    if (!WritePrivateProfileString(_T("Diagnostics"), _T("Enabled"), enabled ? _T("1") : _T("0"), SettingsPath().c_str()))
        return false;
    SetOperationDiagnosticsEnabled(enabled);
    return true;
}

// The one value is parsed as a unit: an incomplete or invalid setting is ignored.
// Signed coordinates are required for monitors left of/above the primary monitor.
bool ParseSavedWindowPlacement(const Text& value, SavedWindowPlacement& saved)
{
    FTP_TRACE();
    std::basic_istringstream<TCHAR> input(value);
    long long x, y, width, height, maximized;
    if (!(input >> x >> y >> width >> height >> maximized)) return FTP_TRACE_RESULT((false));
    input >> std::ws;
    if (!input.eof() || x < -1000000 || x > 1000000 || y < -1000000 || y > 1000000 ||
        width <= 0 || width > 1000000 || height <= 0 || height > 1000000 ||
        (maximized != 0 && maximized != 1)) return FTP_TRACE_RESULT((false));
    saved = {static_cast<int>(x), static_cast<int>(y), static_cast<int>(width),
             static_cast<int>(height), maximized != 0};
    return FTP_TRACE_RESULT((true));
}

bool SaveMainWindowPlacement(HWND hwnd)
{
    FTP_TRACE();
    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(hwnd, &wp)) return FTP_TRACE_RESULT((false));
    // Keep the native workspace coordinates. Restore them with SetWindowPlacement,
    // not SetWindowPos, to avoid coordinate drift with top/left taskbars.
    const RECT& normal = wp.rcNormalPosition;
    if (normal.right <= normal.left || normal.bottom <= normal.top) return FTP_TRACE_RESULT((false));
    // An iconified window should open in its last usable state, not minimized.
    bool maximized = IsZoomed(hwnd) || (IsIconic(hwnd) &&
        (lastWindowMaximized || (wp.flags & WPF_RESTORETOMAXIMIZED)));
    std::basic_ostringstream<TCHAR> value;
    value << normal.left << _T(' ') << normal.top << _T(' ')
          << normal.right - normal.left << _T(' ') << normal.bottom - normal.top
          << _T(' ') << (maximized ? 1 : 0);
    return FTP_TRACE_RESULT((WritePrivateProfileString(_T("Window"), _T("Placement"), value.str().c_str(), SettingsPath().c_str()) != FALSE));
}

bool RestoreMainWindowPlacement(HWND hwnd, bool& maximized)
{
    FTP_TRACE();
    TCHAR buffer[128] = {};
    DWORD count = GetPrivateProfileString(_T("Window"), _T("Placement"), _T(""),
        buffer, static_cast<DWORD>(sizeof(buffer)/sizeof(buffer[0])), SettingsPath().c_str());
    SavedWindowPlacement saved = {};
    if (!count || count >= sizeof(buffer)/sizeof(buffer[0]) - 1 ||
        !ParseSavedWindowPlacement(buffer, saved)) return FTP_TRACE_RESULT((false));
    const RECT minimum = MinimumWindowRect();
    int width = (std::max)(saved.width, static_cast<int>(minimum.right - minimum.left));
    int height = (std::max)(saved.height, static_cast<int>(minimum.bottom - minimum.top));
    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    wp.showCmd = saved.maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
    wp.ptMinPosition.x = wp.ptMinPosition.y = -1;
    wp.ptMaxPosition.x = wp.ptMaxPosition.y = -1;
    wp.rcNormalPosition = {saved.x, saved.y, saved.x + width, saved.y + height};
    // Windows relocates fully off-screen placements when the monitor setup changes.
    if (!SetWindowPlacement(hwnd, &wp)) return FTP_TRACE_RESULT((false));
    maximized = saved.maximized;
    return FTP_TRACE_RESULT((true));
}

Text FromBytes(const std::string& input)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("input_bytes", input.size());
    if (input.empty()) return Text();
    UINT cp = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    int n = MultiByteToWideChar(cp, flags, input.data(), static_cast<int>(input.size()), NULL, 0);
    if (!n) { cp = CP_ACP; flags = 0; n = MultiByteToWideChar(cp, flags, input.data(), static_cast<int>(input.size()), NULL, 0); }
    if (!n) return Text();
    std::wstring wide(n, L'\0');
    if (!MultiByteToWideChar(cp, flags, input.data(), static_cast<int>(input.size()), &wide[0], n)) return Text();
#ifdef UNICODE
    return wide;
#else
    int count = WideCharToMultiByte(CP_ACP, 0, wide.data(), n, NULL, 0, NULL, NULL);
    if (!count) return Text();
    Text result(count, '\0');
    WideCharToMultiByte(CP_ACP, 0, wide.data(), n, &result[0], count, NULL, NULL);
    return result;
#endif
}

std::string ToUtf8(const Text& input)
{
    FTP_TRACE();
    if (input.empty()) return std::string();
#ifdef UNICODE
    const std::wstring& wide = input;
#else
    int n = MultiByteToWideChar(CP_ACP, 0, input.data(), static_cast<int>(input.size()), NULL, 0);
    if (!n) return std::string();
    std::wstring wide(n, L'\0');
    MultiByteToWideChar(CP_ACP, 0, input.data(), static_cast<int>(input.size()), &wide[0], n);
#endif
    int count = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), NULL, 0, NULL, NULL);
    if (!count) return std::string();
    std::string result(count, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), &result[0], count, NULL, NULL);
    return result;
}

bool ReadLanguageBytes(const Text& path, std::string& bytes)
{
    FTP_TRACE();
    HANDLE file = CreateFile(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FTP_TRACE_RESULT((false));
    DWORD size = GetFileSize(file, NULL), got = 0;
    if (size > 1024 * 1024) { CloseHandle(file); return FTP_TRACE_RESULT((false)); }
    if (!size) { CloseHandle(file); bytes.clear(); return FTP_TRACE_RESULT((true)); }
    bytes.assign(size, '\0');
    BOOL ok = ReadFile(file, &bytes[0], size, &got, NULL);
    CloseHandle(file);
    FTP_TRACE_VALUE("requested_bytes", size);
    FTP_TRACE_VALUE("read_bytes", got);
    return FTP_TRACE_RESULT((ok && got == size));
}

bool ParseLanguageBytes(const std::string& bytes, LanguageMap& parsed)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("input_bytes", bytes.size());
    FTP_TRACE_VALUE("parser_buffer_bytes", 0); // no full-buffer copy
    if (bytes.empty() || bytes.size() > 1024 * 1024 || bytes.find('\0') != std::string::npos) return FTP_TRACE_RESULT((false));
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), NULL, 0)) return FTP_TRACE_RESULT((false));
    size_t cursor = bytes.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    parsed.clear();
    while (cursor < bytes.size())
    {
        const size_t end = bytes.find('\n', cursor);
        std::string line = bytes.substr(cursor, end == std::string::npos ? end : end - cursor);
        cursor = end == std::string::npos ? bytes.size() : end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t pos = line.find('=');
        if (pos == std::string::npos || pos == 0) continue;
        std::string value = line.substr(pos + 1);
        std::string decoded;
        for (size_t i = 0; i < value.size(); ++i)
        {
            if (value[i] == '\\' && i + 1 < value.size())
            {
                if (value[i+1] == 'n') { decoded += '\n'; ++i; continue; }
                if (value[i+1] == 'r') { decoded += '\r'; ++i; continue; }
                if (value[i+1] == '\\') { decoded += '\\'; ++i; continue; }
            }
            decoded += value[i];
        }
        if (!parsed.emplace(line.substr(0, pos), FromBytes(decoded)).second) return FTP_TRACE_RESULT((false));
    }
    FTP_TRACE_VALUE("parsed_keys", parsed.size());
    return FTP_TRACE_RESULT((true));
}

bool ValidateLanguage(const LanguageMap& parsed)
{
    FTP_TRACE();
    for (size_t i = 0; i < RequiredLanguageKeyCount; ++i)
    {
        auto it = parsed.find(RequiredLanguageKeys[i]);
        if (it == parsed.end() || it->second.empty()) return FTP_TRACE_RESULT((false));
    }
    // A translated template must retain its data placeholders.
    struct FormatRequirement { const char* key; const TCHAR* slots; };
    const FormatRequirement templates[] = {
        {"log.profile_saved", _T("0")},
        {"log.chmod_local_failed", _T("0")},
        {"log.chmod_local_ok", _T("0")},
        {"log.chmod_remote_failed", _T("0")},
        {"log.chmod_remote_ok", _T("0")},
        {"log.chmod_lookup_failed", _T("0")},
        {"log.chmod_preserve_failed", _T("0")},
        {"log.chmod_synced", _T("0")},
        {"dialog.confirm_local_batch", _T("0")},
        {"dialog.confirm_remote_batch", _T("0")},
        {"log.profile_deleted", _T("0")},
        {"log.profile_local_unavailable", _T("0")},
        {"log.opened", _T("0")},
        {"log.local_file_created", _T("0")},
        {"log.local_folder_created", _T("0")},
        {"dialog.confirm_local", _T("0")},
        {"log.local_deleted", _T("0")},
        {"log.remote_folder_created", _T("0")},
        {"dialog.confirm_remote", _T("0")},
        {"log.remote_deleted", _T("0")},
        {"log.remote_deleting", _T("0")},
        {"dialog.overwrite", _T("0")},
        {"operation.progress_total", _T("012")},
        {"operation.progress_overall", _T("01234")},
        {"log.operation_scan_failed", _T("0")},
        {"log.operation_tree_changed", _T("0")},
        {"operation.progress_speed", _T("0")},
        {"operation.progress_speed_interval", _T("012")},
        {"operation.progress_speed_average", _T("0")},
        {"operation.progress_upload_bytes", _T("01")},
        {"operation.progress_bytes", _T("01")},
        {"transfer.interval_values", _T("01234")},
        {"transfer.total_values", _T("0123")},
        {"log.transfer_interval", _T("0")},
        {"log.transfer_total", _T("0")},
        {"log.transfer_total_partial", _T("0")},
        {"operation.progress_rate", _T("0")},
        {"operation.rate_checkpoint", _T("0")},
        {"operation.progress_rate_final", _T("0")},
        {"operation.progress_delete_interval_empty", _T("0")},
        {"operation.progress_delete_interval", _T("012")},
        {"operation.progress_confirmed_bytes", _T("01")},
        {"operation.progress_confirmed_items", _T("01")},
        {"log.delete_confirmed_interval", _T("0")},
        {"delete.confirmed_interval_values", _T("01234")},
        {"log.delete_confirmed_total", _T("0")},
        {"log.delete_confirmed_partial", _T("0")},
        {"delete.confirmed_total_values", _T("0123")},
        {"log.delete_rate", _T("0")},
        {"delete.rate_values", _T("01")},
        {"download.progress_counts", _T("012")},
        {"upload.progress_counts", _T("012")},
        {"delete.progress_counts", _T("012")},
        {"log.preparing", _T("0")},
        {"log.operation_stage", _T("0")},
        {"log.operation_result", _T("0")},
        {"log.sftp_operation_result", _T("0")},
        {"log.connect_trace", _T("0")},
        {"log.operation_summary", _T("0")},
        {"log.operation_timing", _T("0")},
        {"operation.timing_values", _T("01234")},
        {"log.chmod_compare", _T("0")},
        {"chmod.compare_before", _T("012")},
        {"chmod.compare_after", _T("012")},
        {"log.chmod_unchanged", _T("0")},
        {"log.listing_batch_fallback", _T("0")},
        {"download.progress_stage", _T("0")},
        {"operation.progress_commands", _T("0")},
        {"download.overwrite_all", _T("0")},
        {"log.download_summary", _T("0")},
        {"log.download_timing", _T("0")},
        {"download.timing_values", _T("012345")},
        {"ui.local_path", _T("0")},
        {"ui.remote_path", _T("0")},
        {"format.size", _T("0")},
        {"format.local_date", _T("0123")},
        {"format.remote_date", _T("012")},
        {"window.version_title", _T("01")},
        {"log.lang_created", _T("0")},
        {"log.lang_updated", _T("0")},
        {"log.lang_restored", _T("0")},
        {"log.lang_builtin_fallback", _T("0")},
        {"log.lang_incompatible", _T("0")},
        {"log.lang_resource_missing", _T("0")},
        {"curl.error.other", _T("0")},
        {"curl.error.stage", _T("0")},
        {"curl.error.dns", _T("0")},
        {"curl.error.connect", _T("0")},
        {"curl.error.access", _T("0")},
        {"curl.error.partial", _T("0")},
        {"curl.error.io", _T("0")},
        {"curl.error.timeout", _T("0")},
        {"curl.error.tls", _T("0")},
        {"curl.error.ssh", _T("0")},
        {"curl.error.network", _T("0")},
        {"curl.error.not_found", _T("0")},
        {"log.download_phase", _T("0")},
        {"log.download_manifest", _T("0")},
        {"download.manifest_values", _T("012")},
        {"download.progress_received_bytes", _T("01")},
        {"download.progress_received_files", _T("012")},
        {"download.progress_payload", _T("012")},
        {"download.progress_compare", _T("012")},
        {"log.download_payload_interval", _T("0")},
        {"log.download_payload_total", _T("0")},
        {"log.download_payload_partial", _T("0")},
        {"log.download_compare_failed", _T("0")},
        {"log.download_size_mismatch", _T("0")},
        {"download.size_mismatch", _T("012")},
        {"log.download_tree_mismatch", _T("0")},
        {"log.download_phases", _T("0")},
        {"download.phase_values", _T("0123")},
    };
    for (const auto& requirement : templates)
    {
        const Text& value = parsed.at(requirement.key);
        for (const TCHAR* digit = requirement.slots; *digit; ++digit)
        {
            Text token; token += _T('{'); token += *digit; token += _T('}');
            if (value.find(token) == Text::npos) return FTP_TRACE_RESULT((false));
        }
        for (size_t i = 0; i + 2 < value.size(); ++i)
            if (value[i] == _T('{') && value[i+1] >= _T('0') && value[i+1] <= _T('9') && value[i+2] == _T('}') &&
                !_tcschr(requirement.slots, value[i+1])) return FTP_TRACE_RESULT((false));
    }
    return FTP_TRACE_RESULT((true));
}

std::vector<StartupNotice> startupNotices;

bool ParseVersion(const Text& text, Version& version)
{
    FTP_TRACE();
    Version parsed = {{0, 0, 0}};
    size_t pos = 0;
    for (size_t part = 0; part < parsed.size(); ++part)
    {
        if (pos >= text.size() || text[pos] < _T('0') || text[pos] > _T('9')) return FTP_TRACE_RESULT((false));
        unsigned int value = 0;
        while (pos < text.size() && text[pos] >= _T('0') && text[pos] <= _T('9'))
        {
            value = value * 10 + static_cast<unsigned int>(text[pos++] - _T('0'));
            if (value > 65535) return FTP_TRACE_RESULT((false));
        }
        parsed[part] = value;
        if (part != 2 && (pos >= text.size() || text[pos++] != _T('.'))) return FTP_TRACE_RESULT((false));
    }
    if (pos != text.size()) return FTP_TRACE_RESULT((false));
    version = parsed;
    return FTP_TRACE_RESULT((true));
}

Text LanguageValue(const LanguageMap& lang, const char* key)
{
    FTP_TRACE();
    auto found = lang.find(key);
    return found == lang.end() ? Text() : found->second;
}

bool CompatibleLanguage(const LanguageMap& lang)
{
    FTP_TRACE();
    Version version;
    return FTP_TRACE_RESULT((ValidateLanguage(lang) &&
        LanguageValue(lang, "language.schema") == FromBytes(FTP_LANGUAGE_SCHEMA_STRING) &&
        ParseVersion(LanguageValue(lang, "language.version"), version)));
}

// Resource identifiers are unquoted FTP_LANG_<tag>, with '-' encoded as '_'.
// windres may uppercase identifiers, so normalize ASCII case after enumeration.
std::wstring NormalizeLanguageCode(std::wstring tag)
{
    FTP_TRACE();
    for (wchar_t& ch : tag)
    {
        if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
        if (ch == L'_') ch = L'-';
    }
    return tag;
}

bool ValidLanguageCode(const std::wstring& tag)
{
    FTP_TRACE();
    if (tag.empty() || tag.size() > 63) return FTP_TRACE_RESULT((false));
    size_t segment = 0;
    bool first = true;
    for (wchar_t c : tag)
    {
        if (c == L'-')
        {
            if (!segment || (first && segment < 2)) return FTP_TRACE_RESULT((false));
            segment = 0; first = false; continue;
        }
        bool letter = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
        if (!letter && (first || c < L'0' || c > L'9')) return FTP_TRACE_RESULT((false));
        if (++segment > 8) return FTP_TRACE_RESULT((false));
    }
    return FTP_TRACE_RESULT((segment && (!first || segment >= 2)));
}

Text LanguageCodeText(const std::wstring& code)
{
    FTP_TRACE();
    // Language tags use ASCII only, including in an ANSI build.
    return Text(code.begin(), code.end());
}

bool SameLanguageCode(const Text& a, const Text& b)
{
    FTP_TRACE();
    return FTP_TRACE_RESULT((_tcsicmp(a.c_str(), b.c_str()) == 0));
}

BOOL CALLBACK CollectLanguageResource(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR parameter)
{
    FTP_TRACE();
    if (IS_INTRESOURCE(name) || _wcsnicmp(name, L"FTP_LANG_", 9) != 0) return TRUE;
    std::wstring code = NormalizeLanguageCode(std::wstring(name + 9));
    if (!ValidLanguageCode(code)) return TRUE;
    auto* files = reinterpret_cast<std::vector<BuiltinLanguageSpec>*>(parameter);
    Text tag = LanguageCodeText(code);
    files->push_back({name, tag + _T(".lang"), tag});
    return TRUE;
}

bool ReadBuiltinBytes(const std::wstring& resource, std::string& bytes)
{
    FTP_TRACE();
    HMODULE module = GetModuleHandleW(NULL);
    HRSRC res = FindResourceW(module, resource.c_str(), MAKEINTRESOURCEW(10)); // RT_RCDATA
    if (!res) return FTP_TRACE_RESULT((false));
    DWORD size = SizeofResource(module, res);
    if (!size || size > 1024 * 1024) return FTP_TRACE_RESULT((false));
    HGLOBAL loaded = LoadResource(module, res);
    const char* data = loaded ? static_cast<const char*>(LockResource(loaded)) : NULL;
    if (!data) return FTP_TRACE_RESULT((false));
    bytes.assign(data, size);
    FTP_TRACE_VALUE("resource_bytes", size);
    FTP_TRACE_VALUE("copied_payload_bytes", size);
    return FTP_TRACE_RESULT((true));
}

std::wstring WindowsDisplayLanguage()
{
    FTP_TRACE();
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, NULL, &size) && size > 1)
    {
        std::vector<wchar_t> buffer(size, L'\0');
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buffer.data(), &size) && count && buffer[0])
            return buffer.data();
    }
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = {};
    if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), locale, LOCALE_NAME_MAX_LENGTH, 0) > 0)
        return locale;
    return L"";
}

std::vector<std::wstring> LanguageCandidates(std::wstring tag)
{
    FTP_TRACE();
    std::vector<std::wstring> result;
    tag = NormalizeLanguageCode(tag);
    while (ValidLanguageCode(tag))
    {
        result.push_back(tag);
        size_t split = tag.rfind(L'-');
        if (split == std::wstring::npos) break;
        tag.resize(split);
    }
    if (std::find(result.begin(), result.end(), L"en") == result.end()) result.push_back(L"en");
    return result;
}

// Keep every existing backup. Never replace a file if its backup fails.
bool BackupLanguage(const Text& path)
{
    FTP_TRACE();
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    TCHAR stamp[64] = {};
    if (FAILED(StringCchPrintf(stamp, 64, _T(".bak.%04u%02u%02u-%02u%02u%02u-%03u-%lu"),
        static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth), static_cast<unsigned>(now.wDay),
        static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds), static_cast<unsigned long>(GetCurrentProcessId()))))
        return FTP_TRACE_RESULT((false));
    // Retain legacy short names when the new suffix cannot fit a MAX_PATH path.
    const bool dated = path.size() + _tcslen(stamp) + 4 < MAX_PATH;
    const Text base = path + (dated ? stamp : _T(".bak"));
    FTP_TRACE_VALUE("timestamped_backup", dated);
    for (unsigned int i = 0; i < 1000; ++i)
    {
        Text backup = base;
        if (i) backup += _T(".") + FromBytes(std::to_string(i));
        FTP_TRACE_VALUE("backup_attempt", i + 1);
        if (CopyFile(path.c_str(), backup.c_str(), TRUE)) return FTP_TRACE_RESULT((true));
        DWORD error = GetLastError();
        FTP_TRACE_VALUE("backup_error", error);
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return FTP_TRACE_RESULT((false));
    }
    return FTP_TRACE_RESULT((false));
}

// Write in the destination directory, then rename only after a complete write.
bool InstallLanguageBytes(const Text& directory, const Text& path, const std::string& bytes, bool replace)
{
    FTP_TRACE();
    TCHAR temp[MAX_PATH] = {};
    if (!GetTempFileName(directory.c_str(), _T("lng"), 0, temp)) return FTP_TRACE_RESULT((false));
    HANDLE file = CreateFile(temp, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    bool ok = false;
    if (file != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        DWORD size = static_cast<DWORD>(bytes.size());
        ok = WriteFile(file, bytes.data(), size, &written, NULL) && written == size && FlushFileBuffers(file);
        if (!CloseHandle(file)) ok = false;
    }
    if (ok)
    {
        DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
        ok = MoveFileEx(temp, path.c_str(), flags) != FALSE;
    }
    if (!ok) DeleteFile(temp);
    return FTP_TRACE_RESULT((ok));
}

void PrepareBuiltinLanguages()
{
    FTP_TRACE();
    Text directory = AppDirectory() + _T("languages");
    // If creation is denied, loading directly from RCDATA remains possible.
    CreateDirectory(directory.c_str(), NULL);
    DWORD directoryAttrs = GetFileAttributes(directory.c_str());
    bool writableDirectory = directoryAttrs != INVALID_FILE_ATTRIBUTES &&
        (directoryAttrs & FILE_ATTRIBUTE_DIRECTORY) && !(directoryAttrs & FILE_ATTRIBUTE_REPARSE_POINT);
    std::vector<BuiltinLanguageSpec> files;
    EnumResourceNamesW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(10),
        CollectLanguageResource, reinterpret_cast<LONG_PTR>(&files));
    for (const auto& spec : files)
    {
        std::string bytes;
        LanguageMap embedded;
        if (!ReadBuiltinBytes(spec.resource, bytes) || !ParseLanguageBytes(bytes, embedded) ||
            !CompatibleLanguage(embedded) || !SameLanguageCode(LanguageValue(embedded, "language.code"), spec.code))
        {
            startupNotices.push_back({"log.lang_resource_missing", spec.filename});
            continue;
        }
        BuiltinLanguage& builtin = builtinLanguages[spec.filename];
        builtin.strings.swap(embedded);
        Version internalVersion;
        ParseVersion(LanguageValue(builtin.strings, "language.version"), internalVersion);
        Text path = directory + _T("\\") + spec.filename;
        DWORD attrs = GetFileAttributes(path.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES)
        {
            DWORD error = GetLastError();
            if (writableDirectory && (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) &&
                InstallLanguageBytes(directory, path, bytes, false))
                startupNotices.push_back({"log.lang_created", spec.filename});
            else
            {
                builtin.preferBuiltin = true;
                startupNotices.push_back({"log.lang_builtin_fallback", spec.filename});
            }
            continue;
        }
        // Never replace a directory, symlink or other reparse point.
        if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        {
            builtin.preferBuiltin = true;
            startupNotices.push_back({"log.lang_builtin_fallback", spec.filename});
            continue;
        }
        std::string externalBytes;
        LanguageMap external;
        if (!ReadLanguageBytes(path, externalBytes))
        {
            builtin.preferBuiltin = true;
            startupNotices.push_back({"log.lang_builtin_fallback", spec.filename});
            continue;
        }
        const bool identical = externalBytes == bytes;
        FTP_TRACE_VALUE("external_bytes_identical", identical);
        if (identical)
        {
            // Same validated bytes and language identity. StartupLanguage can
            // use the already validated builtin; explicit changes still read disk.
            FTP_TRACE_VALUE("external_valid", 1);
            FTP_TRACE_VALUE("external_not_older", 1);
            continue;
        }
        bool parsed = ParseLanguageBytes(externalBytes, external);
        Version externalVersion = {{0, 0, 0}};
        bool versioned = parsed && ParseVersion(LanguageValue(external, "language.version"), externalVersion);
        bool valid = parsed && CompatibleLanguage(external) && SameLanguageCode(LanguageValue(external, "language.code"), spec.code);
        FTP_TRACE_VALUE("external_valid", valid);
        FTP_TRACE_VALUE("external_not_older", externalVersion >= internalVersion);
        if (valid && externalVersion >= internalVersion)
        {
            FTP_TRACE_VALUE("cached_keys", external.size());
            startupLanguageCache.emplace(spec.filename, std::move(external));
            continue;
        }
        // An explicitly different schema or a newer incompatible file might be
        // from a future application version. Preserve it; use the built-in copy.
        Text schema = parsed ? LanguageValue(external, "language.schema") : Text();
        if ((versioned && externalVersion > internalVersion) ||
            (!schema.empty() && schema != FromBytes(FTP_LANGUAGE_SCHEMA_STRING)))
        {
            builtin.preferBuiltin = true;
            startupNotices.push_back({"log.lang_incompatible", spec.filename});
            continue;
        }
        if (writableDirectory && BackupLanguage(path) && InstallLanguageBytes(directory, path, bytes, true))
            startupNotices.push_back({valid ? "log.lang_updated" : "log.lang_restored", spec.filename});
        else
        {
            builtin.preferBuiltin = true;
            startupNotices.push_back({"log.lang_builtin_fallback", spec.filename});
        }
    }
}

bool ReadLanguageFile(const Text& filename, LanguageMap& result, const LanguageMap** borrowed)
{
    FTP_TRACE();
    if (borrowed) *borrowed = nullptr;
    auto builtin = builtinLanguages.find(filename);
    if (builtin == builtinLanguages.end() || !builtin->second.preferBuiltin)
    {
        std::string bytes;
        LanguageMap parsed;
        if (ReadLanguageBytes(AppDirectory() + _T("languages\\") + filename, bytes) &&
            ParseLanguageBytes(bytes, parsed) && CompatibleLanguage(parsed) &&
            (builtin == builtinLanguages.end() || SameLanguageCode(LanguageValue(parsed, "language.code"), LanguageValue(builtin->second.strings, "language.code"))))
        {
            FTP_TRACE_VALUE("external_keys", parsed.size());
            result.swap(parsed);
            return FTP_TRACE_RESULT((true));
        }
    }
    if (builtin != builtinLanguages.end())
    {
        std::uint64_t payload = 0;
        if (borrowed) *borrowed = &builtin->second.strings;
        else {
            for (const auto& pair : builtin->second.strings)
                payload += pair.first.size() + pair.second.size() * sizeof(TCHAR);
            result = builtin->second.strings;
        }
        FTP_TRACE_VALUE("builtin_keys", builtin->second.strings.size());
        FTP_TRACE_VALUE("copied_payload_bytes", payload);
        return FTP_TRACE_RESULT((true));
    }
    return FTP_TRACE_RESULT((false));
}

bool ActivateLanguage(const Text& filename)
{
    FTP_TRACE();
    LanguageMap next;
    const LanguageMap* borrowed = nullptr;
    if (!ReadLanguageFile(filename, next, &borrowed)) return FTP_TRACE_RESULT((false));
    activeLanguage.swap(next);
    activeLanguageView = borrowed ? borrowed : &activeLanguage;
    FTP_TRACE_VALUE("activated_keys", activeLanguageView->size());
    FTP_TRACE_VALUE("copied_payload_bytes", 0);
    return FTP_TRACE_RESULT((true));
}

const TCHAR* Tr(const char* key)
{
    FTP_TRACE();
    // All keys are validated before a language is activated.
    if (activeLanguageView)
    {
        auto found = activeLanguageView->find(key);
        if (found != activeLanguageView->end()) return found->second.c_str();
    }
    auto english = builtinLanguages.find(_T("en.lang"));
    if (english != builtinLanguages.end())
    {
        auto fallback = english->second.strings.find(key);
        if (fallback != english->second.strings.end()) return fallback->second.c_str();
    }
    return _T("");
}

Text Format(const char* key, std::initializer_list<Text> values)
{
    FTP_TRACE();
    const TCHAR* pattern = Tr(key);
    const size_t length = _tcslen(pattern);
    Text result;
    result.reserve(length);
    for (size_t i = 0; i < length; ++i)
    {
        if (pattern[i] == _T('{') && i + 2 < length &&
            pattern[i+1] >= _T('0') && pattern[i+1] <= _T('9') && pattern[i+2] == _T('}'))
        {
            size_t index = static_cast<size_t>(pattern[i+1] - _T('0'));
            if (index < values.size()) { result += *(values.begin() + index); i += 2; continue; }
        }
        result += pattern[i];
    }
    return result;
}

// Startup reads only validated snapshots. Explicit language changes still
// call ReadLanguageFile, including its original disk validation/fallback.
namespace {
const LanguageMap* StartupLanguage(const Text& filename)
{
    FTP_TRACE();
    const auto cached = startupLanguageCache.find(filename);
    FTP_TRACE_VALUE("external_cache_hit", cached != startupLanguageCache.end());
    if (cached != startupLanguageCache.end()) return &cached->second;
    const auto builtin = builtinLanguages.find(filename);
    FTP_TRACE_VALUE("builtin_cache_hit", builtin != builtinLanguages.end());
    return builtin == builtinLanguages.end() ? nullptr : &builtin->second.strings;
}

bool ActivateStartupLanguage(const Text& filename)
{
    FTP_TRACE();
    auto cached = startupLanguageCache.find(filename);
    if (cached != startupLanguageCache.end())
    {
        FTP_TRACE_VALUE("activated_keys", cached->second.size());
        activeLanguage.swap(cached->second);
        activeLanguageView = &activeLanguage;
        FTP_TRACE_VALUE("copied_payload_bytes", 0);
        return FTP_TRACE_RESULT((true));
    }
    const auto* lang = StartupLanguage(filename);
    if (!lang) return FTP_TRACE_RESULT((false));
    // The builtin map outlives startup and is never mutated during normal use.
    activeLanguageView = lang;
    activeLanguage.clear();
    FTP_TRACE_VALUE("activated_keys", lang->size());
    FTP_TRACE_VALUE("copied_payload_bytes", 0);
    return FTP_TRACE_RESULT((true));
}
}

bool SelectStartupLanguage(const Text& saved, const std::wstring& windowsTag)
{
    FTP_TRACE();
    // A previous explicit choice overrides the Windows UI language.
    for (const auto& lang : languageFiles)
        if (SameLanguageCode(lang.filename, saved) && ActivateStartupLanguage(lang.filename))
        { activeLanguageFile = lang.filename; return FTP_TRACE_RESULT((true)); }
    // Exact tag, progressively more general tags, then English. Prefer a
    // matching filename over a custom-named file with the same language.code.
    for (const auto& candidate : LanguageCandidates(windowsTag))
    {
        Text code = LanguageCodeText(candidate);
        Text filename = code + _T(".lang");
        for (const auto& lang : languageFiles)
            if (SameLanguageCode(lang.code, code) && SameLanguageCode(lang.filename, filename) && ActivateStartupLanguage(lang.filename))
            { activeLanguageFile = lang.filename; return FTP_TRACE_RESULT((true)); }
        for (const auto& lang : languageFiles)
            if (SameLanguageCode(lang.code, code) && ActivateStartupLanguage(lang.filename))
            { activeLanguageFile = lang.filename; return FTP_TRACE_RESULT((true)); }
    }
    // No suitable translation and no valid English: report startup failure.
    return FTP_TRACE_RESULT((false));
}

bool InitLanguages()
{
    FTP_TRACE();
    activeLanguageView = nullptr; // invalidate before clearing any owner
    activeLanguage.clear();
    startupLanguageCache.clear();
    languageFiles.clear();
    builtinLanguages.clear();
    startupNotices.clear();
    PrepareBuiltinLanguages();
    Text pattern = AppDirectory() + _T("languages\\*.lang");
    WIN32_FIND_DATA fd = {};
    HANDLE find = FindFirstFile(pattern.c_str(), &fd);
    if (find != INVALID_HANDLE_VALUE)
    {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (builtinLanguages.count(fd.cFileName)) continue;
            LanguageMap lang;
            if (ReadLanguageFile(fd.cFileName, lang))
            {
                languageFiles.push_back({fd.cFileName, lang.at("language.name"), lang.at("language.code")});
                FTP_TRACE_VALUE("cached_keys", lang.size());
                startupLanguageCache.emplace(fd.cFileName, std::move(lang));
            }
        } while (FindNextFile(find, &fd));
        FindClose(find);
    }
    for (const auto& builtin : builtinLanguages)
    {
        const auto* lang = StartupLanguage(builtin.first);
        if (lang)
            languageFiles.push_back({builtin.first, lang->at("language.name"), lang->at("language.code")});
    }
    if (languageFiles.empty()) { startupLanguageCache.clear(); return FTP_TRACE_RESULT((false)); }
    std::sort(languageFiles.begin(), languageFiles.end(), [](const LanguageFile& a, const LanguageFile& b) { FTP_TRACE_NAMED("InitLanguages::compareFilename"); return a.filename < b.filename; });
    TCHAR saved[MAX_PATH] = {};
    GetPrivateProfileString(_T("Interface"), _T("Language"), _T(""), saved, MAX_PATH, SettingsPath().c_str());
    FTP_TRACE_VALUE("available_languages", languageFiles.size());
    const bool ok = SelectStartupLanguage(saved, WindowsDisplayLanguage());
    // No stale startup snapshots during normal use. Active and built-in
    // dictionaries remain in application state; manual changes reread disk.
    startupLanguageCache.clear();
    return FTP_TRACE_RESULT((ok));
}

// ==========================================
// ZARZADZANIE PROFILAMI (profiles.ini)
// ==========================================

std::basic_string<TCHAR> GetProfilesFilePath()
{
    FTP_TRACE();
    TCHAR exePath[MAX_PATH];
    GetModuleFileName(NULL, exePath, MAX_PATH);
    TCHAR* lastSlash = _tcsrchr(exePath, _T('\\'));
    if (lastSlash) *(lastSlash + 1) = _T('\0');
    return std::basic_string<TCHAR>(exePath) + _T("profiles.ini");
}

void RefreshProfileCombo(int selectIndex)
{
    FTP_TRACE();
    SendMessage(hProfile, CB_RESETCONTENT, 0, 0);
    for (const auto& p : profiles)
        SendMessage(hProfile, CB_ADDSTRING, 0, (LPARAM)p.name.c_str());
    if (selectIndex >= 0 && selectIndex < (int)profiles.size())
        SendMessage(hProfile, CB_SETCURSEL, selectIndex, 0);
}

// The old six-field format remains readable; field seven is optional.
// A normal Windows directory cannot contain the pipe or newline separators.
void WriteProfileRecord(std::basic_ostream<TCHAR>& file, const FtpProfile& p)
{
    FTP_TRACE();
    file << p.name << _T("|")
         << p.host << _T("|")
         << p.port << _T("|")
         << p.protocol << _T("|")
         << p.user << _T("|")
         << (p.protocol == 2 ? Text() : EncodeHex(p.pass)) << _T("|")
         << p.localPath << _T("\n");
}

bool ParseProfileRecord(Text line, FtpProfile& p)
{
    FTP_TRACE();
    if (!line.empty() && line.back() == _T('\r')) line.pop_back();
    std::vector<Text> parts;
    std::basic_stringstream<TCHAR> ss(line);
    Text item;
    while (std::getline(ss, item, _T('|'))) parts.push_back(item);
    if (!line.empty() && line.back() == _T('|')) parts.push_back(Text());
    if (parts.size() != 6 && parts.size() != 7) return FTP_TRACE_RESULT((false));
    if (parts[3] != _T("0") && parts[3] != _T("1") && parts[3] != _T("2")) return FTP_TRACE_RESULT((false));
    if (parts[5].size() % 4 != 0 ||
        parts[5].find_first_not_of(_T("0123456789abcdefABCDEF")) != Text::npos) return FTP_TRACE_RESULT((false));
    p.name = parts[0];
    p.host = parts[1];
    p.port = parts[2];
    p.protocol = _ttoi(parts[3].c_str());
    p.user = parts[4];
    p.pass = p.protocol == 2 ? Text() : DecodeHex(parts[5]);
    p.localPath = parts.size() == 7 ? parts[6] : Text();
    return FTP_TRACE_RESULT((true));
}

bool SaveProfilesToFile()
{
    FTP_TRACE();
    if (!profilesWritable) return FTP_TRACE_RESULT((false));
    const Text path = GetProfilesFilePath();
    DWORD attrs = GetFileAttributes(path.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES &&
        (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return FTP_TRACE_RESULT((false));
    // Never truncate the original while writing a directory change.
    TCHAR temp[MAX_PATH] = {};
    if (!GetTempFileName(AppDirectory().c_str(), _T("prf"), 0, temp)) return FTP_TRACE_RESULT((false));
    std::basic_ofstream<TCHAR> file(temp);
    bool ok = file.is_open();
    if (ok)
    {
        for (const auto& p : profiles) WriteProfileRecord(file, p);
        file.close();
        ok = !file.fail();
    }
    if (ok) ok = MoveFileEx(temp, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!ok) DeleteFile(temp);
    return FTP_TRACE_RESULT((ok));
}

void LoadProfilesFromFile()
{
    FTP_TRACE();
    profiles.clear();
    profilesWritable = true;
    const Text path = GetProfilesFilePath();
    std::basic_ifstream<TCHAR> file(path.c_str());
    if (!file.is_open())
    {
        DWORD attrs = GetFileAttributes(path.c_str());
        DWORD error = attrs == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_SUCCESS;
        profilesWritable = attrs == INVALID_FILE_ATTRIBUTES &&
            (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND);
        if (!profilesWritable) AddLog("log.profile_write_failed");
        return;
    }
    Text line;
    while (std::getline(file, line))
    {
        if (line.empty() || line == _T("\r")) continue;
        FtpProfile p = {};
        if (ParseProfileRecord(line, p)) profiles.push_back(p);
        else profilesWritable = false;
    }
    if (file.bad() || !file.eof()) profilesWritable = false;
    if (!profilesWritable) AddLog("log.profile_write_failed");
    RefreshProfileCombo(profiles.empty() ? -1 : 0);
}

bool SameProfileEndpoint(const FtpProfile& p, const Text& host, const Text& port,
                         int protocol, const Text& user)
{
    FTP_TRACE();
    return FTP_TRACE_RESULT((p.host == host && p.port == port && p.protocol == protocol && p.user == user));
}

// Track the selected saved profile only if its endpoint still matches the fields.
// An edited password does not change the identity of the connection.
int FindConnectingProfile(const Text& host, const Text& port, int protocol)
{
    FTP_TRACE();
    int idx = (int)SendMessage(hProfile, CB_GETCURSEL, 0, 0);
    TCHAR user[128] = {};
    GetWindowText(hLogin, user, 128);
    if (idx < 0 || idx >= (int)profiles.size()) return -1;
    return SameProfileEndpoint(profiles[idx], host, port, protocol, user) ? idx : -1;
}

bool IsUsableProfileLocalPath(const Text& path)
{
    FTP_TRACE();
    if (path.empty() || path.size() >= MAX_PATH - 2 ||
        path.find_first_of(_T("|\r\n")) != Text::npos) return FTP_TRACE_RESULT((false));
    // Restore only absolute drive or UNC paths, not relative paths.
    bool drive = path.size() >= 3 && path[1] == _T(':') && path[2] == _T('\\');
    bool unc = path.size() >= 3 && path[0] == _T('\\') && path[1] == _T('\\');
    if (!drive && !unc) return FTP_TRACE_RESULT((false));
    DWORD attrs = GetFileAttributes(path.c_str());
    return FTP_TRACE_RESULT((attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)));
}

void RememberConnectedLocalPath()
{
    FTP_TRACE();
    if (!isConnected || connectedProfileIndex < 0 ||
        connectedProfileIndex >= (int)profiles.size()) return;
    FtpProfile& p = profiles[connectedProfileIndex];
    Text path(currentLocalPath);
    if (p.localPath == path || !IsUsableProfileLocalPath(path)) return;
    Text previous = p.localPath;
    p.localPath = path;
    if (!SaveProfilesToFile())
    {
        p.localPath = previous;
        AddLog("log.profile_write_failed");
    }
}

void ApplySelectedProfile()
{
    FTP_TRACE();
    int idx = (int)SendMessage(hProfile, CB_GETCURSEL, 0, 0);
    if (idx < 0 || idx >= (int)profiles.size()) return;

    const auto& p = profiles[idx];
    SetWindowText(hHost, p.host.c_str());
    SetWindowText(hPort, p.port.c_str());
    SendMessage(hProtocol, CB_SETCURSEL, p.protocol, 0);
    SetWindowText(hLogin, p.user.c_str());
    SetWindowText(hPassword, p.pass.c_str());
}

void SaveCurrentProfile()
{
    FTP_TRACE();
    TCHAR host[256], port[16], user[128], pass[128];
    GetWindowText(hHost, host, 256);
    GetWindowText(hPort, port, 16);
    GetWindowText(hLogin, user, 128);
    GetWindowText(hPassword, pass, 128);

    if (_tcslen(host) == 0)
    {
        AddLog("log.profile_host");
        return;
    }

    if (Text(host).find_first_of(_T("|\r\n")) != Text::npos ||
        Text(port).find_first_of(_T("|\r\n")) != Text::npos ||
        Text(user).find_first_of(_T("|\r\n")) != Text::npos)
    { AddLog("log.invalid_connection"); return; }
    int proto = (int)SendMessage(hProtocol, CB_GETCURSEL, 0, 0);
    std::basic_string<TCHAR> profName = (_tcslen(user) > 0)
        ? (std::basic_string<TCHAR>(user) + _T("@") + host)
        : std::basic_string<TCHAR>(host);

    FtpProfile newProf = { profName, host, port, proto, user, proto == 2 ? Text() : Text(pass),
        IsUsableProfileLocalPath(currentLocalPath) ? Text(currentLocalPath) : Text() };

    int foundIdx = -1;
    for (size_t i = 0; i < profiles.size(); ++i)
    {
        if (profiles[i].name == profName)
        {
            // Saving credentials for an existing endpoint must not reset its folder.
            if (SameProfileEndpoint(profiles[i], host, port, proto, user))
                newProf.localPath = profiles[i].localPath.empty() ? newProf.localPath : profiles[i].localPath;
            profiles[i] = newProf;
            foundIdx = (int)i;
            break;
        }
    }

    if (foundIdx == -1)
    {
        profiles.push_back(newProf);
        foundIdx = (int)profiles.size() - 1;
    }

    bool saved = SaveProfilesToFile();
    RefreshProfileCombo(foundIdx);
    if (saved) AddLog("log.profile_saved", profName); else AddLog("log.profile_write_failed");
}

void DeleteSelectedProfile()
{
    FTP_TRACE();
    int idx = (int)SendMessage(hProfile, CB_GETCURSEL, 0, 0);
    if (idx < 0 || idx >= (int)profiles.size())
    {
        AddLog("log.profile_select");
        return;
    }

    std::basic_string<TCHAR> removedName = profiles[idx].name;
    profiles.erase(profiles.begin() + idx);
    bool saved = SaveProfilesToFile();
    RefreshProfileCombo(profiles.empty() ? -1 : 0);
    ApplySelectedProfile();
    if (saved) AddLog("log.profile_deleted", removedName); else AddLog("log.profile_write_failed");
}

Text AnsiToTChar(const std::string& str)
{
    FTP_TRACE();
    return FromBytes(str);
}
