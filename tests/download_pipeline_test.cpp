#include "DownloadTestAdapter.h"
static unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x " failed\n";std::abort();}}while(0)
static fs::path base;
void reset(){fs::remove_all(base);fs::create_directories(base);currentLocalPath=winpath(base);currentRemotePath="/";remoteTree.clear();remotePayload.clear();modes.clear();logs.clear();listingCalls.clear();listingFailures.clear();sizeQueries.clear();attributeQueries.clear();sizeFailures.clear();selections.clear();transfers=groups=chmodCalls=serial=localWrites=lookupCalls=0;cancelAfter=-1;retryFirst=denyMode=false;overwrite=true;lastProgress=DownloadProgress{};}
void dir(const Text& parent,const Text& name){remoteTree[parent].push_back({name,true,"755",0,true});remoteTree[JoinPath(parent,name,'/')];}
void file(const Text& parent,const Text& name,ByteCount n,const Text& mode="644"){remoteTree[parent].push_back({name,false,mode,n,true});remotePayload[JoinPath(parent,name,'/')]=n;}
bool logged(const Text& key){return std::any_of(logs.begin(),logs.end(),[&](const auto& x){return x.first==key;});}
void noTemps(){for(auto& e:fs::recursive_directory_iterator(base))CHECK(e.path().filename().string().find("ftp-test-")!=0);}
int main(int argc,char** argv){assert(argc==2);base=argv[1];reset();ByteCount total=0;
 for(int d=0;d<5;++d){Text name="dir"+std::to_string(d);dir("/",name);selections.push_back({name,KIND_FOLDER,d});for(int f=0;f<60;++f){ByteCount n=1+d+f;file("/"+name,"f"+std::to_string(f)+".php",n,f%2?"644":"600");total+=n;}}
 dir("/dir0","empty"); file("/dir1",".htaccess",0,"600");RunOperation(OperationRequest::Download,nullptr);
 CHECK(transfers==301&&groups==13);CHECK(lastProgress.saved==301&&lastProgress.failed==0&&lastProgress.skipped==0);CHECK(lastProgress.totalFiles==301&&lastProgress.totalFolders==6);CHECK(lastProgress.rate.committed==total&&lastProgress.rate.finished);CHECK(lastProgress.comparedEntries==307);CHECK(listingCalls.size()==7);for(auto p:listingCalls)CHECK(p.second==1);CHECK(lookupCalls==0);CHECK(modes[winpath(base/"dir0"/"f0.php")]=="600");CHECK(fs::is_directory(base/"dir0"/"empty"));CHECK(fs::exists(base/"dir1"/".htaccess"));CHECK(logged("log.download_payload_total"));noTemps();
 reset();file("/","old.php",20,"600");selections={{"old.php",KIND_FILE,1}};payloadFile(winpath(base/"old.php"),7);modes[winpath(base/"old.php")]="644";remotePayload["/old.php"]=19;RunOperation(OperationRequest::Download,nullptr);CHECK(fs::file_size(base/"old.php")==7);CHECK(modes[winpath(base/"old.php")]=="644");CHECK(lastProgress.saved==0&&lastProgress.failed==1);CHECK(logged("log.download_size_mismatch"));noTemps();
 reset();file("/","retry",20);selections={{"retry",KIND_FILE,1}};retryFirst=true;RunOperation(OperationRequest::Download,nullptr);CHECK(lastProgress.saved==1&&lastProgress.rate.committed==25);CHECK(logged("log.download_payload_partial"));CHECK(!logged("log.download_payload_total"));noTemps();
 reset();dir("/","d");for(int f=0;f<5;++f)file("/d","f"+std::to_string(f),10,"600");selections={{"d",KIND_FOLDER,1}};cancelAfter=2;RunOperation(OperationRequest::Download,nullptr);CHECK(lastProgress.cancelled&&lastProgress.saved==2&&transfers==2);CHECK(fs::file_size(base/"d"/"f0")==10&&fs::file_size(base/"d"/"f1")==10);CHECK(!fs::exists(base/"d"/"f2"));CHECK(logged("log.download_cancelled"));CHECK(!logged("log.download_payload_total"));noTemps();
 reset();dir("/","empty");selections={{"empty",KIND_FOLDER,1}};RunOperation(OperationRequest::Download,nullptr);CHECK(transfers==0&&fs::is_directory(base/"empty"));CHECK(modes[winpath(base/"empty")]=="755");CHECK(lastProgress.failed==0&&lastProgress.totalFolders==1);noTemps();
 reset();file("/","same",1);file("/","SAME",2);selections={{"same",KIND_FILE,1},{"SAME",KIND_FILE,2}};RunOperation(OperationRequest::Download,nullptr);CHECK(localWrites==0&&transfers==0);CHECK(logged("log.operation_scan_failed"));
 reset();file("/","good",10);selections={{"bad",KIND_UNSUPPORTED,1},{"good",KIND_FILE,2}};RunOperation(OperationRequest::Download,nullptr);CHECK(lastProgress.saved==1&&lastProgress.failed==1);CHECK(!logged("log.download_payload_total"));noTemps();
 reset();dir("/","d");file("/d","good",10);selections={{"d",KIND_FOLDER,1}};fs::create_directory(base/"d");payloadFile(winpath(base/"d"/"extra"),3);RunOperation(OperationRequest::Download,nullptr);CHECK(fs::exists(base/"d"/"extra")&&lastProgress.saved==1&&lastProgress.failed==1);CHECK(logged("log.download_tree_mismatch"));noTemps();
 reset();file("/","bad:name",10);selections={{"bad:name",KIND_FILE,1}};RunOperation(OperationRequest::Download,nullptr);CHECK(transfers==0&&localWrites==0);
 reset();file("/","unknown",10);remoteTree["/"][0].bytesKnown=false;selections={{"unknown",KIND_FILE,1}};RunOperation(OperationRequest::Download,nullptr);CHECK(transfers==0&&localWrites==0);
 reset();file("/","old",10,"600");payloadFile(winpath(base/"old"),4);modes[winpath(base/"old")]="644";selections={{"old",KIND_FILE,1}};denyMode=true;RunOperation(OperationRequest::Download,nullptr);CHECK(fs::file_size(base/"old")==4&&modes[winpath(base/"old")]=="644");CHECK(lastProgress.failed==1&&lastProgress.saved==0);noTemps();
 reset();file("/","good",10);listingFailures.insert("/");selections={{"good",KIND_FILE,1}};RunOperation(OperationRequest::Download,nullptr);CHECK(lookupCalls==1&&lastProgress.saved==1);noTemps();
 reset();dir("/","d");file("/d","a",10);selections={{"d",KIND_FOLDER,1}};listingFailures.insert("/d");RunOperation(OperationRequest::Download,nullptr);CHECK(localWrites==0&&transfers==0);CHECK(logged("log.operation_scan_failed"));
 reset();file("/","existing",10);payloadFile(winpath(base/"existing"),4);selections={{"existing",KIND_FILE,1}};overwrite=false;RunOperation(OperationRequest::Download,nullptr);CHECK(transfers==0&&lastProgress.skipped==1);CHECK(fs::file_size(base/"existing")==4);noTemps();
 reset();dir("/","d");file("/d","a",10);selections={{"d",KIND_FOLDER,1}};fs::create_directory(base/"outside");fs::create_directory_symlink(base/"outside",base/"d");RunOperation(OperationRequest::Download,nullptr);CHECK(transfers==0&&fs::is_empty(base/"outside"));
 // Test the production top-level mutation orchestration with deterministic service doubles.
 reset();payloadFile(winpath(base/"a"),17);file("/","a",23);selections={{"a",KIND_FILE,1}};mutationEvents.clear();
 RunOperation(OperationRequest::Upload,nullptr);CHECK(uploadDispatch==1);CHECK((mutationEvents==std::vector<Text>{"uploadSnapshot","upload"}));CHECK(logged("log.operation_summary"));CHECK(lastProgress.totalFiles==1&&lastProgress.rate.total==17);
 mutationEvents.clear();RunOperation(OperationRequest::DeleteLocal,nullptr);CHECK(localDeleteDispatch==1);CHECK((mutationEvents==std::vector<Text>{"dialog.confirm_local_batch","localDelete"}));
 mutationEvents.clear();RunOperation(OperationRequest::DeleteRemote,nullptr);CHECK(remoteDeleteDispatch==1);CHECK(lastProgress.rate.total==23&&lastProgress.rate.sizeKnown);CHECK((mutationEvents==std::vector<Text>{"dialog.confirm_remote_batch","verify","remoteDelete"}));
 mutationEvents.clear();confirmDelete=false;RunOperation(OperationRequest::DeleteLocal,nullptr);RunOperation(OperationRequest::DeleteRemote,nullptr);CHECK(localDeleteDispatch==1&&remoteDeleteDispatch==1);CHECK(mutationEvents.size()==2);confirmDelete=true;
 mutationEvents.clear();selectionOK=false;RunOperation(OperationRequest::DeleteRemote,nullptr);CHECK(remoteDeleteDispatch==1);CHECK(!lastProgress.rate.started);CHECK((mutationEvents==std::vector<Text>{"dialog.confirm_remote_batch","verify"}));selectionOK=true;
 mutationEvents.clear();selections={{"missing",KIND_FOLDER,1}};RunOperation(OperationRequest::Upload,nullptr);RunOperation(OperationRequest::DeleteRemote,nullptr);CHECK(uploadDispatch==1&&remoteDeleteDispatch==1);CHECK((mutationEvents==std::vector<Text>{"dialog.confirm_remote_batch","verify"}));CHECK(!lastProgress.rate.started);selections={{"a",KIND_FILE,1}};
 mutationEvents.clear();isConnected=false;RunOperation(OperationRequest::Upload,nullptr);RunOperation(OperationRequest::DeleteRemote,nullptr);CHECK(mutationEvents.empty());CHECK(uploadDispatch==1&&remoteDeleteDispatch==1);isConnected=true;
 mutationEvents.clear();selections.clear();RunOperation(OperationRequest::Upload,nullptr);RunOperation(OperationRequest::DeleteLocal,nullptr);RunOperation(OperationRequest::DeleteRemote,nullptr);CHECK(mutationEvents.empty());
 mutationEvents.clear();selections={{"a",KIND_FILE,1}};mutationOK=false;logs.clear();RunOperation(OperationRequest::Upload,nullptr);CHECK(logged("log.upload_failed"));CHECK(uploadDispatch==2);logs.clear();RunOperation(OperationRequest::DeleteRemote,nullptr);CHECK(logged("log.remote_delete_failed"));CHECK(remoteDeleteDispatch==2);mutationOK=true;
 // Exercise real scanner and measurement separately; no disk writes or timing in Listing.
 reset();fs::create_directory(base/"nested");payloadFile(winpath(base/"nested"/"a"),7);payloadFile(winpath(base/"b"),11);
 {DownloadSession session(nullptr,OperationKind::Upload);OperationTreePlan tree;
 CHECK(BuildOperationTree(currentLocalPath,{{"nested",true},{"b",false}},false,true,tree));
 CHECK(!session.progress.rate.started&&!session.progress.overallKnown);
 CHECK(tree.roots.size()==2&&tree.children.size()==1);
 CHECK(tree.children.begin()->second.front().bytes==7&&tree.roots[1].bytes==11);
 CHECK(sizeQueries[winpath(base/"b")]==1&&attributeQueries[winpath(base/"b")]==0);CHECK(sizeQueries[winpath(base/"nested"/"a")]==1&&attributeQueries[winpath(base/"nested"/"a")]==0);
 auto totals=MeasureOperationTree(tree,false);CHECK(totals.files==2&&totals.folders==1&&totals.bytes==18&&totals.bytesKnown);
 CHECK(!session.progress.rate.started);InitializeMutationMeasurement(totals,false);CHECK(session.progress.rate.started&&session.progress.rate.total==18);
 CHECK(MatchesOperationPlan(tree,winpath(base/"nested"),{{"a",false}}));CHECK(!MatchesOperationPlan(tree,winpath(base/"nested"),{{"a",false},{"unexpected",false}}));
 OperationTreePlan unchanged=tree;CHECK(!BuildOperationTree(currentLocalPath,{{"missing",true}},false,true,tree));CHECK(tree.roots.size()==unchanged.roots.size()&&tree.children.size()==unchanged.children.size());
 sizeFailures.insert(winpath(base/"b"));CHECK(BuildOperationTree(currentLocalPath,{{"b",false}},false,true,tree));CHECK(!MeasureOperationTree(tree,false).bytesKnown);CHECK(attributeQueries[winpath(base/"b")]==1);
 fs::create_directory_symlink(base/"nested",base/"link");CHECK(!BuildOperationTree(currentLocalPath,{{"link",true}},false,true,tree));CHECK(!BuildOperationTree(currentLocalPath,{{"nested",false}},false,true,tree));
 session.progress.cancelled=true;CHECK(!BuildOperationTree(currentLocalPath,{{"b",false}},false,true,tree));}
 reset();dir("/","d");dir("/d","empty");file("/d","x",123);
 {DownloadSession session(nullptr,OperationKind::Delete);OperationTreePlan tree;CHECK(BuildOperationTree("/",{{"d",true}},true,false,tree));CHECK(listingCalls.size()==2&&listingCalls["/d"]==1&&listingCalls["/d/empty"]==1);CHECK(!session.progress.rate.started);
 auto totals=MeasureOperationTree(tree,true);CHECK(totals.files==1&&totals.folders==2&&totals.bytesKnown);InitializeMutationMeasurement(totals,true);CHECK(session.progress.rate.total==123);}
 {OperationTreePlan tree;tree.roots={{"big",false,"",(std::numeric_limits<ByteCount>::max)(),true},{"extra",false,"",1,true},{"unknown",false}};auto totals=MeasureOperationTree(tree,false);CHECK(totals.files==3&&!totals.bytesKnown);CHECK(!MeasureOperationTree(tree,true).bytesKnown);}
 fs::remove_all(base);routedEvents.clear();
 RunOperation(OperationRequest::Connect,nullptr);RunOperation(OperationRequest::Disconnect,nullptr);
 RunOperation(OperationRequest::CreateLocalFile,nullptr);RunOperation(OperationRequest::CreateLocalFolder,nullptr);RunOperation(OperationRequest::CreateRemoteFolder,nullptr);
 RunOperation(OperationRequest::OpenLocalSelected,nullptr);RunOperation(OperationRequest::OpenLocalItem,nullptr,4);RunOperation(OperationRequest::OpenRemoteItem,nullptr,7);
 RunOperation(OperationRequest::ApplyProfile,nullptr);RunOperation(OperationRequest::SaveProfile,nullptr);RunOperation(OperationRequest::DeleteProfile,nullptr);RunOperation(OperationRequest::ChangeLanguage,nullptr);
 RunOperation(OperationRequest::FinishChmod,nullptr,1);RunOperation(OperationRequest::FinishChmod,nullptr,0);
 CHECK((routedEvents==std::vector<Text>{"connect","disconnect","localFile","localFolder","remoteFolder","openSelected","localItem:4","remoteItem:7","applyProfile","saveProfile","deleteProfile","language","chmod:commit","chmod:cancel"}));
 RunOperation(OperationRequest::ExportLog,nullptr);CHECK(routedEvents.back()=="exportLog");
 auto localBefore=localRefresh,remoteBefore=remoteRefresh;RunOperation(OperationRequest::RefreshLocal,nullptr);RunOperation(OperationRequest::RefreshRemote,nullptr);CHECK(localRefresh==localBefore+1);CHECK(remoteRefresh==remoteBefore+1);
 // The same real Download pipeline in both presentation modes.
 for(bool detailed:{false,true}){
  operationDiagnosticsEnabled=detailed;reset();dir("/","d");file("/d","f",10,"600");selections={{"d",KIND_FOLDER,1}};
  RunOperation(OperationRequest::Download,nullptr);
  auto has=[&](const Text& key,const Text& value){return std::find(logs.begin(),logs.end(),std::make_pair(key,value))!=logs.end();};
  CHECK(lastProgress.saved==1&&lastProgress.failed==0&&lastProgress.rate.committed==10);
  CHECK(has("log.download_ok","/d/f")==detailed);CHECK(has("log.download_ok","/d")==detailed);
  CHECK(has("log.download_ok","d"));CHECK(logged("log.download_phases")==detailed);
  CHECK(logged("log.download_summary")==detailed&&logged("log.download_timing")==detailed&&logged("log.download_payload_total"));
  CHECK(logged("log.operation_summary")==!detailed&&logged("log.operation_timing")==!detailed);
  CHECK(logged("log.download_manifest")==detailed&&logged("log.download_phase")==detailed);
  if (!detailed) {
   // The portable FTP_DETAIL_LOG macro intentionally keeps CHMOD details.
   // Check the coordinator order, excluding those test-only entries.
   std::vector<Text> keys;for(const auto& l:logs) if(l.first!="log.chmod_compare"&&l.first!="log.chmod_synced") keys.push_back(l.first);
   CHECK((keys==std::vector<Text>{"log.downloading","log.preparing","log.download_payload_total","log.download_ok","log.operation_summary","log.operation_timing"}));
  } else {
   CHECK(!logged("log.preparing"));
   CHECK(std::count_if(logs.begin(),logs.end(),[](const auto& l){return l.first=="log.download_phase";})==5);
  }
  reset();file("/","bad",10);selections={{"bad",KIND_FILE,1}};remotePayload["/bad"]=9;
  RunOperation(OperationRequest::Download,nullptr);CHECK(lastProgress.failed==1&&has("log.download_failed","/bad"));
 }
 // Top-level dispatcher: OFF start/preparation/result/summary/timing order.
 for (bool detailed:{false,true}) {
  operationDiagnosticsEnabled=detailed;
  for (auto request:{OperationRequest::Upload,OperationRequest::DeleteRemote}) {
   reset();payloadFile(winpath(base/"a"),17);file("/","a",23);selections={{"a",KIND_FILE,1}};
   RunOperation(request,nullptr);
   auto count=[&](const Text& key){return std::count_if(logs.begin(),logs.end(),[&](const auto& e){return e.first==key;});};
   auto pos=[&](const Text& key){return std::find_if(logs.begin(),logs.end(),[&](const auto& e){return e.first==key;})-logs.begin();};
   const bool upload=request==OperationRequest::Upload;
   Text start=upload?"log.uploading":"log.remote_deleting", result=upload?"log.upload_ok":"log.remote_deleted";
   CHECK(count(start)==(upload||!detailed?1:0));CHECK(count("log.preparing")==(!detailed?1:0));
   CHECK(count(result)==1&&count("log.operation_summary")==1&&count("log.operation_timing")==1);
   if(!detailed) CHECK(pos(start)<pos("log.preparing")&&pos("log.preparing")<pos(result)&&pos(result)<pos("log.operation_summary")&&pos("log.operation_summary")<pos("log.operation_timing"));
  }
 }
 operationDiagnosticsEnabled=true;
 std::cout<<"Download pipeline and operation coordination: "<<checks<<" checks PASS\n";
}
