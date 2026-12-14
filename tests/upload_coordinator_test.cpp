#include "RateModel.h"
#include <map>
#include <set>
#include <sstream>
#include <iostream>
#include <utility>
#include <cstdint>
using Text=std::string; using TCHAR=char; using DWORD=uint32_t; using HWND=void*;
#define _T(x) x
#include "SftpProtocol.h"
enum class OperationKind {Download,Upload,Delete};
bool operationDiagnosticsEnabled=true;
static bool sftpMode=false;
static bool IsSftpSession(){return sftpMode;}
#define MAX_PATH 260
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes=0,nFileSizeHigh=0,nFileSizeLow=0; };
constexpr int GetFileExInfoStandard=0, FALSE=0;
constexpr DWORD INVALID_FILE_ATTRIBUTES=0xffffffffu,FILE_ATTRIBUTE_DIRECTORY=16,FILE_ATTRIBUTE_REPARSE_POINT=1024;
constexpr size_t CURL_BATCH_LIMIT=24;
struct CurlJob {Text args,stage; unsigned long long watchdogMs=3660000ULL;};
#include "UploadTypes.inc"
struct Obj {bool dir=false;Text mode="644";ByteCount bytes=0;};
static std::map<Text,Obj> remote,local;
static std::map<Text,std::pair<bool,Text>> overrideReplies;
static std::set<Text> failStor,failChmod,lieChmod,failSync;
static std::vector<Text> events;
static unsigned remoteReads=0,batches=0,modeBatches=0,good=0,bad=0;
static ByteCount confirmed=0;static bool known=true,stopped=false;
static HWND hLog=nullptr;
static std::vector<std::pair<Text,Text>> recordedLogs;
static void AddLog(const char* key,const Text& value=Text()){recordedLogs.emplace_back(key,value);}
static Text Format(const char*,std::initializer_list<Text>){return {};}
static Text JoinPath(const Text& p,const Text& n,char sep){return p+(p.empty()||p.back()!=sep?Text(1,sep):Text())+n;}
static Text parentOf(const Text& p){auto i=p.find_last_of('/');return i? p.substr(0,i):"/";}
static Text baseOf(const Text& p){return p.substr(p.find_last_of('/')+1);}
static Text BuildCurlAuthAndUrl(const Text& p){return p;}
static Text QuoteArg(const Text& p){return "\""+p+"\"";}
static Text ToUtf8(const Text& p){return p;}
static bool IsSafeRemoteName(const Text& p){return !p.empty()&&p!="."&&p!=".."&&p.find_first_of("/\\\r\n")==Text::npos;}
static bool IsSafeLocalName(const Text& p){return IsSafeRemoteName(p);}
static bool DownloadCancelled(){return false;}
static bool OperationStopRequested(){return stopped;}
static void PumpDownloadMessages(){}
static void PrefetchListingPair(const Text&,bool,RemoteListingCache*);
static void PrefetchSiblingListings(const Text&,const std::vector<TreeEntry>&,size_t,RemoteListingCache&);
static Text perms(const Obj& o){Text p=o.dir?"d":"-";for(char c:o.mode){int v=c-'0';p+=v&4?'r':'-';p+=v&2?'w':'-';p+=v&1?'x':'-';}return p;}
static bool RunSystemCurl(const Text&,std::string& raw,const Text& stage,bool,unsigned long long){
 ++remoteReads;events.push_back(stage);auto ov=overrideReplies.find(stage);if(ov!=overrideReplies.end()){raw=ov->second.second;return ov->second.first;}
 const auto pos=stage.find('/');if(pos==Text::npos)return false;Text p=stage.substr(pos);bool all=stage.find("-a")!=Text::npos;
 raw.clear();if(!remote.count(p)||!remote[p].dir)return false;
 for(const auto& item:remote){if(item.first==p||parentOf(item.first)!=p)continue;const Text name=baseOf(item.first);if(!all&&name[0]=='.')continue;
  if(stage.find("NLST")==0)raw+=name+"\r\n";
  else if(stage.find("MLSD")==0)raw+=Text("type=")+(item.second.dir?"dir":"file")+"; "+name+"\r\n";
  else raw+=perms(item.second)+" 1 owner group "+std::to_string(item.second.bytes)+" Dec 13 12:00 "+name+"\r\n";
 }return true;
}
Text ParseUnixMode(const std::string&);
bool LookupRemoteMode(const Text&,RemoteModeInfo&,RemoteListingCache* =nullptr);
bool ReadUploadSnapshot(const Text&,const Text&,const std::vector<TreeEntry>&,const OperationTreePlan&,std::map<Text,RemoteModeInfo>&,std::vector<PanelRow>* = nullptr);
static bool GetFileAttributesEx(const char*,int,WIN32_FILE_ATTRIBUTE_DATA*);
static DWORD GetFileAttributes(const char*);
static bool ReadLocalChildren(const Text&,std::vector<TreeEntry>&);
static Text AnsiToTChar(const std::string& s){return s;}
static Text FromBytes(const std::string& s){return s;}
#include "UploadListing.inc"
static void PrefetchListingPair(const Text& p,bool all,RemoteListingCache* c){if(!c)return;Text raw,url=JoinPath(p,"",'/');ReadRemoteListing((all?Text("--request \"LIST -a\" "):Text())+url,raw,(all?Text("LIST -a "):Text("LIST "))+p,false,c);ReadRemoteListing((all?Text("--list-only --request \"NLST -a\" "):Text("--list-only "))+url,raw,(all?Text("NLST -a "):Text("NLST "))+p,false,c);}
static void PrefetchSiblingListings(const Text& parent,const std::vector<TreeEntry>& entries,size_t first,RemoteListingCache& cache){
 size_t count=0;for(size_t i=first;i<entries.size()&&i-first<4;++i)if(entries[i].directory)++count;
 if(count<2)return;
 for(size_t i=first;i<entries.size()&&i-first<4;++i)if(entries[i].directory)PrefetchListingPair(JoinPath(parent,entries[i].name,'/'),true,&cache);
}
static bool RemoteCommand(const TCHAR* verb,const Text& p){Text cmd=verb;events.push_back(cmd+p);if(cmd=="MKD "){if(remote.count(p))return false;remote[p]={true,"755",0};return true;}if(cmd.find("SITE CHMOD ")==0){if(!remote.count(p)||failChmod.count(p))return false;if(!lieChmod.count(p))remote[p].mode=cmd.substr(11,cmd.size()-12);return true;}return false;}
#include "UploadSecurity.inc"
static DWORD GetFileAttributes(const char* p){auto it=local.find(p);return it==local.end()?INVALID_FILE_ATTRIBUTES:it->second.dir?FILE_ATTRIBUTE_DIRECTORY:0;}
static bool GetFileAttributesEx(const char* p,int,WIN32_FILE_ATTRIBUTE_DATA* data){auto it=local.find(p);if(it==local.end())return false;data->dwFileAttributes=GetFileAttributes(p);data->nFileSizeHigh=static_cast<DWORD>(it->second.bytes>>32);data->nFileSizeLow=static_cast<DWORD>(it->second.bytes);return true;}
static Text ReadLocalMode(const Text& p){events.push_back("LOCAL MODE "+p);return local.at(p).mode;}
static bool SyncLocalMode(const Text& p,const Text& mode){if(failSync.count(p))return false;local.at(p).mode=mode;return true;}
static void DiscoverProgressEntries(size_t){}
static void CountDownloadFile(bool ok,bool=false,bool=false){if(ok)++good;else ++bad;}
static void RecordConfirmedBatch(const ConfirmedBatch& c){confirmed+=c.units;known=known&&c.known;}
static void UpdateWindow(HWND){}
static HWND GetParent(HWND){return nullptr;}
static bool ReadLocalChildren(const Text& p,std::vector<TreeEntry>& out){out.clear();if(!local.count(p)||!local[p].dir)return false;for(const auto& x:local){auto i=x.first.find_last_of('\\');if(i!=Text::npos&&x.first.substr(0,i)==p)out.push_back({x.first.substr(i+1),x.second.dir});}return true;}
static std::vector<bool> RunCurlJobs(const std::vector<CurlJob>& jobs){
 if(jobs.empty())return {};
 if(jobs.front().stage.find("SITE CHMOD ")==0)++modeBatches;else ++batches;
 std::vector<bool> res;for(const auto& j:jobs){
 if(j.stage.find("SITE CHMOD ")==0){auto space=j.stage.find(' ',11);res.push_back(RemoteCommand(j.stage.substr(0,space+1).c_str(),j.stage.substr(space+1)));continue;}
 events.push_back(j.stage);Text p=j.stage.substr(5);auto a=j.args.find('"'),b=j.args.find('"',a+1);Text l=j.args.substr(a+1,b-a-1);remote[p]={false,"644",local.at(l).bytes};res.push_back(!failStor.count(p));}return res;
}
#include "UploadCurl.inc"
bool PrepareUploadModes(const Text&,const Text&,const std::vector<TreeEntry>&,const OperationTreePlan&,const std::map<Text,RemoteModeInfo>&,std::map<Text,UploadWork>&,unsigned=0,bool=true);
#include "UploadMode.inc"
#include "UploadCoordinator.inc"
static std::vector<bool> UploadGroup(const Text& lp,const Text& rp,const std::vector<TreeEntry>& entries,const OperationTreePlan& plan,std::map<Text,RemoteModeInfo>& snapshot){
 std::map<Text,UploadWork> prepared;
 if(!PrepareUploadModes(lp,rp,entries,plan,snapshot,prepared))return std::vector<bool>(entries.size(),false);
 return UploadGroup(lp,rp,entries,plan,snapshot,prepared);
}
static std::vector<bool> RunUpload(const Text& lp,const Text& rp,const std::vector<TreeEntry>& entries,const OperationTreePlan& plan){
 std::map<Text,RemoteModeInfo> snapshot;
 if(!ReadUploadSnapshot(lp,rp,entries,plan,snapshot))return std::vector<bool>(entries.size(),false);
 const auto reads=remoteReads;auto result=UploadGroup(lp,rp,entries,plan,snapshot);
 if(remoteReads!=reads) throw std::runtime_error("Network listing during mutation phase");
 return result;
}
static unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "<<#x<<'\n';return 1;}}while(0)
static void reset(){remote={{"/",{true,"755",0}}};local.clear();overrideReplies.clear();failStor.clear();failChmod.clear();lieChmod.clear();failSync.clear();events.clear();recordedLogs.clear();remoteReads=batches=modeBatches=good=bad=0;confirmed=0;known=true;stopped=false;}
static size_t indexOf(const Text& s){return std::find(events.begin(),events.end(),s)-events.begin();}
int main(){
 reset();remote["/a"]={false,"600",42};remote["/b"]={false,"644",7};remote["/.hidden"]={false,"640",1};RemoteListingCache c;RemoteModeInfo m;
 CHECK(LookupRemoteMode("/a",m,&c)&&m.exists&&m.mode=="600"&&m.bytes==42);auto reads=remoteReads;
 CHECK(LookupRemoteMode("/b",m,&c)&&m.exists&&m.mode=="644"&&m.bytes==7);CHECK(remoteReads==reads);CHECK(c.lookups.at({"/",false}).rows.size()==2);CHECK(c.lookups.at({"/",false}).names.size()==2);
 CHECK(LookupRemoteMode("/.hidden",m,&c)&&m.exists&&m.mode=="640");CHECK(LookupRemoteMode("/missing",m,&c)&&!m.exists);CHECK(c.lookups.size()==2);
 remote["/a"].mode="755";RemoteListingCache fresh;CHECK(LookupRemoteMode("/a",m,&fresh)&&m.mode=="755");CHECK(LookupRemoteMode("/a",m,&c)&&m.mode=="600");
 reset();CHECK(LookupRemoteMode("/missing",m)&&!m.exists);CHECK(remoteReads==2);
 reset();remote["/a"]={false,"644",9};overrideReplies["NLST /"]={true," a\r\n"};CHECK(!LookupRemoteModeListing("/","a",false,m,nullptr)&&m.observed);
 overrideReplies["NLST /"]={true,"a\r\na\r\n"};CHECK(!LookupRemoteModeListing("/","a",false,m,nullptr));
 overrideReplies["NLST /"]={false,""};overrideReplies["MLSD /"]={true,"type=file; a\r\n"};CHECK(LookupRemoteModeListing("/","a",false,m,nullptr)&&m.mode=="644");
 overrideReplies["MLSD /"]={true,"type=dir; a\r\n"};CHECK(!LookupRemoteModeListing("/","a",false,m,nullptr));
 overrideReplies["MLSD /"]={true,"type=file; a\r\nmalformed\r\n"};CHECK(!LookupRemoteModeListing("/","a",false,m,nullptr));
 overrideReplies["LIST /"]={true,"lrwxrwxrwx 1 o g 1 Dec 13 12:00 a -> b\r\n"};CHECK(!LookupRemoteModeListing("/","a",false,m,nullptr)&&m.observed);
 overrideReplies["LIST /"]={true,"-rw-r--r-- 1 o g 1 Dec 13 12:00 a\r\nmalformed\r\n"};CHECK(!LookupRemoteModeListing("/","a",false,m,nullptr)&&m.observed);
 reset();remote["/a"]={false,"600",1};local["L\\a"]={false,"777",10};local["L\\b"]={false,"640",20};local["L\\c"]={false,"",30};
 OperationTreePlan plan;plan.roots={{"a",false},{"b",false},{"c",false}};auto r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true,true,true}));CHECK(good==3&&bad==0&&batches==1&&known&&confirmed==60);
 CHECK(remote["/a"].mode=="600"&&local["L\\a"].mode=="600");CHECK(remote["/b"].mode=="640"&&local["L\\b"].mode=="640");CHECK(remote["/c"].mode=="644"&&local["L\\c"].mode.empty());
 CHECK(modeBatches==1);CHECK(indexOf("LOCAL MODE L\\c")<indexOf("STOR /a"));CHECK(indexOf("STOR /c")<indexOf("SITE CHMOD 600 /a"));CHECK(indexOf("SITE CHMOD 600 /a")<indexOf("SITE CHMOD 640 /b"));auto last=indexOf("SITE CHMOD 640 /b");CHECK(std::count(events.begin()+last+1,events.end(),"LIST -a /")==0);CHECK(std::count(events.begin()+last+1,events.end(),"NLST -a /")==0);
 reset();remote["/a"]={false,"600",1};local["L\\a"]={false,"777",10};local["L\\b"]={false,"640",20};local["L\\c"]={false,"640",30};failStor.insert("/a");failChmod.insert("/b");lieChmod.insert("/c");r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false,false,true}));CHECK(remote["/a"].mode=="600");CHECK(confirmed==50&&known&&good==1&&bad==2);CHECK(local["L\\b"].mode=="640"&&local["L\\c"].mode=="640");
 reset();local["L\\d"]={true,"500",0};local["L\\d\\f"]={false,"600",12};plan.roots={{"d",true}};plan.children={{"L\\d",{{"f",false}}}};r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true}));CHECK(indexOf("MKD /d")<indexOf("STOR /d/f"));CHECK(indexOf("STOR /d/f")<indexOf("SITE CHMOD 500 /d"));CHECK(remote["/d"].mode=="500"&&remote["/d/f"].mode=="600");CHECK(confirmed==12&&good==2);
 reset();local["L\\d"]={true,"500",0};local["L\\d\\extra"]={false,"600",12};r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false}));CHECK(!remote.count("/d")&&batches==0);
 reset();local["L\\a"]={false,"600",10};remote["/a"]={true,"755",0};plan.roots={{"a",false}};r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false})&&batches==0);
 reset();local["L\\a"]={false,"600",10};stopped=true;r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false})&&events.empty());
 reset();remote["/a"]={false,"644",1};CHECK(CHMOD("0600","644",true).applyRemote);CHECK(ApplyRemoteModes({{"/a",CHMOD("0600","644",true).desired}})==std::vector<bool>({true})&&remote["/a"].mode=="600");CHECK(!CHMOD("999","644",true).applyRemote);
 // New folders: no reads of the freshly created directory before its first STOR.
 reset();local["L\\d"]={true,"500",0};local["L\\d\\f"]={false,"600",12};plan.roots={{"d",true}};plan.children={{"L\\d",{{"f",false}}}};
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true}));
 CHECK(indexOf("STOR /d/f")<indexOf("LIST /d"));CHECK(indexOf("STOR /d/f")<indexOf("LIST -a /d"));
 // Newly created siblings need no remote read after the initial parent listing.
 reset();for(const Text d:{"a","b","c"}){local["L\\"+d]={true,"700",0};local["L\\"+d+"\\f"]={false,"600",4};}
 plan.roots={{"a",true},{"b",true},{"c",true}};plan.children={{"L\\a",{{"f",false}}},{"L\\b",{{"f",false}}},{"L\\c",{{"f",false}}}};
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true,true,true}));CHECK(good==6&&confirmed==12&&known);
 CHECK(modeBatches==4);CHECK(indexOf("LOCAL MODE L\\c\\f")<indexOf("MKD /a"));CHECK(indexOf("STOR /c/f")<indexOf("SITE CHMOD 700 /a"));CHECK(indexOf("SITE CHMOD 700 /a")<indexOf("SITE CHMOD 700 /c"));
 CHECK(std::count(events.begin(),events.end(),"LIST -a /")==1);CHECK(std::count(events.begin(),events.end(),"NLST -a /")==1);
 CHECK(remote["/a"].mode=="700"&&remote["/b"].mode=="700"&&remote["/c"].mode=="700");
 // Existing subtrees: all initial observations are made before any mutation.
 reset();for(const Text d:{"a","b","c"}){remote["/"+d]={true,"755",0};remote["/"+d+"/f"]={false,"600",1};local["L\\"+d]={true,"700",0};local["L\\"+d+"\\f"]={false,"640",4};}
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true,true,true}));
 CHECK(indexOf("LIST -a /c")<indexOf("STOR /a/f"));CHECK(indexOf("NLST -a /c")<indexOf("STOR /a/f"));CHECK(indexOf("MKD /a")==events.size());
 CHECK(remote["/a/f"].mode=="600"&&remote["/c/f"].mode=="600");CHECK(local["L\\a"].mode=="755");
 // A failed destination lookup is not absence, including a failed all listing.
 reset();local["L\\a"]={false,"600",10};plan.roots={{"a",false}};plan.children.clear();overrideReplies["LIST /"]={false,""};overrideReplies["LIST -a /"]={false,""};
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false}));CHECK(batches==0&&!remote.count("/a"));
 // A lying server cannot be independently detected without readback; acknowledgement is the new contract.
 reset();local["L\\.a"]={false,"600",10};plan.roots={{".a",false}};lieChmod.insert("/.a");
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true}));CHECK(confirmed==10&&remote["/.a"].mode=="644");
 // A directory that appears after the initial absence observation must not
 // be silently accepted as one that our client created.
 reset();local["L\\d"]={true,"700",0};local["L\\d\\f"]={false,"600",5};plan.roots={{"d",true}};plan.children={{"L\\d",{{"f",false}}}};
 std::map<Text,RemoteModeInfo> snapshot;
 CHECK(ReadUploadSnapshot("L","/",plan.roots,plan,snapshot));CHECK(snapshot.count("/d")&&!snapshot.at("/d").exists);
 remote["/d"]={true,"755",0};r=UploadGroup("L","/",plan.roots,plan,snapshot);CHECK(r==std::vector<bool>({false}));CHECK(!remote.count("/d/f")&&batches==0);CHECK(snapshot.count("/d")&&!snapshot.at("/d").observed);
 // Confirmed metadata is published back to the operation-local view.
 reset();local["L\\a"]={false,"600",9};plan.roots={{"a",false}};plan.children.clear();snapshot.clear();
 CHECK(ReadUploadSnapshot("L","/",plan.roots,plan,snapshot));CHECK(snapshot.count("/a")&&!snapshot.at("/a").exists);
 r=UploadGroup("L","/",plan.roots,plan,snapshot);CHECK(r==std::vector<bool>({true}));CHECK(snapshot.at("/a").exists&&snapshot.at("/a").mode=="600"&&snapshot.at("/a").bytes==9);
 // No content list is needed for an existing folder with no selected descendants.
 reset();remote["/empty"]={true,"755",0};local["L\\empty"]={true,"700",0};plan.roots={{"empty",true}};plan.children={{"L\\empty",{}}};
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true}));CHECK(indexOf("LIST /empty")==events.size()&&indexOf("LIST -a /empty")==events.size());
 // Complete-first Upload: one initial pair; hidden and visible files share it.
 reset();remote["/unrelated"]={false,"644",1};local["L\\a"]={false,"600",8};local["L\\.a"]={false,"640",9};plan.roots={{"a",false},{".a",false}};plan.children.clear();
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true,true}));CHECK(good==2&&confirmed==17&&known);
 CHECK(std::count(events.begin(),events.end(),"LIST -a /")==1);CHECK(std::count(events.begin(),events.end(),"NLST -a /")==1);
 CHECK(indexOf("LIST /")==events.size()&&indexOf("NLST /")==events.size());CHECK(indexOf("NLST -a /")<indexOf("STOR /a"));
 // A complete, nonempty initial pair proves target absence without plain LIST.
 reset();remote["/unrelated"]={false,"644",1};local["L\\a"]={false,"600",9};plan.roots={{"a",false}};snapshot.clear();
 CHECK(ReadUploadSnapshot("L","/",plan.roots,plan,snapshot));CHECK(snapshot.count("/a")&&!snapshot.at("/a").exists);CHECK(remoteReads==2);
 CHECK(indexOf("LIST /")==events.size()&&indexOf("NLST /")==events.size());
 // Unsupported explicit listing: preserve an existing ordinary target,
 // but never assume a new target is absent on incomplete evidence.
 reset();remote["/a"]={false,"600",1};local["L\\a"]={false,"640",10};overrideReplies["LIST -a /"]={false,""};overrideReplies["NLST -a /"]={false,""};
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({true}));CHECK(remote["/a"].mode=="600");CHECK(indexOf("LIST -a /")<indexOf("LIST /"));
 reset();local["L\\a"]={false,"600",10};overrideReplies["LIST -a /"]={false,""};overrideReplies["NLST -a /"]={false,""};r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false}));CHECK(batches==0);
 // Empty all-list that contradicts a regular listing: do not infer absence.
 reset();remote["/other"]={false,"644",1};local["L\\a"]={false,"600",10};overrideReplies["LIST -a /"]={true,""};overrideReplies["NLST -a /"]={true,""};r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false}));CHECK(batches==0);
 // Do not accept ordinary evidence to bypass conflicting full-list target.
 reset();remote["/a"]={false,"644",1};local["L\\a"]={false,"600",10};overrideReplies["NLST -a /"]={true,"a\r\na\r\n"};r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false}));CHECK(batches==0);
 // A successful NLST contradicting empty LIST must not permit hidden overwrite.
 reset();remote["/.a"]={false,"600",1};local["L\\.a"]={false,"640",10};plan.roots={{".a",false}};overrideReplies["LIST -a /"]={true,""};
 r=RunUpload("L","/",plan.roots,plan);CHECK(r==std::vector<bool>({false}));CHECK(batches==0&&remote["/.a"].mode=="600");
 // The UI panel comes from the same initial raw listing and is updated in memory.
 reset();remote["/untouched"]={false,"644",21};local["L\\a"]={false,"600",9};plan.roots={{"a",false}};plan.children.clear();snapshot.clear();std::vector<PanelRow> panel;
 CHECK(ReadUploadSnapshot("L","/",plan.roots,plan,snapshot,&panel));CHECK(panel.size()==1&&panel[0].name=="untouched");
 reads=remoteReads;r=UploadGroup("L","/",plan.roots,plan,snapshot);UpdateUploadPanelRows("/",snapshot,panel);
 CHECK(r==std::vector<bool>({true})&&remoteReads==reads);CHECK(panel.size()==2&&panel[0].data.size=="21"&&panel[0].data.validDate);CHECK(panel[1].name=="a"&&panel[1].data.size=="9"&&panel[1].data.mode=="600"&&!panel[1].data.validDate);
 // Explicit command failure leaves mode unknown, never claims independently verified CHMOD.
 reset();remote["/a"]={false,"644",1};local["L\\a"]={false,"600",9};failChmod.insert("/a");snapshot.clear();panel.clear();
 CHECK(ReadUploadSnapshot("L","/",plan.roots,plan,snapshot,&panel));reads=remoteReads;r=UploadGroup("L","/",plan.roots,plan,snapshot);UpdateUploadPanelRows("/",snapshot,panel);
 CHECK(r==std::vector<bool>({false})&&remoteReads==reads);CHECK(snapshot.at("/a").exists&&snapshot.at("/a").mode.empty()&&snapshot.at("/a").bytes==9);CHECK(panel.size()==1&&panel[0].data.mode.empty());
 // A failed STOR must not add a new row or report successful bytes.
 reset();remote["/untouched"]={false,"644",21};local["L\\a"]={false,"600",9};failStor.insert("/a");snapshot.clear();panel.clear();
 CHECK(ReadUploadSnapshot("L","/",plan.roots,plan,snapshot,&panel));reads=remoteReads;r=UploadGroup("L","/",plan.roots,plan,snapshot);UpdateUploadPanelRows("/",snapshot,panel);
 CHECK(r==std::vector<bool>({false})&&remoteReads==reads&&confirmed==0);CHECK(panel.size()==1&&panel[0].name=="untouched");
 // Real initial Delete snapshot: parent and each selected directory read once.
 reset();remote["/d"]={true,"755",0};remote["/d/f"]={false,"644",12};remote["/d/sub"]={true,"755",0};remote["/d/sub/.hidden"]={false,"600",3};remote["/untouched"]={false,"644",21};remote["/.a"]={false,"600",5};
 OperationTreePlan del;std::vector<size_t> indexes;panel.clear();
 CHECK(ReadDeleteSnapshot("/",{{"d",KIND_FOLDER,0},{".a",KIND_FILE,1}},del,indexes,panel));
 CHECK(del.roots.size()==2&&del.roots[1].bytesKnown&&del.roots[1].bytes==5);CHECK(del.children.size()==2);CHECK(indexes==std::vector<size_t>({0,1}));CHECK(panel.size()==3);CHECK(remoteReads==6);
 CHECK(std::count(events.begin(),events.end(),"LIST -a /")==1&&std::count(events.begin(),events.end(),"NLST -a /")==1);
 CHECK(ReadDeleteChildren(del,"/d/sub")&&ReadDeleteChildren(del,"/d/sub")->front().name==".hidden");CHECK(ReadDeleteChildren(del,"/missing")==nullptr);
 reads=remoteReads;std::vector<Text> removed;RecordDeleteResult(removed,"/.a",true);RecordDeleteResult(removed,"/d",false);RecordDeleteResult(removed,"/d/f",true);UpdateDeletePanelRows("/",removed,panel);CHECK(remoteReads==reads&&panel.size()==2);CHECK(panel[0].name=="d"&&panel[1].name=="untouched");
 reset();remote["/a"]={false,"644",5};CHECK(!ReadDeleteSnapshot("/",{{"a",KIND_FOLDER,0}},del,indexes,panel));
 CHECK(!ReadDeleteSnapshot("/",{{"missing",KIND_FILE,0}},del,indexes,panel));CHECK(!ReadDeleteSnapshot("/",{{"a",KIND_FILE,0},{"a",KIND_FILE,1}},del,indexes,panel));
 reset();remote["/a"]={false,"644",5};overrideReplies["NLST -a /"]={true,"a\r\na\r\n"};CHECK(!ReadDeleteSnapshot("/",{{"a",KIND_FILE,0}},del,indexes,panel));
 reset();remote["/a"]={false,"644",5};overrideReplies["LIST -a /"]={false,""};CHECK(ReadDeleteSnapshot("/",{{"a",KIND_FILE,0}},del,indexes,panel));CHECK(del.roots.size()==1&&panel.size()==1);
 reset();remote["/d"]={true,"755",0};overrideReplies["LIST -a /d"]={false,""};overrideReplies["LIST /d"]={false,""};CHECK(!ReadDeleteSnapshot("/",{{"d",KIND_FOLDER,0}},del,indexes,panel));
 reset();stopped=true;CHECK(!ReadDeleteSnapshot("/",{{"a",KIND_FILE,0}},del,indexes,panel)&&remoteReads==0);
 // SFTP reuses the actual snapshot/coordinator functions. No ordinary or MLSD fallback.
 sftpMode=true;reset();local["L\\a"]={false,"600",10};local["L\\.a"]={false,"640",5};plan.roots={{"a",false},{".a",false}};plan.children.clear();
 CHECK(RunUpload("L","/",plan.roots,plan)==std::vector<bool>({true,true}));CHECK(remoteReads==2&&good==2&&confirmed==15);
 CHECK(indexOf("NLST -a /")<indexOf("STOR /a")&&indexOf("LIST /")==events.size());
 reset();remote["/d"]={true,"755",0};remote["/d/.hidden"]={false,"600",5};local["L\\d"]={true,"700",0};local["L\\d\\.hidden"]={false,"640",10};plan.roots={{"d",true}};plan.children={{"L\\d",{{".hidden",false}}}};
 CHECK(RunUpload("L","/",plan.roots,plan)==std::vector<bool>({true}));CHECK(remoteReads==4&&remote["/d/.hidden"].mode=="600");CHECK(indexOf("NLST -a /d")<indexOf("STOR /d/.hidden"));
 reset();remote["/d"]={true,"755",0};remote["/d/.hidden"]={false,"600",5};CHECK(ReadDeleteSnapshot("/",{{"d",KIND_FOLDER,0}},del,indexes,panel));CHECK(remoteReads==4&&ReadDeleteChildren(del,"/d")->front().name==".hidden");
 reset();remote["/a"]={false,"644",5};overrideReplies["LIST -a /"]={false,""};CHECK(!ReadDeleteSnapshot("/",{{"a",KIND_FILE,0}},del,indexes,panel));CHECK(indexOf("LIST /")==events.size());
 reset();remote["/.a"]={false,"600",5};overrideReplies["LIST -a /"]={true,""};RemoteListingCache conflict;CHECK(!LookupRemoteMode("/different",m,&conflict));CHECK(remoteReads==2);
 reset();remote["/a"]={false,"644",5};overrideReplies["NLST -a /"]={false,""};CHECK(!LookupRemoteMode("/a",m,nullptr));CHECK(indexOf("MLSD /")==events.size());
 reset();remote["/a"]={false,"644",5};std::map<Text,RemoteModeInfo> edit;CHECK(ReadSftpEditSnapshot("/",{"a",".new"},edit,panel));CHECK(remoteReads==2&&edit.at("a").exists&&!edit.at(".new").exists);reads=remoteReads;
 RecordSftpEditRow(panel,"a",false,false,true,"600");RecordSftpEditRow(panel,".new",true,true,true,Text());CHECK(remoteReads==reads&&panel.size()==2&&panel[0].data.mode=="600"&&panel[1].kind==KIND_FOLDER&&panel[1].data.mode.empty());
 // Manual edit uses the same initial read for several selected targets in FTP and SFTP.
 for(bool ssh:{false,true}){
  sftpMode=ssh;reset();remote["/a"]={false,"644",5};remote["/.b"]={false,"600",6};
  std::map<Text,RemoteModeInfo> editAll;std::vector<PanelRow> manualPanel;
  CHECK(ReadRemoteEditSnapshot("/",{"a",".b"},editAll,manualPanel));CHECK(remoteReads==2&&editAll.at("a").mode=="644"&&editAll.at(".b").mode=="600");
  auto readCount=remoteReads;CHECK(ApplyRemoteModes({{"/a",CHMOD("600",editAll.at("a").mode,true).desired}})==std::vector<bool>({true}));CHECK(remoteReads==readCount);
 }
 sftpMode=false;
 // Pure CHMOD decisions: no network or filesystem calls, no inferred defaults.
 reset();
 CHECK(CHMOD(OperationKind::Upload,false,true,"600","600").applyRemote);
 CHECK(!CHMOD(OperationKind::Upload,true,true,"700","755").applyRemote);
 CHECK(CHMOD(OperationKind::Upload,true,true,"700","755").writeLocal);
 CHECK(CHMOD(OperationKind::Upload,false,false,""," ").desired.empty());
 CHECK(CHMOD(OperationKind::Download,false,true,"600","600").writeLocal);
 CHECK(!CHMOD(OperationKind::Download,true,true,"755","755").writeLocal);
 CHECK(!CHMOD(OperationKind::Delete,false,true,"600","644").applyRemote);
 CHECK(!CHMOD("0644","644",true).applyRemote);CHECK(CHMOD("0600","644",false).writeLocal);
 CHECK(events.empty());
 sftpMode=false;
 // Check file and directory confirmations, and failure visibility, in both modes.
 for(bool detailed:{false,true}){
  operationDiagnosticsEnabled=detailed;reset();local["L\\d"]={true,"755",0};local["L\\d\\f"]={false,"600",12};
  plan.roots={{"d",true}};plan.children={{"L\\d",{{"f",false}}}};
  auto count=[&](const Text& key){return std::count_if(recordedLogs.begin(),recordedLogs.end(),[&](const auto& e){return e.first==key;});};
  CHECK(RunUpload("L","/",plan.roots,plan)==std::vector<bool>({true}));CHECK(count("log.upload_ok")== (detailed?2:0));CHECK(good==2&&confirmed==12);
  reset();local["L\\d"]={true,"755",0};local["L\\d\\f"]={false,"600",12};failStor.insert("/d/f");
  CHECK(RunUpload("L","/",plan.roots,plan)==std::vector<bool>({false}));CHECK(count("log.upload_failed")>=1);
 }
 operationDiagnosticsEnabled=true;
 std::cout<<"Upload coordinator, indexed mode lookup, CHMOD and initial Delete snapshot: "<<checks<<" checks PASS\n";
}
