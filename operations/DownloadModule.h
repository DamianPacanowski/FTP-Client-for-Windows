#pragma once
#include "../core/RateModel.h"
#include <map>
#include <functional>
#include <utility>
#include <stdexcept>

// Read-only source manifest. Parent indices encode the tree in preorder;
// the operation state and the local temporary paths are deliberately separate.
template<class String, class Less = std::less<String>>
class DownloadManifest {
public:
    static constexpr size_t noParent = (std::numeric_limits<size_t>::max)();
    struct Entry {
        String name, remote, local, mode;
        size_t parent = noParent, root = 0;
        bool directory = false;
        ByteCount bytes = 0;
    };
    bool add(Entry e) { FTP_TRACE_NAMED("DownloadManifest::add");
        if (e.name.empty() || e.remote.empty() || e.local.empty() || e.mode.empty() ||
            (e.parent != noParent && (e.parent >= entries_.size() ||
                !entries_[e.parent].directory || entries_[e.parent].root != e.root)) ||
            localPaths_.count(e.local) || remotePaths_.count(e.remote)) return FTP_TRACE_RESULT((false));
        if (!e.directory && e.bytes > (std::numeric_limits<ByteCount>::max)() - bytes_) return FTP_TRACE_RESULT((false));
        const size_t index = entries_.size();
        if (e.directory) { ++folders_; e.bytes = 0; }
        else { ++files_; bytes_ += e.bytes; }
        localPaths_.emplace(e.local, index);
        remotePaths_.emplace(e.remote, index);
        entries_.push_back(std::move(e));
        return FTP_TRACE_RESULT((true));
    }
    const std::vector<Entry>& entries() const { FTP_TRACE_NAMED("DownloadManifest::entries"); return entries_; }
    size_t files() const { FTP_TRACE_NAMED("DownloadManifest::files"); return files_; }
    size_t folders() const { FTP_TRACE_NAMED("DownloadManifest::folders"); return folders_; }
    ByteCount bytes() const { FTP_TRACE_NAMED("DownloadManifest::bytes"); return bytes_; }
    bool containsLocal(const String& path) const { FTP_TRACE_NAMED("DownloadManifest::containsLocal"); return FTP_TRACE_RESULT((localPaths_.count(path) != 0)); }
private:
    std::vector<Entry> entries_;
    std::map<String, size_t, Less> localPaths_;
    std::map<String, size_t> remotePaths_;
    size_t files_ = 0, folders_ = 0;
    ByteCount bytes_ = 0;
};

// A fresh ledger per curl invocation. A sample is a cumulative size of a
// temporary file, not an increment. Repeated samples never double-count.
// A retry gets a fresh ledger after its temporary file has been truncated.
class ReceiptLedger {
public:
    explicit ReceiptLedger(size_t count) : sizes_(count, 0) { FTP_TRACE_NAMED("ReceiptLedger::ReceiptLedger"); }
    bool observe(size_t index, ByteCount size, ByteCount& delta) { FTP_TRACE_NAMED("ReceiptLedger::observe");
        delta = 0;
        if (index >= sizes_.size() || size < sizes_[index]) return FTP_TRACE_RESULT((false));
        delta = size - sizes_[index]; sizes_[index] = size; return FTP_TRACE_RESULT((true));
    }
private:
    std::vector<ByteCount> sizes_;
};

// Forward declarations keep this header independent of AppState.h.
// LocalPathLess and DownloadEntryState retain their existing definitions.
struct LocalPathLess;
struct DownloadEntryState;
#if defined(_WIN32) && defined(UNICODE)
using DownloadPlan = DownloadManifest<std::wstring, LocalPathLess>;
#else
using DownloadPlan = DownloadManifest<std::string, LocalPathLess>;
#endif

bool ReceiveDownloadTree(const DownloadPlan& plan, std::vector<DownloadEntryState>& states);

// Read-only listing transport (also used to verify Upload and Delete).
// AppState.h includes this header before defining Text and the cache types.
struct TreeEntry;
struct RemoteListingCache;
#if defined(_WIN32) && defined(UNICODE)
using DownloadListingText = std::wstring;
#else
using DownloadListingText = std::string;
#endif
DownloadListingText BuildRemoteListingUrl(const DownloadListingText& path);
void PrefetchListingPair(const DownloadListingText& path, bool all, RemoteListingCache* cache);
void PrefetchSiblingListings(const DownloadListingText& parent, const std::vector<TreeEntry>& entries,
                             size_t first, RemoteListingCache& cache);
bool ReadRemoteListing(const DownloadListingText& args, std::string& raw, const DownloadListingText& stage,
                       bool reportFailure, RemoteListingCache* cache);
bool ReadDisplayListing(const DownloadListingText& dirPath, std::string& rawOutput, bool allowPassiveFallback);
