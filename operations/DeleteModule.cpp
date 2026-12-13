#include "../core/Modules.h"

bool DeleteLocalTree(const Text& path, bool directory, unsigned depth)
{
    FTP_TRACE();
    if (depth >= 128) return FTP_TRACE_RESULT((false));
    DWORD attrs = GetFileAttributes(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
        ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) != directory) return FTP_TRACE_RESULT((false));
    if (!directory) return FTP_TRACE_RESULT((DeleteFile(path.c_str()) != FALSE));
    std::vector<TreeEntry> children;
    if (!ReadLocalChildren(path, children)) return FTP_TRACE_RESULT((false));
    bool ok = true;
    for (const auto& child : children)
        if (!DeleteLocalTree(JoinPath(path, child.name, _T('\\')), child.directory, depth + 1)) ok = false;
    return FTP_TRACE_RESULT((ok && RemoveDirectory(path.c_str()) != FALSE));
}

CurlJob RemoteDeleteJob(const Text& path)
{
    FTP_TRACE();
    if (IsSftpSession())
    {
        const Text command = SftpMutation(_T("DELE "), path);
        if (command.empty()) return {Text(), _T("DELE ") + path, 135000};
        return {_T("--head -o NUL -Q ") + QuoteArg(command) + _T(" ") +
                BuildCurlAuthAndUrl(_T("/")), _T("DELE ") + path, 135000};
    }
    // Quote paths are relative to the login directory, as before. No CWD is
    // issued by these root-only command transfers, even when reused.
    return {_T("--head --ftp-method nocwd -o NUL -Q ") + QuoteArg(_T("DELE ") + path.substr(1)) + _T(" ") +
            BuildCurlAuthAndUrl(_T("/")), _T("DELE ") + path, 135000};
}

