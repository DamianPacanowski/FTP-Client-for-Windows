#include "Modules.h"

OperationTotals MeasureOperationTree(const OperationTreePlan& plan, bool deletion)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("deletion", deletion);
    (void)deletion; // Both upload and deletion now measure file payload bytes.
    OperationTotals totals;
    const auto count = [&](const std::vector<TreeEntry>& entries) { FTP_TRACE_NAMED("MeasureOperationTree::count");
        for (const auto& entry : entries)
        {
            if (entry.directory) { ++totals.folders; continue; }
            ++totals.files;
            if (!entry.bytesKnown || entry.bytes > (std::numeric_limits<ByteCount>::max)() - totals.bytes)
                totals.bytesKnown = false;
            else totals.bytes += entry.bytes;
        }
    };
    count(plan.roots);
    for (const auto& directory : plan.children) count(directory.second);
    FTP_TRACE_VALUE("files", totals.files);
    FTP_TRACE_VALUE("folders", totals.folders);
    FTP_TRACE_VALUE("bytes", totals.bytes);
    FTP_TRACE_VALUE("bytes_known", totals.bytesKnown);
    return totals;
}

void BeginTransferMeasurement(ByteCount total, bool known)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("total_units", total);
    FTP_TRACE_VALUE("size_known", known);
    if (activeDownload)
    {
        activeDownload->commandClock = CommandClock{};
        activeDownload->rate.begin(total, known, RateClock());
    }
}

void InitializeMutationMeasurement(const OperationTotals& totals, bool deletion)
{
    FTP_TRACE();
    if (!activeDownload) return;
    activeDownload->totalFiles = totals.files;
    activeDownload->totalFolders = totals.folders;
    activeDownload->overallKnown = true;
    (void)deletion;
    BeginTransferMeasurement(totals.bytes, totals.bytesKnown);
    if (!totals.bytesKnown) AddLog("log.transfer_size_unknown");
}

DeleteLiveCounts CountDeleteMarkers(const std::vector<int>& codes, bool final)
{
    FTP_TRACE();
    DeleteLiveCounts counts;
    for (int code : codes)
    {
        if (code == 0) ++counts.saved;
        else if (code != -1 || final) ++counts.failed;
    }
    return counts;
}

void ObserveDeleteMarker(std::vector<int>& codes, size_t i, int code)
{
    FTP_TRACE();
    if (i < codes.size()) codes[i] = codes[i] == -1 ? code : -2;
}

// The same virtual timeline is used for STOR, RETR, DELE and RMD.
// A command's duration is captured at execution, not when its result is verified.
RateTime MeasuredCommandClock()
{
    FTP_TRACE();
    if (!activeDownload) return RateClock();
    const auto& p = *activeDownload;
    return p.rate.start + p.commandClock.elapsed(p.commandClock.running ? RateClock() : RateTime{});
}
bool BeginCommandMeasurement(const Text& stage, const std::vector<Text>* liveStages, RateTime started)
{
    FTP_TRACE();
    if (!activeDownload || !activeDownload->rate.started || activeDownload->rate.finished || activeDownload->commandClock.running) return FTP_TRACE_RESULT(false);
    auto& p = *activeDownload;
    const auto eligible = [&](const Text& name) {
        FTP_TRACE_NAMED("BeginCommandMeasurement::eligible");
        if (p.kind == OperationKind::Upload) return name.compare(0, 5, _T("STOR ")) == 0;
        if (p.kind == OperationKind::Download) return p.downloadPhase == DownloadPhase::Transfer && name.compare(0, 5, _T("RETR ")) == 0;
        return name.compare(0, 5, _T("DELE ")) == 0 || name.compare(0, 4, _T("RMD ")) == 0;
    };
    // Never charge a mixed batch containing a non-execution command.
    if (!eligible(stage) || (liveStages && !std::all_of(liveStages->begin(), liveStages->end(), eligible))) return FTP_TRACE_RESULT(false);
    p.commandClock.begin(started);
    FTP_TRACE_VALUE("operation_kind", static_cast<unsigned>(p.kind));
    return FTP_TRACE_RESULT(true);
}
void EndCommandMeasurement(RateTime ended)
{
    FTP_TRACE();
    if (!activeDownload || !activeDownload->commandClock.running) return;
    auto& clock = activeDownload->commandClock;
    const auto previous = clock.completed;
    (void)previous; // only the diagnostic build consumes this value
    clock.stop(ended);
    FTP_TRACE_VALUE("command_elapsed_us", ElapsedMicroseconds(clock.completed - previous));
    FTP_TRACE_VALUE("command_total_us", ElapsedMicroseconds(clock.completed));
}

void LogMeasuredTransfer(bool allOk)
{
    FTP_TRACE();
    if (!activeDownload || !activeDownload->rate.started) return;
    auto& p = *activeDownload; auto& r = p.rate;
    const bool deletion = p.kind == OperationKind::Delete;
    FTP_TRACE_VALUE("measured_command_total_us", ElapsedMicroseconds(p.commandClock.completed));
    const size_t previous = r.intervals.size();
    const bool download = p.kind == OperationKind::Download;
    const bool full = r.finish(MeasuredCommandClock(), allOk && !p.cancelled && !p.failed && !p.skipped, download);
    LogRateIntervals(r, previous, deletion, download);
    if (!r.completeCounts) { AddLog("log.transfer_measure_incomplete"); return; }
    if (r.sizeKnown && (r.committed > r.total || (allOk && r.committed != r.total)))
        AddLog("log.transfer_size_changed");
    Text value = FinalMeasuredRate(r, deletion);
    AddLog(deletion ? (full ? "log.delete_confirmed_total" : "log.delete_confirmed_partial") :
        (download ? (full ? "log.download_payload_total" : "log.download_payload_partial") :
         (full ? "log.transfer_total" : "log.transfer_total_partial")), Format("transfer.total_values", {
        RateAmount(r.committed), r.sizeKnown ? RateAmount(r.total) : Text(_T("-")),
        FromBytes(DurationSeconds(ElapsedMicroseconds(r.end - r.start))), value}));
}

void RecordConfirmedBatch(const ConfirmedBatch& batch)
{
    FTP_TRACE();
    if (!activeDownload || !activeDownload->rate.started) return;
    auto& p = *activeDownload;
    const size_t previous = p.rate.intervals.size();
    FTP_TRACE_VALUE("confirmed_units", batch.units);
    FTP_TRACE_VALUE("known", batch.known);
    // Preserve known confirmed amounts even if another size was unavailable.
    p.rate.confirm(batch.units, batch.known, MeasuredCommandClock);
    LogRateIntervals(p.rate, previous, p.kind == OperationKind::Delete);
    UpdateDownloadProgress(true);
}

void DiscoverProgressEntries(size_t count)
{
    FTP_TRACE();
    if (!activeDownload) return;
    activeDownload->discovered += count;
    UpdateDownloadProgress(true);
}

void CompleteProgressEntry(bool directory, bool paint)
{
    FTP_TRACE();
    if (!activeDownload) return;
    ++activeDownload->processed;
    if (directory) ++activeDownload->processedFolders;
    else ++activeDownload->processedFiles;
    if (paint) UpdateDownloadProgress(true);
}

void CountDownloadFile(bool ok, bool skipped, bool directory, bool paint)
{
    FTP_TRACE();
    if (!activeDownload) return;
    if (skipped) ++activeDownload->skipped;
    else if (ok) ++activeDownload->saved;
    else ++activeDownload->failed;
    CompleteProgressEntry(directory, paint);
}

void LogMutationSummary(const DownloadSession& session)
{
    FTP_TRACE();
    const auto& p = session.progress;
    FTP_TRACE_VALUE("measured_command_total_us", ElapsedMicroseconds(p.commandClock.completed));
    if (p.kind == OperationKind::Delete)
        FTP_TRACE_VALUE("delete_command_total_us", ElapsedMicroseconds(p.commandClock.completed));
    AddLog("log.operation_summary", Format(p.kind == OperationKind::Upload ? "upload.progress_counts" : "delete.progress_counts", {
        FromBytes(std::to_string(p.saved)), FromBytes(std::to_string(p.failed)), FromBytes(std::to_string(p.skipped))}));
    AddLog("log.operation_timing", Format("operation.timing_values", {
        FromBytes(DurationMilliseconds(ElapsedMicroseconds(RateClock() - p.started))), FromBytes(DurationMilliseconds(ElapsedMicroseconds(p.listingDuration))),
        FromBytes(std::to_string(p.listingProcesses)), FromBytes(DurationMilliseconds(ElapsedMicroseconds(p.mutationDuration))),
        FromBytes(std::to_string(p.mutationProcesses))}));
    if (p.cancelled) AddLog("log.operation_stopped");
}

void RecordReceivedBytes(ByteCount amount, bool valid)
{
    FTP_TRACE();
    if (!activeDownload || activeDownload->kind != OperationKind::Download ||
        activeDownload->downloadPhase != DownloadPhase::Transfer) return;
    auto& p = *activeDownload;
    const size_t previous = p.rate.intervals.size();
    FTP_TRACE_VALUE("received_bytes", amount);
    FTP_TRACE_VALUE("valid", valid);
    p.rate.confirmReceived(amount, valid, MeasuredCommandClock);
    LogRateIntervals(p.rate, previous, false, true);
    // Rendering reads state; it never calculates transfer speed or queries files.
    if (p.rate.intervals.size() != previous) UpdateDownloadProgress(true);
}

DownloadReceiptObserver::DownloadReceiptObserver(const std::vector<Text>* paths)
    : paths_(paths), ledger_(paths ? paths->size() : 0), done_(paths ? paths->size() : 0, false) { FTP_TRACE_NAMED("DownloadReceiptObserver::DownloadReceiptObserver");}

void DownloadReceiptObserver::sample(size_t index, bool final)
{
    FTP_TRACE_NAMED("DownloadReceiptObserver::sample");
    if (!paths_ || index >= paths_->size()) return;
    const Text& path = (*paths_)[index];
    ByteCount size = 0;
    bool known = false;
    if (!final)
    {
        // A live directory entry can have a cached length on Windows. Query
        // the open file by handle, without reading its contents or locking it.
        HANDLE h = CreateFile(path.c_str(), FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
            FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (h != INVALID_HANDLE_VALUE)
        {
            BY_HANDLE_FILE_INFORMATION info = {};
            known = GetFileInformationByHandle(h, &info) &&
                !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
            if (known) size = (static_cast<ByteCount>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
            CloseHandle(h);
        }
    }
    else
    {
        WIN32_FILE_ATTRIBUTE_DATA data = {};
        known = GetFileAttributesEx(path.c_str(), GetFileExInfoStandard, &data) &&
            !(data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
        if (known) size = (static_cast<ByteCount>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    }
    ByteCount delta = 0;
    FTP_TRACE_VALUE("file_index", index);
    FTP_TRACE_VALUE("observed_size", size);
    FTP_TRACE_VALUE("size_known", known);
    if (known && ledger_.observe(index, size, delta))
    { if (delta) pending_.add(delta); }
    else if (final) pending_.add(0, false);
}

void DownloadReceiptObserver::poll()
{
    FTP_TRACE_NAMED("DownloadReceiptObserver::poll");
    if (!paths_ || current_ >= paths_->size()) return;
    const ULONGLONG now = GetTickCount64();
    if (now - lastPoll_ < 250) return;
    lastPoll_ = now;
    sample(current_, false);
    publish();
}

void DownloadReceiptObserver::completed(size_t index)
{
    FTP_TRACE_NAMED("DownloadReceiptObserver::completed");
    if (!paths_ || index >= done_.size() || done_[index]) return;
    sample(index, false);
    done_[index] = true;
    while (current_ < done_.size() && done_[current_]) ++current_;
}

void DownloadReceiptObserver::publish()
{
    FTP_TRACE_NAMED("DownloadReceiptObserver::publish");
    if (pending_.units || !pending_.known) RecordReceivedBytes(pending_.units, pending_.known);
    pending_ = ConfirmedBatch{};
}

void DownloadReceiptObserver::finish()
{
    FTP_TRACE_NAMED("DownloadReceiptObserver::finish");
    if (!paths_) return;
    // All output handles have been closed by curl. This is the definitive
    // byte observation, including any partial payload of unsuccessful RETRs.
    for (size_t i = 0; i < paths_->size(); ++i) sample(i, true);
    publish();
}
