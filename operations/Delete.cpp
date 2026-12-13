#include "../core/Modules.h"

bool DeleteLocalTree(const Text& path, bool directory, unsigned depth)
{
    if (depth >= 128) return false;
    DWORD attrs = GetFileAttributes(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
        ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) != directory) return false;
    if (!directory) return DeleteFile(path.c_str()) != FALSE;
    std::vector<TreeEntry> children;
    if (!ReadLocalChildren(path, children)) return false;
    bool ok = true;
    for (const auto& child : children)
        if (!DeleteLocalTree(JoinPath(path, child.name, _T('\\')), child.directory, depth + 1)) ok = false;
    return ok && RemoveDirectory(path.c_str()) != FALSE;
}

bool ConfirmDeletion(HWND hwnd, bool remote, const std::vector<SelectedEntry>& entries)
{
    Text value = FromBytes(std::to_string(entries.size()));
    if (entries.size() == 1) value += _T(" - ") + entries.front().name;
    return Confirm(hwnd, "dialog.confirm_delete", remote ? "dialog.confirm_remote_batch" : "dialog.confirm_local_batch", value);
}

void DeleteLocalSelected(HWND hwnd)
{
    const auto entries = SelectedEntries(hLocalList);
    if (entries.empty()) { AddLog("log.select_local_delete"); return; }
    if (!ConfirmDeletion(hwnd, false, entries)) return;
    for (const auto& entry : entries)
    {
        bool ok = IsSafeLocalName(entry.name) && DeleteLocalTree(BuildLocalFullPath(entry.name.c_str()), entry.kind == KIND_FOLDER);
        AddLog(ok ? "log.local_deleted" : "log.local_delete_failed", entry.name);
    }
    LoadLocalDirectory();
}

CurlJob RemoteDeleteJob(const Text& path)
{
    // Quote paths are relative to the login directory, as before. No CWD is
    // issued by these root-only command transfers, even when reused.
    return {_T("--head --ftp-method nocwd -o NUL -Q ") + QuoteArg(_T("DELE ") + path.substr(1)) + _T(" ") +
            BuildCurlAuthAndUrl(_T("/")), _T("DELE ") + path, 135000};
}

std::vector<bool> DeleteRemoteGroup(const Text& parent, const std::vector<TreeEntry>& entries, const OperationTreePlan& plan, unsigned depth)
{
    std::vector<bool> results(entries.size(), false);
    if (depth >= 128 || OperationStopRequested()) return results;
    DiscoverProgressEntries(entries.size());
    std::vector<CurlJob> jobs;
    std::vector<size_t> indexes;
    auto flush = [&]() {
        if (jobs.empty()) return;
        auto done = RunCurlJobs(jobs);
        ConfirmedBatch confirmed;
        for (bool ok : done) if (ok) confirmed.add(1);
        // Replace the live preview atomically with the existing final counters.
        if (activeDownload) activeDownload->deleteLive = DeleteLiveCounts{};
        for (size_t i = 0; i < indexes.size(); ++i)
        {
            results[indexes[i]] = done[i];
            CountDownloadFile(done[i], false, false, false);
            AddLog(done[i] ? "log.remote_deleted" : "log.remote_delete_failed", jobs[i].stage.substr(5));
        }
        RecordConfirmedBatch(confirmed);
        jobs.clear(); indexes.clear();
    };
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) break;
        if (entries[i].directory) continue;
        if (!IsSafeRemoteName(entries[i].name)) { CountDownloadFile(false); continue; }
        jobs.push_back(RemoteDeleteJob(JoinPath(parent, entries[i].name, _T('/'))));
        indexes.push_back(i);
        if (jobs.size() >= CURL_BATCH_LIMIT) flush();
    }
    if (!OperationStopRequested()) flush();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) break;
        if (!entries[i].directory) continue;
        if (!IsSafeRemoteName(entries[i].name)) { CompleteProgressEntry(true); continue; }
        Text path = JoinPath(parent, entries[i].name, _T('/'));
        std::vector<TreeEntry> children;
        RemoteListingCache cache;
        if (!ReadRemoteChildren(path, children, &cache) || !MatchesOperationPlan(plan, path, children)) { AddLog("log.remote_listing_unsafe"); CountDownloadFile(false, false, true); continue; }
        auto deleted = DeleteRemoteGroup(path, children, plan, depth + 1);
        if (!OperationStopRequested() && std::find(deleted.begin(), deleted.end(), false) == deleted.end())
            results[i] = RemoteCommand(_T("RMD "), path);
        CountDownloadFile(results[i], false, true);
        if (results[i]) { ConfirmedBatch confirmed; confirmed.add(1); RecordConfirmedBatch(confirmed); }
        AddLog(results[i] ? "log.remote_deleted" : "log.remote_delete_failed", path);
    }
    return results;
}

void DeleteRemoteSelected(HWND hwnd)
{
    if (!isConnected) { AddLog("log.connect_first"); return; }
    const auto entries = SelectedEntries(hRemoteList);
    if (entries.empty()) { AddLog("log.select_remote_delete"); return; }
    if (!ConfirmDeletion(hwnd, true, entries)) return;
    DownloadSession session(hwnd, OperationKind::Delete);
    if (!session.ready()) { AddLog("log.operation_progress_failed"); return; }
    if (!VerifyRemoteSelection(entries)) { AddLog("log.remote_listing_unsafe"); LogMutationSummary(session); return; }
    std::vector<TreeEntry> targets;
    std::vector<size_t> indexes;
    std::vector<bool> results(entries.size(), false);
    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].kind != KIND_UNSUPPORTED && IsSafeRemoteName(entries[i].name))
        { targets.push_back({entries[i].name, entries[i].kind == KIND_FOLDER}); indexes.push_back(i); }
    OperationTreePlan plan;
    if (!FinishOperationPlan(currentRemotePath, targets, true, plan)) { LogMutationSummary(session); return; }
    auto deleted = DeleteRemoteGroup(currentRemotePath, targets, plan);
    LogMeasuredTransfer(std::find(deleted.begin(), deleted.end(), false) == deleted.end());
    UpdateDownloadProgress(true);
    for (size_t i = 0; i < indexes.size(); ++i) results[indexes[i]] = deleted[i];
    for (size_t i = 0; i < entries.size(); ++i)
        AddLog(results[i] ? "log.remote_deleted" : "log.remote_delete_failed", entries[i].name);
    LoadRemoteDirectory();
    LogMutationSummary(session);
}
