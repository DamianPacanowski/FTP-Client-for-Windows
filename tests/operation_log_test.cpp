// Test the real central logger with a deterministic stand-in for a Win32 EDIT.
#include "../core/OperationModule.h"
#include "../core/RateModel.h"
#include "../operations/DownloadModule.h"
#include <cassert>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <iostream>
#include <string>
#include <vector>
#include <initializer_list>
#include <utility>
#include <cstdint>
using Text=std::string;
using DWORD=unsigned long;
using ULONGLONG=unsigned long long;
using HWND=void*;
using LPARAM=std::intptr_t;
using WPARAM=std::uintptr_t;
struct SCROLLINFO { unsigned cbSize, fMask; int nMin, nMax; unsigned nPage; int nPos, nTrackPos; };
#define _T(x) x
constexpr int FALSE=0, TRUE=1, EM_SETSEL=1, EM_SCROLLCARET=2, EM_SETREADONLY=3, EM_REPLACESEL=4, EM_GETSEL=5, SIF_RANGE=1, SIF_PAGE=2, SIF_POS=4, SB_VERT=1;
static DWORD lastError=0;
static ULONGLONG tick=2000;
static HWND hLog=reinterpret_cast<HWND>(1);
static Text console;
static bool readOnly=true, rejectAppend=false, validWindow=true;
static unsigned appends=0, rebuilds=0, moves=0;
static HWND focus=nullptr, capture=nullptr;
static DWORD selStart=0, selEnd=0;
static SCROLLINFO scrollState={0,0,0,99,10,90,0};
static HWND GetFocus(){return focus;}
static HWND GetCapture(){return capture;}
static bool GetScrollInfo(HWND,int,SCROLLINFO* out){*out=scrollState;return true;}
static DWORD GetLastError(){return lastError;}
static void SetLastError(DWORD error){lastError=error;}
static ULONGLONG GetTickCount64(){lastError=98;return tick;}
static bool IsWindow(HWND){lastError=99;return validWindow;}
static int GetWindowTextLength(HWND){return static_cast<int>(console.size());}
static bool SetWindowText(HWND,const char* text){++rebuilds;console=text;lastError=96;return true;}
static long SendMessage(HWND,int code,WPARAM a,LPARAM b){
    if(code==EM_GETSEL){*reinterpret_cast<DWORD*>(a)=selStart;*reinterpret_cast<DWORD*>(b)=selEnd;}
    if(code==EM_SETSEL){++moves;selStart=static_cast<DWORD>(a);selEnd=static_cast<DWORD>(b);}
    if(code==EM_SCROLLCARET){++moves;scrollState.nPos=90;}
    if(code==EM_SETREADONLY)readOnly=a!=0;
    if(code==EM_REPLACESEL){++appends;if(!readOnly&&!rejectAppend)console.replace((std::min)(size_t(selStart),console.size()),(std::min)(size_t(selEnd-selStart),console.size()-(std::min)(size_t(selStart),console.size())),reinterpret_cast<const char*>(b));}
    lastError=97;return 0;
}
static Text FromBytes(const std::string& x){FTP_TRACE();return x;}
static std::string ToUtf8(const Text& x){FTP_TRACE();return x;}
static Text Format(const char* key,std::initializer_list<Text> values){FTP_TRACE();Text result=key;for(const auto& v:values)result+="|"+v;return result;}
#include "LogRecordTestTypes.h"
#include "LogStorageTest.inc"
#include "CentralLogTest.inc"
// Real export coordinator, simulated filesystem and native Save As boundaries.
using HANDLE=void*;
#define INVALID_HANDLE_VALUE reinterpret_cast<HANDLE>(-1)
constexpr int GENERIC_WRITE=1, CREATE_NEW=2, FILE_ATTRIBUTE_NORMAL=3;
static void* activeDownload=nullptr;
static bool choose=true, fileExists=false, writeOK=true, flushOK=true, closeOK=true, reported=false, reportOK=false;
static unsigned created=0, removed=0;
static std::string fileBytes;
static bool ChooseLogExportPath(HWND,Text& path){path="test.txt";return choose;}
static void ReportLogExport(HWND,bool ok){reported=true;reportOK=ok;}
static HANDLE CreateFile(const char*,int,int,void*,int mode,int,void*){++created;if(fileExists||mode!=CREATE_NEW)return INVALID_HANDLE_VALUE;fileExists=true;fileBytes.clear();return reinterpret_cast<HANDLE>(1);}
static bool WriteFile(HANDLE,const char* data,DWORD size,DWORD* written,void*){if(!writeOK)return false;*written=(std::min)(size,DWORD(8192));fileBytes.append(data,*written);return true;}
static bool FlushFileBuffers(HANDLE){return flushOK;}
static bool CloseHandle(HANDLE){return closeOK;}
static bool DeleteFile(const char*){++removed;fileExists=false;fileBytes.clear();return true;}
#include "LogExportTest.inc"
// Real entry point and coordinator, with simulated OS/UI boundaries.
using HINSTANCE=void*;
using LPTSTR=char*;
#define WINAPI
#define _tWinMain WinMain
static int startupFailure=0, loopExit=0, forwardedShow=0;
static HINSTANCE forwardedInstance=nullptr;
static std::vector<std::string> startupCalls;
static unsigned storedDiagnosticSetting=1;
static bool settingsWriteOK=true;
static std::string SettingsPath(){return "settings.ini";}
static unsigned GetPrivateProfileInt(const char* section,const char* key,int fallback,const char* path){
    assert(std::string(section)=="Diagnostics"&&std::string(key)=="Enabled"&&std::string(path)=="settings.ini");
    return storedDiagnosticSetting==99?static_cast<unsigned>(fallback):storedDiagnosticSetting;
}
static bool WritePrivateProfileString(const char* section,const char* key,const char* value,const char* path){
    assert(std::string(section)=="Diagnostics"&&std::string(key)=="Enabled"&&std::string(path)=="settings.ini");
    if (!settingsWriteOK) return false;
    storedDiagnosticSetting=std::string(value)=="1"?1:0; return true;
}
#include "DiagnosticSettingsTest.inc"
static bool InitLanguages(){FTP_TRACE();startupCalls.push_back("settings");return startupFailure!=1;}
static void ShowStartupLanguageError(){FTP_TRACE();startupCalls.push_back("language_error");}
static bool RegisterMainWindow(HINSTANCE instance){FTP_TRACE();forwardedInstance=instance;startupCalls.push_back("register");return startupFailure!=2;}
static HWND CreateMainWindow(HINSTANCE instance){FTP_TRACE();startupCalls.push_back("create");return startupFailure==3||instance!=forwardedInstance?nullptr:reinterpret_cast<HWND>(1);}
static void ShowMainWindow(HWND window,int show){FTP_TRACE();startupCalls.push_back(window==reinterpret_cast<HWND>(1)?"show":"wrong_window");forwardedShow=show;}
static int RunMainMessageLoop(){FTP_TRACE();startupCalls.push_back("loop");return loopExit;}
static void ReleaseInterfaceResources(){FTP_TRACE();startupCalls.push_back("release");}
#include "ApplicationLifecycleTest.inc"
#include "ApplicationEntryTest.inc"
#undef _tWinMain
#undef WINAPI
#line 60 "operation_log_test.cpp"
static unsigned checks=0;
#define CHECK(x) do { ++checks; if(!(x)) {std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;} } while(0)
static bool inner(){FTP_TRACE_NAMED("Listing::inner");FTP_TRACE_VALUE("children",7);return FTP_TRACE_RESULT((false));}
static void outer(){FTP_TRACE_NAMED("OperationModule::outer");(void)inner();}
static void disabled(){FTP_TRACE_IF(false);}
#include "LogMenuGuardTest.inc"
#include "AdditionalScopesTest.inc"
#line 98 "operation_log_test.cpp"
int main(){
    CHECK(!OperationDiagnosticsEnabled());
    SetOperationDiagnosticsEnabled(true);
    logViewportReady=true;
    lastError=42;errno=EDOM;
    outer();disabled();
    CHECK(lastError==42&&errno==EDOM);
    CHECK(logEntries.size()==6);
    CHECK(logEntries[0].kind==LogEventKind::Enter);
    CHECK(logEntries[1].parentId==logEntries[0].id);
    CHECK(std::string(logEntries[1].parentFunction)=="OperationModule::outer");
    CHECK(logEntries[2].number==7&&std::string(logEntries[2].detail)=="children");
    CHECK(logEntries[3].kind==LogEventKind::Value&&logEntries[3].number==0);
    CHECK(logEntries[4].kind==LogEventKind::Leave&&logEntries[4].durationUs>=0);
    CHECK(logEntries[5].kind==LogEventKind::Leave&&logEntries[5].id==logEntries[0].id);
    CHECK(console.empty()&&appends==0&&rebuilds==0);
    FlushOperationLog(true);
    CHECK(lastError==42&&errno==EDOM&&readOnly);
    CHECK(logEntries.size()==6&&renderedLogEntries==6&&!logDirty);
    CHECK(appends==1&&rebuilds==0);
    CHECK(console.find("OperationModule::outer -> ")!=Text::npos);
    CHECK(console.find("children=7")!=Text::npos&&console.find("result=0")!=Text::npos);
    const Text first=console;
    deferLogRendering=true;
    AddLog("old.message","retained");
    CHECK(console==first&&logDirty);
    tick+=999;FlushOperationLog(false);CHECK(console==first);
    tick+=1;FlushOperationLog(false);CHECK(console==first+"old.message|retained\r\n");
    CHECK(logEntries.size()==7&&appends==2&&rebuilds==0);
    FlushOperationLog(true);CHECK(appends==2);
    RenderLog();CHECK(rebuilds==1&&logEntries.size()==7&&console==first+"old.message|retained\r\n");
    rejectAppend=true;AddLog("append.fallback","yes");FlushOperationLog(true);
    CHECK(rebuilds==2&&readOnly&&console.find("append.fallback|yes")!=Text::npos);
    CHECK(renderedLogEntries==8&&!logDirty);
    validWindow=false;AddLog("offline","ok");FlushOperationLog(true);
    CHECK(lastError==42&&errno==EDOM&&logDirty&&renderedLogEntries==8);
    validWindow=true;rejectAppend=false;FlushOperationLog(true);
    CHECK(console.find("offline|ok")!=Text::npos&&renderedLogEntries==9);
    // A user working in the console must not lose selection or viewport, even
    // on a forced flush or a language change. Pending records stay in RAM.
    const Text snapshot=console;
    const unsigned oldMoves=moves, oldAppends=appends, oldRebuilds=rebuilds;
    focus=hLog;
    AddLog("focused","one");FlushOperationLog(true);
    CHECK(console==snapshot&&moves==oldMoves&&appends==oldAppends&&logDirty);
    RenderLog();CHECK(logRebuildPending&&rebuilds==oldRebuilds);
    focus=nullptr;capture=hLog;FlushOperationLog(true);
    CHECK(console==snapshot&&moves==oldMoves&&logRebuildPending);
    capture=nullptr;selStart=2;selEnd=8;FlushOperationLog(true);
    CHECK(console==snapshot&&selStart==2&&selEnd==8&&moves==oldMoves);
    selEnd=selStart;logMenuActive=true;FlushOperationLog(true);
    CHECK(console==snapshot&&moves==oldMoves);
    logMenuActive=false;scrollState.nPos=31;NoteLogViewportInput();FlushOperationLog(true);
    CHECK(console==snapshot&&scrollState.nPos==31&&moves==oldMoves);
    AddLog("scrolled","two");CHECK(logDirty&&console==snapshot);
    scrollState.nPos=90;FlushOperationLog(true);
    CHECK(rebuilds==oldRebuilds+1&&!logDirty&&!logRebuildPending);
    CHECK(console==snapshot+"focused|one\r\nscrolled|two\r\n");
    // A deferred language rebuild is retried even when no records are pending.
    focus=hLog;RenderLog();CHECK(logRebuildPending&&!logDirty);
    focus=nullptr;FlushOperationLog(true);CHECK(!logRebuildPending&&rebuilds==oldRebuilds+2);
    CHECK(lastError==42&&errno==EDOM&&readOnly);
    // No false freeze from a passive scrollbar change during layout.
    scrollState.nPos=0; AddLog("layout","passive"); FlushOperationLog(true);
    CHECK(console.find("layout|passive")!=Text::npos&&!logDirty);
    // No early rendering before layout, even with a forced flush.
    logViewportReady=false; AddLog("startup","pending"); FlushOperationLog(true);
    CHECK(console.find("startup|pending")==Text::npos&&logDirty);
    logViewportReady=true; FlushOperationLog(true);
    CHECK(console.find("startup|pending")!=Text::npos&&!logDirty);
    // Export independent of paused viewport, selection and pending rendering.
    focus=hLog; AddLog("not-rendered","export me");
    const Text frozen=console; const size_t retained=logEntries.size();
    std::string exported;
    CHECK(WriteLogSnapshot([&](const std::string& b){exported+=b;return true;}));
    CHECK(exported.rfind("\xEF\xBB\xBF",0)==0&&exported.find("not-rendered|export me")!=Text::npos);
    CHECK(logEntries.size()==retained&&console==frozen&&logDirty);
    CHECK(!WriteLogSnapshot([](const std::string&){return false;}));
    totalLostLogEntries=2; exported.clear();
    CHECK(WriteLogSnapshot([&](const std::string& b){exported+=b;return true;}));
    CHECK(exported.find("total records not retained: 2")!=Text::npos);
    totalLostLogEntries=0;focus=nullptr;FlushOperationLog(true);
    // Stress: retain every record, batch one console append rather than rendering per call.
    unsigned before=appends;size_t initial=logEntries.size();
    for(int i=0;i<10000;++i)outer();
    CHECK(logEntries.size()==initial+60000&&appends==before);
    FlushOperationLog(true);
    CHECK(appends==before+1&&renderedLogEntries==logEntries.size()&&!logDirty);
    CHECK(lastError==42&&errno==EDOM&&readOnly);
    ByteCount parsed=0;
    CHECK(ParseByteCount("123",parsed)&&parsed==123);
    TransferRate rate;rate.begin(parsed,true,RateClock());
    CHECK(rate.total==123&&rate.started);
    DownloadManifest<std::string> manifest;
    DownloadManifest<std::string>::Entry file{"a","/a","local/a","644",DownloadManifest<std::string>::noParent,0,false,123};
    CHECK(manifest.add(file)&&manifest.bytes()==123&&manifest.files()==1);
    CHECK(!manifest.add(file));
    CHECK(logEntries.back().kind==LogEventKind::Leave);
    CHECK(std::string(logEntries.back().function)=="DownloadManifest::add");
    exported.clear(); CHECK(WriteLogSnapshot([&](const std::string& b){exported+=b;return true;}));
    CHECK(exported.find("not-rendered|export me")!=Text::npos&&exported.find("DownloadManifest::add")!=Text::npos);
    // A real export request must write the entire retained prefix even if the
    // EDIT is paused, handle partial writes, and never overwrite an old file.
    focus=hLog;const Text priorView=console;reported=false;
    ExportOperationLog(nullptr);
    CHECK(reported&&reportOK&&fileExists&&fileBytes.size()>65536&&fileBytes.find("not-rendered|export me")!=Text::npos);
    CHECK(console==priorView&&fileBytes.rfind("\xEF\xBB\xBF",0)==0);
    const auto oldFile=fileBytes;reported=false;ExportOperationLog(nullptr);
    CHECK(reported&&!reportOK&&fileBytes==oldFile&&removed==0);
    choose=false;reported=false;const auto beforeCreate=created;ExportOperationLog(nullptr);
    CHECK(!reported&&created==beforeCreate);
    choose=true;activeDownload=reinterpret_cast<void*>(1);ExportOperationLog(nullptr);CHECK(created==beforeCreate);activeDownload=nullptr;
    fileExists=false;writeOK=false;ExportOperationLog(nullptr);CHECK(reported&&!reportOK&&!fileExists&&removed==1);
    writeOK=true;flushOK=false;ExportOperationLog(nullptr);CHECK(!reportOK&&!fileExists&&removed==2);
    flushOK=true;closeOK=false;ExportOperationLog(nullptr);CHECK(!reportOK&&!fileExists&&removed==3);
    closeOK=true;focus=nullptr;
    const unsigned loggerChecks=checks;
    struct Scenario {int failure, loop, expected; std::vector<std::string> calls;};
    const std::vector<Scenario> cases{
        {0, 0, 0, {"settings","register","create","show","loop","release"}},
        {1, 0, 1, {"settings","language_error"}},
        {2, 0, 0, {"settings","register"}},
        {3, 0, 0, {"settings","register","create","release"}},
        {0, 17, 17, {"settings","register","create","show","loop","release"}},
        {0, -1, -1, {"settings","register","create","show","loop","release"}}
    };
    for (const auto& test:cases){
        startupFailure=test.failure; loopExit=test.loop; startupCalls.clear();
        const size_t start=logEntries.size();
        HWND savedLog=hLog;hLog=nullptr;
        HINSTANCE instance=reinterpret_cast<HINSTANCE>(7);
        CHECK(WinMain(instance,nullptr,nullptr,5)==test.expected);
        CHECK(startupCalls==test.calls);
        if(!test.failure){CHECK(forwardedInstance==instance&&forwardedShow==5);}
        const auto& root=logEntries[start];const auto& coordinator=logEntries[start+1];
        CHECK(root.kind==LogEventKind::Enter&&root.parentId==0&&std::string(root.function)=="WinMain");
        CHECK(std::string(root.file)=="main.cpp");
        CHECK(coordinator.kind==LogEventKind::Enter&&coordinator.parentId==root.id&&std::string(coordinator.function)=="RunApplication");
        CHECK(std::string(coordinator.file)=="core/OperationModule.cpp");
        CHECK(std::string(logEntries[start+2].function)=="InitLanguages"&&logEntries[start+2].parentId==coordinator.id);
        size_t children=0;
        for(size_t j=start+2;j<logEntries.size();++j){
            const auto& e=logEntries[j];
            if(e.kind==LogEventKind::Enter){CHECK(e.parentId==coordinator.id);++children;}
        }
        CHECK(children==test.calls.size());
        CHECK(logEntries[logEntries.size()-2].kind==LogEventKind::Leave&&logEntries[logEntries.size()-2].id==coordinator.id);
        CHECK(logEntries.back().kind==LogEventKind::Leave&&logEntries.back().id==root.id);
        CHECK(currentLogCall==nullptr);
        hLog=savedLog;
    }
    // Actual Interface guard: nested menus restore the previous flag,
    // trace records are buffered, never written into the active menu/EDIT.
    const unsigned lifecycleChecks=checks-loggerChecks;
    const unsigned beforeGuardChecks=checks;
    const auto guardStart=logEntries.size();
    const auto guardMoves=moves, guardAppends=appends, guardRebuilds=rebuilds;
    const auto guardConsole=console;
    logMenuActive=false;
    lastError=42; errno=EDOM;
    {
        FTP_TRACE_NAMED("GuardTest::contextMenu");
        LogMenuGuard outerMenu(true);
        CHECK(logMenuActive);
        { LogMenuGuard nonConsole(false); CHECK(logMenuActive); }
        CHECK(logMenuActive);
        { LogMenuGuard nestedMenu(true); CHECK(logMenuActive); }
        CHECK(logMenuActive);
        FlushOperationLog(true);
        CHECK(console==guardConsole && moves==guardMoves && appends==guardAppends && rebuilds==guardRebuilds);
    }
    CHECK(!logMenuActive);
    { LogMenuGuard nonConsole(false); CHECK(!logMenuActive); }
    CHECK(!logMenuActive && lastError==42 && errno==EDOM);
    CHECK(logEntries.size()==guardStart+18);
    for(size_t i=guardStart+1;i<guardStart+13;i+=2) {
        CHECK(logEntries[i].kind==LogEventKind::Enter && logEntries[i+1].kind==LogEventKind::Leave);
        CHECK(logEntries[i].id==logEntries[i+1].id && logEntries[i].parentId==logEntries[guardStart].id);
        CHECK(std::string(logEntries[i].function).find("LogMenuGuard::") == 0);
    }
    CHECK(logEntries[guardStart+13].id==logEntries[guardStart].id);
    CHECK(console==guardConsole && moves==guardMoves && appends==guardAppends && rebuilds==guardRebuilds);
    const unsigned guardChecks=checks-beforeGuardChecks;
    const unsigned beforeScopeChecks=checks;
    const auto scopeStart=logEntries.size();
    CHECK(TestAdditionalScopes());
    CHECK(logEntries[scopeStart].kind==LogEventKind::Enter);
    CHECK(logEntries.back().kind==LogEventKind::Leave && logEntries.back().id==logEntries[scopeStart].id);
    std::map<std::string,unsigned> entered;
    for(size_t i=scopeStart+1;i+1<logEntries.size()-1;i+=2) {
        const auto& enter=logEntries[i]; const auto& exit=logEntries[i+1];
        CHECK(enter.kind==LogEventKind::Enter && exit.kind==LogEventKind::Leave && enter.id==exit.id);
        CHECK(enter.parentId==logEntries[scopeStart].id && exit.parentId==enter.parentId);
        CHECK(std::string(enter.function)==exit.function && exit.durationUs>=0);
        ++entered[enter.function];
    }
    const std::map<std::string,unsigned> expected={
        {"CurlVersionInfo::atLeast",2},{"ReadRemoteChildren::findName",2},
        {"ReadRemoteChildren::findExactEntry",2},{"ParseModeListing::add",2},
        {"VerifyRemoteSelection::nonHiddenName",3},{"BeginCommandMeasurement::eligible",8},
        {"InitLanguages::compareFilename",3}};
    CHECK(entered==expected);
    CHECK(currentLogCall==nullptr);
    CHECK(lastError==42 && errno==EDOM);
    CHECK(console==guardConsole && moves==guardMoves && appends==guardAppends && rebuilds==guardRebuilds);
    std::cout<<"Application lifecycle: "<<lifecycleChecks<<" checks PASS (6 scenarios)\n";
    std::cout<<"Menu guard regression: "<<guardChecks<<" checks PASS\n";
    std::cout<<"Seven additional active trace scopes: "<<checks-beforeScopeChecks<<" checks PASS\n";
    const unsigned beforeSwitchChecks=checks;
    const size_t initialOff=logEntries.size();
    CHECK(SaveDiagnosticSettings(false)&&storedDiagnosticSetting==0);
    int evaluation=0;
    bool functionalResults=true;
    for(int i=0;i<10000;++i) {
        FTP_TRACE();
        FTP_TRACE_VALUE("expensive", ++evaluation);
        { FTP_TRACE_IF(++evaluation); }
        functionalResults=FTP_TRACE_RESULT(++evaluation>0)&&functionalResults;
    }
    CHECK(functionalResults&&evaluation==10000&&logEntries.size()==initialOff&&currentLogCall==nullptr);
    OperationTraceValue("direct",1); outer();
    CHECK(logEntries.size()==initialOff);
    AddLog("normal.message","off");
    CHECK(logEntries.size()==initialOff+1&&logEntries.back().kind==LogEventKind::Message);
    const size_t beforePreparing = logEntries.size();
    focus=nullptr; capture=nullptr; logMenuActive=false; logUserScrolled=false;
    logViewportReady=true; validWindow=true; deferLogRendering=false;
    FlushOperationLog(true);
    const Text prefix = console;
    CHECK(!OperationCommandLogEnabled());
    int detailEvaluations=0;
    FTP_DETAIL_LOG("log.chmod_compare", std::to_string(++detailEvaluations));
    CHECK(detailEvaluations==0 && logEntries.size()==beforePreparing);
    {
        OperationPreparingScope preparing;
        CHECK(console==prefix+"log.preparing|.\r\n");
        tick+=1000; FlushOperationLog(true);
        CHECK(console==prefix+"log.preparing|..\r\n");
        tick+=1000; FlushOperationLog(true);
        CHECK(console==prefix+"log.preparing|...\r\n");
        tick+=1000; FlushOperationLog(true);
        CHECK(console==prefix+"log.preparing|.\r\n" && logEntries.size()==beforePreparing);
        { OperationPreparingScope nested; }
        CHECK(preparingActive);
        focus=hLog; const auto frozen=console; tick+=1000; FlushOperationLog(true);
        CHECK(console==frozen);
        focus=nullptr; FlushOperationLog(true);
        CHECK(console==prefix+"log.preparing|..\r\n");
        AddLog("listing.error","preserved");
        CHECK(console==prefix+"listing.error|preserved\r\nlog.preparing|..\r\n");
        preparing.Finish();
        CHECK(console==prefix+"listing.error|preserved\r\nlog.preparing|...\r\n");
        CHECK(!preparingActive && renderedPreparingChars==0);
    }
    CHECK(logEntries.size()==beforePreparing+2);
    SetOperationDiagnosticsEnabled(true);
    CHECK(OperationCommandLogEnabled());
    { OperationPreparingScope preparing; CHECK(!preparingActive); }
    FTP_DETAIL_LOG("log.chmod_compare", std::to_string(++detailEvaluations));
    CHECK(detailEvaluations==1);
    SetOperationDiagnosticsEnabled(false);
    const auto beforeDisabledExport=created;
    fileExists=false; choose=true; writeOK=true; flushOK=true; closeOK=true; reported=false;
    const auto beforeOffExportRecords=logEntries.size();
    std::string expectedOffExport;
    CHECK(WriteLogSnapshot([&](const std::string& bytes){expectedOffExport+=bytes;return true;}));
    ExportOperationLog(nullptr);
    CHECK(created==beforeDisabledExport+1 && reported && reportOK && fileExists);
    CHECK(fileBytes==expectedOffExport && fileBytes.find("normal.message|off")!=std::string::npos);
    CHECK(logEntries.size()==beforeOffExportRecords && !OperationDiagnosticsEnabled());
    activeDownload=reinterpret_cast<void*>(1);
    ExportOperationLog(nullptr);CHECK(created==beforeDisabledExport+1);
    activeDownload=nullptr;
    settingsWriteOK=false;
    CHECK(!SaveDiagnosticSettings(true)&&!OperationDiagnosticsEnabled()&&storedDiagnosticSetting==0);
    settingsWriteOK=true;
    CHECK(SaveDiagnosticSettings(true)&&storedDiagnosticSetting==1);
    const size_t boundary=logEntries.size();
    {
        FTP_TRACE_NAMED("switch_outer");
        {
            FTP_TRACE_NAMED("switch_inner");
            CHECK(SaveDiagnosticSettings(false)&&storedDiagnosticSetting==0);
            CHECK(currentLogCall==nullptr&&logEntries.size()==boundary+6);
            CHECK(std::string(logEntries[boundary+2].detail)=="diagnostics_scope_truncated");
            CHECK(logEntries[boundary+3].id==logEntries[boundary+1].id);
            CHECK(logEntries[boundary+5].id==logEntries[boundary].id);
            outer(); CHECK(logEntries.size()==boundary+6);
            CHECK(SaveDiagnosticSettings(true)); outer();
            CHECK(logEntries.size()==boundary+12&&logEntries[boundary+6].parentId==0);
        }
    }
    CHECK(logEntries.size()==boundary+12&&currentLogCall==nullptr);
    CHECK(SaveDiagnosticSettings(false));
    startupFailure=0;loopExit=0;startupCalls.clear();
    const auto startOff=logEntries.size();
    CHECK(WinMain(reinterpret_cast<HINSTANCE>(7),nullptr,nullptr,5)==0);
    CHECK(!OperationDiagnosticsEnabled()&&logEntries.size()==startOff&&currentLogCall==nullptr);
    CHECK(startupCalls==std::vector<std::string>({"settings","register","create","show","loop","release"}));
    storedDiagnosticSetting=99; LoadDiagnosticSettings(); CHECK(!OperationDiagnosticsEnabled());
    storedDiagnosticSetting=7; LoadDiagnosticSettings(); CHECK(!OperationDiagnosticsEnabled());
    storedDiagnosticSetting=1; LoadDiagnosticSettings(); CHECK(OperationDiagnosticsEnabled());
    std::cout<<"Diagnostics toggle: "<<checks-beforeSwitchChecks<<" checks PASS (10,000 disabled scopes)\n";
    std::cout<<"Central operation log: "<<loggerChecks<<" checks PASS (60,000 trace records batched)\n";
}
