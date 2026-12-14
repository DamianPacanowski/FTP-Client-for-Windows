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

