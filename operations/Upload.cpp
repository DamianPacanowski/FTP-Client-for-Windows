#include "../core/Modules.h"

// A pre-existing server mode always wins. Only an explicitly set local mode
// can initialize a NEW server object; an unset local mode uses server defaults.
bool FinalizeUploadMode(const Text& local, const Text& remote, bool directory,
                        const RemoteModeInfo& before, const Text& localMode,
                        RemoteListingCache* afterCache, RemoteModeInfo* observedAfter)
{
    RemoteModeInfo after;
    if (!LookupRemoteMode(remote, after, afterCache) || !after.exists || after.directory != directory)
    { AddLog("log.chmod_preserve_failed", remote); return false; }
    if (observedAfter) *observedAfter = after;
    Text desired = before.exists ? before.mode : localMode;
    AddLog("log.chmod_compare", Format("chmod.compare_after", {remote,
        desired.empty() ? Text(_T("-")) : desired, after.mode}));
    if (!desired.empty() && after.mode != desired)
    {
        if (!SetRemoteMode(remote, directory, desired))
        { AddLog("log.chmod_preserve_failed", remote); return false; }
        after.mode = desired;
        AddLog("log.chmod_remote_ok", remote + _T(" = ") + desired);
    }
    return SyncLocalMode(local, after.mode);
}

std::vector<bool> UploadGroup(const Text& localParent, const Text& remoteParent,
                              const std::vector<TreeEntry>& entries, const OperationTreePlan& plan, unsigned depth, bool parentAlreadyExisted)
{
    std::vector<bool> results(entries.size(), false);
    if (depth >= 128 || OperationStopRequested()) return results;
    DiscoverProgressEntries(entries.size());
    std::vector<UploadWork> work(entries.size());
    {
        RemoteListingCache beforeCache;
        if (parentAlreadyExisted && !entries.empty() &&
            std::all_of(entries.begin(), entries.end(), [](const TreeEntry& e){ return !e.name.empty() && e.name[0] != _T('.'); }))
            PrefetchListingPair(remoteParent, false, &beforeCache);
        for (size_t i = 0; i < entries.size(); ++i)
        {
            PumpDownloadMessages();
            if (OperationStopRequested()) break;
            const auto& entry = entries[i];
            if (!IsSafeLocalName(entry.name) || !IsSafeRemoteName(entry.name)) continue;
            auto& w = work[i];
            w.local = JoinPath(localParent, entry.name, _T('\\'));
            w.remote = JoinPath(remoteParent, entry.name, _T('/'));
            DWORD attrs = GetFileAttributes(w.local.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
                ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) != entry.directory) continue;
            if (!LookupRemoteMode(w.remote, w.before, &beforeCache) ||
                (w.before.exists && w.before.directory != entry.directory))
            { AddLog("log.chmod_lookup_failed", w.remote); continue; }
            w.localMode = ReadLocalMode(w.local);
            AddLog("log.chmod_compare", Format("chmod.compare_before", {w.remote,
                w.localMode.empty() ? Text(_T("-")) : w.localMode, w.before.exists ? w.before.mode : Text(_T("-"))}));
            if (w.before.exists && !SyncLocalMode(w.local, w.before.mode)) continue;
            w.ready = true;
        }
    }
    // Keep permission verification close to the data transfer, not at the end
    // of an entire tree. Separate snapshots before and after each batch.
    std::vector<CurlJob> jobs;
    std::vector<size_t> indexes;
    auto flush = [&]()
    {
        if (jobs.empty()) return;
        auto sent = RunCurlJobs(jobs);
        ConfirmedBatch confirmed;
        RemoteListingCache afterCache;
        if (std::find(sent.begin(), sent.end(), true) != sent.end())
            PrefetchListingPair(remoteParent, false, &afterCache);
        for (size_t j = 0; j < indexes.size(); ++j)
        {
            size_t i = indexes[j]; auto& w = work[i];
            // Even a failed overwrite may have affected the destination.
            RemoteModeInfo observedAfter;
            bool preserved = (sent[j] || w.before.exists) &&
                FinalizeUploadMode(w.local, w.remote, false, w.before, w.localMode, &afterCache, &observedAfter);
            // A successful STOR and an independently observed server file size.
            // CHMOD outcome is separate from the data already accepted by the server.
            if (sent[j]) confirmed.add(observedAfter.bytes,
                observedAfter.exists && !observedAfter.directory && observedAfter.bytesKnown);
            results[i] = sent[j] && preserved;
            CountDownloadFile(results[i]);
            AddLog(results[i] ? "log.upload_ok" : "log.upload_failed", w.remote);
        }
        RecordConfirmedBatch(confirmed);
        jobs.clear(); indexes.clear();
        UpdateWindow(GetParent(hLog));
    };
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) break;
        auto& w = work[i];
        if (entries[i].directory) continue;
        if (!w.ready) { CountDownloadFile(false); AddLog("log.upload_failed", entries[i].name); continue; }
        jobs.push_back({_T("-T ") + QuoteArg(w.local) + _T(" -o NUL ") + BuildCurlAuthAndUrl(w.remote), _T("STOR ") + w.remote});
        indexes.push_back(i);
        if (jobs.size() >= CURL_BATCH_LIMIT) flush();
    }
    if (!OperationStopRequested()) flush();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) break;
        auto& w = work[i];
        if (!entries[i].directory) continue;
        if (!w.ready) { CountDownloadFile(false, false, true); AddLog("log.upload_failed", entries[i].name); continue; }
        std::vector<TreeEntry> children;
        if (!ReadLocalChildren(w.local, children) || !MatchesOperationPlan(plan, w.local, children)) { CountDownloadFile(false, false, true); AddLog("log.upload_failed", w.remote); continue; }
        if (!w.before.exists && !RemoteCommand(_T("MKD "), w.remote)) { CountDownloadFile(false, false, true); AddLog("log.upload_failed", w.remote); continue; }
        auto uploaded = UploadGroup(w.local, w.remote, children, plan, depth + 1, w.before.exists);
        bool ok = std::find(uploaded.begin(), uploaded.end(), false) == uploaded.end();
        // Apply new directory modes only after uploading contents. A fresh
        // parent listing is required after recursion.
        RemoteListingCache afterCache;
        bool preserved = FinalizeUploadMode(w.local, w.remote, true, w.before, w.localMode, &afterCache);
        results[i] = ok && preserved;
        CountDownloadFile(results[i], false, true);
        AddLog(results[i] ? "log.upload_ok" : "log.upload_failed", w.remote);
    }
    return results;
}

void UploadFile()
{
    if (!isConnected) { AddLog("log.connect_first"); return; }
    const auto entries = SelectedEntries(hLocalList);
    if (entries.empty()) { AddLog("log.select_upload"); return; }
    DownloadSession session(GetParent(hLog), OperationKind::Upload);
    if (!session.ready()) { AddLog("log.operation_progress_failed"); return; }
    std::vector<TreeEntry> targets;
    for (const auto& entry : entries)
    {
        AddLog("log.uploading", entry.name);
        targets.push_back({entry.name, entry.kind == KIND_FOLDER});
    }
    UpdateWindow(GetParent(hLog));
    OperationTreePlan plan;
    if (!FinishOperationPlan(currentLocalPath, targets, false, plan)) { LogMutationSummary(session); return; }
    auto results = UploadGroup(currentLocalPath, currentRemotePath, targets, plan);
    LogMeasuredTransfer(std::find(results.begin(), results.end(), false) == results.end());
    UpdateDownloadProgress(true);
    for (size_t i = 0; i < entries.size(); ++i)
        AddLog(results[i] ? "log.upload_ok" : "log.upload_failed", entries[i].name);
    LoadRemoteDirectory();
    LoadLocalDirectory();
    LogMutationSummary(session);
}
