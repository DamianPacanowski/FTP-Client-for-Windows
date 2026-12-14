#include "Modules.h"

namespace {
using Status = DownloadEntryStatus;
bool SafeDirectory(const Text& path)
{
    FTP_TRACE();
    DWORD attrs = GetFileAttributes(path.c_str());
    return FTP_TRACE_RESULT((attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
        !(attrs & FILE_ATTRIBUTE_REPARSE_POINT)));
}

Text ParentPath(const Text& path)
{
    FTP_TRACE();
    const size_t split = path.find_last_of(_T('\\'));
    if (split == Text::npos) return Text();
    // Preserve the backslash in a drive root (C:\).
    return path.substr(0, split == 2 && path[1] == _T(':') ? split + 1 : split);
}

// Path safety and overwrite decisions are preparation, not transfer-time
// metadata verification. No remote commands are executed here.
bool CreateStageFile(const DownloadPlan& plan, const Text& target, Text& path);

bool CreateStageFile(const DownloadPlan& plan, const Text& target, Text& path)
{
    FTP_TRACE();
    const Text parent = ParentPath(target);
    if (!SafeDirectory(parent)) return FTP_TRACE_RESULT((false));
    for (unsigned attempt = 0; attempt < 16; ++attempt)
    {
        TCHAR temp[MAX_PATH] = {};
        if (!GetTempFileName(parent.c_str(), _T("ftp"), 0, temp)) return FTP_TRACE_RESULT((false));
        if (!plan.containsLocal(temp)) { path = temp; return FTP_TRACE_RESULT((true)); }
        // A temporary name must never coincide with a planned real target.
        if (!DeleteFile(temp)) return FTP_TRACE_RESULT((false));
    }
    return FTP_TRACE_RESULT((false));
}

}

void PrepareDownloadTargets(const DownloadPlan& plan, const Text& localBase, std::vector<DownloadEntryState>& states)
{
    FTP_TRACE();
    const auto& entries = plan.entries();
    FTP_TRACE_VALUE("manifest_entries", entries.size());
    FTP_TRACE_VALUE("state_entries", states.size());
    if (!SafeDirectory(localBase))
    { AddLog("log.download_compare_failed", localBase); CancelActiveDownload(); return; }
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (DownloadCancelled()) break;
        const auto& entry = entries[i]; auto& state = states[i];
        bool ok = entry.parent == DownloadPlan::noParent || states[entry.parent].status == Status::Ready;
        ok = ok && SafeDirectory(ParentPath(entry.local));
        if (ok)
        {
            const DWORD attrs = GetFileAttributes(entry.local.c_str());
            const DWORD error = attrs == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_SUCCESS;
            state.existed = attrs != INVALID_FILE_ATTRIBUTES;
            if (state.existed)
                ok = !(attrs & FILE_ATTRIBUTE_REPARSE_POINT) &&
                    (((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) == entry.directory);
            else ok = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
        }
        if (ok && entry.directory && !state.existed)
            ok = CreateDirectory(entry.local.c_str(), NULL) != FALSE;
        if (ok && !entry.directory && state.existed && !ConfirmDownloadOverwrite(entry.local))
        {
            state.status = Status::Skipped;
            CountDownloadFile(false, true);
            continue;
        }
        if (ok && !entry.directory && !CreateStageFile(plan, entry.local, state.temp))
        { AddLog("log.temp_failed", entry.local); ok = false; }
        state.status = ok ? Status::Ready : Status::Failed;
        if (!ok)
        { CountDownloadFile(false, false, entry.directory); AddLog("log.download_failed", entry.remote); }
        else if (entry.directory) CompleteProgressEntry(true);
    }
}

// Local mutations only. OperationModule invokes CompareModule before/after.
bool CommitDownloadedFile(const DownloadPlan::Entry& entry, DownloadEntryState& state)
{
    FTP_TRACE();
    // Set CHMOD on the staged object before publishing it. A failure leaves
    // the old destination untouched. The ADS is not an NTFS ACL.
    if (!state.mode.writeLocal || !WriteLocalMode(state.temp, state.mode.desired))
    { AddLog("log.chmod_local_failed", entry.local); return FTP_TRACE_RESULT((false)); }
    if (!MoveFileEx(state.temp.c_str(), entry.local.c_str(), state.existed ? MOVEFILE_REPLACE_EXISTING : 0))
    { AddLog("log.move_failed", entry.local); return FTP_TRACE_RESULT((false)); }
    state.temp.clear();
    return FTP_TRACE_RESULT((true));
}

bool CommitDownloadedMode(const DownloadPlan::Entry& entry, const DownloadEntryState& state)
{
    FTP_TRACE();
    // Verify a predetermined no-change result locally, do not recalculate it.
    if (!state.mode.writeLocal) return FTP_TRACE_RESULT(ReadLocalMode(entry.local) == state.mode.desired);
    return FTP_TRACE_RESULT(SyncLocalMode(entry.local, state.mode.desired));
}

bool DiscardDownloadStage(DownloadEntryState& state)
{
    FTP_TRACE();
    if (state.temp.empty()) return FTP_TRACE_RESULT((true));
    if (DeleteFile(state.temp.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND)
    { state.temp.clear(); return FTP_TRACE_RESULT((true)); }
    return FTP_TRACE_RESULT((false));
}

void CleanupDownloadStages(std::vector<DownloadEntryState>& states)
{
    FTP_TRACE();
    // Best-effort cleanup at scope exit, as in the previous release.
    for (auto& state : states) if (!state.temp.empty()) DeleteFile(state.temp.c_str());
}

// BEGIN LOCAL MODE COMMIT IO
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

bool SyncLocalMode(const Text& local, const Text& mode)
{
    FTP_TRACE();
    if (ReadLocalMode(local) == mode && !mode.empty())
    { if (activeDownload) FTP_DETAIL_LOG("log.chmod_unchanged", local + _T(" = ") + mode); return FTP_TRACE_RESULT((true)); }
    if (!WriteLocalMode(local, mode)) { AddLog("log.chmod_local_failed", local); return FTP_TRACE_RESULT((false)); }
    FTP_DETAIL_LOG("log.chmod_synced", local + _T(" = ") + mode);
    return FTP_TRACE_RESULT((true));
}

