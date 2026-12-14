#include "DownloadTestAdapter.h"
static RateTime fakeClock{};
RateTime RateClock(){return fakeClock;}
void SimulateListingTime(){fakeClock+=std::chrono::milliseconds(200);}
static std::vector<Text> commands;
static bool failDelete=false,failRmd=false,stopAfterBatch=false;
static CurlJob RemoteDeleteJob(const Text& path){return {path,"DELE "+path,0};}
static std::vector<bool> RunCurlJobs(const std::vector<CurlJob>& jobs){
    const bool timed=BeginCommandMeasurement(jobs.front().stage,nullptr,RateClock());
    fakeClock+=std::chrono::milliseconds(100);
    if(timed)EndCommandMeasurement(RateClock());
    for(auto& job:jobs)commands.push_back(job.stage);
    if(stopAfterBatch)activeDownload->cancelled=true;
    return std::vector<bool>(jobs.size(),!failDelete);
}
static bool RemoteCommand(const TCHAR* verb,const Text& path){const bool timed=BeginCommandMeasurement(Text(verb)+path,nullptr,RateClock());fakeClock+=std::chrono::milliseconds(50);if(timed)EndCommandMeasurement(RateClock());commands.push_back(Text(verb)+path);return !failRmd;}
#include "DeleteCoordinatorTest.inc"
static unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "<<#x<<'\n';return 1;}}while(0)
int main(){
    const OperationTreePlan plan{{{"d",true}},{{"/d",{{"file",false,"",100,true},{"sub",true}}},{"/d/sub",{{"inner",false,"",200,true}}}}};
    std::vector<Text> removed;
    std::vector<PanelRow> panel;
    auto reset=[&]{fakeClock=RateTime{};commands.clear();remoteTree=plan.children;logs.clear();listingCalls.clear();listingFailures.clear();failDelete=failRmd=stopAfterBatch=false;removed.clear();panel={{"d"},{"untouched"}};};
    auto run=[&]() -> bool {DownloadSession session(nullptr,OperationKind::Delete);OperationTreePlan initial=plan;
        for(auto& d:initial.children)if(!ReadRemoteChildren(d.first,d.second))return false;
        const auto reads=listingCalls;InitializeMutationMeasurement(MeasureOperationTree(initial,true),true);
        auto results=DeleteRemoteGroup("/",initial.roots,initial,removed);
        UpdateDeletePanelRows("/",removed,panel);
        if(reads!=listingCalls)throw std::runtime_error("Listing after initial read");
        LogMeasuredTransfer(results[0]);return results[0];};
    reset();CHECK(run());CHECK(commands==std::vector<Text>({"DELE /d/file","DELE /d/sub/inner","RMD /d/sub","RMD /d"}));CHECK(lastProgress.saved==4);CHECK(lastProgress.rate.committed==300);CHECK(lastProgress.rate.finished);CHECK(lastProgress.rate.end-lastProgress.rate.start==std::chrono::milliseconds(300));CHECK(fakeClock.time_since_epoch()==std::chrono::milliseconds(700));CHECK(listingCalls["/d"]==1&&listingCalls["/d/sub"]==1);CHECK(FinalSpeed(lastProgress.rate,true).valid);CHECK(std::abs(FinalSpeed(lastProgress.rate,true).value-300000.0/300.0)<1e-8);CHECK(removed.size()==4);CHECK(panel.size()==1&&panel[0].name=="untouched");
    reset();listingFailures.insert("/d/sub");CHECK(!run());CHECK(commands.empty());CHECK(removed.empty());CHECK(panel.size()==2);
    reset();failDelete=true;CHECK(!run());CHECK(commands==std::vector<Text>({"DELE /d/file","DELE /d/sub/inner"}));CHECK(lastProgress.saved==0);CHECK(lastProgress.rate.committed==0);CHECK(removed.empty());CHECK(panel.size()==2);
    reset();stopAfterBatch=true;CHECK(!run());CHECK(commands==std::vector<Text>({"DELE /d/file"}));CHECK(lastProgress.cancelled);CHECK(lastProgress.rate.committed==100);CHECK(removed==std::vector<Text>({"/d/file"}));CHECK(panel.size()==2);
    reset();failRmd=true;CHECK(!run());CHECK(commands==std::vector<Text>({"DELE /d/file","DELE /d/sub/inner","RMD /d/sub"}));CHECK(lastProgress.rate.committed==300);CHECK(removed==std::vector<Text>({"/d/file","/d/sub/inner"}));CHECK(panel.size()==2);
    reset();remoteTree["/d"][0].bytesKnown=false;CHECK(run());CHECK(lastProgress.saved==4);CHECK(!lastProgress.rate.completeCounts);CHECK(!FinalSpeed(lastProgress.rate,true).valid);
    reset();remoteTree["/d"][0].bytes=150;CHECK(run());CHECK(lastProgress.rate.committed==350);CHECK(lastProgress.rate.total==350);CHECK(lastProgress.saved==4);
    reset();remoteTree["/d"][0].bytes=0;remoteTree["/d/sub"][0].bytes=0;CHECK(run());CHECK(lastProgress.rate.committed==0);CHECK(lastProgress.saved==4);CHECK(FinalSpeed(lastProgress.rate,true).valid&&FinalSpeed(lastProgress.rate,true).value==0);
    reset();{ const OperationTreePlan empty{{{"empty",true}},{{"/empty",{}}}}; remoteTree=empty.children;DownloadSession session(nullptr,OperationKind::Delete);InitializeMutationMeasurement(MeasureOperationTree(empty,true),true);CHECK(DeleteRemoteGroup("/",empty.roots,empty,removed)[0]);LogMeasuredTransfer(true);CHECK(session.progress.rate.total==0&&session.progress.rate.committed==0);CHECK(session.progress.saved==1);CHECK(FinalSpeed(session.progress.rate,true).valid&&FinalSpeed(session.progress.rate,true).value==0);CHECK(listingCalls.empty()); }
    // A missing snapshot must not turn a directory into an empty directory.
    reset();{OperationTreePlan incomplete=plan;incomplete.children.erase("/d");DownloadSession session(nullptr,OperationKind::Delete);InitializeMutationMeasurement(MeasureOperationTree(incomplete,true),true);CHECK(!DeleteRemoteGroup("/",incomplete.roots,incomplete,removed)[0]);CHECK(commands.empty());CHECK(listingCalls.empty());}
    // Unlisted external additions are not deleted; a server RMD rejection retains the parent.
    reset();{DownloadSession session(nullptr,OperationKind::Delete);InitializeMutationMeasurement(MeasureOperationTree(plan,true),true);remoteTree["/d"].push_back({"new",false});failRmd=true;CHECK(!DeleteRemoteGroup("/",plan.roots,plan,removed)[0]);CHECK(std::find(commands.begin(),commands.end(),"DELE /d/new")==commands.end());CHECK(listingCalls.empty());}
    // Acknowledged removals of a file and directory must leave other rows intact.
    reset();panel={{"a"},{"b"},{"d"}};RecordDeleteResult(removed,"/a",true);RecordDeleteResult(removed,"/b",false);RecordDeleteResult(removed,"/d/inner",true);UpdateDeletePanelRows("/",removed,panel);CHECK(panel.size()==2&&panel[0].name=="b"&&panel[1].name=="d");
    // Actual Measurement implementation, deterministic timestamps. Time spent
    // in listing, MKD, CHMOD and later confirmation must not move this clock.
    reset();{
        DownloadSession session(nullptr,OperationKind::Upload);
        CHECK(!BeginCommandMeasurement("STOR /f",nullptr,RateClock()));
        BeginTransferMeasurement(300,true);
        const auto origin=session.progress.rate.start;
        auto skip=[&](const Text& stage,const std::vector<Text>* stages=nullptr){
            const bool began=BeginCommandMeasurement(stage,stages,RateClock());
            fakeClock+=std::chrono::milliseconds(200);
            return !began;
        };
        CHECK(skip("LIST /"));CHECK(skip("NLST /"));CHECK(skip("MLSD /"));CHECK(skip("MKD /d"));CHECK(skip("SITE CHMOD 644 /f"));CHECK(skip("RETR /f"));CHECK(skip("DELE /f"));CHECK(skip("RMD /d"));CHECK(skip(""));
        const std::vector<Text> mixed{"STOR /a","LIST /"};
        CHECK(skip("STOR /a",&mixed));CHECK(MeasuredCommandClock()==origin);
        const std::vector<Text> stores{"STOR /a","STOR /b"};
        CHECK(BeginCommandMeasurement("STOR /a",&stores,RateClock()));
        fakeClock+=std::chrono::microseconds(123456);
        CHECK(MeasuredCommandClock()-origin==std::chrono::microseconds(123456));
        CHECK(!BeginCommandMeasurement("STOR /b",nullptr,RateClock()));
        EndCommandMeasurement(RateClock());
        CHECK(skip("LIST /"));CHECK(skip("SITE CHMOD /a"));
        ConfirmedBatch first;first.add(100);RecordConfirmedBatch(first);
        CHECK(session.progress.rate.committed==100);CHECK(session.progress.rate.intervals.size()==1);
        CHECK(session.progress.rate.intervals[0].displayedUs==123456);
        CHECK(BeginCommandMeasurement("STOR /c",nullptr,RateClock()));
        fakeClock+=std::chrono::microseconds(176544);EndCommandMeasurement(RateClock());
        EndCommandMeasurement(RateClock());CHECK(skip("LIST /"));CHECK(skip("SITE CHMOD /c"));
        ConfirmedBatch second;second.add(200);RecordConfirmedBatch(second);
        fakeClock+=std::chrono::seconds(60);LogMeasuredTransfer(true);
        CHECK(session.progress.rate.committed==300);CHECK(session.progress.rate.end-origin==std::chrono::milliseconds(300));
        CHECK(session.progress.rate.intervals.size()==2);CHECK(session.progress.rate.intervals.back().displayedUs==176544);
        CHECK(std::abs(FinalSpeed(session.progress.rate,false).value-0.008)<1e-12);
        CHECK(!BeginCommandMeasurement("STOR /d",nullptr,RateClock()));
    }
    reset();{
        DownloadSession session(nullptr,OperationKind::Download);BeginTransferMeasurement(300,true);
        auto& p=session.progress;const auto origin=p.rate.start;
        p.downloadPhase=DownloadPhase::Listing;CHECK(!BeginCommandMeasurement("LIST /",nullptr,RateClock()));CHECK(!BeginCommandMeasurement("RETR /a",nullptr,RateClock()));
        fakeClock+=std::chrono::seconds(20);p.downloadPhase=DownloadPhase::Transfer;
        CHECK(!BeginCommandMeasurement("STOR /a",nullptr,RateClock()));CHECK(!BeginCommandMeasurement("LIST /",nullptr,RateClock()));
        CHECK(BeginCommandMeasurement("RETR /a",nullptr,RateClock()));fakeClock+=std::chrono::milliseconds(100);RecordReceivedBytes(100);CHECK(p.rate.intervals[0].displayedUs==100000);EndCommandMeasurement(RateClock());
        fakeClock+=std::chrono::seconds(15);CHECK(MeasuredCommandClock()-origin==std::chrono::milliseconds(100));
        const std::vector<Text> jobs{"RETR /b","RETR /c"};CHECK(BeginCommandMeasurement("RETR /b",&jobs,RateClock()));fakeClock+=std::chrono::milliseconds(200);EndCommandMeasurement(RateClock());
        fakeClock+=std::chrono::seconds(3);RecordReceivedBytes(200);LogMeasuredTransfer(true);
        CHECK(p.rate.committed==300);CHECK(p.rate.end-origin==std::chrono::milliseconds(300));CHECK(p.rate.intervals.back().displayedUs==200000);CHECK(std::abs(FinalSpeed(p.rate,false).value-0.008)<1e-12);
        p.downloadPhase=DownloadPhase::Compare;CHECK(!BeginCommandMeasurement("RETR /x",nullptr,RateClock()));
    }
    CHECK(!BeginCommandMeasurement("STOR /a",nullptr,RateClock()));
    for(bool detailed:{false,true}){
        operationDiagnosticsEnabled=detailed;reset();CHECK(run());
        auto count=[&](const Text& key){return std::count_if(logs.begin(),logs.end(),[&](const auto& e){return e.first==key;});};
        CHECK(count("log.remote_deleted")== (detailed?4:0));CHECK(count("log.delete_confirmed_total")==1);
        CHECK(lastProgress.saved==4&&lastProgress.rate.committed==300);
        reset();failDelete=true;CHECK(!run());CHECK(count("log.remote_delete_failed")>=2);
        reset();failRmd=true;CHECK(!run());CHECK(count("log.remote_delete_failed")>=1);
    }
    operationDiagnosticsEnabled=true;
    std::cout<<"Remote delete coordinator and shared STOR/RETR/DELE/RMD clock: "<<checks<<" checks PASS\n";
}
