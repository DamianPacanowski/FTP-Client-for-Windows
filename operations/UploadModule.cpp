#include "../core/Modules.h"

// Execute only the batch selected by OperationModule. No remote lookup,
// directory traversal, permission decisions or progress finalization here.
std::vector<bool> SendUploadBatch(const std::vector<UploadWork>& work, const std::vector<size_t>& indexes)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("batch_files", indexes.size());
    std::vector<CurlJob> jobs;
    jobs.reserve(indexes.size());
    for (size_t i : indexes)
    {
        const auto& w = work[i];
        jobs.push_back({_T("-T ") + QuoteArg(w.local) + _T(" -o NUL ") + BuildCurlAuthAndUrl(w.remote), _T("STOR ") + w.remote});
    }
    return RunCurlJobs(jobs);
}

std::vector<UploadModeResult> SendUploadModes(const std::vector<UploadWork>& work,
    const std::vector<size_t>& indexes, const std::vector<bool>* sent)
{
    FTP_TRACE();
    std::vector<UploadModeResult> results(indexes.size());
    if (sent && sent->size() != indexes.size()) return results;
    std::vector<std::pair<Text, Text>> changes;
    std::vector<size_t> positions;
    for (size_t j = 0; j < indexes.size(); ++j)
    {
        const auto& w = work[indexes[j]];
        // The decision is immutable. A failed overwrite may still need the
        // previously planned restoration; failed creations are not touched.
        if (!w.mode.applyRemote || (sent && !(*sent)[j] && !w.before.exists)) continue;
        results[j].attempted = true;
        changes.emplace_back(w.remote, w.mode.desired);
        positions.push_back(j);
    }
    FTP_TRACE_VALUE("chmod_jobs", changes.size());
    const auto acknowledged = ApplyRemoteModes(changes);
    for (size_t i = 0; i < positions.size(); ++i)
        results[positions[i]].acknowledged = acknowledged[i];
    return results;
}
