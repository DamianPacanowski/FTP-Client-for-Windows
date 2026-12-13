#include "../core/Modules.h"

namespace { using Status = DownloadEntryStatus; }

// Transport only. Sequential groups are formed from the immutable manifest
// across directory boundaries, retaining the validated single-file fallback.
// No LIST, NLST, MLSD, CHMOD or expected-size comparison occurs in this phase.
bool ReceiveDownloadTree(const DownloadPlan& plan, std::vector<DownloadEntryState>& states)
{
    FTP_TRACE();
    const auto& entries = plan.entries();
    FTP_TRACE_VALUE("manifest_entries", entries.size());
    FTP_TRACE_VALUE("state_entries", states.size());
    std::vector<DownloadCurlJob> jobs;
    std::vector<size_t> indexes;
    auto flush = [&]() { FTP_TRACE_NAMED("ReceiveDownloadTree::flush");
        if (jobs.empty()) return;
        FTP_TRACE_VALUE("jobs", jobs.size());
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
    return FTP_TRACE_RESULT((all));
}


// BEGIN REMOTE LISTING TRANSPORT (relocated from Listing.cpp, 1.0.38)
Text BuildRemoteListingUrl(const Text& path)
{
    FTP_TRACE();
    return BuildCurlAuthAndUrl(JoinPath(path, Text(), _T('/')));
}

void PrefetchListingPair(const Text& path, bool all, RemoteListingCache* cache)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("include_hidden", all);
    FTP_TRACE_VALUE("cache_present", cache != nullptr);
    if (!cache || !activeDownload || !activeDownload->listingBatchAllowed ||
        DownloadCancelled() || !SupportsCurlBatchStatus()) return;
    Text url = BuildCurlAuthAndUrl(JoinPath(path, Text(), _T('/')));
    Text args1 = (all ? Text(_T("--request \"LIST -a\" ")) : Text()) + url;
    Text args2 = (all ? Text(_T("--list-only --request \"NLST -a\" ")) : Text(_T("--list-only "))) + url;
    if (cache->replies.count(args1) || cache->replies.count(args2)) return;
    TCHAR tmpDir[MAX_PATH] = {}, first[MAX_PATH] = {}, second[MAX_PATH] = {};
    DWORD len = GetTempPath(MAX_PATH, tmpDir);
    if (!len || len >= MAX_PATH || !GetTempFileName(tmpDir, _T("ftl"), 0, first)) return;
    if (!GetTempFileName(tmpDir, _T("ftl"), 0, second)) { DeleteFile(first); return; }
    const Text stage1 = (all ? Text(_T("LIST -a ")) : Text(_T("LIST "))) + path;
    const Text stage2 = (all ? Text(_T("NLST -a ")) : Text(_T("NLST "))) + path;
    const bool ssh = IsSftpSession();
    const Text prefix = ssh ? _T("-o ") : _T("--ftp-method singlecwd -o ");
    CurlJob a{prefix + QuoteArg(first) + _T(" ") + (ssh ? SftpListingWireArgs(args1) : args1), stage1, 135000};
    CurlJob b{prefix + QuoteArg(second) + _T(" ") + (ssh ? SftpListingWireArgs(args2) : args2), stage2, 135000};
    Text command = BatchSegment(a, 0) + _T(" --next ") + BatchSegment(b, 1);
    std::string raw, one, two;
    if (command.size() < CURL_BATCH_COMMAND_LIMIT)
    {
        std::vector<Text> stages{stage1, stage2};
        bool ok = RunSystemCurl(command, raw, stage1, false, 270000, &stages);
        auto codes = ParseBatchStatuses(raw, 2);
        bool firstOk = codes[0] == 0 && ReadLanguageBytes(first, one);
        bool secondOk = codes[1] == 0 && ReadLanguageBytes(second, two);
        if (!DownloadCancelled() && firstOk && secondOk && ok)
        {
            FTP_TRACE_VALUE("copied_response_bytes", one.size() + two.size());
            cache->replies.emplace(args1, RemoteListingCache::Reply{true, one});
            cache->replies.emplace(args2, RemoteListingCache::Reply{true, two});
        }
        else if (!DownloadCancelled() && ssh)
        {
            // Fail closed rather than refetching a partly failed SFTP snapshot.
            cache->replies.emplace(args1, RemoteListingCache::Reply{false, {}});
            cache->replies.emplace(args2, RemoteListingCache::Reply{false, {}});
        }
        else if (!DownloadCancelled() && all && firstOk && IsEmptyUnixListing(one))
        {
            // The original strict parser accepts a complete explicit empty
            // LIST -a even if NLST returns 550. Do not poison batching for the
            // rest of a tree just because it contains an empty directory.
            FTP_TRACE_VALUE("copied_response_bytes", one.size());
            cache->replies.emplace(args1, RemoteListingCache::Reply{true, one});
        }
        else if (!DownloadCancelled())
        {
            // Discard both snapshots: do not mix partially failed batch output
            // with a fresh listing or treat a failed request as an empty folder.
            activeDownload->listingBatchAllowed = false;
            AddLog("log.listing_batch_fallback", path);
        }
    }
    DeleteFile(first); DeleteFile(second);
}

// Group sibling snapshots only during planning; mutation verification always
// uses a fresh per-directory pair. Publish a pair only when both transfers
// and the whole read-only process succeeded. Otherwise retry via normal reader.
void PrefetchSiblingListings(const Text& parent, const std::vector<TreeEntry>& entries,
                             size_t first, RemoteListingCache& cache)
{
    FTP_TRACE();
    if (!activeDownload || !activeDownload->listingBatchAllowed ||
        OperationStopRequested() || !SupportsCurlBatchStatus()) return;
    struct Pair { Text path, args[2], stages[2], files[2]; };
    std::vector<Pair> pairs;
    for (size_t i = first; i < entries.size() && i - first < 4; ++i)
    {
        if (!entries[i].directory || !IsSafeRemoteName(entries[i].name)) continue;
        Pair item;
        item.path = JoinPath(parent, entries[i].name, _T('/'));
        const Text url = BuildCurlAuthAndUrl(JoinPath(item.path, Text(), _T('/')));
        item.args[0] = _T("--request \"LIST -a\" ") + url;
        item.args[1] = _T("--list-only --request \"NLST -a\" ") + url;
        item.stages[0] = _T("LIST -a ") + item.path;
        item.stages[1] = _T("NLST -a ") + item.path;
        pairs.push_back(std::move(item));
    }
    if (pairs.size() < 2) return;
    // Temporary files are cleaned on all normal/failure paths, including cancellation.
    struct Cleanup { std::vector<Pair>& pairs; ~Cleanup() { FTP_TRACE_NAMED("PrefetchSiblingListings::cleanup");
        for (const auto& pair : pairs) for (const auto& file : pair.files)
            if (!file.empty()) DeleteFile(file.c_str()); } } cleanup{pairs};
    TCHAR tmpDir[MAX_PATH] = {};
    const DWORD len = GetTempPath(MAX_PATH, tmpDir);
    if (!len || len >= MAX_PATH) return;
    Text command;
    std::vector<Text> stages;
    for (auto& pair : pairs) for (size_t j = 0; j < 2; ++j)
    {
        TCHAR temp[MAX_PATH] = {};
        if (!GetTempFileName(tmpDir, _T("ftl"), 0, temp)) return;
        pair.files[j] = temp;
        const bool ssh = IsSftpSession();
        CurlJob job{Text(ssh ? _T("-o ") : _T("--ftp-method singlecwd -o ")) + QuoteArg(pair.files[j]) + _T(" ") +
                    (ssh ? SftpListingWireArgs(pair.args[j]) : pair.args[j]), pair.stages[j], 135000};
        if (!command.empty()) command += _T(" --next ");
        command += BatchSegment(job, stages.size());
        if (command.size() >= CURL_BATCH_COMMAND_LIMIT) return;
        stages.push_back(pair.stages[j]);
    }
    if (OperationStopRequested()) return;
    FTP_TRACE_VALUE("listing_batch_directories", pairs.size());
    std::string raw;
    const bool ok = RunSystemCurl(command, raw, stages.front(), false, 135000ULL * stages.size(), &stages, nullptr, nullptr, nullptr, true);
    if (OperationStopRequested()) return;
    const auto codes = ParseBatchStatuses(raw, stages.size());
    for (size_t i = 0; i < pairs.size(); ++i)
    {
        auto& pair = pairs[i];
        std::string one, two;
        const bool firstOk = codes[i*2] == 0 && ReadLanguageBytes(pair.files[0], one);
        const bool secondOk = codes[i*2+1] == 0 && ReadLanguageBytes(pair.files[1], two);
        if (ok && firstOk && secondOk)
        {
            cache.replies.emplace(pair.args[0], RemoteListingCache::Reply{true, std::move(one)});
            cache.replies.emplace(pair.args[1], RemoteListingCache::Reply{true, std::move(two)});
        }
        else if (IsSftpSession())
        {
            cache.replies.emplace(pair.args[0], RemoteListingCache::Reply{false, {}});
            cache.replies.emplace(pair.args[1], RemoteListingCache::Reply{false, {}});
        }
        else if (firstOk && IsEmptyUnixListing(one))
            cache.replies.emplace(pair.args[0], RemoteListingCache::Reply{true, std::move(one)});
        else FTP_TRACE_VALUE("listing_pair_retry", i);
    }
}

bool ReadRemoteListing(const Text& args, std::string& raw, const Text& stage,
                       bool reportFailure, RemoteListingCache* cache)
{
    FTP_TRACE();
    if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
    if (cache)
    {
        auto it = cache->replies.find(args);
        if (it != cache->replies.end()) { FTP_TRACE_VALUE("cache_hit", 1); raw = it->second.text; FTP_TRACE_VALUE("copied_response_bytes", raw.size()); FTP_TRACE_VALUE("response_bytes", raw.size()); return FTP_TRACE_RESULT((it->second.ok)); }
    }
    FTP_TRACE_VALUE("cache_hit", 0);
    if (IsSftpSession() && stage.compare(0, 5, _T("MLSD ")) == 0) return FTP_TRACE_RESULT((false));
    bool ok = RunSystemCurl(IsSftpSession() ? SftpListingWireArgs(args) : args, raw, stage, reportFailure, 135000);
    FTP_TRACE_VALUE("response_bytes", raw.size());
    if (cache) { FTP_TRACE_VALUE("copied_response_bytes", raw.size()); cache->replies.emplace(args, RemoteListingCache::Reply{ok, raw}); }
    return FTP_TRACE_RESULT((ok));
}

// Retry only a read-only initial LIST. Never replay a mutation or weaken TLS.
bool ReadDisplayListing(const Text& dirPath, std::string& rawOutput, bool allowPassiveFallback)
{
    FTP_TRACE();
    const Text stage = _T("LIST ") + dirPath;
    DWORD code = 1;
    if (!allowPassiveFallback)
        return FTP_TRACE_RESULT((RunSystemCurl(BuildCurlAuthAndUrl(dirPath), rawOutput, stage, true, 135000, nullptr, &code)));
    if (ReadInitialListingWithTrace(dirPath, rawOutput, code)) return FTP_TRACE_RESULT((true));
    if (IsSftpSession() || !allowPassiveFallback || forceClassicPassive || DownloadCancelled() ||
        (code != 56 && code != 7 && code != 18 && code != 28)) return FTP_TRACE_RESULT((false));

    AddLog("log.data_mode_retry", FromBytes(std::to_string(code)));
    forceClassicPassive = true;
    if (ReadInitialListingWithTrace(dirPath, rawOutput, code))
    {
        AddLog("log.data_mode_pasv");
        return FTP_TRACE_RESULT((true));
    }
    forceClassicPassive = false;
    return FTP_TRACE_RESULT((false));
}

// END REMOTE LISTING TRANSPORT
