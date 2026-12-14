#include "Modules.h"
#include <cerrno>

// BEGIN CENTRAL LOG IMPLEMENTATION (also compiled against a test console).
namespace {
// This application runs its workflows on the UI thread. The stack is local
// to the thread so a nested call can identify its real caller, including UI
// reentrancy. No logging of the logging/rendering machinery itself.
thread_local OperationTraceScope* currentLogCall = nullptr;
thread_local bool renderingLog = false;
// One transient suffix, never a series of animation records in the export.
bool preparingActive = false;
ULONGLONG preparingStarted = 0;
size_t renderedPreparingChars = 0;
size_t renderedPreparingDots = 0;
size_t PreparingDots() noexcept
{
    return preparingActive ? static_cast<size_t>((GetTickCount64() - preparingStarted) / 1000 % 3 + 1) : 0;
}

struct LogErrorGuard {
    DWORD winError = GetLastError();
    int cError = errno;
    ~LogErrorGuard() { errno = cError; SetLastError(winError); }
};
struct LogRenderGuard {
    LogRenderGuard() { renderingLog = true; }
    ~LogRenderGuard() { renderingLog = false; }
};
long long LogNowUs() noexcept
{
    using Clock = std::chrono::steady_clock;
    static const auto origin = Clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - origin).count();
}
void StoreLog(LogEntry&& entry) noexcept
{
    try { logEntries.push_back(std::move(entry)); logDirty = true; }
    catch (...) { ++lostLogEntries; ++totalLostLogEntries; logDirty = true; }
}
const char* LogBasename(const char* path) noexcept
{
    if (!path) return "-";
    const char* base = path;
    for (; *path; ++path) if (*path == '/' || *path == '\\') base = path + 1;
    return base;
}
void AppendLogText(Text& text, const LogEntry& e)
{
    if (e.kind == LogEventKind::Message)
    {
        text += Format(e.key.c_str(), {e.value}) + _T("\r\n");
        return;
    }
    std::string line = "[+" + std::to_string(e.timestampUs) + " us #" + std::to_string(e.id);
    if (e.parentId) line += " parent=#" + std::to_string(e.parentId);
    line += "] ";
    if (e.kind == LogEventKind::Enter)
    {
        line += "ENTER ";
        if (e.parentId) { line += LogBasename(e.parentFile); line += "::"; line += e.parentFunction; line += " -> "; }
    }
    else if (e.kind == LogEventKind::Leave) line += "EXIT ";
    else line += "DATA ";
    line += LogBasename(e.file); line += "::"; line += e.function;
    if (e.kind == LogEventKind::Leave) line += " duration=" + std::to_string(e.durationUs) + " us";
    if (e.kind == LogEventKind::Value) { line += " "; line += e.detail; line += "=" + std::to_string(e.number); }
    text += FromBytes(line) + _T("\r\n");
}
// Only update a passive console which is already following the tail.
// This also applies to forced flushes and language rebuilds. The log store
// continues to receive every record while the user is reading or copying.
bool LogViewBusy() noexcept
{
    if (logMenuActive || GetFocus() == hLog || GetCapture() == hLog) return true;
    DWORD start = 0, end = 0;
    SendMessage(hLog, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    if (start != end) return true;
    if (!logUserScrolled) return false;
    SCROLLINFO scroll = {};
    scroll.cbSize = sizeof(scroll);
    scroll.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    if (!GetScrollInfo(hLog, SB_VERT, &scroll)) return false;
    const long long pageAdjustment = scroll.nPage > 0 ? static_cast<long long>(scroll.nPage) - 1 : 0;
    const long long bottom = (std::max)(static_cast<long long>(scroll.nMin),
        static_cast<long long>(scroll.nMax) - pageAdjustment);
    const bool away = static_cast<long long>(scroll.nPos) < bottom;
    if (!away) logUserScrolled = false;
    return away;
}
void FinishLogRender(size_t count) noexcept
{
    renderedLogEntries = count;
    logRebuildPending = false;
    logDirty = renderedLogEntries != logEntries.size() || lostLogEntries != 0;
    lastLogRender = GetTickCount64();
    const int end = GetWindowTextLength(hLog);
    SendMessage(hLog, EM_SETSEL, end, end);
    SendMessage(hLog, EM_SCROLLCARET, 0, 0);
}
// Caller already holds the rendering guard. All actual console writes live here.
void WriteLog(bool rebuild) noexcept
{
    LogErrorGuard errors;
    if (!logViewportReady || !hLog || !IsWindow(hLog)) return;
    LogRenderGuard guard;
    if (LogViewBusy()) return;
    try {
        const size_t count = logEntries.size();
        const size_t first = rebuild ? 0 : renderedLogEntries;
        const size_t dots = PreparingDots();
        if (!rebuild && count == first && !lostLogEntries && dots == renderedPreparingDots) return;
        Text preparing;
        if (dots) preparing = Format("log.preparing", {Text(dots, _T('.'))}) + _T("\r\n");
        Text text;
        for (size_t i = first; i < count; ++i) AppendLogText(text, logEntries[i]);
        if (lostLogEntries)
            text += FromBytes("[OperationModule] WARNING: records not retained (allocation failure): " + std::to_string(lostLogEntries)) + _T("\r\n");
        text += preparing;
        if (rebuild) {
            if (!SetWindowText(hLog, text.c_str())) return;
        } else if (!text.empty() || renderedPreparingChars) {
            const int before = GetWindowTextLength(hLog);
            const bool validTail = before >= 0 && static_cast<size_t>(before) >= renderedPreparingChars;
            const int base = validTail ? before - static_cast<int>(renderedPreparingChars) : 0;
            SendMessage(hLog, EM_SETSEL, base, before);
            // Some EDIT implementations reject replacement in read-only mode.
            // This synchronous update never leaves the edit writable to the user.
            SendMessage(hLog, EM_SETREADONLY, FALSE, 0);
            SendMessage(hLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
            SendMessage(hLog, EM_SETREADONLY, TRUE, 0);
            const int after = GetWindowTextLength(hLog);
            if (!validTail || after < base || static_cast<size_t>(after - base) != text.size()) {
                // Preserve previous behaviour if append is unsupported or truncated.
                Text complete;
                for (size_t i = 0; i < count; ++i) AppendLogText(complete, logEntries[i]);
                if (lostLogEntries)
                    complete += FromBytes("[OperationModule] WARNING: records not retained (allocation failure): " + std::to_string(lostLogEntries)) + _T("\r\n");
                complete += preparing;
                if (!SetWindowText(hLog, complete.c_str())) return;
            }
        }
        renderedPreparingChars = preparing.size();
        renderedPreparingDots = dots;
        lostLogEntries = 0;
        FinishLogRender(count);
    } catch (...) {
        // Diagnostics must not interrupt transfers or change their result.
        logDirty = true;
    }
}
} // namespace

OperationTraceScope::OperationTraceScope(const char* file, const char* function, bool enabled) noexcept
    : file_(file), function_(function)
{
    if (!OperationDiagnosticsEnabled() || !enabled || renderingLog) return;
    LogErrorGuard errors;
    parent_ = currentLogCall;
    id_ = ++nextLogCallId;
    started_ = LogNowUs();
    currentLogCall = this;
    LogEntry e;
    e.kind = LogEventKind::Enter; e.file = file_; e.function = function_;
    e.id = id_; e.timestampUs = started_;
    if (parent_) { e.parentId = parent_->id_; e.parentFile = parent_->file_; e.parentFunction = parent_->function_; }
    StoreLog(std::move(e));
}
OperationTraceScope::~OperationTraceScope() noexcept
{
    Finish();
}
void OperationTraceScope::Finish() noexcept
{
    if (!id_) return;
    LogErrorGuard errors;
    const long long now = LogNowUs();
    LogEntry e;
    e.kind = LogEventKind::Leave; e.file = file_; e.function = function_;
    e.id = id_; e.timestampUs = now; e.durationUs = now - started_;
    if (parent_) e.parentId = parent_->id_;
    currentLogCall = parent_;
    StoreLog(std::move(e));
    id_ = 0;
}
void SetOperationDiagnosticsEnabled(bool enabled) noexcept
{
    if (enabled == OperationDiagnosticsEnabled()) return;
    if (!enabled) {
        // Mark partial scopes at the switch boundary, never log their later destructors.
        while (currentLogCall) {
            OperationTraceValue("diagnostics_scope_truncated", 1);
            currentLogCall->Finish();
        }
    }
    operationDiagnosticsEnabled = enabled;
}
void OperationTraceValue(const char* label, std::uint64_t value) noexcept
{
    if (!OperationDiagnosticsEnabled() || renderingLog || !currentLogCall) return;
    LogErrorGuard errors;
    LogEntry e;
    e.kind = LogEventKind::Value; e.file = currentLogCall->file_; e.function = currentLogCall->function_;
    e.id = currentLogCall->id_; e.timestampUs = LogNowUs(); e.detail = label; e.number = value;
    if (currentLogCall->parent_) e.parentId = currentLogCall->parent_->id_;
    StoreLog(std::move(e));
}
void NoteLogViewportInput() noexcept
{
    if (!renderingLog) logUserScrolled = true;
}

// Serialize the store itself, not the EDIT contents. Bounded chunks; no
// message pumping or reentrancy while the immutable prefix is exported.
template<class Sink>
bool WriteLogSnapshot(Sink&& sink) noexcept
{
    if (renderingLog) return false;
    LogErrorGuard errors;
    LogRenderGuard guard;
    try {
        const size_t count = logEntries.size();
        const auto lost = totalLostLogEntries;
        if (!sink(std::string("\xEF\xBB\xBF"))) return false;
        Text chunk;
        for (size_t i = 0; i < count; ++i) {
            AppendLogText(chunk, logEntries[i]);
            if (chunk.size() >= 32768) {
                const auto bytes = ToUtf8(chunk);
                if (bytes.empty() || !sink(bytes)) return false;
                chunk.clear();
            }
        }
        if (lost) chunk += FromBytes("[OperationModule] WARNING: total records not retained: " + std::to_string(lost)) + _T("\r\n");
        if (!chunk.empty()) {
            const auto bytes = ToUtf8(chunk);
            if (bytes.empty() || !sink(bytes)) return false;
        }
        return true;
    } catch (...) { return false; }
}

void RenderLog() noexcept
{
    if (renderingLog) return;
    logRebuildPending = true;
    WriteLog(true);
}
void FlushOperationLog(bool force) noexcept
{
    if (renderingLog || (!logDirty && !logRebuildPending && !preparingActive && !renderedPreparingChars) || !hLog) return;
    LogErrorGuard errors;
    if (!force && GetTickCount64() - lastLogRender < 1000) return;
    WriteLog(logRebuildPending);
}
void AddLog(const char* key, const Text& value) noexcept
{
    if (renderingLog) return;
    LogErrorGuard errors;
    try {
        LogEntry e; e.key = key; e.value = value;
        e.timestampUs = LogNowUs();
        StoreLog(std::move(e));
    } catch (...) { ++lostLogEntries; ++totalLostLogEntries; logDirty = true; }
    FlushOperationLog(!deferLogRendering);
}
// Successful protocol command details are diagnostic-only, regardless of protocol.
// Failed results remain visible in both modes.
bool OperationCommandLogEnabled() noexcept
{
    return OperationDiagnosticsEnabled();
}
OperationPreparingScope::OperationPreparingScope() noexcept
{
    if (OperationDiagnosticsEnabled() || preparingActive) return;
    LogErrorGuard errors;
    owns_ = true;
    preparingStarted = GetTickCount64();
    preparingActive = true;
    FlushOperationLog(true);
}
OperationPreparingScope::~OperationPreparingScope() noexcept { Finish(); }
void OperationPreparingScope::Finish() noexcept
{
    if (!owns_) return;
    LogErrorGuard errors;
    owns_ = false;
    preparingActive = false;
    // One stable entry for copy/export. The renderer replaces the transient suffix.
    try { AddLog("log.preparing", _T("...")); } catch (...) {}
    FlushOperationLog(true);
}
// END CENTRAL LOG IMPLEMENTATION

void ExportOperationLog(HWND hwnd)
{
    FTP_TRACE();
    if (activeDownload) return;
    Text path;
    if (!ChooseLogExportPath(hwnd, path)) return;
    bool ok = false;
    const size_t snapshotCount = logEntries.size();
    HANDLE file = CreateFile(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        ok = WriteLogSnapshot([&](const std::string& bytes) {
            size_t offset = 0;
            while (offset < bytes.size()) {
                DWORD written = 0;
                DWORD size = static_cast<DWORD>((std::min)(bytes.size() - offset, size_t(65536)));
                if (!WriteFile(file, bytes.data() + offset, size, &written, NULL) || !written) return false;
                offset += written;
            }
            return true;
        });
        if (ok) ok = FlushFileBuffers(file) != FALSE;
        if (!CloseHandle(file)) ok = false;
        if (!ok) DeleteFile(path.c_str());
    }
    FTP_TRACE_VALUE("export_result", ok);
    FTP_TRACE_VALUE("export_snapshot_records", snapshotCount);
    ReportLogExport(hwnd, ok);
}


// BEGIN APPLICATION LIFECYCLE
int RunApplication(HINSTANCE hInstance, int nCmdShow)
{
    FTP_TRACE();
    logViewportReady = false;
    logUserScrolled = false;
    if (!InitLanguages())
    {
        FTP_TRACE_VALUE("startup_language_failed", 1);
        ShowStartupLanguageError();
        FTP_TRACE_VALUE("exit_code_u32", 1);
        return 1;
    }
    if (!RegisterMainWindow(hInstance))
    {
        FTP_TRACE_VALUE("startup_register_failed", 1);
        FTP_TRACE_VALUE("exit_code_u32", 0);
        return 0;
    }
    HWND hwnd = CreateMainWindow(hInstance);
    if (!hwnd)
    {
        FTP_TRACE_VALUE("startup_window_failed", 1);
        ReleaseInterfaceResources();
        FTP_TRACE_VALUE("exit_code_u32", 0);
        return 0;
    }
    ShowMainWindow(hwnd, nCmdShow);
    logViewportReady = true;
    FlushOperationLog(true);
    const int exitCode = RunMainMessageLoop();
    ReleaseInterfaceResources();
    FTP_TRACE_VALUE("exit_code_u32", static_cast<unsigned int>(exitCode));
    return exitCode;
}
// END APPLICATION LIFECYCLE



namespace {
using Status = DownloadEntryStatus;

void SetPhase(DownloadPhase phase, const char* key)
{
    FTP_TRACE();
    if (!activeDownload) return;
    FTP_TRACE_VALUE("phase", phase);
    auto& p = *activeDownload;
    p.downloadPhase = phase;
    p.stage = Tr(key); p.stageStarted = RateClock();
    if (OperationDiagnosticsEnabled()) AddLog("log.download_phase", p.stage);
    UpdateDownloadProgress(true);
}

bool FinalizeDownloadedFile(const DownloadPlan& plan, const Text& localBase, size_t index, DownloadEntryState& state)
{
    FTP_TRACE();
    const auto& entry = plan.entries()[index];
    FTP_TRACE_VALUE("entry_index", index);
    FTP_TRACE_VALUE("expected_file_bytes", entry.bytes);
    if (!CompareStagedFile(plan, localBase, index, state)) return FTP_TRACE_RESULT((false));
    if (!CommitDownloadedFile(entry, state)) return FTP_TRACE_RESULT((false));
    if (!ComparePublishedSize(entry)) return FTP_TRACE_RESULT((false));
    if (!CompareLocalMode(entry)) return FTP_TRACE_RESULT((CommitDownloadedMode(entry, state)));
    FTP_DETAIL_LOG("log.chmod_synced", entry.local + _T(" = ") + entry.mode);
    return FTP_TRACE_RESULT((true));
}

void FinalizeDownloadedTree(const DownloadPlan& plan, const Text& localBase, std::vector<DownloadEntryState>& states)
{
    FTP_TRACE();
    const auto& entries = plan.entries();
    if (states.size() != entries.size()) return;
    // Finish successful downloads even after cancellation, as in 1.0.20.
    // Never initiate another RETR; failed/partial temp files are deleted.
    for (size_t i = 0; i < entries.size(); ++i)
    {
        if (entries[i].directory) continue;
        auto& state = states[i];
        if (state.status == DownloadEntryStatus::Received)
        {
            PumpDownloadMessages();
            const bool ok = FinalizeDownloadedFile(plan, localBase, i, state);
            state.status = ok ? DownloadEntryStatus::Verified : DownloadEntryStatus::Failed;
            if (activeDownload) { if (ok) ++activeDownload->saved; else ++activeDownload->failed; }
            if (OperationDiagnosticsEnabled() || !ok) AddLog(ok ? "log.download_ok" : "log.download_failed", entries[i].remote);
        }
        if (!DiscardDownloadStage(state)) AddLog("log.download_compare_failed", state.temp); // RAII retries cleanup.
        if (activeDownload && (state.status == DownloadEntryStatus::Verified || state.status == DownloadEntryStatus::Failed || state.status == DownloadEntryStatus::Skipped))
            ++activeDownload->comparedEntries;
        UpdateDownloadProgress();
    }
    std::vector<std::vector<size_t>> children(entries.size());
    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].parent != DownloadPlan::noParent) children[entries[i].parent].push_back(i);
    // Postorder: apply directory modes only after the contents have been
    // reconciled. The immutable listing provides every expected child.
    for (size_t i = entries.size(); i-- > 0;)
    {
        if (!entries[i].directory) continue;
        auto& state = states[i];
        if (state.status == DownloadEntryStatus::Ready)
        {
            PumpDownloadMessages();
            bool allChildren = true;
            for (size_t child : children[i]) if (states[child].status != DownloadEntryStatus::Verified) allChildren = false;
            bool ok = !DownloadCancelled() && CompareDirectorySafe(plan, localBase, i);
            if (ok)
            {
                const bool structure = CompareDirectoryChildren(plan, i, children[i]);
                const bool mode = CommitDownloadedMode(entries[i], state);
                ok = structure && mode && allChildren;
            }
            state.status = ok ? DownloadEntryStatus::Verified : DownloadEntryStatus::Failed;
            if (!ok && activeDownload && !DownloadCancelled()) ++activeDownload->failed;
            if (OperationDiagnosticsEnabled() || !ok) AddLog(ok ? "log.download_ok" : "log.download_failed", entries[i].remote);
        }
        if (activeDownload && (state.status == DownloadEntryStatus::Verified || state.status == DownloadEntryStatus::Failed || state.status == DownloadEntryStatus::Skipped))
            ++activeDownload->comparedEntries;
        UpdateDownloadProgress();
    }
}

struct TempCleanup {
    std::vector<DownloadEntryState>& states;
    ~TempCleanup() { FTP_TRACE_NAMED("TempCleanup::~TempCleanup"); CleanupDownloadStages(states); }
};
}

void DownloadFile()
{
    FTP_TRACE();
    if (!isConnected) { AddLog("log.connect_first"); return; }
    const auto selected = SelectedEntries(hRemoteList);
    if (selected.empty()) { AddLog("log.select_download"); return; }
    DownloadSession session(GetParent(hLog));
    if (!session.ready()) { AddLog("log.download_progress_failed"); return; }
    auto& p = session.progress;
    if (!OperationDiagnosticsEnabled())
        for (const auto& entry : selected) AddLog("log.downloading", entry.name);
    OperationPreparingScope preparing;
    SetPhase(DownloadPhase::Listing, "download.phase_listing");
    const Text localBase = currentLocalPath;
    const Text remoteBase = currentRemotePath;
    DownloadPlan plan;
    const RateTime listingStart = RateClock();
    if (!BuildDownloadPlan(remoteBase, localBase, selected, plan))
    { if (DownloadCancelled()) AddLog("log.download_cancelled"); return; }
    const auto listingTime = RateClock() - listingStart;
    FTP_TRACE_VALUE("manifest_files", plan.files());
    FTP_TRACE_VALUE("manifest_folders", plan.folders());
    FTP_TRACE_VALUE("manifest_bytes", plan.bytes());
    p.totalFiles = plan.files(); p.totalFolders = plan.folders(); p.overallKnown = true;
    DiscoverProgressEntries(plan.entries().size());
    if (OperationDiagnosticsEnabled())
    {
        AddLog("log.download_manifest", Format("download.manifest_values", {
            RateAmount(plan.files()), RateAmount(plan.folders()), RateAmount(plan.bytes())}));
        for (const auto& entry : selected) AddLog("log.downloading", entry.name);
    }
    std::vector<DownloadEntryState> states(plan.entries().size());
    TempCleanup cleanup{states};
    SetPhase(DownloadPhase::Prepare, "download.phase_prepare");
    const RateTime prepareStart = RateClock();
    if (!PrepareDownloadModes(plan, states)) return;
    PrepareDownloadTargets(plan, localBase, states);
    const auto prepareTime = RateClock() - prepareStart;
    preparing.Finish();
    bool supported = true;
    for (const auto& entry : selected) if (entry.kind == KIND_UNSUPPORTED) { supported = false; ++p.failed; }
    const RateTime transferStart = RateClock();
    bool allTransferred = false;
    if (!DownloadCancelled())
    {
        SetPhase(DownloadPhase::Transfer, "download.phase_transfer");
        BeginTransferMeasurement(plan.bytes(), true);
        allTransferred = ReceiveDownloadTree(plan, states);
        // Freeze the transfer-only time before any final size, tree or CHMOD comparison.
        LogMeasuredTransfer(allTransferred && supported);
    }
    const auto transferTime = RateClock() - transferStart;
    SetPhase(DownloadPhase::Compare, "download.phase_compare");
    const RateTime comparisonStart = RateClock();
    FinalizeDownloadedTree(plan, localBase, states);
    p.finalizeDuration += RateClock() - comparisonStart;
    SetPhase(DownloadPhase::Done, "download.phase_done");
    std::vector<bool> results(selected.size(), false);
    for (size_t i = 0; i < plan.entries().size(); ++i)
        if (plan.entries()[i].parent == DownloadPlan::noParent)
            results[plan.entries()[i].root] = states[i].status == Status::Verified;
    for (size_t i = 0; i < selected.size(); ++i)
        AddLog(results[i] ? "log.download_ok" : "log.download_failed", selected[i].name);
    if (DownloadCancelled()) AddLog("log.download_cancelled");
    AddLog(OperationDiagnosticsEnabled() ? "log.download_summary" : "log.operation_summary", Format("download.progress_counts", {
        RateAmount(p.saved), RateAmount(p.failed), RateAmount(p.skipped)}));
    AddLog(OperationDiagnosticsEnabled() ? "log.download_timing" : "log.operation_timing", Format("download.timing_values", {
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(RateClock() - p.started))),
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(p.listingDuration))), RateAmount(p.listingProcesses),
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(p.retrDuration))), RateAmount(p.retrProcesses),
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(p.finalizeDuration)))}));
    if (OperationDiagnosticsEnabled()) AddLog("log.download_phases", Format("download.phase_values", {FromBytes(DurationMilliseconds(ElapsedMicroseconds(listingTime))),
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(prepareTime))),
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(transferTime))),
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(p.finalizeDuration)))}));
    UpdateDownloadProgress(true);
    LoadLocalDirectory();
}

// BEGIN REMOTE DELETE COORDINATION
namespace {
std::vector<bool> DeleteRemoteGroup(const Text& parent, const std::vector<TreeEntry>& entries,
                                    const OperationTreePlan& plan, std::vector<Text>& removed, unsigned depth = 0)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("entries", entries.size());
    FTP_TRACE_VALUE("depth", depth);
    std::vector<bool> results(entries.size(), false);
    if (depth >= 128 || OperationStopRequested()) return results;
    DiscoverProgressEntries(entries.size());
    std::vector<CurlJob> jobs;
    std::vector<size_t> indexes;
    auto flush = [&]() { FTP_TRACE_NAMED("DeleteRemoteGroup::flush");
        if (jobs.empty()) return;
        auto done = RunCurlJobs(jobs);
        ConfirmedBatch confirmed;
        for (size_t i = 0; i < indexes.size(); ++i)
            if (done[i])
            {
                const auto& entry = entries[indexes[i]];
                // DELE confirms removal; the byte amount comes from listing,
                // not from FTP traffic or from an arbitrary per-item weight.
                confirmed.add(entry.bytes, entry.bytesKnown);
            }
        // Replace the live preview atomically with the existing final counters.
        if (activeDownload) activeDownload->deleteLive = DeleteLiveCounts{};
        for (size_t i = 0; i < indexes.size(); ++i)
        {
            results[indexes[i]] = done[i];
            RecordDeleteResult(removed, JoinPath(parent, entries[indexes[i]].name, _T('/')), done[i]);
            CountDownloadFile(done[i], false, false, false);
            if (OperationDiagnosticsEnabled() || !done[i]) AddLog(done[i] ? "log.remote_deleted" : "log.remote_delete_failed", jobs[i].stage.substr(5));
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
        const auto* children = ReadDeleteChildren(plan, path);
        if (!children || depth + 1 >= 128) { AddLog("log.remote_listing_unsafe"); CountDownloadFile(false, false, true); continue; }
        auto deleted = DeleteRemoteGroup(path, *children, plan, removed, depth + 1);
        if (!OperationStopRequested() && std::find(deleted.begin(), deleted.end(), false) == deleted.end())
        {
            results[i] = RemoteCommand(_T("RMD "), path);
        }
        RecordDeleteResult(removed, path, results[i]);
        CountDownloadFile(results[i], false, true);
        // RMD takes execution time but does not remove file payload bytes.
        if (results[i]) { ConfirmedBatch confirmed; RecordConfirmedBatch(confirmed); }
        if (OperationDiagnosticsEnabled() || !results[i]) AddLog(results[i] ? "log.remote_deleted" : "log.remote_delete_failed", path);
    }
    return results;
}
 } // namespace
// END REMOTE DELETE COORDINATION

// BEGIN UPLOAD COORDINATION
namespace {
// Operation-local results; no persistent state in the coordinator.
std::vector<bool> UploadGroup(const Text& localParent, const Text& remoteParent,
                              const std::vector<TreeEntry>& entries, const OperationTreePlan& plan,
                              std::map<Text, RemoteModeInfo>& snapshot, const std::map<Text, UploadWork>& prepared, unsigned depth = 0)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("entries", entries.size());
    FTP_TRACE_VALUE("depth", depth);
    std::vector<bool> results(entries.size(), false);
    if (depth >= 128 || OperationStopRequested()) return results;
    DiscoverProgressEntries(entries.size());
    std::vector<UploadWork> work(entries.size());
    {
        for (size_t i = 0; i < entries.size(); ++i)
        {
            PumpDownloadMessages();
            if (OperationStopRequested()) break;
            const auto& entry = entries[i];
            const Text remote = JoinPath(remoteParent, entry.name, _T('/'));
            const auto found = prepared.find(remote);
            if (found == prepared.end()) continue;
            auto& w = work[i];
            w = found->second;
            if (w.local != JoinPath(localParent, entry.name, _T('\\'))) { w.ready = false; continue; }
            DWORD attrs = GetFileAttributes(w.local.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
                (((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) != entry.directory)) { w.ready = false; continue; }
            // Execute the local synchronization decided before the first STOR/MKD.
            if (w.mode.writeLocal && !SyncLocalMode(w.local, w.mode.desired)) w.ready = false;
        }
    }
    // The initial snapshot is the only remote listing phase.
    std::vector<size_t> indexes;
    auto flush = [&]()
    { FTP_TRACE_NAMED("UploadGroup::flush");
        if (indexes.empty()) return;
        for (size_t i : indexes)
            work[i].sourceBytesKnown = ReadUploadSourceSize(work[i].local, work[i].sourceBytes);
        auto sent = SendUploadBatch(work, indexes);
        ConfirmedBatch confirmed;
        for (size_t j = 0; j < indexes.size(); ++j)
        {
            const size_t i = indexes[j]; auto& w = work[i];
            ByteCount afterSize = 0;
            const bool stableSize = sent[j] && w.sourceBytesKnown &&
                ReadUploadSourceSize(w.local, afterSize) && afterSize == w.sourceBytes;
            RecordUploadFileResult(snapshot, w.remote, sent[j], w.sourceBytes, stableSize, w.before);
            if (sent[j]) confirmed.add(w.sourceBytes, stableSize);
            results[i] = sent[j] && (!w.sourceBytesKnown || stableSize);
        }
        const auto modes = SendUploadModes(work, indexes, &sent);
        for (size_t j = 0; j < indexes.size(); ++j)
        {
            if (!modes[j].attempted) continue;
            const size_t i = indexes[j]; const auto& w = work[i];
            RecordUploadModeResult(snapshot, w.remote, modes[j].acknowledged, w.mode.desired);
            if (!modes[j].acknowledged) { AddLog("log.chmod_preserve_failed", w.remote); results[i] = false; }
        }
        for (size_t i : indexes)
        {
            CountDownloadFile(results[i]);
            if (OperationDiagnosticsEnabled() || !results[i]) AddLog(results[i] ? "log.upload_ok" : "log.upload_failed", work[i].remote);
        }
        RecordConfirmedBatch(confirmed);
        indexes.clear();
        UpdateWindow(GetParent(hLog));
    };
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) break;
        auto& w = work[i];
        if (entries[i].directory) continue;
        if (!w.ready) { CountDownloadFile(false); AddLog("log.upload_failed", entries[i].name); continue; }
        indexes.push_back(i);
        if (indexes.size() >= CURL_BATCH_LIMIT) flush();
    }
    if (!OperationStopRequested()) flush();
    // Process descendants before applying final directory permissions.
    std::vector<size_t> directories;
    std::vector<bool> contentsOk;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) break;
        auto& w = work[i];
        if (!entries[i].directory) continue;
        if (!w.ready) { CountDownloadFile(false, false, true); AddLog("log.upload_failed", entries[i].name); continue; }
        std::vector<TreeEntry> children;
        if (!ReadLocalChildren(w.local, children) || !MatchesOperationPlan(plan, w.local, children)) { CountDownloadFile(false, false, true); AddLog("log.upload_failed", w.remote); continue; }
        if (!w.before.exists)
        {
            const bool created = RemoteCommand(_T("MKD "), w.remote);
            RecordUploadDirectoryResult(snapshot, w.remote, created, w.before);
            if (!created) { CountDownloadFile(false, false, true); AddLog("log.upload_failed", w.remote); continue; }
        }
        auto uploaded = UploadGroup(w.local, w.remote, children, plan, snapshot, prepared, depth + 1);
        if (w.before.exists) RecordUploadDirectoryResult(snapshot, w.remote, true, w.before);
        directories.push_back(i);
        contentsOk.push_back(std::find(uploaded.begin(), uploaded.end(), false) == uploaded.end());
    }
    FTP_TRACE_VALUE("upload_directory_group", directories.size());
    if (!directories.empty())
    {
        const auto modes = SendUploadModes(work, directories, nullptr);
        for (size_t j = 0; j < directories.size(); ++j)
        {
            const size_t i = directories[j]; const auto& w = work[i];
            results[i] = contentsOk[j];
            if (!modes[j].attempted) continue;
            RecordUploadModeResult(snapshot, w.remote, modes[j].acknowledged, w.mode.desired);
            if (!modes[j].acknowledged) { AddLog("log.chmod_preserve_failed", w.remote); results[i] = false; }
        }
        for (size_t i : directories)
        {
            CountDownloadFile(results[i], false, true);
            if (OperationDiagnosticsEnabled() || !results[i]) AddLog(results[i] ? "log.upload_ok" : "log.upload_failed", work[i].remote);
        }
    }
    return results;
}
} // namespace
// END UPLOAD COORDINATION

void UploadFile()
{
    FTP_TRACE();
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
    OperationPreparingScope preparing;
    OperationTreePlan plan;
    if (!BuildOperationTree(currentLocalPath, targets, false, true, plan)) { preparing.Finish(); LogMutationSummary(session); return; }
    const auto totals = MeasureOperationTree(plan, false);
    InitializeMutationMeasurement(totals, false);
    UpdateDownloadProgress(true);
    std::map<Text, RemoteModeInfo> snapshot;
    std::vector<PanelRow> panel;
    if (!ReadUploadSnapshot(currentLocalPath, currentRemotePath, plan.roots, plan, snapshot, &panel))
    { preparing.Finish(); LogMutationSummary(session); return; }
    std::map<Text, UploadWork> prepared;
    if (!PrepareUploadModes(currentLocalPath, currentRemotePath, plan.roots, plan, snapshot, prepared))
    { preparing.Finish(); LogMutationSummary(session); return; }
    preparing.Finish();
    auto results = UploadGroup(currentLocalPath, currentRemotePath, plan.roots, plan, snapshot, prepared);
    LogMeasuredTransfer(std::find(results.begin(), results.end(), false) == results.end());
    UpdateDownloadProgress(true);
    for (size_t i = 0; i < entries.size(); ++i)
        AddLog(results[i] ? "log.upload_ok" : "log.upload_failed", entries[i].name);
    UpdateUploadPanelRows(currentRemotePath, snapshot, panel);
    RenderPanelRows(hRemoteList, panel, remoteDisplay);
    LoadLocalDirectory();
    LogMutationSummary(session);
}

// DeleteFile is a Win32 A/W macro. Only the coordinator uses this name;
// the actual Win32 deletion API remains unchanged in DeleteModule.cpp.
#ifdef DeleteFile
#undef DeleteFile
#endif
namespace {
bool ConfirmDeletion(HWND hwnd, bool remote, const std::vector<SelectedEntry>& entries)
{
    FTP_TRACE();
    Text value = FromBytes(std::to_string(entries.size()));
    if (entries.size() == 1) value += _T(" - ") + entries.front().name;
    return FTP_TRACE_RESULT((Confirm(hwnd, "dialog.confirm_delete", remote ? "dialog.confirm_remote_batch" : "dialog.confirm_local_batch", value)));
}

void DeleteFile(HWND hwnd, bool remote)
{
    FTP_TRACE();
    if (!remote)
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
        return;
    }
    if (!isConnected) { AddLog("log.connect_first"); return; }
    const auto entries = SelectedEntries(hRemoteList);
    if (entries.empty()) { AddLog("log.select_remote_delete"); return; }
    if (!ConfirmDeletion(hwnd, true, entries)) return;
    DownloadSession session(hwnd, OperationKind::Delete);
    if (!session.ready()) { AddLog("log.operation_progress_failed"); return; }
    OperationTreePlan plan;
    std::vector<size_t> indexes;
    std::vector<PanelRow> panel;
    std::vector<bool> results(entries.size(), false);
    const Text parent = currentRemotePath;
    if (!OperationDiagnosticsEnabled())
        for (const auto& entry : entries) AddLog("log.remote_deleting", entry.name);
    OperationPreparingScope preparing;
    if (!ReadDeleteSnapshot(parent, entries, plan, indexes, panel))
    { AddLog("log.remote_listing_unsafe"); preparing.Finish(); LogMutationSummary(session); return; }
    std::vector<Text> removed;
    const auto totals = MeasureOperationTree(plan, true);
    InitializeMutationMeasurement(totals, true);
    UpdateDownloadProgress(true);
    preparing.Finish();
    auto deleted = DeleteRemoteGroup(parent, plan.roots, plan, removed);
    LogMeasuredTransfer(std::find(deleted.begin(), deleted.end(), false) == deleted.end());
    UpdateDownloadProgress(true);
    for (size_t i = 0; i < indexes.size(); ++i) results[indexes[i]] = deleted[i];
    for (size_t i = 0; i < entries.size(); ++i)
        AddLog(results[i] ? "log.remote_deleted" : "log.remote_delete_failed", entries[i].name);
    UpdateDeletePanelRows(parent, removed, panel);
    RenderPanelRows(hRemoteList, panel, remoteDisplay);
    LogMutationSummary(session);
}
}

void RunOperation(OperationRequest request, HWND hwnd, int argument)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("operation_request", request);
    FTP_TRACE_VALUE("operation_argument_u32", static_cast<unsigned>(argument));
    switch (request)
    {
    case OperationRequest::Download: DownloadFile(); break;
    case OperationRequest::Upload: UploadFile(); break;
    case OperationRequest::DeleteLocal: DeleteFile(hwnd, false); break;
    case OperationRequest::DeleteRemote: DeleteFile(hwnd, true); break;
    case OperationRequest::Connect: ConnectServer(); break;
    case OperationRequest::Disconnect: DisconnectServer(); break;
    case OperationRequest::CreateLocalFile: CreateLocalFile(hwnd); break;
    case OperationRequest::CreateLocalFolder: CreateLocalFolder(hwnd); break;
    case OperationRequest::CreateRemoteFolder: CreateRemoteFolder(hwnd); break;
    case OperationRequest::OpenLocalSelected: OpenLocalSelected(); break;
    case OperationRequest::OpenLocalItem: OpenLocalItem(argument); break;
    case OperationRequest::OpenRemoteItem: OpenRemoteItem(argument); break;
    case OperationRequest::ApplyProfile: ApplySelectedProfile(); break;
    case OperationRequest::SaveProfile: SaveCurrentProfile(); break;
    case OperationRequest::DeleteProfile: DeleteSelectedProfile(); break;
    case OperationRequest::ChangeLanguage: ChangeLanguage(hwnd); break;
    case OperationRequest::FinishChmod: FinishChmodEdit(argument != 0); break;
    case OperationRequest::RefreshLocal: LoadLocalDirectory(); break;
    case OperationRequest::RefreshRemote: LoadRemoteDirectory(); break;
    case OperationRequest::ExportLog: ExportOperationLog(hwnd); break;
    }
}
