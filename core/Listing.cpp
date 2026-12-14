#include "Modules.h"

// ==========================================
// WCZYTYWANIE KATALOGU LOKALNEGO
// ==========================================

// Listing supplies row data; no HWND, translation or rendering here.
std::vector<PanelRow> ReadLocalPanelRows(const Text& path)
{
    FTP_TRACE();
    std::vector<PanelRow> rows;
    TCHAR searchPath[MAX_PATH];
    Text pattern = path;
    if (!pattern.empty() && pattern.back() != _T('\\')) pattern += _T("\\");
    pattern += _T("*");
    if (FAILED(StringCchCopy(searchPath, MAX_PATH, pattern.c_str()))) return rows;
    WIN32_FIND_DATA fd;
    HANDLE hFind = FindFirstFile(searchPath, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return rows;
    do
    {
        if (_tcscmp(fd.cFileName, _T(".")) == 0 || _tcscmp(fd.cFileName, _T("..")) == 0) continue;
        const bool directory = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        PanelRow row; row.name = fd.cFileName;
        row.kind = directory ? KIND_FOLDER : (_tcsrchr(fd.cFileName, _T('.')) ? KIND_EXTENSION : KIND_FILE);
        auto& data = row.data;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            data.mode = ReadLocalMode(JoinPath(path, row.name, _T('\\')));
        if (!directory)
            data.size = FromBytes(std::to_string((static_cast<ULONGLONG>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow));
        FILETIME localTime;
        SYSTEMTIME st;
        if (FileTimeToLocalFileTime(&fd.ftLastWriteTime, &localTime) && FileTimeToSystemTime(&localTime, &st))
        {
            TCHAR day[8], month[8], year[8], clock[12];
            StringCchPrintf(day, 8, _T("%02d"), st.wDay);
            StringCchPrintf(month, 8, _T("%02d"), st.wMonth);
            StringCchPrintf(year, 8, _T("%04d"), st.wYear);
            StringCchPrintf(clock, 12, _T("%02d:%02d"), st.wHour, st.wMinute);
            data.day = day; data.month = month; data.yearOrTime = year; data.clock = clock; data.validDate = true;
        }
        rows.push_back(std::move(row));
    } while (FindNextFile(hFind, &fd));
    FindClose(hFind);
    FTP_TRACE_VALUE("rows", rows.size());
    return rows;
}

namespace {
void ParseRemotePanelRows(const std::string& rawOutput, std::vector<PanelRow>& rows)
{
    FTP_TRACE();
    rows.clear();
    std::istringstream stream(rawOutput);
    std::string line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::istringstream ls(line);
        std::string perms, links, owner, group, sizeStr, month, day, timeOrYear;
        if (!(ls >> perms >> links >> owner >> group >> sizeStr >> month >> day >> timeOrYear)) continue;
        std::string name;
        std::getline(ls, name);
        size_t firstChar = name.find_first_not_of(" \t");
        if (firstChar == std::string::npos) continue;
        name = name.substr(firstChar);
        if (name == "." || name == "..") continue;
        const bool directory = !perms.empty() && perms[0] == 'd';
        PanelRow row; row.name = AnsiToTChar(name);
        if (row.name.empty() || row.name.size() >= MAX_PATH) continue;
        row.kind = directory ? KIND_FOLDER :
            (perms[0] != '-' ? KIND_UNSUPPORTED : (name.rfind('.') != std::string::npos ? KIND_EXTENSION : KIND_FILE));
        if (ToUtf8(row.name) != name) row.kind = KIND_UNSUPPORTED;
        row.data.size = directory ? Text() : AnsiToTChar(sizeStr);
        if (row.kind != KIND_UNSUPPORTED) row.data.mode = ParseUnixMode(perms);
        row.data.remote = true; row.data.validDate = true;
        row.data.day = AnsiToTChar(day); row.data.month = AnsiToTChar(month); row.data.yearOrTime = AnsiToTChar(timeOrYear);
        rows.push_back(std::move(row));
    }
    FTP_TRACE_VALUE("rows", rows.size());
}

} // namespace

bool ReadRemotePanelRows(const Text& path, bool allowPassiveFallback, std::vector<PanelRow>& rows)
{
    FTP_TRACE();
    Text dirPath = path;
    if (dirPath.empty()) dirPath = _T("/");
    if (dirPath.back() != _T('/')) dirPath += _T("/");
    std::string rawOutput;
    if (!ReadDisplayListing(dirPath, rawOutput, allowPassiveFallback)) return FTP_TRACE_RESULT((false));
    ParseRemotePanelRows(rawOutput, rows);
    return FTP_TRACE_RESULT((true));
}

std::basic_string<TCHAR> BuildLocalFullPath(const TCHAR* name)
{
    FTP_TRACE();
    size_t len = _tcslen(currentLocalPath);
    if (len > 0 && currentLocalPath[len - 1] == _T('\\'))
        return std::basic_string<TCHAR>(currentLocalPath) + name;
    return std::basic_string<TCHAR>(currentLocalPath) + _T("\\") + name;
}

Text JoinPath(const Text& parent, const Text& name, TCHAR separator)
{
    FTP_TRACE();
    return parent + ((!parent.empty() && parent.back() == separator) ? Text() : Text(1, separator)) + name;
}

bool ReadLocalChildren(const Text& path, std::vector<TreeEntry>& entries)
{
    FTP_TRACE();
    entries.clear();
    DWORD attrs = GetFileAttributes(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY) ||
        (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return FTP_TRACE_RESULT((false));
    WIN32_FIND_DATA fd = {};
    HANDLE find = FindFirstFile(JoinPath(path, _T("*"), _T('\\')).c_str(), &fd);
    if (find == INVALID_HANDLE_VALUE) return FTP_TRACE_RESULT((GetLastError() == ERROR_FILE_NOT_FOUND));
    bool ok = true;
    do
    {
        Text name = fd.cFileName;
        if (name == _T(".") || name == _T("..")) continue;
        if (!IsSafeLocalName(name) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) { ok = false; break; }
        entries.push_back({name, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
    } while (FindNextFile(find, &fd));
    if (ok && GetLastError() != ERROR_NO_MORE_FILES) ok = false;
    FindClose(find);
    FTP_TRACE_VALUE("children", entries.size());
    return FTP_TRACE_RESULT((ok));
}

// Combine two independent, read-only listing requests in one sequential curl
// process. Keep the existing parsers and name verification. A server/curl that
// cannot do this falls back to the original separate requests for this operation.
bool IsEmptyUnixListing(const std::string& raw)
{
    FTP_TRACE();
    std::istringstream input(raw);
    std::string line;
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.compare(0, 6, "total ") == 0 && line.size() > 6 &&
            line.find_first_not_of("0123456789", 6) == std::string::npos) continue;
        std::istringstream fields(line);
        std::string perms, links, owner, group, size, month, day, date, name;
        if (!(fields >> perms >> links >> owner >> group >> size >> month >> day >> date) ||
            ParseUnixMode(perms).empty() || size.find_first_not_of("0123456789") != std::string::npos) return FTP_TRACE_RESULT((false));
        std::getline(fields, name);
        size_t first = name.find_first_not_of(" \t");
        if (first == std::string::npos || (name.substr(first) != "." && name.substr(first) != "..")) return FTP_TRACE_RESULT((false));
    }
    return FTP_TRACE_RESULT((true));
}

// Strict Unix LIST parsing for recursive operations. Unknown formats and links fail closed.
bool ReadRemoteChildren(const Text& path, std::vector<TreeEntry>& children, RemoteListingCache* cache)
{
    FTP_TRACE();
    children.clear();
    const Text url = BuildRemoteListingUrl(path);
    std::string raw;
    PrefetchListingPair(path, true, cache);
    bool all = ReadRemoteListing(_T("--request \"LIST -a\" ") + url, raw, _T("LIST -a ") + path, false, cache);
    if (!all && (IsSftpSession() || !ReadRemoteListing(url, raw, _T("LIST ") + path, true, cache))) return FTP_TRACE_RESULT((false));
    std::istringstream stream(raw);
    std::string line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.compare(0, 6, "total ") == 0 && line.size() > 6 &&
            line.find_first_not_of("0123456789", 6) == std::string::npos) continue;
        std::istringstream ls(line);
        std::string perms, links, owner, group, size, month, day, date;
        if (!(ls >> perms >> links >> owner >> group >> size >> month >> day >> date) ||
            ParseUnixMode(perms).empty() || size.find_first_not_of("0123456789") != std::string::npos) return FTP_TRACE_RESULT((false));
        std::string name;
        std::getline(ls, name);
        size_t first = name.find_first_not_of(" \t");
        if (first == std::string::npos) return FTP_TRACE_RESULT((false));
        name = name.substr(first);
        if (name == "." || name == "..") continue;
        Text converted = AnsiToTChar(name);
        if (!IsSafeRemoteName(converted) || converted.size() >= MAX_PATH || ToUtf8(converted) != name) return FTP_TRACE_RESULT((false));
        for (const auto& previous : children) if (previous.name == converted) return FTP_TRACE_RESULT((false));
        TreeEntry child{converted, perms[0] == 'd', ParseUnixMode(perms)};
        child.bytesKnown = ParseByteCount(size, child.bytes);
        children.push_back(child);
    }
    // Many servers return 550 for NLST of an empty directory. Do not send
    // a redundant NLST if the explicit all-files listing is already empty.
    FTP_TRACE_VALUE("parsed_children", children.size());
    if (all && children.empty() && !IsSftpSession()) return FTP_TRACE_RESULT((true));
    std::string names;
    bool nlstOk = ReadRemoteListing((all ? Text(_T("--list-only --request \"NLST -a\" ")) : Text(_T("--list-only "))) + url,
                                      names, (all ? Text(_T("NLST -a ")) : Text(_T("NLST "))) + path, false, cache);
    if (nlstOk)
    {
        std::istringstream nameStream(names);
        std::vector<Text> exactNames;
        while (std::getline(nameStream, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == "." || line == "..") continue;
            Text exact = AnsiToTChar(line);
            if (!IsSafeRemoteName(exact) || ToUtf8(exact) != line) return FTP_TRACE_RESULT((false));
            exactNames.push_back(exact);
        }
        bool exact = exactNames.size() == children.size();
        for (const auto& child : children)
            if (std::count(exactNames.begin(), exactNames.end(), child.name) != 1) exact = false;
        if (exact) return FTP_TRACE_RESULT((true));
        // Missing directories in NLST are known on some servers. Extra or
        // contradictory names are unsafe; do not silently discard them.
        for (const auto& name : exactNames)
            if (std::count(exactNames.begin(), exactNames.end(), name) != 1 ||
                std::find_if(children.begin(), children.end(), [&](const TreeEntry& child){ FTP_TRACE_NAMED("ReadRemoteChildren::findName"); return child.name == name; }) == children.end()) return FTP_TRACE_RESULT((false));
    }
    if (IsSftpSession() || !ReadRemoteListing(_T("--request MLSD ") + url, names, _T("MLSD ") + path, true, cache)) return FTP_TRACE_RESULT((false));
    std::istringstream factsStream(names);
    std::vector<Text> verified;
    while (std::getline(factsStream, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t split = line.find(' ');
        if (split == std::string::npos || split + 1 == line.size() || split == 0 || line[split-1] != ';') return FTP_TRACE_RESULT((false));
        std::string facts = line.substr(0, split), name = line.substr(split + 1);
        for (char& c : facts) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        facts = ";" + facts;
        if (facts.find(";type=cdir;") != std::string::npos || facts.find(";type=pdir;") != std::string::npos) continue;
        Text exact = AnsiToTChar(name);
        if (!IsSafeRemoteName(exact) || ToUtf8(exact) != name || std::find(verified.begin(), verified.end(), exact) != verified.end()) return FTP_TRACE_RESULT((false));
        auto child = std::find_if(children.begin(), children.end(), [&](const TreeEntry& entry){ FTP_TRACE_NAMED("ReadRemoteChildren::findExactEntry"); return entry.name == exact; });
        if (child == children.end() || facts.find(child->directory ? ";type=dir;" : ";type=file;") == std::string::npos) return FTP_TRACE_RESULT((false));
        verified.push_back(exact);
    }
    return FTP_TRACE_RESULT((verified.size() == children.size()));
}

namespace {
// Listing owns traversal and observations only. The caller selects which
// metadata is needed. No counters, rate clocks or progress updates here.
bool ScanOperationTree(const Text& parent, std::vector<TreeEntry>& entries,
                       bool remote, bool readSizes, OperationTreePlan& plan, unsigned depth)
{
    FTP_TRACE();
    if (OperationStopRequested()) return FTP_TRACE_RESULT((false));
    if (depth >= 128) { AddLog("log.operation_scan_failed", parent); return FTP_TRACE_RESULT((false)); }
    RemoteListingCache siblingCache;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        auto& entry = entries[i];
        if (remote && i % 4 == 0) { siblingCache = RemoteListingCache{}; PrefetchSiblingListings(parent, entries, i, siblingCache); }
        PumpDownloadMessages();
        if (OperationStopRequested()) return FTP_TRACE_RESULT((false));
        if (remote ? !IsSafeRemoteName(entry.name) : !IsSafeLocalName(entry.name))
        { AddLog("log.operation_scan_failed", entry.name); return FTP_TRACE_RESULT((false)); }
        const Text path = JoinPath(parent, entry.name, remote ? _T('/') : _T('\\'));
        if (!remote)
        {
            DWORD attrs = INVALID_FILE_ATTRIBUTES;
            if (readSizes && !entry.directory)
            {
                // One metadata query normally supplies both the type and size.
                // If size is unavailable, retain the previous unknown-size path
                // and independently validate the type before accepting the entry.
                WIN32_FILE_ATTRIBUTE_DATA data = {};
                entry.bytesKnown = GetFileAttributesEx(path.c_str(), GetFileExInfoStandard, &data) != FALSE;
                if (entry.bytesKnown)
                {
                    attrs = data.dwFileAttributes;
                    entry.bytes = (static_cast<ByteCount>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
                }
                else attrs = GetFileAttributes(path.c_str());
            }
            else attrs = GetFileAttributes(path.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
                ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) != entry.directory)
            { AddLog("log.operation_scan_failed", path); return FTP_TRACE_RESULT((false)); }
        }
        if (!entry.directory) continue;
        std::vector<TreeEntry> children;
        const bool ok = remote ? ReadRemoteChildren(path, children, &siblingCache) : ReadLocalChildren(path, children);
        if (!ok || OperationStopRequested())
        { if (!OperationStopRequested()) AddLog("log.operation_scan_failed", path); return FTP_TRACE_RESULT((false)); }
        // std::map insertion preserves references. Move the child vector into
        // the snapshot, then enrich it in place instead of copying it.
        auto inserted = plan.children.emplace(path, std::move(children));
        if (!inserted.second) { AddLog("log.operation_scan_failed", path); return FTP_TRACE_RESULT((false)); }
        if (!ScanOperationTree(path, inserted.first->second, remote, readSizes, plan, depth + 1)) return FTP_TRACE_RESULT((false));
    }
    return FTP_TRACE_RESULT((true));
}
}

bool BuildOperationTree(const Text& parent, const std::vector<TreeEntry>& entries,
                        bool remote, bool readSizes, OperationTreePlan& plan)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("roots", entries.size());
    FTP_TRACE_VALUE("remote", remote);
    FTP_TRACE_VALUE("read_sizes", readSizes);
    OperationTreePlan candidate;
    candidate.roots = entries;
    if (!ScanOperationTree(parent, candidate.roots, remote, readSizes, candidate, 0)) return FTP_TRACE_RESULT((false));
    plan = std::move(candidate);
    FTP_TRACE_VALUE("directory_lists", plan.children.size());
    return FTP_TRACE_RESULT((true));
}

// BEGIN INDEXED MODE LOOKUP
namespace {
bool ParseModeListing(const std::string& raw, RemoteLookupSnapshot& snapshot)
{
    FTP_TRACE();
    std::istringstream listing(raw);
    std::string line;
    while (std::getline(listing, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.compare(0, 6, "total ") == 0 && line.size() > 6 &&
            line.find_first_not_of("0123456789", 6) == std::string::npos) continue;
        std::istringstream ls(line);
        std::string perms, links, owner, group, size, month, day, date, entry;
        if (!(ls >> perms >> links >> owner >> group >> size >> month >> day >> date) ||
            perms.size() < 10 || size.find_first_not_of("0123456789") != std::string::npos) return FTP_TRACE_RESULT((false));
        std::getline(ls, entry);
        size_t first = entry.find_first_not_of(" \t");
        if (first == std::string::npos) return FTP_TRACE_RESULT((false));
        entry = entry.substr(first);
        if (entry == "." || entry == "..") continue;
        snapshot.listedEntries = true;
        auto add = [&](const std::string& name) {
            FTP_TRACE_NAMED("ParseModeListing::add");
            auto& row = snapshot.rows[name];
            ++row.matches; row.perms = perms; row.size = size;
        };
        add(entry);
        // Preserve the original target-specific symlink rejection, including
        // names containing the literal separator. No symlink is accepted.
        if (perms[0] == 'l')
            for (size_t pos = entry.find(" -> "); pos != std::string::npos; pos = entry.find(" -> ", pos+1))
                add(entry.substr(0, pos));
    }
    FTP_TRACE_VALUE("indexed_list_names", snapshot.rows.size());
    return FTP_TRACE_RESULT((true));
}
void ParseModeNames(const std::string& raw, RemoteLookupSnapshot& snapshot)
{
    FTP_TRACE();
    std::istringstream stream(raw);
    std::string line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        ++snapshot.names[line].exact;
        size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) ++snapshot.names[line.substr(first)].ambiguous;
    }
    FTP_TRACE_VALUE("indexed_nlst_names", snapshot.names.size());
}
bool ParseModeFacts(const std::string& raw, RemoteLookupSnapshot& snapshot)
{
    FTP_TRACE();
    std::istringstream stream(raw);
    std::string line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t split = line.find(' ');
        if (split == std::string::npos || split + 1 == line.size() || split == 0 || line[split-1] != ';') return FTP_TRACE_RESULT((false));
        std::string facts = line.substr(0, split), entry = line.substr(split + 1);
        for (char& c : facts) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        facts = ";" + facts;
        if (facts.find(";type=cdir;") != std::string::npos || facts.find(";type=pdir;") != std::string::npos) continue;
        size_t first = entry.find_first_not_of(" \t");
        if (first != std::string::npos) ++snapshot.facts[entry.substr(first)].ambiguous;
        auto& row = snapshot.facts[entry];
        ++row.exact;
        row.directory = facts.find(";type=dir;") != std::string::npos;
        row.file = facts.find(";type=file;") != std::string::npos;
    }
    FTP_TRACE_VALUE("indexed_mlsd_names", snapshot.facts.size());
    return FTP_TRACE_RESULT((true));
}
} // namespace
bool LookupRemoteModeListing(const Text& parent, const Text& name, bool all, RemoteModeInfo& info, RemoteListingCache* cache)
{
    FTP_TRACE();
    info = RemoteModeInfo();
    if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
    RemoteLookupSnapshot temporary;
    auto& snapshot = cache ? cache->lookups[{parent, all}] : temporary;
    const Text url = BuildRemoteListingUrl(parent);
    std::string raw;
    FTP_TRACE_VALUE("parsed_list_cache_hit", snapshot.listLoaded);
    if (!snapshot.listLoaded)
    {
        snapshot.listLoaded = true;
        snapshot.listOk = ReadRemoteListing((all ? Text(_T("--request \"LIST -a\" ")) : Text()) + url, raw,
                           (all ? Text(_T("LIST -a ")) : Text(_T("LIST "))) + parent, all, cache) && ParseModeListing(raw, snapshot);
    }
    const std::string target = ToUtf8(name);
    info.listedEntries = snapshot.listedEntries;
    const auto row = snapshot.rows.find(target);
    if (row != snapshot.rows.end())
    {
        info.observed = info.exists = true;
        info.directory = row->second.perms[0] == 'd';
        info.mode = ParseUnixMode(row->second.perms);
        info.bytesKnown = ParseByteCount(row->second.size, info.bytes);
    }
    if (!snapshot.listOk || (row != snapshot.rows.end() && (row->second.matches > 1 || info.mode.empty()))) return FTP_TRACE_RESULT((false));
    if (all && !snapshot.listedEntries && !IsSftpSession())
    {
        // If a complete pair was already obtained during Upload, do not
        // accept an empty LIST that contradicts its successful NLST. Keep
        // the existing empty-directory handling when NLST failed (550).
        if (cache && cache->uploadCompleteFirst)
        {
            const Text namesArgs = _T("--list-only --request \"NLST -a\" ") + url;
            const auto namesReply = cache->replies.find(namesArgs);
            if (namesReply != cache->replies.end() && namesReply->second.ok)
            {
                if (!snapshot.namesLoaded)
                {
                    snapshot.namesLoaded = snapshot.namesOk = true;
                    ParseModeNames(namesReply->second.text, snapshot);
                }
                for (const auto& n : snapshot.names)
                    if (n.first != "." && n.first != "..")
                    {
                        info.observed = true; // contradictory evidence, not absence
                        FTP_TRACE_VALUE("upload_empty_list_conflict", 1);
                        return FTP_TRACE_RESULT((false));
                    }
            }
        }
        return FTP_TRACE_RESULT((true));
    }
    if (!all && !info.exists) return FTP_TRACE_RESULT((true));
    if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
    FTP_TRACE_VALUE("parsed_names_cache_hit", snapshot.namesLoaded);
    if (!snapshot.namesLoaded)
    {
        snapshot.namesLoaded = true;
        snapshot.namesOk = ReadRemoteListing((all ? Text(_T("--list-only --request \"NLST -a\" ")) : Text(_T("--list-only "))) + url,
                               raw, (all ? Text(_T("NLST -a ")) : Text(_T("NLST "))) + parent, false, cache);
        if (snapshot.namesOk) ParseModeNames(raw, snapshot);
    }
    if (snapshot.namesOk)
    {
        if (IsSftpSession() && !snapshot.listedEntries)
            for (const auto& n : snapshot.names)
                if (n.first != "." && n.first != "..")
                { info.observed = true; return FTP_TRACE_RESULT((false)); }
        const auto n = snapshot.names.find(target);
        unsigned exact = n == snapshot.names.end() ? 0 : n->second.exact;
        unsigned ambiguous = n == snapshot.names.end() ? 0 : n->second.ambiguous;
        if (exact || ambiguous) info.observed = true;
        if (info.exists ? (exact == 1 && ambiguous == 1) : (exact == 0 && ambiguous == 0)) return FTP_TRACE_RESULT((true));
        if (!info.exists || exact || ambiguous) return FTP_TRACE_RESULT((false));
    }
    if (IsSftpSession() || DownloadCancelled()) return FTP_TRACE_RESULT((false));
    FTP_TRACE_VALUE("parsed_facts_cache_hit", snapshot.factsLoaded);
    if (!snapshot.factsLoaded)
    {
        snapshot.factsLoaded = true;
        snapshot.factsOk = ReadRemoteListing(_T("--request MLSD ") + url, raw, _T("MLSD ") + parent, all, cache) && ParseModeFacts(raw, snapshot);
    }
    if (!snapshot.factsOk) return FTP_TRACE_RESULT((false));
    const auto f = snapshot.facts.find(target);
    unsigned exact = f == snapshot.facts.end() ? 0 : f->second.exact;
    unsigned ambiguous = f == snapshot.facts.end() ? 0 : f->second.ambiguous;
    bool correctType = f != snapshot.facts.end() && (info.directory ? f->second.directory : f->second.file);
    if (exact || ambiguous) info.observed = true;
    return FTP_TRACE_RESULT((info.exists ? (exact == 1 && ambiguous == 1 && correctType) : (exact == 0 && ambiguous == 0)));
}
// END INDEXED MODE LOOKUP

bool LookupRemoteMode(const Text& path, RemoteModeInfo& info, RemoteListingCache* cache)
{
    FTP_TRACE();
    size_t slash = path.find_last_of(_T('/'));
    if (slash == Text::npos || slash + 1 == path.size()) return FTP_TRACE_RESULT((false));
    Text name = path.substr(slash + 1);
    if (!IsSafeRemoteName(name)) return FTP_TRACE_RESULT((false));
    Text parent = slash == 0 ? _T("/") : path.substr(0, slash);
    if (IsSftpSession()) return FTP_TRACE_RESULT((LookupRemoteModeListing(parent, name, true, info, cache)));
    // Upload uses a complete observation from the outset. Keep ordinary
    // listing only as a compatibility check for uncertain or empty responses.
    if (cache && cache->uploadCompleteFirst)
    {
        RemoteModeInfo complete;
        const bool completeOk = LookupRemoteModeListing(parent, name, true, complete, cache);
        if (completeOk && (complete.exists || complete.listedEntries || name[0] == _T('.')))
        { info = complete; return FTP_TRACE_RESULT((true)); }
        if (name[0] != _T('.') && !complete.observed && !DownloadCancelled())
        {
            FTP_TRACE_VALUE("upload_ordinary_fallback", 1);
            PrefetchListingPair(parent, false, cache);
            RemoteModeInfo ordinary;
            const bool ordinaryOk = LookupRemoteModeListing(parent, name, false, ordinary, cache);
            if (ordinaryOk && ordinary.exists)
            { info = ordinary; return FTP_TRACE_RESULT((true)); }
            // Never infer absence from an unsupported/failed complete listing,
            // or when ordinary evidence contradicts an empty complete listing.
            if (completeOk && ordinaryOk && !ordinary.observed && !ordinary.listedEntries)
            { info = complete; return FTP_TRACE_RESULT((true)); }
        }
        info = complete;
        return FTP_TRACE_RESULT((false));
    }
    // Explicit LIST -a also checks hidden entries that ordinary LIST can omit.
    // Try the regular listing first for an existing non-hidden target.
    RemoteModeInfo ordinary;
    if (cache)
    {
        const Text allArgs = _T("--request \"LIST -a\" ") + BuildRemoteListingUrl(parent);
        auto cached = cache->replies.find(allArgs);
        if (cached != cache->replies.end() && cached->second.ok &&
            LookupRemoteModeListing(parent, name, true, info, cache) && info.exists) return FTP_TRACE_RESULT((true));
    }
    if (name[0] != _T('.') && LookupRemoteModeListing(parent, name, false, ordinary, cache) && ordinary.exists)
    { info = ordinary; return FTP_TRACE_RESULT((true)); }
    if (!LookupRemoteModeListing(parent, name, true, info, cache)) return FTP_TRACE_RESULT((false));
    if (!info.exists && (ordinary.observed || (ordinary.listedEntries && !info.listedEntries))) return FTP_TRACE_RESULT((false));
    return FTP_TRACE_RESULT((true));
}

// Read the destination of the existing local operation tree before any STOR,
// MKD or CHMOD. Keep verified target observations, not invented LIST replies.
// A missing directory has no remote subtree to scan. An unsafe or failed
// lookup is NOT a missing object: leave it out of the snapshot.
namespace {
bool ReadUploadSnapshotTree(const Text& localParent, const Text& remoteParent,
                        const std::vector<TreeEntry>& entries, const OperationTreePlan& plan,
                        std::map<Text, RemoteModeInfo>& snapshot, RemoteListingCache& cache,
                        unsigned depth)
{
    FTP_TRACE();
    if (depth >= 128 || OperationStopRequested()) return FTP_TRACE_RESULT((false));
    if (entries.empty()) return FTP_TRACE_RESULT((true));
    // The entire selected subtree uses explicit all-entry listings. Sibling
    // prefetch may have already populated this pair; the transport reuses it.
    PrefetchListingPair(remoteParent, true, &cache);
    std::vector<TreeEntry> existingDirectories;
    for (const auto& entry : entries)
    {
        PumpDownloadMessages();
        if (OperationStopRequested()) return FTP_TRACE_RESULT((false));
        if (!IsSafeLocalName(entry.name) || !IsSafeRemoteName(entry.name)) continue;
        const Text remote = JoinPath(remoteParent, entry.name, _T('/'));
        RemoteModeInfo before;
        if (!LookupRemoteMode(remote, before, &cache) ||
            (before.exists && before.directory != entry.directory)) continue;
        snapshot.emplace(remote, before);
        if (before.exists && entry.directory)
        {
            const Text local = JoinPath(localParent, entry.name, _T('\\'));
            const auto children = plan.children.find(local);
            if (children == plan.children.end()) return FTP_TRACE_RESULT((false));
            // Nothing selected below this directory: its own verified mode
            // is sufficient; avoid listing unrelated remote children.
            if (!children->second.empty()) existingDirectories.push_back(entry);
        }
    }
    for (size_t i = 0; i < existingDirectories.size(); ++i)
    {
        if (i % 4 == 0) PrefetchSiblingListings(remoteParent, existingDirectories, i, cache);
        const auto& entry = existingDirectories[i];
        const Text local = JoinPath(localParent, entry.name, _T('\\'));
        const auto children = plan.children.find(local);
        if (children == plan.children.end()) return FTP_TRACE_RESULT((false));
        if (!ReadUploadSnapshotTree(local, JoinPath(remoteParent, entry.name, _T('/')),
                                children->second, plan, snapshot, cache, depth + 1))
            return FTP_TRACE_RESULT((false));
    }
    FTP_TRACE_VALUE("upload_snapshot_entries", snapshot.size());
    return FTP_TRACE_RESULT((!OperationStopRequested()));
}

} // namespace

bool ReadUploadSnapshot(const Text& localParent, const Text& remoteParent,
                        const std::vector<TreeEntry>& entries, const OperationTreePlan& plan,
                        std::map<Text, RemoteModeInfo>& snapshot, std::vector<PanelRow>* panel)
{
    FTP_TRACE();
    snapshot.clear();
    RemoteListingCache cache;
    cache.uploadCompleteFirst = true;
    if (!ReadUploadSnapshotTree(localParent, remoteParent, entries, plan, snapshot, cache, 0))
        return FTP_TRACE_RESULT((false));
    if (panel)
    {
        const Text url = BuildRemoteListingUrl(remoteParent);
        auto it = cache.replies.find(_T("--request \"LIST -a\" ") + url);
        if (it == cache.replies.end() || !it->second.ok) it = cache.replies.find(url);
        // Never obtain another listing for the display. Without a readable
        // initial panel snapshot, abort before any mutations.
        if (it == cache.replies.end() || !it->second.ok) return FTP_TRACE_RESULT((false));
        ParseRemotePanelRows(it->second.text, *panel);
    }
    return FTP_TRACE_RESULT((true));
}

bool ReadUploadBefore(const Text& path, bool parentAlreadyExisted,
                      const std::map<Text, RemoteModeInfo>& snapshot, RemoteModeInfo& before)
{
    FTP_TRACE();
    before = RemoteModeInfo{};
    if (!parentAlreadyExisted)
    {
        FTP_TRACE_VALUE("upload_new_parent", 1);
        return FTP_TRACE_RESULT((true));
    }
    const auto found = snapshot.find(path);
    FTP_TRACE_VALUE("upload_initial_snapshot_hit", found != snapshot.end());
    if (found == snapshot.end()) return FTP_TRACE_RESULT((false));
    before = found->second;
    return FTP_TRACE_RESULT((true));
}

bool ReadUploadSourceSize(const Text& path, ByteCount& bytes)
{
    FTP_TRACE();
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (!GetFileAttributesEx(path.c_str(), GetFileExInfoStandard, &data) ||
        (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return FTP_TRACE_RESULT((false));
    bytes = (static_cast<ByteCount>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    return FTP_TRACE_RESULT((true));
}
void RecordUploadFileResult(std::map<Text, RemoteModeInfo>& snapshot, const Text& path,
                            bool sent, ByteCount bytes, bool bytesKnown, const RemoteModeInfo& before)
{
    FTP_TRACE();
    // STOR acknowledgement is evidence of the transfer, not a fresh remote
    // stat. Size is the stable local source size; mode and date are unknown.
    RemoteModeInfo result;
    result.uploadChanged = true;
    result.exists = sent || before.exists;
    result.observed = sent;
    result.bytes = sent && bytesKnown ? bytes : 0;
    result.bytesKnown = sent && bytesKnown;
    FTP_TRACE_VALUE("upload_stor_acknowledged", sent);
    FTP_TRACE_VALUE("upload_source_size_known", result.bytesKnown);
    snapshot[path] = std::move(result);
}

void RecordUploadDirectoryResult(std::map<Text, RemoteModeInfo>& snapshot, const Text& path,
                                 bool created, const RemoteModeInfo& before)
{
    FTP_TRACE();
    RemoteModeInfo result = before;
    result.uploadChanged = true;
    result.exists = created || before.exists;
    result.directory = true;
    result.observed = created;
    if (!created) result.mode.clear();
    FTP_TRACE_VALUE("upload_directory_available", created);
    FTP_TRACE_VALUE("upload_directory_preexisting", before.exists);
    snapshot[path] = std::move(result);
}

void RecordUploadModeResult(std::map<Text, RemoteModeInfo>& snapshot, const Text& path,
                            bool acknowledged, const Text& mode)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("upload_chmod_acknowledged", acknowledged);
    auto found = snapshot.find(path);
    if (found == snapshot.end()) return;
    found->second.mode = acknowledged && found->second.observed ? mode : Text();
}

void UpdateUploadPanelRows(const Text& parent, const std::map<Text, RemoteModeInfo>& snapshot,
                           std::vector<PanelRow>& rows)
{
    FTP_TRACE();
    const Text prefix = JoinPath(parent, Text(), _T('/'));
    for (const auto& entry : snapshot)
    {
        const auto& path = entry.first;
        const auto& info = entry.second;
        if (!info.uploadChanged || path.compare(0, prefix.size(), prefix) != 0) continue;
        const Text name = path.substr(prefix.size());
        if (name.empty() || name.find(_T('/')) != Text::npos) continue;
        auto row = std::find_if(rows.begin(), rows.end(), [&](const PanelRow& r) {
            FTP_TRACE_NAMED("UpdateUploadPanelRows::match"); return r.name == name;
        });
        if (row == rows.end())
        {
            if (!info.observed || !info.exists) continue;
            PanelRow added{};
            added.name = name;
            added.kind = info.directory ? KIND_FOLDER : (name.find(_T('.')) != Text::npos ? KIND_EXTENSION : KIND_FILE);
            rows.push_back(std::move(added));
            row = rows.end()-1;
        }
        // No guessed remote timestamps, modes or sizes after a mutation.
        row->data = DisplayData{};
        row->data.remote = true;
        if (info.observed && info.exists)
        {
            row->data.mode = info.mode;
            if (!info.directory && info.bytesKnown) row->data.size = FromBytes(std::to_string(info.bytes));
        }
    }
}

// SFTP manual mutations also follow the one initial snapshot rule.
// Targets are checked against the shared exact-name index before any write.
bool ReadSftpEditSnapshot(const Text& parent, const std::vector<Text>& names,
                          std::map<Text, RemoteModeInfo>& snapshot, std::vector<PanelRow>& panel)
{
    FTP_TRACE();
    snapshot.clear(); panel.clear();
    RemoteListingCache cache;
    for (const auto& name : names)
    {
        if (!IsSafeRemoteName(name)) continue;
        RemoteModeInfo info;
        if (LookupRemoteModeListing(parent, name, true, info, &cache)) snapshot.emplace(name, info);
    }
    const Text args = _T("--request \"LIST -a\" ") + BuildRemoteListingUrl(parent);
    auto found = cache.replies.find(args);
    if (found == cache.replies.end() || !found->second.ok) return FTP_TRACE_RESULT((false));
    ParseRemotePanelRows(found->second.text, panel);
    return FTP_TRACE_RESULT((true));
}

bool ReadRemoteEditSnapshot(const Text& parent, const std::vector<Text>& names,
                          std::map<Text, RemoteModeInfo>& snapshot, std::vector<PanelRow>& panel)
{
    FTP_TRACE();
    snapshot.clear(); panel.clear();
    RemoteListingCache cache;
    cache.uploadCompleteFirst = true;
    PrefetchListingPair(parent, true, &cache);
    for (const auto& name : names)
    {
        if (!IsSafeRemoteName(name)) continue;
        RemoteModeInfo info;
        if (LookupRemoteMode(JoinPath(parent, name, _T('/')), info, &cache)) snapshot.emplace(name, info);
    }
    const Text args = _T("--request \"LIST -a\" ") + BuildRemoteListingUrl(parent);
    auto found = cache.replies.find(args);
    if (!IsSftpSession() && (found == cache.replies.end() || !found->second.ok))
        found = cache.replies.find(BuildRemoteListingUrl(parent));
    if (found == cache.replies.end() || !found->second.ok) return FTP_TRACE_RESULT((false));
    ParseRemotePanelRows(found->second.text, panel);
    return FTP_TRACE_RESULT((true));
}

void RecordSftpEditRow(std::vector<PanelRow>& panel, const Text& name, bool directory,
                        bool created, bool acknowledged, const Text& mode)
{
    FTP_TRACE();
    auto row = std::find_if(panel.begin(), panel.end(), [&](const PanelRow& r){
        FTP_TRACE_NAMED("RecordSftpEditRow::match"); return r.name == name;
    });
    if (created && acknowledged && row == panel.end())
    {
        PanelRow added{}; added.name = name; added.kind = directory ? KIND_FOLDER : KIND_FILE;
        added.data.remote = true; panel.push_back(std::move(added));
        row = panel.end()-1;
    }
    if (row != panel.end()) row->data.mode = acknowledged ? mode : Text();
}

bool VerifyRemoteSelection(const std::vector<SelectedEntry>& entries, RemoteListingCache* cache,
                           std::map<Text, ByteCount>* fileSizes)
{
    FTP_TRACE();
    RemoteListingCache ownCache;
    if (!cache) cache = &ownCache;
    if (IsSftpSession()) PrefetchListingPair(currentRemotePath, true, cache);
    else if (!entries.empty() && std::all_of(entries.begin(), entries.end(), [](const SelectedEntry& e){
        FTP_TRACE_NAMED("VerifyRemoteSelection::nonHiddenName");
        return !e.name.empty() && e.name[0] != _T('.'); })) PrefetchListingPair(currentRemotePath, false, cache);
    for (const auto& entry : entries)
    {
        if (entry.kind == KIND_UNSUPPORTED) continue;
        RemoteModeInfo info;
        if (!IsSafeRemoteName(entry.name) ||
            !LookupRemoteMode(JoinPath(currentRemotePath, entry.name, _T('/')), info, cache) ||
            !info.exists || info.directory != (entry.kind == KIND_FOLDER)) return FTP_TRACE_RESULT((false));
        if (fileSizes && !info.directory && info.bytesKnown) (*fileSizes)[entry.name] = info.bytes;
    }
    return FTP_TRACE_RESULT((true));
}

// Delete obtains the selected tree and panel in a single read-only phase.
// The panel is decoded from the same parent reply; it is never read again.
bool ReadDeleteSnapshot(const Text& parent, const std::vector<SelectedEntry>& entries,
                        OperationTreePlan& plan, std::vector<size_t>& indexes,
                        std::vector<PanelRow>& panel)
{
    FTP_TRACE();
    if (OperationStopRequested()) return FTP_TRACE_RESULT((false));
    RemoteListingCache cache;
    PrefetchListingPair(parent, true, &cache);
    std::vector<TreeEntry> targets;
    indexes.clear();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        if (OperationStopRequested()) return FTP_TRACE_RESULT((false));
        const auto& entry = entries[i];
        if (entry.kind == KIND_UNSUPPORTED) continue;
        RemoteModeInfo info;
        if (!IsSafeRemoteName(entry.name)) return FTP_TRACE_RESULT((false));
        if (!LookupRemoteModeListing(parent, entry.name, true, info, &cache))
        {
            // Compatibility fallback is confined to the initial read phase.
            if (IsSftpSession() || entry.name[0] == _T('.') || info.observed || OperationStopRequested()) return FTP_TRACE_RESULT((false));
            PrefetchListingPair(parent, false, &cache);
            if (!LookupRemoteModeListing(parent, entry.name, false, info, &cache)) return FTP_TRACE_RESULT((false));
        }
        if (!info.exists || info.directory != (entry.kind == KIND_FOLDER)) return FTP_TRACE_RESULT((false));
        for (const auto& target : targets)
            if (target.name == entry.name) return FTP_TRACE_RESULT((false));
        TreeEntry target{entry.name, info.directory, info.mode};
        if (!info.directory) { target.bytes = info.bytes; target.bytesKnown = info.bytesKnown; }
        targets.push_back(std::move(target)); indexes.push_back(i);
    }
    if (targets.empty() || OperationStopRequested()) return FTP_TRACE_RESULT((false));
    const Text url = BuildRemoteListingUrl(parent);
    auto reply = cache.replies.find(_T("--request \"LIST -a\" ") + url);
    if (reply == cache.replies.end() || !reply->second.ok) reply = cache.replies.find(url);
    if (reply == cache.replies.end() || !reply->second.ok) return FTP_TRACE_RESULT((false));
    ParseRemotePanelRows(reply->second.text, panel);
    for (const auto& target : targets)
    {
        size_t matches = 0;
        for (const auto& row : panel)
            if (row.name == target.name)
            {
                if (row.kind == KIND_UNSUPPORTED || (row.kind == KIND_FOLDER) != target.directory)
                    return FTP_TRACE_RESULT((false));
                ++matches;
            }
        if (matches != 1) return FTP_TRACE_RESULT((false));
    }
    // Only selected subdirectories are read; each is stored in the plan.
    if (!BuildOperationTree(parent, targets, true, false, plan)) return FTP_TRACE_RESULT((false));
    FTP_TRACE_VALUE("delete_initial_directories", plan.children.size() + 1);
    return FTP_TRACE_RESULT((!OperationStopRequested()));
}

const std::vector<TreeEntry>* ReadDeleteChildren(const OperationTreePlan& plan, const Text& path)
{
    FTP_TRACE();
    const auto found = plan.children.find(path);
    FTP_TRACE_VALUE("delete_snapshot_hit", found != plan.children.end());
    return found == plan.children.end() ? nullptr : &found->second;
}

void RecordDeleteResult(std::vector<Text>& removed, const Text& path, bool acknowledged)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("delete_acknowledged", acknowledged);
    if (acknowledged) removed.push_back(path);
}

void UpdateDeletePanelRows(const Text& parent, const std::vector<Text>& removed,
                           std::vector<PanelRow>& panel)
{
    FTP_TRACE();
    [[maybe_unused]] const size_t before = panel.size();
    // Only acknowledged removals are subtracted from the initial panel.
    for (auto row = panel.begin(); row != panel.end();)
    {
        const Text path = JoinPath(parent, row->name, _T('/'));
        if (std::find(removed.begin(), removed.end(), path) != removed.end()) row = panel.erase(row);
        else ++row;
    }
    FTP_TRACE_VALUE("delete_panel_removed", before - panel.size());
}

namespace {
// This pass is complete before any RETR or local mutation. Every directory
// is read once through the existing verified LIST/NLST/MLSD reader.
bool AppendDownloadTree(const Text& remoteParent, const Text& localParent,
    const TreeEntry& entry, size_t parent, size_t root, DownloadPlan& plan, unsigned depth,
    RemoteListingCache* prefetched = nullptr)
{
    FTP_TRACE();
    if (depth >= 128 || DownloadCancelled()) return FTP_TRACE_RESULT((false));
    PumpDownloadMessages();
    if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
    const Text remote = JoinPath(remoteParent, entry.name, _T('/'));
    const Text local = JoinPath(localParent, entry.name, _T('\\'));
    if (!IsSafeLocalName(entry.name) || !IsSafeRemoteName(entry.name) ||
        local.size() >= MAX_PATH || NormalizeMode(entry.verifiedMode).empty() ||
        (!entry.directory && !entry.bytesKnown))
    { AddLog("log.operation_scan_failed", remote); return FTP_TRACE_RESULT((false)); }
    const size_t index = plan.entries().size();
    DownloadPlan::Entry item;
    item.name = entry.name; item.remote = remote; item.local = local;
    item.mode = entry.verifiedMode; item.parent = parent; item.root = root;
    item.directory = entry.directory; item.bytes = entry.bytes;
    if (!plan.add(std::move(item))) { AddLog("log.operation_scan_failed", remote); return FTP_TRACE_RESULT((false)); }
    if (!entry.directory) return FTP_TRACE_RESULT((true));
    RemoteListingCache cache;
    std::vector<TreeEntry> children;
    if (!ReadRemoteChildren(remote, children, prefetched ? prefetched : &cache))
    { if (!DownloadCancelled()) AddLog("log.operation_scan_failed", remote); return FTP_TRACE_RESULT((false)); }
    RemoteListingCache siblingCache;
    for (size_t i = 0; i < children.size(); ++i)
    {
        if (i % 4 == 0) { siblingCache = RemoteListingCache{}; PrefetchSiblingListings(remote, children, i, siblingCache); }
        if (!AppendDownloadTree(remote, local, children[i], index, root, plan, depth + 1, &siblingCache)) return FTP_TRACE_RESULT((false));
    }
    return FTP_TRACE_RESULT((true));
}
}

bool BuildDownloadPlan(const Text& remoteParent, const Text& localParent,
                       const std::vector<SelectedEntry>& selected, DownloadPlan& plan)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("selected_entries", selected.size());
    DownloadPlan candidate;
    RemoteListingCache cache;
    // One verified parent listing for all selected roots. Fall back to the
    // exact selected-name lookup if unrelated entries (e.g. links) prevent
    // the strict whole-parent parser from accepting the listing.
    std::vector<TreeEntry> parentEntries;
    const bool fullParent = ReadRemoteChildren(remoteParent, parentEntries, &cache);
    FTP_TRACE_VALUE("full_parent_listing", fullParent);
    FTP_TRACE_VALUE("parent_entries", parentEntries.size());
    if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
    std::map<Text, TreeEntry> byName;
    if (fullParent) for (const auto& entry : parentEntries) byName.emplace(entry.name, entry);
    for (size_t i = 0; i < selected.size(); ++i)
    {
        const auto& selectedEntry = selected[i];
        if (selectedEntry.kind == KIND_UNSUPPORTED) continue;
        TreeEntry source{selectedEntry.name, selectedEntry.kind == KIND_FOLDER};
        if (fullParent)
        {
            auto found = byName.find(source.name);
            if (found == byName.end() || found->second.directory != source.directory)
            { AddLog("log.remote_listing_unsafe"); return FTP_TRACE_RESULT((false)); }
            source = found->second;
        }
        else
        {
            RemoteModeInfo info;
            if (!IsSafeRemoteName(source.name) ||
                !LookupRemoteMode(JoinPath(remoteParent, source.name, _T('/')), info, &cache) ||
                !info.exists || info.directory != source.directory)
            { AddLog("log.remote_listing_unsafe"); return FTP_TRACE_RESULT((false)); }
            source.verifiedMode = info.mode; source.bytes = info.bytes; source.bytesKnown = info.bytesKnown;
        }
        if (!AppendDownloadTree(remoteParent, localParent, source, DownloadPlan::noParent, i, candidate, 0))
            return FTP_TRACE_RESULT((false));
    }
    if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
    plan = std::move(candidate);
    return FTP_TRACE_RESULT((true));
}


// BEGIN LOCAL MODE IO
Text ParseUnixMode(const std::string& perms)
{
    FTP_TRACE();
    if (perms.size() < 10 || (perms[0] != '-' && perms[0] != 'd')) return Text();
    int special = 0;
    Text mode;
    for (int i = 0; i < 3; ++i)
    {
        char r = perms[1 + i * 3], w = perms[2 + i * 3], x = perms[3 + i * 3];
        if ((r != 'r' && r != '-') || (w != 'w' && w != '-')) return Text();
        int digit = (r == 'r' ? 4 : 0) + (w == 'w' ? 2 : 0);
        if (x == 'x') digit += 1;
        else if (i < 2 && (x == 's' || x == 'S'))
        { special |= (i == 0 ? 4 : 2); if (x == 's') digit += 1; }
        else if (i == 2 && (x == 't' || x == 'T'))
        { special |= 1; if (x == 't') digit += 1; }
        else if (x != '-') return Text();
        mode += static_cast<TCHAR>(_T('0') + digit);
    }
    if (special) mode.insert(mode.begin(), static_cast<TCHAR>(_T('0') + special));
    return mode;
}

Text LocalModeStream(const Text& path) { FTP_TRACE(); return path + _T(":FTPClient.CHMOD:$DATA"); }

Text ReadLocalMode(const Text& path)
{
    FTP_TRACE();
    DWORD attrs = GetFileAttributes(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return Text();
    HANDLE stream = CreateFile(LocalModeStream(path).c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (stream == INVALID_HANDLE_VALUE) return Text();
    char bytes[5] = {};
    DWORD count = 0;
    BOOL ok = ReadFile(stream, bytes, sizeof(bytes), &count, NULL);
    CloseHandle(stream);
    if (!ok || (count != 3 && count != 4)) return Text();
    Text value;
    for (DWORD i = 0; i < count; ++i) value += static_cast<TCHAR>(bytes[i]);
    return NormalizeMode(value);
}

