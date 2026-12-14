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

// BEGIN CHMOD DECISION
Text NormalizeMode(const Text& value)
{
    FTP_TRACE();
    if ((value.size() != 3 && value.size() != 4) ||
        value.find_first_not_of(_T("01234567")) != Text::npos) return Text();
    return value.size() == 4 && value[0] == _T('0') ? value.substr(1) : value;
}

// Pure comparison. A STOR may reset permissions, even when the initial
// values match. New objects have no known server mode. Never guess umask.
ModeDecision CHMOD(OperationKind operation, bool directory, bool exists,
                   const Text& local, const Text& remote)
{
    FTP_TRACE();
    ModeDecision result;
    if (operation == OperationKind::Upload)
    {
        result.desired = exists ? NormalizeMode(remote) : NormalizeMode(local);
        result.applyRemote = !result.desired.empty() && (!exists || !directory);
        result.writeLocal = exists && !result.desired.empty() && NormalizeMode(local) != result.desired;
    }
    else if (operation == OperationKind::Download)
    {
        result.desired = NormalizeMode(remote);
        // A staged file needs its own ADS even if the old destination matched.
        result.writeLocal = !result.desired.empty() && (!directory || !exists || NormalizeMode(local) != result.desired);
    }
    FTP_TRACE_VALUE("chmod_known", !result.desired.empty());
    FTP_TRACE_VALUE("chmod_remote_required", result.applyRemote);
    FTP_TRACE_VALUE("chmod_local_required", result.writeLocal);
    return result;
}

ModeDecision CHMOD(const Text& requested, const Text& previous, bool remote)
{
    FTP_TRACE();
    ModeDecision result;
    result.desired = NormalizeMode(requested);
    const bool changed = !result.desired.empty() && result.desired != NormalizeMode(previous);
    result.applyRemote = remote && changed;
    result.writeLocal = !remote && changed;
    return result;
}
// END CHMOD DECISION

// BEGIN UPLOAD MODE PREPARATION
// Work records describe the existing operation tree, not another tree/list.
// Complete all comparisons before the first server modification.
bool PrepareUploadModes(const Text& localParent, const Text& remoteParent,
                        const std::vector<TreeEntry>& entries, const OperationTreePlan& plan,
                        const std::map<Text, RemoteModeInfo>& snapshot,
                        std::map<Text, UploadWork>& prepared, unsigned depth, bool parentExisted)
{
    FTP_TRACE();
    if (depth >= 128 || OperationStopRequested()) return FTP_TRACE_RESULT(false);
    for (const auto& entry : entries)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) return FTP_TRACE_RESULT(false);
        if (!IsSafeLocalName(entry.name) || !IsSafeRemoteName(entry.name)) continue;
        UploadWork w;
        w.local = JoinPath(localParent, entry.name, _T('\\'));
        w.remote = JoinPath(remoteParent, entry.name, _T('/'));
        DWORD attrs = GetFileAttributes(w.local.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
            (((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) != entry.directory)) continue;
        if (!ReadUploadBefore(w.remote, parentExisted, snapshot, w.before) ||
            (w.before.exists && w.before.directory != entry.directory))
        { AddLog("log.chmod_lookup_failed", w.remote); continue; }
        w.localMode = ReadLocalMode(w.local);
        w.mode = CHMOD(OperationKind::Upload, entry.directory, w.before.exists, w.localMode, w.before.mode);
        FTP_DETAIL_LOG("log.chmod_compare", Format("chmod.compare_before", {w.remote,
            w.localMode.empty() ? Text(_T("-")) : w.localMode, w.before.exists ? w.before.mode : Text(_T("-"))}));
        // An existing object with unknown mode is not safe to overwrite.
        if (w.before.exists && w.mode.desired.empty()) continue;
        w.ready = true;
        const Text local = w.local, remote = w.remote;
        const bool existed = w.before.exists;
        if (!prepared.emplace(remote, std::move(w)).second) return FTP_TRACE_RESULT(false);
        if (entry.directory)
        {
            auto children = plan.children.find(local);
            if (children == plan.children.end() || !PrepareUploadModes(local, remote, children->second,
                plan, snapshot, prepared, depth + 1, existed)) return FTP_TRACE_RESULT(false);
        }
    }
    return FTP_TRACE_RESULT(!OperationStopRequested());
}
// END UPLOAD MODE PREPARATION

// BEGIN DOWNLOAD MODE PREPARATION
bool PrepareDownloadModes(const DownloadPlan& plan, std::vector<DownloadEntryState>& states)
{
    FTP_TRACE();
    if (states.size() != plan.entries().size()) return FTP_TRACE_RESULT(false);
    for (size_t i = 0; i < states.size(); ++i)
    {
        PumpDownloadMessages();
        if (DownloadCancelled()) return FTP_TRACE_RESULT(false);
        const auto& entry = plan.entries()[i];
        const DWORD attrs = GetFileAttributes(entry.local.c_str());
        const bool exists = attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
        const Text previous = exists ? ReadLocalMode(entry.local) : Text();
        states[i].mode = CHMOD(OperationKind::Download, entry.directory, exists, previous, entry.mode);
        if (states[i].mode.desired.empty()) return FTP_TRACE_RESULT(false);
        FTP_DETAIL_LOG("log.chmod_compare", Format("chmod.compare_before", {entry.remote,
            previous.empty() ? Text(_T("-")) : previous, states[i].mode.desired}));
    }
    return FTP_TRACE_RESULT(true);
}
// END DOWNLOAD MODE PREPARATION
