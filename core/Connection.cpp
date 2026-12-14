#include "Modules.h"

bool isConnected = false;
Text sftpPrivateKey, sftpHostFingerprint;
bool IsSftpSession()
{
    FTP_TRACE();
    return SendMessage(hProtocol, CB_GETCURSEL, 0, 0) == 2;
}


// Session-local AUTO fallback; reset for every explicit connection.
bool forceClassicPassive = false;

// Do not overwrite an unreadable or malformed profile file.
std::basic_string<TCHAR> currentRemotePath = _T("/");

bool ReadInitialListingWithTrace(const Text& dirPath, std::string& rawOutput, DWORD& code)
{
    FTP_TRACE();
    if (IsSftpSession())
    {
        // Never expose SSH authentication/key diagnostics in the operation log.
        const bool ok = RunSystemCurl(BuildCurlAuthAndUrl(dirPath), rawOutput, _T("LIST ") + dirPath,
                                       false, 135000, nullptr, &code);
        if (!ok) LogCurlFailure(_T("LIST ") + dirPath, code);
        return FTP_TRACE_RESULT((ok));
    }
    std::string trace;
    if (!OperationDiagnosticsEnabled()) {
        // Preserve the initial LIST stdout/stderr separation, without verbose
        // tracing, credential collection, formatting or trace retention.
        const bool ok = RunSystemCurl(BuildCurlAuthAndUrl(dirPath), rawOutput, _T("LIST ") + dirPath,
                                       false, 135000, nullptr, &code, &trace);
        if (!ok) LogCurlFailure(_T("LIST ") + dirPath, code);
        return ok;
    }
    const bool classic = forceClassicPassive;
    TCHAR user[128] = {}, pass[128] = {};
    GetWindowText(hLogin, user, 128);
    GetWindowText(hPassword, pass, 128);
    std::vector<std::string> secrets = {ToUtf8(user), ToUtf8(pass)};
#ifndef UNICODE
    secrets.push_back(user); secrets.push_back(pass);
#endif
    const RateTime started = RateClock();
    const bool ok = RunSystemCurl(BuildCurlAuthAndUrl(dirPath), rawOutput, _T("LIST ") + dirPath,
                                  false, 135000, nullptr, &code, &trace);
    std::string header = classic ? "PASV/IPv4 (--ftp-pasv --disable-epsv --ipv4)" : "AUTO (--ftp-pasv; EPSV preferred)";
    header += " | curl: " + std::to_string(code) + " | " + DurationSeconds(ElapsedMicroseconds(RateClock() - started)) + " s\r\n";
    const std::string safe = SanitizeConnectTrace(trace, secrets);
    AddLog("log.connect_trace", FromBytes(header + (safe.empty() ? "[no diagnostic lines]" : safe)));
    if (!ok) LogCurlFailure(_T("LIST ") + dirPath, code);
    return FTP_TRACE_RESULT((ok));
}

void ConnectServer()
{
    FTP_TRACE();
    if (isConnected)
    {
        AddLog("log.already_connected");
        return;
    }

    TCHAR host[256] = {}, port[16] = {};
    GetWindowText(hHost, host, 256);
    GetWindowText(hPort, port, 16);
    TCHAR* end = NULL;
    long portNumber = _tcstol(port, &end, 10);
    Text hostText(host);
    if (hostText.empty() || hostText.find_first_of(_T(" /\\?&#@\r\n\t%")) != Text::npos ||
        !end || *end || portNumber < 1 || portNumber > 65535)
    { AddLog("log.invalid_connection"); return; }
    int protoIdx = (int)SendMessage(hProtocol, CB_GETCURSEL, 0, 0);
    if (protoIdx < 0 || protoIdx > 2) { AddLog("log.invalid_connection"); return; }
    sftpPrivateKey.clear(); sftpHostFingerprint.clear(); SetSftpCurlExecutable(Text());
    forceClassicPassive = false;
    if (protoIdx == 2)
    {
        TCHAR user[128] = {};
        GetWindowText(hLogin, user, 128);
        if (!user[0] || Text(user).find_first_of(_T(":\r\n")) != Text::npos)
        { AddLog("log.invalid_connection"); return; }
        AddLog("log.connect_sftp");
        if (!SupportsSftp())
        {
            AddLog("log.sftp_backend");
            Text backend;
            if (!ChooseSftpCurl(GetParent(hHost), backend)) return;
            SetSftpCurlExecutable(backend);
            if (!SupportsSftp()) { AddLog("log.sftp_backend"); SetSftpCurlExecutable(Text()); return; }
        }
        if (!ConfigureSftpConnection(GetParent(hHost), sftpHostFingerprint, sftpPrivateKey))
        { sftpPrivateKey.clear(); sftpHostFingerprint.clear(); SetSftpCurlExecutable(Text()); return; }
    }
    else
    {
        AddLog(protoIdx == 1 ? "log.connect_ftps" : "log.connect_ftp");
        AddLog("log.data_mode_auto");
    }

    connectedProfileIndex = -1;
    int profileIndex = FindConnectingProfile(host, port, protoIdx);
    currentRemotePath = _T("/");
    if (LoadRemoteDirectory(true))
    {
        isConnected = true;
        connectedProfileIndex = profileIndex;
        if (connectedProfileIndex >= 0)
        {
            const Text savedPath = profiles[connectedProfileIndex].localPath;
            if (savedPath.empty()) RememberConnectedLocalPath();
            else if (IsUsableProfileLocalPath(savedPath))
            {
                StringCchCopy(currentLocalPath, MAX_PATH, savedPath.c_str());
                LoadLocalDirectory();
            }
            else AddLog("log.profile_local_unavailable", savedPath);
        }
        UpdateConnectionControls();
        UpdatePanelTitles();
        AddLog("log.connected");
    }
    else
    {
        AddLog("log.connect_failed");
        sftpPrivateKey.clear(); sftpHostFingerprint.clear(); SetSftpCurlExecutable(Text());
    }
}

void DisconnectServer()
{
    FTP_TRACE();
    sftpPrivateKey.clear(); sftpHostFingerprint.clear(); SetSftpCurlExecutable(Text());
    forceClassicPassive = false;
    connectedProfileIndex = -1;
    isConnected = false;
    currentRemotePath = _T("/");
    ListView_DeleteAllItems(hRemoteList);
    remoteDisplay.clear();
    UpdateConnectionControls();
    UpdatePanelTitles();
    AddLog("log.disconnected");
}
