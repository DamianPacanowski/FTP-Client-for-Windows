#!/usr/bin/env python3
"""Compile actual timing helpers, exercise their marker on local FTP/FTPS."""
from pathlib import Path
import subprocess, tempfile, os, shlex, re
root=Path(__file__).resolve().parents[1]
s=(root/'core/CurlModule.cpp').read_text()
h=s.split('// BEGIN TRANSFER TIMING DIAGNOSTICS',1)[1].split('// END TRANSFER TIMING DIAGNOSTICS',1)[0]; h=h[h.index('namespace {'):]
b=s[s.index('Text BatchSegment('):s.index('std::vector<bool> RunCurlJobs(')]
p=s[s.index('Text DownloadBatchPrefix('):s.index('Text DownloadBatchItem(')]
q=(root/'core/Security.cpp').read_text().split('Text QuoteArg(',1)[1].split('std::basic_string<TCHAR> BuildCurlAuthAndUrl',1)[0]
pre=r'''
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#include <stdexcept>
#define FTP_TRACE() ((void)0)
#define FTP_TRACE_NAMED(name) ((void)0)
#define FTP_TRACE_VALUE(k,v) ((void)(v))
#define _T(x) x
using Text=std::string; using TCHAR=char; using DWORD=unsigned long;
static bool diagnosticsEnabled=true;
static bool OperationDiagnosticsEnabled(){return diagnosticsEnabled;}
struct CurlJob { Text args, stage; };
Text FromBytes(const std::string& s) {return s;}
'''
main=r'''
void check(bool ok) { if (!ok) throw std::runtime_error("timing test failed"); }
int main(int argc,char** argv) {
 curlVersion=ParseCurlVersionInfo("curl 8.10.1 (test)"); curlVersionChecked=true;
 if(argc>1) {
  std::string mode=argv[1];
  if(mode=="marker") {std::cout<<TransferTimingMarker(argv[2],std::string(argv[3])=="1");return 0;}
  if(mode=="batch") {std::cout<<BatchSegment({"ARGS",argv[2]},std::stoul(argv[3]));return 0;}
  if(mode=="download") {std::cout<<DownloadBatchPrefix("OPTIONS");return 0;}
  if(mode=="parse") {std::string raw((std::istreambuf_iterator<char>(std::cin)),{});for(const auto& r:ParseTransferTimings(raw,std::stoul(argv[2]),std::string(argv[3])=="1")){std::cout<<r.state;for(auto n:r.fields)std::cout<<' '<<n;std::cout<<'\n';}return 0;}
  return 2;
 }
 check(curlVersionChecked && curlVersion.patch==1 && curlVersion.atLeast(8,10));
 check(!ParseCurlVersionInfo("curl 8.9.9").atLeast(8,10));
 check(ParseCurlVersionInfo("curl 7.75.0").atLeast(7,75));
 check(!ParseCurlVersionInfo("curl 7.74.9").atLeast(7,75));
 check(!ParseCurlVersionInfo("bad version").known);
 check(TransferTimingKind("LIST /x")==0 && TransferTimingKind("STOR /x")==1 && TransferTimingKind("RETR /x")==2);
 check(TransferTimingMarker("0",false).find("time_posttransfer")==std::string::npos);
 std::string v="FTPCLIENT_TIMING_0:0|0.000001|0.000002|0.000003|0.000004|0.000005|0.000006|0.000007|123|0|1\r\n";
 auto r=ParseTransferTimings(v,2,true);
 check(r[0].state==1 && r[0].postAvailable && r[0].fields[1]==1 && r[0].fields[7]==7 && r[0].fields[8]==123 && r[1].state==0);
 check(ParseTransferTimings(v+v,1,true)[0].state==2);
 check(ParseTransferTimings(v.substr(0,v.size()-2),1,true)[0].state==2);
 check(ParseTransferTimings(v,1,false)[0].state==2);
 auto old=v;old.replace(old.find("0.000006"),8,"NA");check(ParseTransferTimings(old,1,false)[0].state==1 && !ParseTransferTimings(old,1,false)[0].postAvailable);
 check(ParseTransferTimings(v.substr(0,v.find_last_of('|')),1,true)[0].state==2);
 check(ParseTransferTimings(v.substr(0,v.size()-2)+"|\n",1,true)[0].state==2);
 auto huge=v;huge.replace(huge.find("|123|"),5,"|18446744073709551616|");check(ParseTransferTimings(huge,1,true)[0].state==2);
 auto bad=v;bad.replace(bad.find("0.000001"),8,"secret");check(ParseTransferTimings(bad,1,true)[0].state==2);
 std::uint64_t n=0;check(TimingMicroseconds("1.234567",n) && n==1234567);check(!TimingMicroseconds("1.2345678",n));check(!TimingMicroseconds("-1",n));
 check(ParseBatchStatuses("FTPCLIENT_STATUS_0:0\n"+v,1)[0]==0);check(ParseBatchStatuses(v,1)[0]==-1);
 check(BatchSegment({"ARGS","LIST /x"},0).find("FTPCLIENT_TIMING_")==std::string::npos);
 check(BatchSegment({"ARGS","STOR /x"},0).find("FTPCLIENT_TIMING_")!=std::string::npos);
 check(DownloadBatchPrefix("OPTIONS").find("FTPCLIENT_TIMING_%{urlnum}")!=std::string::npos);
 curlVersion=ParseCurlVersionInfo("curl 7.75.0");check(DownloadBatchPrefix("OPTIONS").find("time_posttransfer")==std::string::npos);
 LogCurlTransferDiagnostics(v,"STOR /x",nullptr,true,true,0);
 diagnosticsEnabled=false;
 check(BatchSegment({"ARGS","STOR /x"},0).find("FTPCLIENT_TIMING_")==std::string::npos);
 check(BatchSegment({"ARGS","STOR /x"},0).find("FTPCLIENT_STATUS_0:")!=std::string::npos);
 check(DownloadBatchPrefix("OPTIONS").find("FTPCLIENT_TIMING_")==std::string::npos);
 check(DownloadBatchPrefix("OPTIONS").find("FTPCLIENT_STATUS_%{urlnum}")!=std::string::npos);
 std::cout<<"Timing helper checks passed\n";
}
'''
with tempfile.TemporaryDirectory() as td:
 cpp=Path(td)/'test.cpp';exe=Path(td)/'test';cpp.write_text(pre+h+'\nText QuoteArg('+q+'\n'+b+p+main)
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
 ns={};exec((root/'tests/protocol_smoke.py').read_text().split('for tls in (False,True):',1)[0],ns)
 ver=tuple(map(int,re.match(r'(\d+)\.(\d+)\.(\d+)',subprocess.check_output(['curl','--version'],text=True).split()[1]).groups()));assert ver>=(7,75,0);post=ver>=(8,10,0)
 marker=lambda i:subprocess.check_output([str(exe),'marker',str(i),str(int(post))],text=True)
 for tls in (False,True):
  auth=['--ftp-pasv','--connect-timeout','2','--max-time','10','-u','test:test']+(['--ssl-reqd','-k'] if tls else [])
  data,out,base=ns['data'],ns['out'],ns['base'];local=out/'timing-source';local.write_bytes(bytes(range(256))*4096);folder=data/'timing';folder.mkdir(exist_ok=True)
  def run(args):return subprocess.run(['curl','-q','-s','-S','--globoff']+args,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=30)
  def parse(p,n):return [list(map(int,l.split())) for l in subprocess.check_output([str(exe),'parse',str(n),str(int(post))],input=p.stdout).splitlines()]
  def verify(p,n,up):
   assert p.returncode==0,p.stdout
   rows=parse(p,n);assert len(rows)==n
   for row in rows:assert row[:2]==[1,0] and row[8]>=row[5] and row[8]>0 and row[9 if up else 10]==local.stat().st_size,row
  p=run(['-T',str(local),'-o',os.devnull]+auth+[base+'/timing/single','--write-out',marker(0)]);verify(p,1,True);assert (folder/'single').read_bytes()==local.read_bytes()
  p=run(['-o',str(out/'timing-single')]+auth+[base+'/timing/single','--write-out',marker(0)]);verify(p,1,False);assert (out/'timing-single').read_bytes()==local.read_bytes()
  args=[]
  for i in range(3):
   fmt=shlex.split(subprocess.check_output([str(exe),'batch','STOR /x',str(i)],text=True))[2] if post else f'%{{stderr}}\\nFTPCLIENT_STATUS_{i}:%{{exitcode}}\\n'+marker(i)
   args+=(['--next'] if i else [])+['--globoff','--write-out',fmt,'-T',str(local),'-o',os.devnull]+auth+[base+f'/timing/u{i}']
  p=run(args);verify(p,3,True);assert all(f'FTPCLIENT_STATUS_{i}:0'.encode() in p.stdout.splitlines() for i in range(3));assert all((folder/f'u{i}').read_bytes()==local.read_bytes() for i in range(3))
  fmt=shlex.split(subprocess.check_output([str(exe),'download'],text=True))[-2] if post else '%{stderr}\\nFTPCLIENT_STATUS_%{urlnum}:%{exitcode}\\n'+marker('%{urlnum}')
  prefix=['--fail-early','--ftp-method','singlecwd','--write-out',fmt]+auth
  p=run(prefix+sum((['--url',base+f'/timing/u{i}','-o',str(out/f'timing-down{i}')] for i in range(3)),[]));verify(p,3,False);assert all((out/f'timing-down{i}').read_bytes()==local.read_bytes() for i in range(3))
  p=run(prefix+['--url',base+'/timing/u0','-o',str(out/'timing-good'),'--url',base+'/timing/nonexistent','-o',str(out/'timing-bad'),'--url',base+'/timing/u1','-o',str(out/'timing-unattempted')]);rows=parse(p,3);assert p.returncode!=0 and rows[0][:2]==[1,0] and rows[1][0]==1 and rows[1][1]!=0 and rows[2][0]==0,(rows,p.stdout)
  print(('FTPS' if tls else 'FTP')+': single and grouped STOR/RETR, byte equality, markers, failure and missing records OK',flush=True)
 ns['srv'].shutdown();ns['srv'].server_close();ns['scratch'].cleanup()
