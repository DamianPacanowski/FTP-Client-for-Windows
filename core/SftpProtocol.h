#pragma once
// SFTP wire options; Text, _T and diagnostic macros supplied by the caller.
// Keep logical FTP stage names for the existing measurement ledger.
inline bool SftpFingerprint(Text& value)
{
    FTP_TRACE();
    if (value.compare(0, 7, _T("SHA256:")) == 0) value.erase(0, 7);
    if (value.size() == 43) value += _T('=');
    if (value.size() != 44 || value.back() != _T('=')) return false;
    if (value.substr(0, 43).find_first_not_of(_T("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/")) != Text::npos) return false;
    return Text(_T("AEIMQUYcgkosw048")).find(value[42]) != Text::npos;
}
inline bool CurlAdvertisesSftp(const std::string& raw)
{
    FTP_TRACE();
    std::istringstream input(raw); std::string line;
    while (std::getline(input, line)) if (line.compare(0, 10, "Protocols:") == 0)
    {
        std::istringstream words(line.substr(10)); std::string word;
        while (words >> word) if (word == "sftp") return true;
    }
    return false;
}
// libcurl interprets the quote grammar itself, not a remote shell. Reject
// dangerous or ambiguous components; quote whitespace and embedded quotes.
inline Text SftpQuotedPath(const Text& path)
{
    FTP_TRACE();
    if (path.size() <= 1 || path.front() != _T('/') || path.back() == _T('/')) return Text();
    for (auto c : path) if (static_cast<unsigned int>(c) < 32 || c == _T('\\') || c == _T('\x7f')) return Text();
    size_t i = 1;
    while (i < path.size())
    {
        size_t end = path.find(_T('/'), i);
        Text part = path.substr(i, end == Text::npos ? Text::npos : end-i);
        if (part.empty() || part == _T(".") || part == _T("..") || (i == 1 && part == _T("~"))) return Text();
        if (end == Text::npos) break;
        i = end+1;
    }
    Text out = _T("\"");
    for (auto c : path) { if (c == _T('"') || c == _T('\'')) out += _T('\\'); out += c; }
    return out + _T("\"");
}
inline Text SftpMutation(const Text& verb, const Text& path)
{
    FTP_TRACE();
    const Text arg = SftpQuotedPath(path);
    if (arg.empty()) return Text();
    if (verb == _T("MKD ")) return _T("mkdir ") + arg;
    if (verb == _T("RMD ")) return _T("rmdir ") + arg;
    if (verb == _T("DELE ")) return _T("rm ") + arg;
    if (verb.compare(0, 11, _T("SITE CHMOD ")) == 0 && verb.back() == _T(' '))
    {
        Text mode = verb.substr(11, verb.size()-12);
        if ((mode.size() == 3 || mode.size() == 4) && mode.find_first_not_of(_T("01234567")) == Text::npos)
            return _T("chmod ") + mode + _T(" ") + arg;
    }
    return Text();
}
inline Text SftpListingWireArgs(const Text& logical)
{
    FTP_TRACE();
    const Text full = _T("--request \"LIST -a\" ");
    const Text names = _T("--list-only --request \"NLST -a\" ");
    if (logical.compare(0, full.size(), full) == 0) return logical.substr(full.size());
    if (logical.compare(0, names.size(), names) == 0) return _T("--list-only ") + logical.substr(names.size());
    return logical;
}
