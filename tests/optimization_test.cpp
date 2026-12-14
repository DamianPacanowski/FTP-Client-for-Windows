#include "RateModel.h"
#include <map>
#include <set>
#include <cstring>
#include <iostream>
#include <initializer_list>
#include <sstream>
#include <locale>
using Text=std::string;using TCHAR=char;using DWORD=unsigned long;using ULONGLONG=unsigned long long;using HWND=void*;using WPARAM=unsigned long long;
#define _T(x) x
#include "SftpProtocol.h"
static bool sftpMode=false;
static bool IsSftpSession(){return sftpMode;}
constexpr int MAX_PATH=260,PBM_SETPOS=1;
#include "ProgressStateTest.inc"
struct TreeEntry{Text name;bool directory;};
struct CurlJob{Text args,stage;ULONGLONG watchdogMs;};
struct RemoteListingCache{struct Reply{bool ok;std::string text;};std::map<Text,Reply> replies;};
constexpr size_t CURL_BATCH_COMMAND_LIMIT=26000;
static DownloadProgress state;static DownloadProgress* activeDownload=&state;
static bool batchSupported=true,processOk=true,cancelInProcess=false,forceClassicPassive=false;
static bool initialOk=false, fallbackOk=false;
static DWORD simulatedCode=56;
static unsigned initialReads=0;
static bool lastReadOnly=false;
static Text lastArgs;
static ULONGLONG lastWatchdog=0;
static unsigned created=0,processes=0,failTempAt=0;
static std::set<Text> tempFiles;
static std::vector<Text> processStages;
static std::vector<int> statuses;
static std::map<Text,std::string> content;
static bool SupportsCurlBatchStatus(){return batchSupported;}
static bool OperationStopRequested(){return state.cancelled;}
static bool DownloadCancelled(){return state.cancelled && state.kind==OperationKind::Download;}
static bool IsSafeRemoteName(const Text& n){return !n.empty()&&n!=".."&&n!="."&&n.find('/')==Text::npos;}
static Text JoinPath(const Text& p,const Text& n,char sep){return p+(p.back()==sep?"":Text(1,sep))+n;}
static Text BuildCurlAuthAndUrl(const Text& p){return "url:"+p;}
static Text QuoteArg(const Text& p){return "\""+p+"\"";}
static DWORD GetTempPath(DWORD,TCHAR* p){std::strcpy(p,"tmp/");return 4;}
static unsigned GetTempFileName(const TCHAR*,const TCHAR*,unsigned,TCHAR* p){++created;if(created==failTempAt)return 0;auto f="tmp/"+std::to_string(created);std::strcpy(p,f.c_str());tempFiles.insert(f);return created;}
static bool DeleteFile(const TCHAR* p){return tempFiles.erase(p)>0;}
static Text BatchSegment(const CurlJob& j,size_t i){return std::to_string(i)+":"+j.args;}
static bool RunSystemCurl(const Text& args,std::string& raw,const Text& stage,bool,ULONGLONG watchdog,const std::vector<Text>* stages=nullptr,DWORD* code=nullptr,std::string* =nullptr,const std::vector<Text>* =nullptr,bool readOnly=false){
 ++processes;lastArgs=args;lastWatchdog=watchdog;lastReadOnly=readOnly;processStages=stages?*stages:std::vector<Text>{stage};
 if(!stages)raw="single-reply";
 if(code)*code=processOk?0:simulatedCode;
 if(cancelInProcess)state.cancelled=true;
 return processOk;
}
static std::vector<int> ParseBatchStatuses(const std::string&,size_t n){auto result=statuses;result.resize(n,-1);return result;}
static bool ReadLanguageBytes(const Text& path,std::string& out){auto it=content.find(path);if(it==content.end())return false;out=it->second;return true;}
static bool IsEmptyUnixListing(const std::string& raw){return raw.empty();}
static Text FromBytes(const std::string& x);
static void AddLog(const char* key,const Text& value=Text());
static bool ReadInitialListingWithTrace(const Text&,std::string& raw,DWORD& code){++initialReads;bool ok=forceClassicPassive?fallbackOk:initialOk;code=ok?0:simulatedCode;if(ok)raw="initial-reply";return ok;}
#include "ListingBatchTest.inc"
static ULONGLONG now=1000;static unsigned extraUs=0;
RateTime RateClock(){return RateTime{}+std::chrono::milliseconds(now)+std::chrono::microseconds(extraUs);}
static unsigned formats=0,conversions=0,paints=0,barPaints=0;
static ULONGLONG GetTickCount64(){return now;}
static const char* Tr(const char* key){return key;}
static Text FromBytes(const std::string& x){++conversions;return x;}
static Text Format(const char* key,std::initializer_list<Text> values){++formats;Text r=key;for(auto& x:values)r+="|"+x;return r;}
Text FormatRateNumber(double value,int precision=2);
static std::vector<std::pair<Text,Text>> logs;
static void AddLog(const char* key,const Text& value){logs.emplace_back(key,value);}
static Text lastLabel;
bool operationDiagnosticsEnabled=true;
static std::vector<Text> paintedLabels;
static bool SetWindowText(HWND,const char* text){++paints;lastLabel=text;paintedLabels.emplace_back(text);return true;}
static void SendMessage(HWND,int,WPARAM,int){++barPaints;}
#include "ProgressPaintTest.inc"
static unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "<<#x<<'\n';return 1;}}while(0)
int main(){
 const std::vector<TreeEntry> entries{{"d1",true},{"f",false},{"d2",true},{"d3",true},{"d4",true}};
 auto reset=[&]{state=DownloadProgress{};created=processes=failTempAt=0;tempFiles.clear();processStages.clear();content.clear();statuses={0,0,0,0,0,0};processOk=batchSupported=true;cancelInProcess=false;forceClassicPassive=false;initialOk=fallbackOk=false;initialReads=0;simulatedCode=56;lastReadOnly=false;lastArgs.clear();lastWatchdog=0;logs.clear();for(int i=1;i<=6;++i)content["tmp/"+std::to_string(i)]="payload"+std::to_string(i);};
 RemoteListingCache cache;
 reset();PrefetchSiblingListings("/",entries,0,cache);CHECK(processes==1&&created==6);CHECK(lastReadOnly&&lastWatchdog==810000);CHECK(tempFiles.empty());CHECK(cache.replies.size()==6);CHECK(cache.replies.at("--request \"LIST -a\" url:/d1/").text=="payload1");CHECK(cache.replies.at("--list-only --request \"NLST -a\" url:/d2/").text=="payload4");CHECK(processStages==std::vector<Text>({"LIST -a /d1","NLST -a /d1","LIST -a /d2","NLST -a /d2","LIST -a /d3","NLST -a /d3"}));
 reset();cache.replies.clear();processOk=false;PrefetchSiblingListings("/",entries,0,cache);CHECK(cache.replies.empty()&&tempFiles.empty());
 reset();cache.replies.clear();statuses[1]=7;PrefetchSiblingListings("/",entries,0,cache);CHECK(cache.replies.size()==4);CHECK(!cache.replies.count("--request \"LIST -a\" url:/d1/"));
 reset();cache.replies.clear();statuses[1]=7;content["tmp/1"]="";PrefetchSiblingListings("/",entries,0,cache);CHECK(cache.replies.size()==5);CHECK(cache.replies.count("--request \"LIST -a\" url:/d1/"));CHECK(!cache.replies.count("--list-only --request \"NLST -a\" url:/d1/"));
 reset();cache.replies.clear();cancelInProcess=true;PrefetchSiblingListings("/",entries,0,cache);CHECK(cache.replies.empty()&&tempFiles.empty());
 reset();cache.replies.clear();failTempAt=4;PrefetchSiblingListings("/",entries,0,cache);CHECK(processes==0&&tempFiles.empty());
 reset();cache.replies.clear();batchSupported=false;PrefetchSiblingListings("/",entries,0,cache);CHECK(processes==0&&created==0);
 reset();cache.replies.clear();PrefetchSiblingListings("/",entries,4,cache);CHECK(processes==0&&created==0);
 reset();cache.replies.clear();PrefetchSiblingListings("/",{{"..",true},{"d",true}},0,cache);CHECK(processes==0&&created==0);
 // The relocated functions themselves, not substitute transport code.
 reset();cache.replies.clear();PrefetchListingPair("/d1",false,&cache);CHECK(processes==1&&created==2&&tempFiles.empty());CHECK(!lastReadOnly&&lastWatchdog==270000);CHECK(cache.replies.size()==2);CHECK(processStages==std::vector<Text>({"LIST /d1","NLST /d1"}));
 PrefetchListingPair("/d1",false,&cache);CHECK(processes==1);
 reset();cache.replies.clear();statuses[1]=7;PrefetchListingPair("/d1",false,&cache);CHECK(cache.replies.empty()&&!state.listingBatchAllowed&&tempFiles.empty());
 reset();cache.replies.clear();statuses[1]=7;content["tmp/1"]="";PrefetchListingPair("/d1",true,&cache);CHECK(cache.replies.size()==1&&state.listingBatchAllowed&&tempFiles.empty());CHECK(cache.replies.count("--request \"LIST -a\" url:/d1/"));
 reset();cache.replies.clear();state.kind=OperationKind::Download;cancelInProcess=true;PrefetchListingPair("/d1",true,&cache);CHECK(cache.replies.empty()&&tempFiles.empty()&&state.listingBatchAllowed);
 reset();cache.replies.clear();failTempAt=2;PrefetchListingPair("/d1",true,&cache);CHECK(processes==0&&tempFiles.empty());
 reset();cache.replies.clear();std::string raw;CHECK(BuildRemoteListingUrl("/d1")=="url:/d1/");CHECK(ReadRemoteListing("args",raw,"LIST /d1",false,&cache));CHECK(raw=="single-reply"&&processes==1&&lastWatchdog==135000);raw.clear();CHECK(ReadRemoteListing("args",raw,"LIST /d1",false,&cache)&&raw=="single-reply"&&processes==1);
 reset();cache.replies.clear();processOk=false;CHECK(!ReadRemoteListing("args",raw,"LIST /d1",false,&cache)&&processes==1);processOk=true;CHECK(!ReadRemoteListing("args",raw,"LIST /d1",false,&cache)&&processes==1);
 reset();state.kind=OperationKind::Download;state.cancelled=true;CHECK(!ReadRemoteListing("args",raw,"LIST /d1",false,&cache)&&processes==0);
 reset();CHECK(ReadDisplayListing("/d1/",raw,false));CHECK(processes==1&&initialReads==0&&lastArgs=="url:/d1/");
 reset();initialOk=true;CHECK(ReadDisplayListing("/d1/",raw,true)&&initialReads==1&&!forceClassicPassive);
 reset();fallbackOk=true;CHECK(ReadDisplayListing("/d1/",raw,true)&&initialReads==2&&forceClassicPassive);
 reset();CHECK(!ReadDisplayListing("/d1/",raw,true)&&initialReads==2&&!forceClassicPassive);
 reset();simulatedCode=67;CHECK(!ReadDisplayListing("/d1/",raw,true)&&initialReads==1&&!forceClassicPassive);
 reset();state.kind=OperationKind::Download;state.cancelled=true;CHECK(!ReadDisplayListing("/d1/",raw,true)&&initialReads==1&&!forceClassicPassive);
 // SFTP uses the same logical cache keys but not FTP wire options. Failed
 // batches remain failed instead of causing another directory read.
 sftpMode=true;reset();cache.replies.clear();PrefetchListingPair("/d1",true,&cache);
 CHECK(processes==1&&cache.replies.size()==2&&lastArgs.find("--request")==Text::npos&&lastArgs.find("--ftp-method")==Text::npos);
 reset();cache.replies.clear();statuses[1]=7;PrefetchListingPair("/d1",true,&cache);CHECK(processes==1&&cache.replies.size()==2);
 CHECK(!ReadRemoteListing("--request \"LIST -a\" url:/d1/",raw,"LIST -a /d1",true,&cache)&&processes==1);
 CHECK(!ReadRemoteListing("--request MLSD url:/d1/",raw,"MLSD /d1",true,&cache)&&processes==1);
 reset();fallbackOk=true;CHECK(!ReadDisplayListing("/d1/",raw,true)&&initialReads==1&&!forceClassicPassive);
 sftpMode=false;
 // The real display body reads state only; repeated unchanged calls must not reformat or repaint.
 reset();now=1000;state.kind=OperationKind::Delete;state.started=state.stageStarted=RateClock();state.status=state.counts=state.progressTotal=state.speed=state.overallBar=state.overallTotal=state.progressBar=reinterpret_cast<HWND>(1);state.overallKnown=true;state.totalFiles=4;state.discovered=4;state.rate.begin(4,true,RateClock());state.stage="listing";
 UpdateDownloadProgress(true);CHECK(paints==5&&barPaints==2);auto f=formats,c=conversions,p=paints,b=barPaints;
 for(int i=0;i<100;++i)UpdateDownloadProgress(true);
 CHECK(formats==f&&conversions==c&&paints==p&&barPaints==b);
 now+=123;UpdateDownloadProgress(true);CHECK(paints==p+2&&lastLabel.find("0.123000 s")!=Text::npos);p=paints;
 extraUs=27;UpdateDownloadProgress(true);CHECK(paints==p+2&&lastLabel.find("0.123027 s")!=Text::npos);p=paints;
 now+=877;UpdateDownloadProgress(true);CHECK(paints==p+2&&barPaints==b&&lastLabel.find("1.000027 s")!=Text::npos);p=paints;
 state.stage="DELE";UpdateDownloadProgress(true);CHECK(paints==p+1);p=paints;
 state.deleteLive.saved=1;UpdateDownloadProgress(true);CHECK(paints==p+3&&barPaints==b+2);p=paints;
 state.deleteLive.saved=0;state.saved=1;state.processed=state.processedFiles=1;UpdateDownloadProgress(true);CHECK(paints==p);
 state.rate.confirm(1,true,RateClock);UpdateDownloadProgress(true);CHECK(paints==p+1);p=paints;
 state.rate.finish(RateClock(),false);UpdateDownloadProgress(true);CHECK(paints==p+1);
 // Quiet mode: no names/time repaint; counts change only when actual results arrive.
 operationDiagnosticsEnabled=false;paintedLabels.clear();UpdateDownloadProgress(true);
 CHECK(paintedLabels.size()==2);CHECK(paintedLabels[0]=="operation.progress_commands|0");
 CHECK(paintedLabels[1].find(" s")==Text::npos);p=paints;
 now+=1000;state.stage="hidden command";UpdateDownloadProgress(true);CHECK(paints==p);
 state.completedCommands=3;UpdateDownloadProgress(true);CHECK(paints==p+1&&lastLabel=="operation.progress_commands|3");
 p=paints;now+=1000;UpdateDownloadProgress(true);CHECK(paints==p);
 operationDiagnosticsEnabled=true;paintedLabels.clear();UpdateDownloadProgress(true);
 CHECK(paintedLabels.size()==2&&paintedLabels[0].find("hidden command")!=Text::npos&&paintedLabels[0].find(" s")!=Text::npos);
 const RateTime t{};TransferRate rate;rate.begin(300,true,t);rate.confirm(100,true,[&]{return t+std::chrono::milliseconds(100);});rate.confirm(200,true,[&]{return t+std::chrono::milliseconds(200);});rate.finish(t+std::chrono::milliseconds(300),true);
 CHECK(FinalMeasuredRate(rate,true)=="1000.000000 B/s");CHECK(IntervalRateLabel(rate.intervals.front(),true)=="1000.000000 B/s");CHECK(FinalMeasuredRate(rate,false)=="0.008000 Mb/s");
 state.rate=rate;CHECK(CurrentMeasuredRate(state).find("1000.000000 B/s")!=Text::npos);CHECK(CurrentMeasuredRate(state).find("operation.progress_confirmed_bytes|300|300")!=Text::npos);
 LogRateIntervals(rate,0,true,false);CHECK(logs.front().first=="log.delete_confirmed_interval");CHECK(logs.front().second.find("transfer.interval_values")!=Text::npos);CHECK(logs.front().second.find("1000.000000 B/s")!=Text::npos);CHECK(logs.front().second.find("0.100000")!=Text::npos);
 // Quiet presentation must not format or store intervals; the rate model remains intact.
 logs.clear(); const auto oldFormats=formats,oldConversions=conversions;
 const auto oldIntervals=rate.intervals.size();
 operationDiagnosticsEnabled=false;
 for(bool del:{false,true}) for(bool recv:{false,true}) LogRateIntervals(rate,0,del,recv);
 CHECK(logs.empty()&&formats==oldFormats&&conversions==oldConversions);
 CHECK(rate.intervals.size()==oldIntervals&&FinalMeasuredRate(rate,true)=="1000.000000 B/s");
 operationDiagnosticsEnabled=true;
 LogRateIntervals(rate,0,false,true);CHECK(logs.size()==oldIntervals&&logs.front().first=="log.download_payload_interval");
 logs.clear();LogRateIntervals(rate,0,false,false);CHECK(logs.size()==oldIntervals&&logs.front().first=="log.transfer_interval");
 CHECK(FormatMbps(0.002646138)=="0.002646 Mb/s");CHECK(FormatMbps(0.000482)=="0.000482 Mb/s");
 std::cout<<"Listing batching and unchanged progress rendering: "<<checks<<" checks PASS\n";
}
