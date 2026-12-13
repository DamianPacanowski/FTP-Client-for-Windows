#include "Modules.h"

std::basic_string<TCHAR> EncodeHex(const std::basic_string<TCHAR>& input)
{
    FTP_TRACE();
    const TCHAR hexChars[] = _T("0123456789ABCDEF");
    std::basic_string<TCHAR> out;
    for (TCHAR c : input)
    {
        unsigned int val = (unsigned int)c ^ 0x5A;
        out += hexChars[(val >> 12) & 0xF];
        out += hexChars[(val >> 8) & 0xF];
        out += hexChars[(val >> 4) & 0xF];
        out += hexChars[val & 0xF];
    }
    return out;
}

std::basic_string<TCHAR> DecodeHex(const std::basic_string<TCHAR>& hex)
{
    FTP_TRACE();
    std::basic_string<TCHAR> out;
    if (hex.length() % 4 != 0) return out;
    for (size_t i = 0; i < hex.length(); i += 4)
    {
        std::basic_string<TCHAR> part = hex.substr(i, 4);
        unsigned int val = (unsigned int)_tcstoul(part.c_str(), NULL, 16);
        out += (TCHAR)(val ^ 0x5A);
    }
    return out;
}

// ==========================================
// URUCHAMIANIE WBUDOWANEGO CURL.EXE W TLE
// ==========================================


Text QuoteArg(const Text& arg)
{
    FTP_TRACE();
    Text result = _T("\"");
    size_t slashes = 0;
    for (TCHAR c : arg)
    {
        if (c == _T('\\')) { ++slashes; continue; }
        if (c == _T('"')) { result.append(slashes * 2 + 1, _T('\\')); result += c; }
        else { result.append(slashes, _T('\\')); result += c; }
        slashes = 0;
    }
    result.append(slashes * 2, _T('\\'));
    result += _T('"');
    return result;
}

std::basic_string<TCHAR> BuildCurlAuthAndUrl(const std::basic_string<TCHAR>& remoteSubPath,
                                              Text* commonOptions, Text* quotedUrl)
{
    FTP_TRACE();
    TCHAR host[256], port[16], user[128], pass[128];
    GetWindowText(hHost, host, 256);
    GetWindowText(hPort, port, 16);
    GetWindowText(hLogin, user, 128);
    GetWindowText(hPassword, pass, 128);

    int protoIdx = (int)SendMessage(hProtocol, CB_GETCURSEL, 0, 0);
    bool listingOrCommand = remoteSubPath.empty() || remoteSubPath.back() == _T('/');
    const bool ssh = protoIdx == 2;
    std::basic_string<TCHAR> args;
    if (ssh)
    {
        args = _T("--proto =sftp --noproxy * --hostpubsha256 ") + QuoteArg(sftpHostFingerprint) + _T(" ");
        if (!sftpPrivateKey.empty())
        {
            args += _T("--key ") + QuoteArg(sftpPrivateKey) + _T(" ");
            if (pass[0]) args += _T("--pass ") + QuoteArg(pass) + _T(" ");
        }
    }
    else
    {
        args = _T("--ftp-pasv ");
        if (forceClassicPassive) args += _T("--ipv4 --disable-epsv ");
    }
    args += _T("--connect-timeout 10 --speed-limit 1 --speed-time 60 ");
    args += listingOrCommand ? _T("--max-time 120 ") : _T("--max-time 3600 ");

    if (protoIdx == 1)
        args += _T("--ssl-reqd ");

    if (_tcslen(user) > 0)
    {
        args += _T("-u ") + QuoteArg(Text(user) + _T(":") + (ssh && !sftpPrivateKey.empty() ? Text() : Text(pass))) + _T(" ");
    }

    std::basic_string<TCHAR> cleanPath = remoteSubPath;
    if (cleanPath.empty() || cleanPath[0] != _T('/'))
        cleanPath = _T("/") + cleanPath;

    Text encodedPath;
    const TCHAR hex[] = _T("0123456789ABCDEF");
    for (unsigned char c : ToUtf8(cleanPath))
    {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~' || c == '/')
            encodedPath += static_cast<TCHAR>(c);
        else { encodedPath += _T('%'); encodedPath += hex[c >> 4]; encodedPath += hex[c & 15]; }
    }

    std::basic_string<TCHAR> scheme = ssh ? _T("sftp://") : ((_tcscmp(port, _T("990")) == 0 && protoIdx == 1)
        ? _T("ftps://") : _T("ftp://"));

    Text url = QuoteArg(scheme + host + _T(":") + port + encodedPath);
    if (commonOptions) *commonOptions = args;
    if (quotedUrl) *quotedUrl = url;
    return args + url;
}

Text NormalizeMode(const Text& value)
{
    FTP_TRACE();
    if ((value.size() != 3 && value.size() != 4) ||
        value.find_first_not_of(_T("01234567")) != Text::npos) return Text();
    return value.size() == 4 && value[0] == _T('0') ? value.substr(1) : value;
}

Text ParseUnixMode(const std::string& perms)
{
    FTP_TRACE();
    if (perms.size() < 10 || (perms[0] != '-' && perms[0] != 'd')) return Text();
    int special = 0;
    Text mode;
    for (int i = 0; i < 3; ++i)
    {
        char r = perms[1 + i * 3], w = perms[2 + i * 3], x = perms[3 + i * 3];
        if ((r != 'r' && r != '-') || (w != 'w' && w != '-')) return Text();
        int digit = (r == 'r' ? 4 : 0) + (w == 'w' ? 2 : 0);
        if (x == 'x') digit += 1;
        else if (i < 2 && (x == 's' || x == 'S'))
        { special |= (i == 0 ? 4 : 2); if (x == 's') digit += 1; }
        else if (i == 2 && (x == 't' || x == 'T'))
        { special |= 1; if (x == 't') digit += 1; }
        else if (x != '-') return Text();
        mode += static_cast<TCHAR>(_T('0') + digit);
    }
    if (special) mode.insert(mode.begin(), static_cast<TCHAR>(_T('0') + special));
    return mode;
}

Text LocalModeStream(const Text& path) { FTP_TRACE(); return path + _T(":FTPClient.CHMOD:$DATA"); }

Text ReadLocalMode(const Text& path)
{
    FTP_TRACE();
    DWORD attrs = GetFileAttributes(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return Text();
    HANDLE stream = CreateFile(LocalModeStream(path).c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (stream == INVALID_HANDLE_VALUE) return Text();
    char bytes[5] = {};
    DWORD count = 0;
    BOOL ok = ReadFile(stream, bytes, sizeof(bytes), &count, NULL);
    CloseHandle(stream);
    if (!ok || (count != 3 && count != 4)) return Text();
    Text value;
    for (DWORD i = 0; i < count; ++i) value += static_cast<TCHAR>(bytes[i]);
    return NormalizeMode(value);
}

bool WriteLocalMode(const Text& path, const Text& requested)
{
    FTP_TRACE();
    Text mode = NormalizeMode(requested);
    DWORD attrs = GetFileAttributes(path.c_str());
    if (mode.empty() || attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return FTP_TRACE_RESULT((false));
    if (ReadLocalMode(path) == mode) return FTP_TRACE_RESULT((true));
    HANDLE stream = CreateFile(LocalModeStream(path).c_str(), GENERIC_WRITE,
        FILE_SHARE_READ, NULL, OPEN_ALWAYS,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (stream == INVALID_HANDLE_VALUE) return FTP_TRACE_RESULT((false));
    std::string bytes = ToUtf8(mode);
    DWORD count = 0;
    bool ok = WriteFile(stream, bytes.data(), static_cast<DWORD>(bytes.size()), &count, NULL) &&
        count == bytes.size() && SetEndOfFile(stream) && FlushFileBuffers(stream);
    CloseHandle(stream);
    return FTP_TRACE_RESULT((ok && ReadLocalMode(path) == mode));
}

// ==========================================
// WCZYTYWANIE KATALOGU NA SERWERZE
// ==========================================

// Do not log the process command line, listing contents or raw credentials.
// curl verbose FTP authentication commands can contain a literal password.
std::string SanitizeConnectTrace(const std::string& raw, const std::vector<std::string>& secrets)
{
    FTP_TRACE();
    std::istringstream input(raw);
    std::string line, result;
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        for (char& c : line)
            if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
        if (line.compare(0, 2, "> ") == 0)
        {
            size_t end = line.find(' ', 2);
            std::string verb = line.substr(2, end == std::string::npos ? end : end - 2);
            if (verb == "USER" || verb == "PASS" || verb == "ACCT" || verb == "ADAT")
                line = "> " + verb + " [hidden]";
            else if (verb != "AUTH" && verb != "PBSZ" && verb != "PROT" && verb != "PWD" &&
                     verb != "CWD" && verb != "TYPE" && verb != "EPSV" && verb != "PASV" &&
                     verb != "LIST" && verb != "SYST" && verb != "FEAT" && verb != "QUIT" &&
                     verb != "OPTS" && verb != "NOOP" && verb != "CLNT")
                line = "> [command hidden]";
        }
        else if (line.compare(0, 2, "< ") == 0)
        {
            // Authentication replies can echo credentials or account details.
            if (line.size() < 5 || line[2] < '0' || line[2] > '9' ||
                line[3] < '0' || line[3] > '9' || line[4] < '0' || line[4] > '9') continue;
            const std::string code = line.substr(2, 3);
            if (code == "230" || code == "331" || code == "332" || code == "530" || code == "532")
                line = "< " + code + " [authentication reply hidden]";
        }
        else if (line.compare(0, 2, "* ") == 0 || line.compare(0, 6, "curl: ") == 0)
        {
            std::string lower = line;
            for (char& c : lower) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (lower.find("proxy") != std::string::npos || lower.find("cookie") != std::string::npos ||
                lower.find("password") != std::string::npos || lower.find("authorization") != std::string::npos ||
                lower.find("credential") != std::string::npos || lower.find("user name") != std::string::npos ||
                lower.find("username") != std::string::npos || lower.find("user '") != std::string::npos ||
                lower.find('@') != std::string::npos)
                line = "* [sensitive diagnostic line hidden]";
        }
        else if (line != "[trace truncated]") continue;
        // Replace literal credentials echoed anywhere else, without recursively
        // processing the replacement text (including one-character passwords).
        std::string safe;
        for (size_t pos = 0; pos < line.size();)
        {
            size_t matched = 0;
            for (const auto& secret : secrets)
                if (!secret.empty() && secret.size() > matched && line.compare(pos, secret.size(), secret) == 0)
                    matched = secret.size();
            if (matched) { safe += "[hidden]"; pos += matched; }
            else safe += line[pos++];
        }
        result += safe + "\r\n";
    }
    return result;
}

bool IsSafeLocalName(const Text& name)
{
    FTP_TRACE();
    if (name.empty() || name == _T(".") || name == _T("..") ||
        name.back() == _T('.') || name.back() == _T(' ') ||
        name.find_first_of(_T("\\/:*?\"<>|")) != Text::npos) return FTP_TRACE_RESULT((false));
    for (TCHAR c : name) if (static_cast<unsigned int>(c) < 32) return FTP_TRACE_RESULT((false));
    Text stem = name.substr(0, name.find(_T('.')));
    while (!stem.empty() && stem.back() == _T(' ')) stem.pop_back();
    for (TCHAR& c : stem) c = static_cast<TCHAR>(_totupper(c));
    if (stem == _T("CON") || stem == _T("PRN") || stem == _T("AUX") || stem == _T("NUL")) return FTP_TRACE_RESULT((false));
    if (stem.size() == 4 && (stem.substr(0,3) == _T("COM") || stem.substr(0,3) == _T("LPT")) &&
        stem[3] >= _T('1') && stem[3] <= _T('9')) return FTP_TRACE_RESULT((false));
    return FTP_TRACE_RESULT((true));
}

bool IsSafeRemoteName(const Text& name)
{
    FTP_TRACE();
    if (name.empty() || name == _T(".") || name == _T("..") || (IsSftpSession() && name == _T("~")) ||
        name.find_first_of(_T("/\\\r\n")) != Text::npos) return FTP_TRACE_RESULT((false));
    for (TCHAR c : name) if (static_cast<unsigned int>(c) < 32 || (IsSftpSession() && c == _T('\x7f'))) return FTP_TRACE_RESULT((false));
    return FTP_TRACE_RESULT((true));
}

bool ApplyRemoteMode(const Text& path, const Text& requested)
{
    FTP_TRACE();
    Text mode = NormalizeMode(requested);
    if (mode.empty()) return FTP_TRACE_RESULT((false));
    Text verb = _T("SITE CHMOD ") + mode + _T(" ");
    return FTP_TRACE_RESULT((RemoteCommand(verb.c_str(), path)));
}

bool VerifyRemoteMode(const Text& path, bool directory, const Text& requested, RemoteListingCache* cache)
{
    FTP_TRACE();
    Text mode = NormalizeMode(requested);
    if (mode.empty()) return FTP_TRACE_RESULT((false));
    RemoteModeInfo after;
    return FTP_TRACE_RESULT((LookupRemoteMode(path, after, cache) && after.exists && after.directory == directory && after.mode == mode));
}

// Keep the existing single-object editor's immediate verification contract.
bool SetRemoteMode(const Text& path, bool directory, const Text& requested)
{
    FTP_TRACE();
    return FTP_TRACE_RESULT((ApplyRemoteMode(path, requested) && VerifyRemoteMode(path, directory, requested)));
}

bool SyncLocalMode(const Text& local, const Text& mode)
{
    FTP_TRACE();
    if (ReadLocalMode(local) == mode && !mode.empty())
    { if (activeDownload) AddLog("log.chmod_unchanged", local + _T(" = ") + mode); return FTP_TRACE_RESULT((true)); }
    if (!WriteLocalMode(local, mode)) { AddLog("log.chmod_local_failed", local); return FTP_TRACE_RESULT((false)); }
    AddLog("log.chmod_synced", local + _T(" = ") + mode);
    return FTP_TRACE_RESULT((true));
}

// Upload uses command acknowledgement; manual CHMOD retains its independent verification.
bool FinishUploadMode(const UploadWork& w, bool directory, std::map<Text, RemoteModeInfo>& snapshot)
{
    FTP_TRACE();
    const Text desired = w.before.exists ? w.before.mode : w.localMode;
    FTP_TRACE_VALUE("upload_desired_mode_known", !desired.empty());
    // A server-assigned default cannot be inferred. No mode was requested;
    // leave local/remote mode unknown rather than inventing a default.
    if (desired.empty()) return FTP_TRACE_RESULT((true));
    // Existing directories have not been replaced by MKD or STOR. For other
    // objects explicitly set the required mode instead of reading it back.
    if (directory && w.before.exists) return FTP_TRACE_RESULT((SyncLocalMode(w.local, desired)));
    const bool acknowledged = ApplyRemoteMode(w.remote, desired);
    RecordUploadModeResult(snapshot, w.remote, acknowledged, desired);
    if (!acknowledged) { AddLog("log.chmod_preserve_failed", w.remote); return FTP_TRACE_RESULT((false)); }
    return FTP_TRACE_RESULT((SyncLocalMode(w.local, desired)));
}

