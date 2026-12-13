#include "../core/Modules.h"

namespace {
using Status = DownloadEntryStatus;

void SetPhase(DownloadPhase phase, const char* key)
{
    if (!activeDownload) return;
    auto& p = *activeDownload;
    p.downloadPhase = phase;
    p.stage = Tr(key); p.stageStarted = GetTickCount64();
    AddLog("log.download_phase", p.stage);
    UpdateDownloadProgress(true);
}

bool SafeDirectory(const Text& path)
{
    DWORD attrs = GetFileAttributes(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
        !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
}

Text ParentPath(const Text& path)
{
    const size_t split = path.find_last_of(_T('\\'));
    if (split == Text::npos) return Text();
    // Preserve the backslash in a drive root (C:\).
    return path.substr(0, split == 2 && path[1] == _T(':') ? split + 1 : split);
}

// Path safety and overwrite decisions are preparation, not transfer-time
// metadata verification. No remote commands are executed here.
bool CreateStageFile(const DownloadPlan& plan, const Text& target, Text& path);

void PrepareTargets(const DownloadPlan& plan, const Text& localBase, std::vector<DownloadEntryState>& states)
{
    const auto& entries = plan.entries();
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

bool CreateStageFile(const DownloadPlan& plan, const Text& target, Text& path)
{
    const Text parent = ParentPath(target);
    if (!SafeDirectory(parent)) return false;
    for (unsigned attempt = 0; attempt < 16; ++attempt)
    {
        TCHAR temp[MAX_PATH] = {};
        if (!GetTempFileName(parent.c_str(), _T("ftp"), 0, temp)) return false;
        if (!plan.containsLocal(temp)) { path = temp; return true; }
        // A temporary name must never coincide with a planned real target.
        if (!DeleteFile(temp)) return false;
    }
    return false;
}

// Transport only. Sequential groups are formed from the immutable manifest
// across directory boundaries, retaining the validated single-file fallback.
// No LIST, NLST, MLSD, CHMOD or expected-size comparison occurs in this phase.
bool ReceiveTree(const DownloadPlan& plan, std::vector<DownloadEntryState>& states)
{
    const auto& entries = plan.entries();
    std::vector<DownloadCurlJob> jobs;
    std::vector<size_t> indexes;
    auto flush = [&]() {
        if (jobs.empty()) return;
        auto results = RunDownloadJobs(jobs);
        for (size_t j = 0; j < indexes.size(); ++j)
        {
            auto& state = states[indexes[j]];
            if (results[j])
            {
                state.status = Status::Received;
                if (activeDownload) ++activeDownload->receivedFiles;
                CompleteProgressEntry(false, false);
            }
            else
            {
                state.status = DownloadCancelled() ? Status::Skipped : Status::Failed;
                CountDownloadFile(false, DownloadCancelled(), false, false);
                AddLog("log.download_failed", entries[indexes[j]].remote);
            }
        }
        jobs.clear(); indexes.clear();
        UpdateDownloadProgress(true);
    };
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (DownloadCancelled()) break;
        auto& state = states[i];
        if (entries[i].directory || state.status != Status::Ready) continue;
        jobs.push_back(MakeDownloadCurlJob(entries[i].remote, state.temp)); indexes.push_back(i);
        if (jobs.size() >= CURL_BATCH_LIMIT) flush();
    }
    flush(); // RunDownloadJobs respects cancellation, even for an unstarted final batch.
    bool all = !DownloadCancelled();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const auto s = states[i].status;
        if (entries[i].directory ? s != Status::Ready : s != Status::Received) all = false;
    }
    return all;
}

struct TempCleanup {
    std::vector<DownloadEntryState>& states;
    ~TempCleanup() {
        for (const auto& s : states) if (!s.temp.empty()) DeleteFile(s.temp.c_str());
    }
};
}

void DownloadFile()
{
    if (!isConnected) { AddLog("log.connect_first"); return; }
    const auto selected = SelectedEntries(hRemoteList);
    if (selected.empty()) { AddLog("log.select_download"); return; }
    DownloadSession session(GetParent(hLog));
    if (!session.ready()) { AddLog("log.download_progress_failed"); return; }
    auto& p = session.progress;
    SetPhase(DownloadPhase::Listing, "download.phase_listing");
    const Text localBase = currentLocalPath;
    const Text remoteBase = currentRemotePath;
    DownloadPlan plan;
    const ULONGLONG listingStart = GetTickCount64();
    if (!BuildDownloadPlan(remoteBase, localBase, selected, plan))
    { if (DownloadCancelled()) AddLog("log.download_cancelled"); return; }
    const ULONGLONG listingTime = GetTickCount64() - listingStart;
    p.totalFiles = plan.files(); p.totalFolders = plan.folders(); p.overallKnown = true;
    DiscoverProgressEntries(plan.entries().size());
    AddLog("log.download_manifest", Format("download.manifest_values", {
        RateAmount(plan.files()), RateAmount(plan.folders()), RateAmount(plan.bytes())}));
    for (const auto& entry : selected) AddLog("log.downloading", entry.name);
    std::vector<DownloadEntryState> states(plan.entries().size());
    TempCleanup cleanup{states};
    SetPhase(DownloadPhase::Prepare, "download.phase_prepare");
    const ULONGLONG prepareStart = GetTickCount64();
    PrepareTargets(plan, localBase, states);
    const ULONGLONG prepareTime = GetTickCount64() - prepareStart;
    bool supported = true;
    for (const auto& entry : selected) if (entry.kind == KIND_UNSUPPORTED) { supported = false; ++p.failed; }
    const ULONGLONG transferStart = GetTickCount64();
    bool allTransferred = false;
    if (!DownloadCancelled())
    {
        SetPhase(DownloadPhase::Transfer, "download.phase_transfer");
        p.rate.begin(plan.bytes(), true, RateClock());
        allTransferred = ReceiveTree(plan, states);
        // Freeze the transfer-only time before any final size, tree or CHMOD comparison.
        LogMeasuredTransfer(allTransferred && supported);
    }
    const ULONGLONG transferTime = GetTickCount64() - transferStart;
    SetPhase(DownloadPhase::Compare, "download.phase_compare");
    const ULONGLONG comparisonStart = GetTickCount64();
    CompareDownloadedTree(plan, localBase, states);
    p.finalizeMs += GetTickCount64() - comparisonStart;
    SetPhase(DownloadPhase::Done, "download.phase_done");
    std::vector<bool> results(selected.size(), false);
    for (size_t i = 0; i < plan.entries().size(); ++i)
        if (plan.entries()[i].parent == DownloadPlan::noParent)
            results[plan.entries()[i].root] = states[i].status == Status::Verified;
    for (size_t i = 0; i < selected.size(); ++i)
        AddLog(results[i] ? "log.download_ok" : "log.download_failed", selected[i].name);
    if (DownloadCancelled()) AddLog("log.download_cancelled");
    AddLog("log.download_summary", Format("download.progress_counts", {
        RateAmount(p.saved), RateAmount(p.failed), RateAmount(p.skipped)}));
    AddLog("log.download_timing", Format("download.timing_values", {
        RateAmount(GetTickCount64() - p.started), RateAmount(p.listingMs), RateAmount(p.listingProcesses),
        RateAmount(p.retrMs), RateAmount(p.retrProcesses), RateAmount(p.finalizeMs)}));
    AddLog("log.download_phases", Format("download.phase_values", {RateAmount(listingTime),
        RateAmount(prepareTime), RateAmount(transferTime), RateAmount(p.finalizeMs)}));
    UpdateDownloadProgress(true);
    LoadLocalDirectory();
}
