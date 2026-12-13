#include "Modules.h"

bool MatchesOperationPlan(const OperationTreePlan& plan, const Text& path,
                          const std::vector<TreeEntry>& actual)
{
    auto found = plan.children.find(path);
    bool same = found != plan.children.end() && found->second.size() == actual.size();
    if (same)
    {
        std::map<Text, bool> expected;
        for (const auto& entry : found->second) expected.emplace(entry.name, entry.directory);
        for (const auto& entry : actual)
        {
            auto it = expected.find(entry.name);
            if (it == expected.end() || it->second != entry.directory) { same = false; break; }
            expected.erase(it);
        }
        same = same && expected.empty();
    }
    if (!same) AddLog("log.operation_tree_changed", path);
    return same;
}

namespace {
bool SafeDirectory(const Text& path)
{
    const DWORD attrs = GetFileAttributes(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
        !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool ReadRegularSize(const Text& path, ByteCount& size)
{
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (!GetFileAttributesEx(path.c_str(), GetFileExInfoStandard, &data) ||
        (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    size = (static_cast<ByteCount>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    return true;
}

bool ParentChainSafe(const DownloadPlan& plan, const Text& localBase, size_t index)
{
    const auto& entries = plan.entries();
    for (size_t i = entries[index].parent; i != DownloadPlan::noParent; i = entries[i].parent)
        if (!SafeDirectory(entries[i].local)) return false;
    return SafeDirectory(localBase);
}

bool CompareAndCommitFile(const DownloadPlan& plan, const Text& localBase, size_t index, DownloadEntryState& state)
{
    const auto& entry = plan.entries()[index];
    ByteCount size = 0;
    if (!ParentChainSafe(plan, localBase, index) || !ReadRegularSize(state.temp, size))
    { AddLog("log.download_compare_failed", entry.local); return false; }
    if (size != entry.bytes)
    {
        AddLog("log.download_size_mismatch", Format("download.size_mismatch", {entry.remote,
            RateAmount(entry.bytes), RateAmount(size)}));
        return false;
    }
    const DWORD attrs = GetFileAttributes(entry.local.c_str());
    const DWORD attrError = attrs == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_SUCCESS;
    if ((attrs != INVALID_FILE_ATTRIBUTES && (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) ||
        (attrs == INVALID_FILE_ATTRIBUTES && attrError != ERROR_FILE_NOT_FOUND && attrError != ERROR_PATH_NOT_FOUND))
    { AddLog("log.download_compare_failed", entry.local); return false; }
    const Text before = attrs != INVALID_FILE_ATTRIBUTES ? ReadLocalMode(entry.local) : Text();
    AddLog("log.chmod_compare", Format("chmod.compare_before", {entry.remote,
        before.empty() ? Text(_T("-")) : before, entry.mode}));
    // Set CHMOD on the staged object before publishing it. A failure leaves
    // the old destination untouched. The ADS is not an NTFS ACL.
    if (!WriteLocalMode(state.temp, entry.mode))
    { AddLog("log.chmod_local_failed", entry.local); return false; }
    if (!MoveFileEx(state.temp.c_str(), entry.local.c_str(), state.existed ? MOVEFILE_REPLACE_EXISTING : 0))
    { AddLog("log.move_failed", entry.local); return false; }
    state.temp.clear();
    if (!ReadRegularSize(entry.local, size) || size != entry.bytes)
    { AddLog("log.download_compare_failed", entry.local); return false; }
    if (ReadLocalMode(entry.local) != entry.mode)
    {
        if (!SyncLocalMode(entry.local, entry.mode)) return false;
    }
    else AddLog("log.chmod_synced", entry.local + _T(" = ") + entry.mode);
    return true;
}

bool CheckDirectoryChildren(const DownloadPlan& plan, size_t index,
                            const std::vector<size_t>& childIndexes)
{
    const auto& entries = plan.entries();
    std::vector<TreeEntry> actual;
    if (!ReadLocalChildren(entries[index].local, actual))
    { AddLog("log.download_compare_failed", entries[index].local); return false; }
    // Exact names, not merely case-insensitive matches. Do not remove extras
    // from an existing destination tree; report a difference instead.
    std::map<Text, bool> expected;
    for (size_t child : childIndexes) expected.emplace(entries[child].name, entries[child].directory);
    bool same = true;
    for (const auto& entry : actual)
    {
        auto it = expected.find(entry.name);
        if (it == expected.end() || it->second != entry.directory) { same = false; continue; }
        expected.erase(it);
    }
    if (!expected.empty()) same = false;
    if (!same) AddLog("log.download_tree_mismatch", entries[index].local);
    return same;
}
}

void CompareDownloadedTree(const DownloadPlan& plan, const Text& localBase, std::vector<DownloadEntryState>& states)
{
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
            const bool ok = CompareAndCommitFile(plan, localBase, i, state);
            state.status = ok ? DownloadEntryStatus::Verified : DownloadEntryStatus::Failed;
            if (activeDownload) { if (ok) ++activeDownload->saved; else ++activeDownload->failed; }
            AddLog(ok ? "log.download_ok" : "log.download_failed", entries[i].remote);
        }
        if (!state.temp.empty())
        {
            if (DeleteFile(state.temp.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND) state.temp.clear();
            else AddLog("log.download_compare_failed", state.temp); // RAII retries cleanup.
        }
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
            bool ok = !DownloadCancelled() && ParentChainSafe(plan, localBase, i) && SafeDirectory(entries[i].local);
            if (ok)
            {
                const bool structure = CheckDirectoryChildren(plan, i, children[i]);
                const Text before = ReadLocalMode(entries[i].local);
                AddLog("log.chmod_compare", Format("chmod.compare_before", {entries[i].remote,
                    before.empty() ? Text(_T("-")) : before, entries[i].mode}));
                const bool mode = SyncLocalMode(entries[i].local, entries[i].mode);
                ok = structure && mode && allChildren;
            }
            state.status = ok ? DownloadEntryStatus::Verified : DownloadEntryStatus::Failed;
            if (!ok && activeDownload && !DownloadCancelled()) ++activeDownload->failed;
            AddLog(ok ? "log.download_ok" : "log.download_failed", entries[i].remote);
        }
        if (activeDownload && (state.status == DownloadEntryStatus::Verified || state.status == DownloadEntryStatus::Failed || state.status == DownloadEntryStatus::Skipped))
            ++activeDownload->comparedEntries;
        UpdateDownloadProgress();
    }
}
