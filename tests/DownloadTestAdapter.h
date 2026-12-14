#pragma once
// Test-only adapter. Production builds use real Windows APIs and curl.exe.
// This models paths, file data and ADS metadata without pretending to test
// Win32, TLS or a live server. The production Download/Comparison/Manifest
// bodies are compiled unchanged against these deterministic services.
#include "../operations/DownloadModule.h"
#include <cassert>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>
#include <set>
#include <map>
#include <vector>
#include <chrono>
#include <functional>
#include <thread>
#include <algorithm>
#include <cstdint>
using Text=std::string; using TCHAR=char; using DWORD=uint32_t; using ULONGLONG=unsigned long long; using HWND=void*;
#define _T(x) x
#define MAX_PATH 260
#define FALSE 0
#define NULL_HWND nullptr
constexpr DWORD INVALID_FILE_ATTRIBUTES=0xffffffffu, FILE_ATTRIBUTE_DIRECTORY=16, FILE_ATTRIBUTE_REPARSE_POINT=1024, ERROR_FILE_NOT_FOUND=2, ERROR_PATH_NOT_FOUND=3, ERROR_SUCCESS=0, MOVEFILE_REPLACE_EXISTING=1;
constexpr DWORD FILE_READ_ATTRIBUTES=128, FILE_SHARE_READ=1, FILE_SHARE_WRITE=2, FILE_SHARE_DELETE=4, OPEN_EXISTING=3, FILE_FLAG_OPEN_REPARSE_POINT=0x200000;
constexpr int GetFileExInfoStandard=0;
using HANDLE=void*;
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes=0,nFileSizeHigh=0,nFileSizeLow=0; };
using BY_HANDLE_FILE_INFORMATION=WIN32_FILE_ATTRIBUTE_DATA;
namespace fs=std::filesystem;
inline fs::path native(Text s) {std::replace(s.begin(),s.end(),'\\','/');return fs::path(s);}
inline Text winpath(fs::path p) {Text s=p.string();std::replace(s.begin(),s.end(),'/','\\');return s;}
inline int _tcsicmp(const char* a,const char* b) {while(*a&&*b) {int x=std::tolower((unsigned char)*a++),y=std::tolower((unsigned char)*b++);if(x!=y)return x-y;}return *a-*b;}
struct LocalPathLess {bool operator()(const Text&a,const Text&b)const{return _tcsicmp(a.c_str(),b.c_str())<0;}};
enum FileKind {KIND_FILE=1,KIND_FOLDER=2,KIND_EXTENSION=3,KIND_UNSUPPORTED=4};
struct PanelRow {Text name;};
inline std::vector<int> remoteDisplay;
struct SelectedEntry {Text name;FileKind kind;int index;};
struct TreeEntry {Text name;bool directory;Text verifiedMode=Text();ByteCount bytes=0;bool bytesKnown=false;};
struct RemoteListingCache { struct Reply{bool ok;std::string text;}; std::map<Text,Reply> replies;};
struct RemoteModeInfo {bool exists=false,directory=false,observed=false,listedEntries=false; Text mode;ByteCount bytes=0;bool bytesKnown=false;};
enum class OperationKind {Download,Upload,Delete};
enum class DownloadPhase {None,Listing,Prepare,Transfer,Compare,Done};
enum class DownloadEntryStatus {Pending,Ready,Received,Skipped,Failed,Verified};
struct ModeDecision {Text desired;bool applyRemote=false,writeLocal=false;};
struct DownloadEntryState {DownloadEntryStatus status=DownloadEntryStatus::Pending;Text temp;bool existed=false;ModeDecision mode;};
struct DeleteLiveCounts {size_t saved=0,failed=0;};
struct DownloadProgress {
 OperationKind kind=OperationKind::Download; DownloadPhase downloadPhase=DownloadPhase::None;
 TransferRate rate;
 DeleteLiveCounts deleteLive;
    CommandClock commandClock; bool cancelled=false,overallKnown=false; size_t totalFiles=0,totalFolders=0,discovered=0,processed=0,processedFiles=0,processedFolders=0,receivedFiles=0,comparedEntries=0,saved=0,failed=0,skipped=0;
 RateTime started{},stageStarted{};RateTime::duration listingDuration{},retrDuration{},finalizeDuration{},mutationDuration{};size_t listingProcesses=0,retrProcesses=0,mutationProcesses=0; Text stage;
};
struct CurlJob {Text args,stage;ULONGLONG watchdogMs=0;};
struct DownloadCurlJob {CurlJob original;Text options,url,output,tempPath;};
constexpr size_t CURL_BATCH_LIMIT=24;
inline DownloadProgress* activeDownload=nullptr;
inline DownloadProgress lastProgress;
inline bool isConnected=true;inline Text currentRemotePath="/",currentLocalPath;inline HWND hRemoteList=nullptr,hLog=nullptr,hLocalList=nullptr;
inline std::vector<SelectedEntry> selections;
inline std::map<Text,std::vector<TreeEntry>> remoteTree;
inline std::map<Text,ByteCount> remotePayload;
inline std::map<Text,Text> modes;
inline std::set<Text> listingFailures;
inline std::vector<std::pair<Text,Text>> logs;
inline std::map<Text,unsigned> listingCalls;
inline unsigned transfers=0,groups=0,chmodCalls=0,serial=0,localWrites=0,lookupCalls=0;
inline int cancelAfter=-1;inline bool retryFirst=false,denyMode=false,overwrite=true;
inline DWORD lastError=0;
inline std::map<Text,unsigned> sizeQueries, attributeQueries;
inline std::set<Text> sizeFailures;
inline HWND GetParent(HWND){return nullptr;}
inline ULONGLONG GetTickCount64(){return std::chrono::duration_cast<std::chrono::milliseconds>(RateClock().time_since_epoch()).count();}
inline DWORD GetLastError(){return lastError;}
inline DWORD TestAttributes(const char* path){std::error_code ec;auto st=fs::symlink_status(native(path),ec);if(ec||!fs::exists(st)){lastError=ERROR_FILE_NOT_FOUND;return INVALID_FILE_ATTRIBUTES;}return fs::is_symlink(st)?FILE_ATTRIBUTE_REPARSE_POINT:fs::is_directory(st)?FILE_ATTRIBUTE_DIRECTORY:0;}
inline DWORD GetFileAttributes(const char* path){++attributeQueries[path];return TestAttributes(path);}
inline bool GetFileAttributesEx(const char* path,int,WIN32_FILE_ATTRIBUTE_DATA* data){++sizeQueries[path];if(sizeFailures.count(path))return false;auto attrs=TestAttributes(path);if(attrs==INVALID_FILE_ATTRIBUTES)return false;data->dwFileAttributes=attrs; if(!attrs){std::error_code ec;auto n=fs::file_size(native(path),ec);if(ec)return false;data->nFileSizeHigh=DWORD(n>>32);data->nFileSizeLow=DWORD(n);}return true;}
inline HANDLE CreateFile(const char* path,DWORD,DWORD,void*,DWORD,DWORD,void*){if(GetFileAttributes(path)==INVALID_FILE_ATTRIBUTES)return INVALID_HANDLE_VALUE;return new Text(path);}
inline bool GetFileInformationByHandle(HANDLE h,BY_HANDLE_FILE_INFORMATION* data){return GetFileAttributesEx(static_cast<Text*>(h)->c_str(),0,data);}
inline void CloseHandle(HANDLE h){delete static_cast<Text*>(h);}
inline bool CreateDirectory(const char* path,void*){assert(activeDownload->downloadPhase==DownloadPhase::Prepare);std::error_code ec;bool ok=fs::create_directory(native(path),ec);if(ok)++localWrites;return ok;}
inline bool DeleteFile(const char* path){std::error_code ec;bool ok=fs::remove(native(path),ec);if(ok)modes.erase(path);return ok;}
inline unsigned GetTempFileName(const char* dir,const char*,unsigned,char* out){assert(activeDownload->downloadPhase==DownloadPhase::Prepare);auto path=winpath(native(dir)/("ftp-test-"+std::to_string(++serial)+".tmp"));if(path.size()>=MAX_PATH)return 0;std::ofstream f(native(path),std::ios::binary);if(!f)return 0;std::strcpy(out,path.c_str());++localWrites;return serial;}
inline bool MoveFileEx(const char* from,const char* to,DWORD flags){assert(activeDownload->downloadPhase==DownloadPhase::Compare);if(fs::exists(native(to))&&!(flags&MOVEFILE_REPLACE_EXISTING))return false;std::error_code ec;fs::rename(native(from),native(to),ec);if(ec)return false;modes[to]=modes[from];modes.erase(from);return true;}
inline Text Tr(const char* key){return key;}
inline Text Format(const char* key,std::initializer_list<Text> values){Text t=key;for(auto& x:values)t+="|"+x;return t;}
inline Text RateAmount(ByteCount n){return std::to_string(n);}
inline Text FromBytes(const std::string& s){return s;}
inline Text FormatRateNumber(double x,int=2){return std::to_string(x);}
inline Text FinalMeasuredRate(const TransferRate&r,bool deletion){auto n=FinalSpeed(r,deletion);return n.valid?std::to_string(n.value):"-";}
inline void LogRateIntervals(const TransferRate&,size_t,bool,bool=false){}
inline bool operationDiagnosticsEnabled = true;
inline void AddLog(const char* key,const Text& value=Text()){logs.emplace_back(key,value);}
inline void UpdateDownloadProgress(bool=false){}
inline void PumpDownloadMessages(){}
inline bool OperationStopRequested(){return activeDownload&&activeDownload->cancelled;}
inline bool DownloadCancelled(){return OperationStopRequested()&&activeDownload->kind==OperationKind::Download;}
inline void CancelActiveDownload(){activeDownload->cancelled=true;}
inline bool ConfirmDownloadOverwrite(const Text&){assert(activeDownload->downloadPhase==DownloadPhase::Prepare);return overwrite;}
inline std::vector<SelectedEntry> SelectedEntries(HWND){return selections;}
inline unsigned localRefresh=0,remoteRefresh=0;
inline void LoadLocalDirectory(){if(activeDownload&&activeDownload->kind==OperationKind::Download)assert(activeDownload->downloadPhase==DownloadPhase::Done);++localRefresh;}
inline void LoadRemoteDirectory(){++remoteRefresh;}
inline void RenderPanelRows(HWND,const std::vector<PanelRow>&,std::vector<int>&){++remoteRefresh;}
inline void UpdateUploadPanelRows(const Text&,const std::map<Text,RemoteModeInfo>&,std::vector<PanelRow>&){}
inline void UpdateWindow(HWND){}
inline Text JoinPath(const Text& parent,const Text& name,char sep){return parent+((!parent.empty()&&parent.back()==sep)?Text():Text(1,sep))+name;}
inline bool IsSafeLocalName(const Text& s){return !s.empty()&&s!="."&&s!=".."&&s.back()!='.'&&s.back()!=' '&&s.find_first_of("\\/:*?\"<>|")==Text::npos;}
inline bool IsSafeRemoteName(const Text& s){return !s.empty()&&s!="."&&s!=".."&&s.find_first_of("/\\\r\n")==Text::npos;}
#ifdef FTP_REAL_DELETE_TEST
inline Text NormalizeMode(const Text& s){return ((s.size()==3||s.size()==4)&&s.find_first_not_of("01234567")==Text::npos)?s:Text();}
#else
Text NormalizeMode(const Text& s);
#endif
inline void PrefetchSiblingListings(const Text&,const std::vector<TreeEntry>&,size_t,RemoteListingCache&){}
#ifdef FTP_REAL_DELETE_TEST
void SimulateListingTime();
#endif
inline bool ReadRemoteChildren(const Text& path,std::vector<TreeEntry>& out,RemoteListingCache* =nullptr){
#ifdef FTP_REAL_DELETE_TEST
SimulateListingTime();
#endif
assert(activeDownload->kind!=OperationKind::Download||activeDownload->downloadPhase==DownloadPhase::Listing);++listingCalls[path];if(listingFailures.count(path)||!remoteTree.count(path))return false;out=remoteTree[path];return true;}
inline bool LookupRemoteMode(const Text& path,RemoteModeInfo& info,RemoteListingCache* =nullptr){assert(activeDownload->downloadPhase==DownloadPhase::Listing);++lookupCalls;auto n=path.find_last_of('/');auto parent=n?path.substr(0,n):"/";for(auto& x:remoteTree[parent])if(x.name==path.substr(n+1)){info.exists=true;info.directory=x.directory;info.mode=x.verifiedMode;info.bytes=x.bytes;info.bytesKnown=x.bytesKnown;return true;}return false;}
inline bool ReadLocalChildren(const Text& path,std::vector<TreeEntry>& out){assert(activeDownload->kind!=OperationKind::Download||activeDownload->downloadPhase==DownloadPhase::Compare);out.clear();std::error_code ec;for(auto& x:fs::directory_iterator(native(path),ec)){if(x.is_symlink())return false;out.push_back({x.path().filename().string(),x.is_directory()});}return !ec;}
inline Text ReadLocalMode(const Text& path){assert(activeDownload->downloadPhase==DownloadPhase::Prepare||activeDownload->downloadPhase==DownloadPhase::Compare);auto it=modes.find(path);return it==modes.end()?Text():it->second;}
inline bool WriteLocalMode(const Text& path,const Text& mode){assert(activeDownload->downloadPhase==DownloadPhase::Compare);++chmodCalls;if(denyMode)return false;modes[path]=mode;return true;}
inline bool SyncLocalMode(const Text& path,const Text& mode){return WriteLocalMode(path,mode);}
struct DownloadSession{DownloadProgress progress;explicit DownloadSession(HWND,OperationKind kind=OperationKind::Download){progress.kind=kind;activeDownload=&progress;progress.started=progress.stageStarted=RateClock();}bool ready()const{return true;}~DownloadSession(){lastProgress=progress;activeDownload=nullptr;}};
RateTime MeasuredCommandClock();
bool BeginCommandMeasurement(const Text&,const std::vector<Text>*,RateTime);
void EndCommandMeasurement(RateTime);
void LogMeasuredTransfer(bool allOk);
void RecordReceivedBytes(ByteCount amount,bool valid=true);
void RecordConfirmedBatch(const ConfirmedBatch&);
void DiscoverProgressEntries(size_t count);
void CompleteProgressEntry(bool directory=false,bool paint=true);
void CountDownloadFile(bool ok,bool skipped=false,bool directory=false,bool paint=true);
class DownloadReceiptObserver {
public:explicit DownloadReceiptObserver(const std::vector<Text>* paths);void poll();void completed(size_t index);void publish();void finish();
private:const std::vector<Text>* paths_;ReceiptLedger ledger_;std::vector<bool> done_;ConfirmedBatch pending_;size_t current_=0;ULONGLONG lastPoll_=0;void sample(size_t,bool);
};
inline DownloadCurlJob MakeDownloadCurlJob(const Text& remote,const Text& temp){DownloadCurlJob job;job.url=remote;job.tempPath=temp;return job;}
inline void payloadFile(const Text& path,ByteCount n){std::ofstream f(native(path),std::ios::binary|std::ios::trunc);for(ByteCount i=0;i<n;++i)f.put('x');assert(f.good());}
inline std::vector<bool> RunDownloadJobs(const std::vector<DownloadCurlJob>& jobs){assert(activeDownload->downloadPhase==DownloadPhase::Transfer);assert(chmodCalls==0);++groups;std::vector<bool> results(jobs.size(),false);std::vector<Text> paths;for(auto& j:jobs)paths.push_back(j.tempPath);DownloadReceiptObserver monitor(&paths);bool timed=BeginCommandMeasurement("RETR test",nullptr,RateClock());for(size_t i=0;i<jobs.size();++i){if(DownloadCancelled())break;if(cancelAfter>=0&&transfers>=static_cast<unsigned>(cancelAfter)){CancelActiveDownload();break;}const auto& j=jobs[i];if(retryFirst&&transfers==0){payloadFile(j.tempPath,5);const std::vector<Text> one{j.tempPath};DownloadReceiptObserver failed(&one);failed.finish();}payloadFile(j.tempPath,remotePayload.at(j.url));++transfers;results[i]=true;monitor.completed(i);monitor.publish();}if(timed)EndCommandMeasurement(RateClock());monitor.finish();return results;}
bool BuildDownloadPlan(const Text&,const Text&,const std::vector<SelectedEntry>&,DownloadPlan&);
bool PrepareDownloadModes(const DownloadPlan&,std::vector<DownloadEntryState>&);
bool CompareStagedFile(const DownloadPlan&,const Text&,size_t,const DownloadEntryState&);
bool ComparePublishedSize(const DownloadPlan::Entry&);
bool CompareLocalMode(const DownloadPlan::Entry&);
bool CompareDirectorySafe(const DownloadPlan&,const Text&,size_t);
bool CompareDirectoryChildren(const DownloadPlan&,size_t,const std::vector<size_t>&);
void PrepareDownloadTargets(const DownloadPlan&,const Text&,std::vector<DownloadEntryState>&);
bool CommitDownloadedFile(const DownloadPlan::Entry&,DownloadEntryState&);
bool CommitDownloadedMode(const DownloadPlan::Entry&,const DownloadEntryState&);
bool DiscardDownloadStage(DownloadEntryState&);
void CleanupDownloadStages(std::vector<DownloadEntryState>&);
enum class OperationRequest { Download, Upload, DeleteLocal, DeleteRemote,
    Connect, Disconnect, CreateLocalFile, CreateLocalFolder, CreateRemoteFolder,
    OpenLocalSelected, OpenLocalItem, OpenRemoteItem, ApplyProfile, SaveProfile,
    DeleteProfile, ChangeLanguage, FinishChmod, RefreshLocal, RefreshRemote, ExportLog };
void RunOperation(OperationRequest,HWND,int = 0);
inline std::vector<Text> routedEvents;
inline void ExportOperationLog(HWND){routedEvents.push_back("exportLog");}
inline void ConnectServer(){routedEvents.push_back("connect");} inline void DisconnectServer(){routedEvents.push_back("disconnect");}
inline void CreateLocalFile(HWND){routedEvents.push_back("localFile");} inline void CreateLocalFolder(HWND){routedEvents.push_back("localFolder");} inline void CreateRemoteFolder(HWND){routedEvents.push_back("remoteFolder");}
inline void OpenLocalSelected(){routedEvents.push_back("openSelected");} inline void OpenLocalItem(int i){routedEvents.push_back("localItem:"+std::to_string(i));} inline void OpenRemoteItem(int i){routedEvents.push_back("remoteItem:"+std::to_string(i));}
inline void ApplySelectedProfile(){routedEvents.push_back("applyProfile");} inline void SaveCurrentProfile(){routedEvents.push_back("saveProfile");} inline void DeleteSelectedProfile(){routedEvents.push_back("deleteProfile");}
inline void ChangeLanguage(HWND){routedEvents.push_back("language");} inline void FinishChmodEdit(bool commit){routedEvents.push_back(commit?"chmod:commit":"chmod:cancel");}
inline unsigned uploadDispatch=0,localDeleteDispatch=0,remoteDeleteDispatch=0;
// Test doubles of existing upload/delete services, NOT production mutation algorithms.
struct OperationTreePlan {std::vector<TreeEntry> roots;std::map<Text,std::vector<TreeEntry>> children;};
struct OperationTotals {size_t files=0,folders=0;ByteCount bytes=0;bool bytesKnown=true;};
OperationTotals MeasureOperationTree(const OperationTreePlan&,bool);
void InitializeMutationMeasurement(const OperationTotals&,bool);
void BeginTransferMeasurement(ByteCount,bool);
bool MatchesOperationPlan(const OperationTreePlan&,const Text&,const std::vector<TreeEntry>&);
inline bool confirmDelete=true,selectionOK=true,mutationOK=true;
inline std::vector<Text> mutationEvents;
inline bool Confirm(HWND,const char*,const char* key,const Text&){mutationEvents.push_back(key);return confirmDelete;}
inline Text BuildLocalFullPath(const char* name){return JoinPath(currentLocalPath,name,'\\');}
inline bool DeleteLocalTree(const Text&,bool,unsigned=0){++localDeleteDispatch;mutationEvents.push_back("localDelete");return mutationOK;}
inline bool VerifyRemoteSelection(const std::vector<SelectedEntry>& entries, RemoteListingCache* = nullptr, std::map<Text,ByteCount>* sizes = nullptr){mutationEvents.push_back("verify");if(selectionOK && sizes) for(const auto& selected:entries) for(const auto& e:remoteTree[currentRemotePath]) if(e.name==selected.name&&!e.directory&&e.bytesKnown)(*sizes)[e.name]=e.bytes;return selectionOK;}
bool BuildOperationTree(const Text&,const std::vector<TreeEntry>&,bool,bool,OperationTreePlan&);
// This dispatcher test uses the real UploadFile and simulated Upload stages.
// The real destination snapshot and UploadGroup are covered by run_upload_test.
inline bool ReadUploadSnapshot(const Text&,const Text&,const std::vector<TreeEntry>&,const OperationTreePlan&,std::map<Text,RemoteModeInfo>&,std::vector<PanelRow>* = nullptr){mutationEvents.push_back("uploadSnapshot");return true;}
struct UploadWork {};
inline bool PrepareUploadModes(const Text&,const Text&,const std::vector<TreeEntry>&,const OperationTreePlan&,const std::map<Text,RemoteModeInfo>&,std::map<Text,UploadWork>&){return true;}
inline std::vector<bool> UploadGroup(const Text&,const Text&,const std::vector<TreeEntry>& entries,const OperationTreePlan&,std::map<Text,RemoteModeInfo>&,const std::map<Text,UploadWork>&){assert(activeDownload->rate.started&&activeDownload->overallKnown);++uploadDispatch;mutationEvents.push_back("upload");return std::vector<bool>(entries.size(),mutationOK);}
#ifndef FTP_REAL_DELETE_TEST
inline bool ReadDeleteSnapshot(const Text& parent,const std::vector<SelectedEntry>& entries,OperationTreePlan& plan,std::vector<size_t>& indexes,std::vector<PanelRow>& panel){
    mutationEvents.push_back("verify");if(!selectionOK)return false;std::vector<TreeEntry> targets;
    for(size_t i=0;i<entries.size();++i){const auto& e=entries[i];if(e.kind==KIND_UNSUPPORTED)continue;bool found=false;for(const auto& row:remoteTree[parent])if(row.name==e.name&&row.directory==(e.kind==KIND_FOLDER)){targets.push_back(row);indexes.push_back(i);found=true;break;}if(!found)return false;}
    for(const auto& row:remoteTree[parent])panel.push_back({row.name});
    return !targets.empty()&&BuildOperationTree(parent,targets,true,false,plan);
}
inline void UpdateDeletePanelRows(const Text&,const std::vector<Text>&,std::vector<PanelRow>&){}
inline std::vector<bool> DeleteRemoteGroup(const Text&,const std::vector<TreeEntry>& entries,const OperationTreePlan&,std::vector<Text>&){assert(activeDownload->rate.started&&activeDownload->overallKnown);++remoteDeleteDispatch;mutationEvents.push_back("remoteDelete");return std::vector<bool>(entries.size(),mutationOK);}
#endif
void LogMutationSummary(const DownloadSession&);

