#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <tchar.h>
#include <strsafe.h>
#include <string>
#include <sstream>
#include <vector>
#include <fstream>
#include <map>
#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <array>
#include <locale>
#include <chrono>
#include <limits>
#include <cmath>
#include "../ftp_version.h"
#include "RateModel.h"
#include "../operations/DownloadModule.h"
#include <functional>
#include <set>
#include <utility>

constexpr int MIN_CLIENT_WIDTH = 990;

constexpr int MIN_CLIENT_HEIGHT = 400;

using Text = std::basic_string<TCHAR>;

// Internal file kinds; never compare translated text.
enum FileKind { KIND_FILE = 1, KIND_FOLDER = 2, KIND_EXTENSION = 3, KIND_UNSUPPORTED = 4 };

struct DisplayData { Text size; Text mode; Text day; Text month; Text yearOrTime; Text clock; bool remote = false; bool validDate = false; };
struct PanelRow { Text name; FileKind kind; DisplayData data; };

struct FtpProfile {
    std::basic_string<TCHAR> name;
    std::basic_string<TCHAR> host;
    std::basic_string<TCHAR> port;
    int protocol; // 0 = FTP, 1 = FTPS, 2 = SFTP
    std::basic_string<TCHAR> user;
    std::basic_string<TCHAR> pass;
    Text localPath; // Last local directory for this saved connection profile.
};

// ID polecen menu kontekstowego
enum {
    ID_CTX_LOCAL_OPEN = 201,
    ID_CTX_LOCAL_NEWFILE = 202,
    ID_CTX_LOCAL_NEWDIR = 203,
    ID_CTX_LOCAL_DELETE = 204,
    ID_CTX_REMOTE_NEWDIR = 205,
    ID_CTX_REMOTE_DELETE = 206
};

// ==========================================
// DZIENNIK OPERACJI (LOG)
// ==========================================


// ==========================================
// EXTERNAL LANGUAGE FILES (UTF-8, key=value)
// ==========================================
using LanguageMap = std::map<std::string, Text>;

struct LanguageFile { Text filename; Text label; Text code; };

struct SavedWindowPlacement
{
    int x, y, width, height;
    bool maximized;
};

// Built-in files are raw UTF-8 bytes compiled by windres into RCDATA.
using Version = std::array<unsigned int, 3>;

struct BuiltinLanguage { LanguageMap strings; bool preferBuiltin = false; };

struct LanguageFilenameLess {
    bool operator()(const Text& a, const Text& b) const { FTP_TRACE_NAMED("LanguageFilenameLess::operator()"); return _tcsicmp(a.c_str(), b.c_str()) < 0; }
};

struct StartupNotice { const char* key; Text filename; };

struct BuiltinLanguageSpec { std::wstring resource; Text filename; Text code; };

enum class LogEventKind { Message, Enter, Leave, Value };
struct LogEntry {
    std::string key;
    Text value;
    LogEventKind kind = LogEventKind::Message;
    const char* file = nullptr;
    const char* function = nullptr;
    const char* parentFile = nullptr;
    const char* parentFunction = nullptr;
    const char* detail = nullptr;
    std::uint64_t id = 0, parentId = 0, number = 0;
    long long timestampUs = 0, durationUs = 0;
};

struct InputBoxState {
    const TCHAR* prompt;
    TCHAR result[MAX_PATH];
    bool accepted;
};

struct ConfirmState { Text title, prompt; };

// Download runs on the original GUI thread, with its owner disabled and a
// dedicated modeless progress dialog. Pump messages while waiting for curl,
// so Windows can repaint and the user can cancel without starting another job.
enum class OperationKind { Download, Upload, Delete };
enum class DownloadPhase { None, Listing, Prepare, Transfer, Compare, Done };

struct DeleteLiveCounts { size_t saved = 0, failed = 0; };

struct DownloadProgress
{
    OperationKind kind = OperationKind::Download;
    bool listingBatchAllowed = true;
    HWND owner = NULL, dialog = NULL, status = NULL, counts = NULL, cancel = NULL;
    HWND progressBar = NULL, progressTotal = NULL, speed = NULL;
    HWND overallBar = NULL, overallTotal = NULL;
    size_t discovered = 0, processed = 0;
    bool overallKnown = false;
    size_t totalFiles = 0, totalFolders = 0, processedFiles = 0, processedFolders = 0;
    // DELE statuses already received, not yet reconciled by DeleteRemoteGroup.
    // Presentation only; never used to decide whether an FTP command succeeded.
    DeleteLiveCounts deleteLive;
    TransferRate rate;
    CommandClock commandClock;
    DownloadPhase downloadPhase = DownloadPhase::None;
    size_t receivedFiles = 0;
    // Presentation only: completed logical curl jobs, not transfer bytes or process count.
    size_t completedCommands = 0;
    size_t comparedEntries = 0;
    bool cancelled = false, quit = false, batchDownloadAllowed = true, fastCwdAllowed = true;
    RateTime::duration listingDuration{}, retrDuration{}, finalizeDuration{};
    size_t listingProcesses = 0, retrProcesses = 0, mutationProcesses = 0;
    RateTime::duration mutationDuration{};
    int quitCode = 0, overwrite = 0; // 0 ask, 1 replace existing, 2 skip existing.
    size_t saved = 0, failed = 0, skipped = 0;
    RateTime started{}, stageStarted{};
    ULONGLONG lastPaint = 0;
    Text stage;
    // Last presented input for each control; separate from measured state.
    struct PaintKey { bool valid = false; std::vector<ByteCount> values; Text stage;
        bool changed(std::initializer_list<ByteCount> next, const Text& nextStage = Text())
        {
            FTP_TRACE_NAMED("PaintKey::changed");
            if (valid && values.size() == next.size() && std::equal(values.begin(), values.end(), next.begin()) && stage == nextStage) return false;
            valid = true; values.assign(next.begin(), next.end()); stage = nextStage; return true;
        }
    } statusPaint, countsPaint, totalPaint, overallPaint, speedPaint, barPaint;
};

class DownloadSession {
public:
    DownloadProgress progress;
    explicit DownloadSession(HWND owner, OperationKind kind = OperationKind::Download);
    bool ready() const;
    ~DownloadSession();
};
// A separate curl process cannot reuse another process's FTP connection.
// Keep related operations in a single invocation with --next. Each transfer
// has its own exit code; the process exit code alone is NOT sufficient.
struct CurlJob { Text args; Text stage; ULONGLONG watchdogMs = 3660000ULL; };

const size_t CURL_BATCH_LIMIT = 24;

const size_t CURL_BATCH_COMMAND_LIMIT = 26000;

// Download-only jobs share the same authentication and transfer options. Unlike
// --next, multiple URLs in one operation use one common option set. curl still
// transfers sequentially. --fail-early stops a broken group at the first error.
struct DownloadCurlJob
{
    CurlJob original;
    Text options, url, output, tempPath;
};

// ==========================================
// TWORZENIE KONTROLEK GUI
// ==========================================

// CHMOD is a POSIX transfer mode, not a Windows NTFS ACL. Local values are
// stored on the object itself in a named NTFS stream; absence is shown as '-'.
// Never replace or weaken the Windows security descriptor.
const int CHMOD_COLUMN = 4;

struct SelectedEntry { Text name; FileKind kind; int index; };

struct TreeEntry { Text name; bool directory; Text verifiedMode = Text(); ByteCount bytes = 0; bool bytesKnown = false; };

// A snapshot is deliberately short-lived: one parent directory / read phase.
// Never carry pre-transfer listings into post-transfer verification.
// Parsed lookup indexes are owned by the same short-lived read snapshot as
// the raw replies. Never reuse them after a mutation of the parent directory.
struct RemoteLookupSnapshot
{
    struct ListRow { unsigned matches = 0; std::string perms, size; };
    struct NameRow { unsigned exact = 0, ambiguous = 0; bool file = false, directory = false; };
    bool listLoaded = false, listOk = false, listedEntries = false;
    bool namesLoaded = false, namesOk = false;
    bool factsLoaded = false, factsOk = false;
    std::map<std::string, ListRow> rows;
    std::map<std::string, NameRow> names, facts;
};
struct RemoteListingCache
{
    struct Reply { bool ok; std::string text; };
    std::map<Text, Reply> replies;
    std::map<std::pair<Text, bool>, RemoteLookupSnapshot> lookups;
    // Listing selects this policy for Upload snapshots only.
    bool uploadCompleteFirst = false;
};

// A fixed denominator requires discovering the complete selected tree first.
// This is read-only. Keep the verified source listing for downloads to avoid
// repeating every network read. Remote Delete executes only these selected
// paths and records acknowledged removals separately. No post-mutation LIST;
// the initial snapshot does not isolate against concurrent external changes.
struct OperationTreePlan
{
    std::vector<TreeEntry> roots;
    std::map<Text, std::vector<TreeEntry>> children;
};

// Read an exact target from its parent LIST and verify its name with NLST.
// A missing result is usable only after checking the listing including dotfiles.
struct RemoteModeInfo { bool exists = false; bool directory = false; bool observed = false; bool listedEntries = false; Text mode; ByteCount bytes = 0; bool bytesKnown = false; bool uploadChanged = false; };

// The editor is a native EDIT control placed on the selected ListView subitem.
struct ChmodEditState {
    HWND list = NULL;
    Text directory;
    std::vector<SelectedEntry> entries;
};

struct ModeDecision
{
    Text desired;
    bool applyRemote = false;
    bool writeLocal = false;
};

struct UploadWork
{
    Text local, remote, localMode;
    ModeDecision mode;
    RemoteModeInfo before;
    ByteCount sourceBytes = 0;
    bool sourceBytesKnown = false;
    bool ready = false;
};

struct UploadModeResult
{
    bool attempted = false;
    bool acknowledged = false;
};

extern HWND hProfile, hSaveProfile, hDeleteProfile;
extern HWND hHost, hPort, hProtocol, hLogin, hPassword;
extern HWND hLocalList, hRemoteList, hLog;
extern HWND hConnect, hDisconnect, hUpload, hDownload;
extern HWND hLogLabel;
extern HWND hLocalTitle, hRemoteTitle;
extern HWND hConnectionLabel, hHostLabel, hPortLabel, hLoginLabel, hPasswordLabel;
extern HWND hLanguage;
extern HFONT interfaceFont;
extern bool lastWindowMaximized;
extern std::vector<DisplayData> localDisplay, remoteDisplay;
extern const char* const MonthKeys[];
extern const char* const MonthNames[];
extern std::vector<FtpProfile> profiles;
extern bool isConnected;
extern bool forceClassicPassive;
extern int connectedProfileIndex;
extern bool profilesWritable;
extern std::basic_string<TCHAR> currentRemotePath;
extern TCHAR currentLocalPath[MAX_PATH];
extern TCHAR szClassName[];
extern std::vector<LanguageFile> languageFiles;
extern LanguageMap activeLanguage; // owned external language
extern const LanguageMap* activeLanguageView; // borrowed builtin or owned external
// Validated external snapshots, used only during startup.
extern std::map<Text, LanguageMap, LanguageFilenameLess> startupLanguageCache;
extern const char* const RequiredLanguageKeys[];
extern const size_t RequiredLanguageKeyCount;
extern Text activeLanguageFile;
extern std::map<Text, BuiltinLanguage, LanguageFilenameLess> builtinLanguages;
extern std::vector<StartupNotice> startupNotices;
extern std::vector<LogEntry> logEntries;
extern bool deferLogRendering, logDirty;
extern bool logRebuildPending, logMenuActive, logViewportReady, logUserScrolled;
extern ULONGLONG lastLogRender;
extern size_t renderedLogEntries;
extern std::uint64_t nextLogCallId, lostLogEntries, totalLostLogEntries;
extern DownloadProgress* activeDownload;
extern HWND chmodEditor;
extern ChmodEditState chmodState;

// Metadata is immutable after listing. Mutable state belongs to Download only.
struct LocalPathLess {
    bool operator()(const Text& a, const Text& b) const { FTP_TRACE_NAMED("LocalPathLess::operator()"); return _tcsicmp(a.c_str(), b.c_str()) < 0; }
};
enum class DownloadEntryStatus { Pending, Ready, Received, Skipped, Failed, Verified };
struct DownloadEntryState {
    DownloadEntryStatus status = DownloadEntryStatus::Pending;
    Text temp;
    bool existed = false;
    ModeDecision mode;
};
