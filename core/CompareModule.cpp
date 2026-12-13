#include "Modules.h"

bool MatchesOperationPlan(const OperationTreePlan& plan, const Text& path,
                          const std::vector<TreeEntry>& actual)
{
    FTP_TRACE();
    auto found = plan.children.find(path);
    FTP_TRACE_VALUE("actual_children", actual.size());
    FTP_TRACE_VALUE("expected_children", found == plan.children.end() ? 0 : found->second.size());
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
    return FTP_TRACE_RESULT((same));
}

namespace {
bool SafeDirectory(const Text& path)
{
    FTP_TRACE();
    const DWORD attrs = GetFileAttributes(path.c_str());
    return FTP_TRACE_RESULT((attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
        !(attrs & FILE_ATTRIBUTE_REPARSE_POINT)));
}

bool ReadRegularSize(const Text& path, ByteCount& size)
{
    FTP_TRACE();
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (!GetFileAttributesEx(path.c_str(), GetFileExInfoStandard, &data) ||
        (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return FTP_TRACE_RESULT((false));
    size = (static_cast<ByteCount>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    return FTP_TRACE_RESULT((true));
}

bool ParentChainSafe(const DownloadPlan& plan, const Text& localBase, size_t index)
{
    FTP_TRACE();
    const auto& entries = plan.entries();
    for (size_t i = entries[index].parent; i != DownloadPlan::noParent; i = entries[i].parent)
        if (!SafeDirectory(entries[i].local)) return FTP_TRACE_RESULT((false));
    return FTP_TRACE_RESULT((SafeDirectory(localBase)));
}

}

void LogDownloadModeComparison(const DownloadPlan::Entry& entry, bool exists)
{
    FTP_TRACE();
    const Text before = exists ? ReadLocalMode(entry.local) : Text();
    AddLog("log.chmod_compare", Format("chmod.compare_before", {entry.remote,
        before.empty() ? Text(_T("-")) : before, entry.mode}));
}

bool CompareStagedFile(const DownloadPlan& plan, const Text& localBase, size_t index, const DownloadEntryState& state)
{
    FTP_TRACE();
    const auto& entry = plan.entries()[index];
    ByteCount size = 0;
    if (!ParentChainSafe(plan, localBase, index) || !ReadRegularSize(state.temp, size))
    { AddLog("log.download_compare_failed", entry.local); return FTP_TRACE_RESULT((false)); }
    FTP_TRACE_VALUE("expected_file_bytes", entry.bytes);
    FTP_TRACE_VALUE("actual_file_bytes", size);
    if (size != entry.bytes)
    {
        AddLog("log.download_size_mismatch", Format("download.size_mismatch", {entry.remote,
            RateAmount(entry.bytes), RateAmount(size)}));
        return FTP_TRACE_RESULT((false));
    }
    const DWORD attrs = GetFileAttributes(entry.local.c_str());
    const DWORD attrError = attrs == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_SUCCESS;
    if ((attrs != INVALID_FILE_ATTRIBUTES && (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) ||
        (attrs == INVALID_FILE_ATTRIBUTES && attrError != ERROR_FILE_NOT_FOUND && attrError != ERROR_PATH_NOT_FOUND))
    { AddLog("log.download_compare_failed", entry.local); return FTP_TRACE_RESULT((false)); }
    LogDownloadModeComparison(entry, attrs != INVALID_FILE_ATTRIBUTES);
    return FTP_TRACE_RESULT((true));
}

bool ComparePublishedSize(const DownloadPlan::Entry& entry)
{
    FTP_TRACE();
    ByteCount size = 0;
    if (!ReadRegularSize(entry.local, size) || size != entry.bytes)
    { AddLog("log.download_compare_failed", entry.local); return FTP_TRACE_RESULT((false)); }
    return FTP_TRACE_RESULT((true));
}

bool CompareLocalMode(const DownloadPlan::Entry& entry)
{
    FTP_TRACE();
    return FTP_TRACE_RESULT((ReadLocalMode(entry.local) == entry.mode));
}

bool CompareDirectorySafe(const DownloadPlan& plan, const Text& localBase, size_t index)
{
    FTP_TRACE();
    return FTP_TRACE_RESULT((ParentChainSafe(plan, localBase, index) && SafeDirectory(plan.entries()[index].local)));
}

bool CompareDirectoryChildren(const DownloadPlan& plan, size_t index,
                            const std::vector<size_t>& childIndexes)
{
    FTP_TRACE();
    const auto& entries = plan.entries();
    std::vector<TreeEntry> actual;
    if (!ReadLocalChildren(entries[index].local, actual))
    { AddLog("log.download_compare_failed", entries[index].local); return FTP_TRACE_RESULT((false)); }
    FTP_TRACE_VALUE("actual_children", actual.size());
    FTP_TRACE_VALUE("expected_children", childIndexes.size());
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
    return FTP_TRACE_RESULT((same));
}
