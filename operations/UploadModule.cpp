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
