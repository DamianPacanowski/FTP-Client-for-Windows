#!/usr/bin/env python3
"""Compile actual Windows-independent command builders and run them against a
local SFTP v3 fixture using libssh. No external server or credentials.
Linux integration: requires libssh.so, OpenSSL, C++17 and SFTP-capable curl.
Does not compile WinAPI or test native Windows controls/process launching.
"""
from pathlib import Path
import os, subprocess, tempfile, stat, base64, shlex
from sftp_fixture import Server
root=Path(__file__).resolve().parents[1]
# In Windows the argument list is parsed by the C runtime, not a POSIX shell.
def windows_args(s):
    out=[]; i=0
    while i<len(s):
        while i<len(s) and s[i] in ' \t':i+=1
        if i==len(s):break
        a=''; quoted=False
        while i<len(s) and (quoted or s[i] not in ' \t'):
            if s[i]=='\\':
                j=i
                while i<len(s) and s[i]=='\\':i+=1
                count=i-j
                if i<len(s) and s[i]=='"':
                    a+='\\'*(count//2)
                    if count%2:a+='"'
                    else:quoted=not quoted
                    i+=1
                else:a+='\\'*count
            elif s[i]=='"':quoted=not quoted;i+=1
            else:a+=s[i];i+=1
        assert not quoted, s
        out.append(a)
    return out
sec=(root/'core/Security.cpp').read_text();curl=(root/'core/CurlModule.cpp').read_text();delete=(root/'operations/DeleteModule.cpp').read_text();upload=(root/'operations/UploadModule.cpp').read_text()
pre=r'''
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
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
#define FTP_TRACE_RESULT(v) (v)
#define _T(x) x
#define _tcslen std::strlen
#define _tcscmp std::strcmp
using Text=std::string; using TCHAR=char; using DWORD=unsigned long; using ULONGLONG=unsigned long long;
#include "SftpProtocol.h"
int hHost=0,hPort=1,hLogin=2,hPassword=3,hProtocol=4,proto=2;const int CB_GETCURSEL=0;
Text fields[4],sftpPrivateKey,sftpHostFingerprint;bool forceClassicPassive=false;
void GetWindowText(int id,char* out,int n){std::strncpy(out,fields[id].c_str(),n);out[n-1]=0;}
int SendMessage(int,int,int,int){return proto;}
Text ToUtf8(const Text& s){return s;}
Text FromBytes(const Text& s){return s;}
bool IsSftpSession(){return proto==2;}
bool OperationDiagnosticsEnabled(){return std::getenv("FTP_TEST_DIAGNOSTICS_OFF")==nullptr;}
struct CurlJob{Text args,stage;ULONGLONG watchdogMs=3660000ULL;};
struct DownloadCurlJob{Text options,url,output,tempPath;CurlJob original;};
struct UploadWork{Text local,remote;};
Text BuildCurlAuthAndUrl(const Text&,Text* =nullptr,Text* =nullptr);
bool RunSystemCurl(const Text& args,std::string&,const Text&,bool,ULONGLONG){std::cout<<args;return true;}
'''
timing=curl.split('// BEGIN TRANSFER TIMING DIAGNOSTICS',1)[1].split('// END TRANSFER TIMING DIAGNOSTICS',1)[0];timing=timing[timing.index('namespace {'):]
parts=[pre,timing,sec[sec.index('Text QuoteArg('):sec.index('// ==========================================\n// WCZYTYWANIE')],curl[curl.index('Text BatchSegment('):curl.index('std::vector<int> ParseBatchStatuses(')],curl[curl.index('DownloadCurlJob MakeDownloadCurlJob('):curl.index('namespace {\n// A failed attempt')],curl[curl.index('// BEGIN REMOTE MUTATION JOB'):curl.index('std::vector<bool> ApplyRemoteModes(')],delete[delete.index('CurlJob RemoteDeleteJob('):],r'''
std::vector<bool> RunCurlJobs(const std::vector<CurlJob>& jobs){for(size_t i=0;i<jobs.size();++i){if(i)std::cout<<" --next ";std::cout<<BatchSegment(jobs[i],i);}return std::vector<bool>(jobs.size(),true);}
''',curl[curl.index('std::vector<bool> ApplyRemoteModes('):],upload.split('\n',1)[1].split('std::vector<UploadModeResult> SendUploadModes(',1)[0],r'''
void check(bool v){if(!v)throw std::runtime_error("helper assertion");}
int main(int argc,char** argv){
 curlVersion=ParseCurlVersionInfo("curl 8.14.1 (test)");curlVersionChecked=true;
 if(argc==1){
  Text pin="SHA256:"+Text(43,'A');check(SftpFingerprint(pin)&&pin==Text(43,'A')+"=");
  Text bad=Text(42,'A')+"B=";check(!SftpFingerprint(bad));
  check(CurlAdvertisesSftp("curl 8.14.1\nProtocols: ftp ftps sftp\nFeatures: SSL\n"));
  check(!CurlAdvertisesSftp("curl 8.14.1 sftp\nProtocols: ftp ftps\n"));
  check(SftpMutation("MKD ","/a b")=="mkdir \"/a b\"");
  check(SftpMutation("SITE CHMOD 640 ","/a b")=="chmod 640 \"/a b\"");
  check(SftpMutation("SITE CHMOD 888 ","/a").empty());
  check(SftpMutation("DELE ","/../a").empty()&&SftpMutation("DELE ","/~").empty());
  check(SftpMutation("DELE ","/a\nb").empty()&&SftpMutation("DELE ","/a//b").empty());
  check(SftpMutation("RMD ","/").empty()&&SftpMutation("INVALID ","/a").empty());
  check(SftpListingWireArgs("--request \"LIST -a\" auth") == "auth");
  check(SftpListingWireArgs("--list-only --request \"NLST -a\" auth") == "--list-only auth");
  check(RemoteDeleteJob("/../invalid").args.empty());
  std::cout<<"13 SFTP helper checks PASS\n";return 0;
 }
 if(argc<8)return 2;
 fields[0]="127.0.0.1"; fields[1]=argv[1];fields[2]="test";fields[3]=argv[2];sftpPrivateKey=argv[3];sftpHostFingerprint=argv[4];proto=std::atoi(argv[5]);Text action=argv[6],path=argv[7];
 if(action=="list")std::cout<<SftpListingWireArgs("--request \"LIST -a\" "+BuildCurlAuthAndUrl(path));
 else if(action=="names")std::cout<<SftpListingWireArgs("--list-only --request \"NLST -a\" "+BuildCurlAuthAndUrl(path));
 else if(action=="auth")std::cout<<BuildCurlAuthAndUrl(path);
 else if(action=="mutation"){if(argc<9)return 2;return RemoteCommand(argv[8],path)?0:3;}
 else if(action=="chmodbatch"){std::vector<std::pair<Text,Text>> changes;for(int i=7;i+1<argc;i+=2)changes.emplace_back(argv[i],argv[i+1]);ApplyRemoteModes(changes);}
 else if(action=="delete"){std::cout<<RemoteDeleteJob(path).args;}
 else if(action=="deletebatch"){std::vector<CurlJob> jobs;for(int i=7;i<argc;++i)jobs.push_back(RemoteDeleteJob(argv[i]));RunCurlJobs(jobs);}
 else if(action=="upload"){if(argc<9)return 2;SendUploadBatch({{argv[8],path}},{0});}
 else if(action=="uploadbatch"){if(argc<10||argc%2!=1)return 2;std::vector<UploadWork> work;std::vector<size_t> indexes;for(int i=7;i+1<argc;i+=2){indexes.push_back(work.size());work.push_back({argv[i+1],argv[i]});}SendUploadBatch(work,indexes);}
 else if(action=="download"){if(argc<9)return 2;std::cout<<MakeDownloadCurlJob(path,argv[8]).original.args;}
 else if(action=="downloadbatch"){if(argc<10||argc%2!=1)return 2;auto first=MakeDownloadCurlJob(path,argv[8]);std::cout<<DownloadBatchPrefix(first.options);for(int i=7;i+1<argc;i+=2)std::cout<<DownloadBatchItem(MakeDownloadCurlJob(argv[i],argv[i+1]));}
 else if(action=="listbatch"){if(argc<10)return 2;Text auth=BuildCurlAuthAndUrl(path);CurlJob a{"-o "+QuoteArg(argv[8])+" "+SftpListingWireArgs("--request \"LIST -a\" "+auth),"LIST -a "+path};CurlJob b{"-o "+QuoteArg(argv[9])+" "+SftpListingWireArgs("--list-only --request \"NLST -a\" "+auth),"NLST -a "+path};RunCurlJobs({a,b});}
 else return 2;
}
''']
with tempfile.TemporaryDirectory(prefix='ftp-sftp-test-') as td:
    tmp=Path(td);cpp=tmp/'builders.cpp';exe=tmp/'builders';cpp.write_text('\n'.join(parts))
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-Wno-unused-function','-I',str(root/'core'),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
    curl_exe=os.environ.get('SFTP_CURL','/usr/bin/curl');assert ' sftp ' in subprocess.check_output([curl_exe,'--version'],text=True)+' ', 'SFTP-capable curl required'
    server=Server(td);data=server.root;count=0
    try:
        def args(action,*paths,pin=None,secret='testpass',key='',protocol=2):
            v=subprocess.check_output([str(exe),str(server.port),secret,str(key),pin or server.pin,str(protocol),action,*map(str,paths)],text=True)
            result=windows_args(v);return [os.devnull if a=='NUL' else a for a in result]
        def run(action,*paths,success=True,**kwargs):
            wire=args(action,*paths,**kwargs)
            assert '--ftp-pasv' not in wire and '--ftp-method' not in wire and '--request' not in wire
            assert '--insecure' not in wire and '-k' not in wire
            p=subprocess.run([curl_exe,'-q','-s','-S','--globoff',*wire],capture_output=True,timeout=25)
            assert (p.returncode==0)==success,(action,p.returncode,p.stdout,p.stderr)
            return p
        # FTP/FTPS auth options and schemes remain unchanged.
        for protocol in (0,1):
            a=args('auth','/space file',protocol=protocol);assert '--ftp-pasv' in a and a[-1].startswith('ftp://') and a[-1].endswith('/space%20file');assert ('--ssl-reqd' in a)==(protocol==1)
        (data/'.hidden').write_bytes(b'hidden');(data/'folder name').mkdir();(data/'folder name'/'empty').mkdir();(data/'file.txt').write_bytes(b'old')
        # Password authentication and strict host key pinning.
        assert b'.hidden' in run('list','/').stdout and b'folder name' in run('names','/').stdout
        badpin=base64.b64encode(bytes(32)).decode();before=server.counts['password'];run('list','/',pin=badpin,success=False);assert server.counts['password']==before
        run('list','/',secret='wrong',success=False)
        # Private key, then encrypted PEM and wrong passphrase.
        assert b'file.txt' in run('list','/',secret='',key=server.client).stdout
        encrypted=tmp/'encrypted key.pem';subprocess.run(['openssl','rsa','-in',str(server.client),'-traditional','-aes256','-passout','pass:client test pass','-out',str(encrypted)],capture_output=True,check=True)
        assert b'.hidden' in run('list','/',secret='client test pass',key=encrypted).stdout
        run('list','/',secret='wrong',key=encrypted,success=False)
        print('SFTP: password, plain/encrypted key, invalid password/passphrase and wrong host fingerprint PASS',flush=True)
        # Full and exact-name list batched, with zero FTP-specific switches.
        long=tmp/'list result';names=tmp/'names result';p=run('listbatch','/',long,names)
        assert b'FTPCLIENT_STATUS_0:0' in p.stderr and b'FTPCLIENT_STATUS_1:0' in p.stderr and b'.hidden' in long.read_bytes() and b'.hidden' in names.read_bytes()
        assert run('list','/folder name/empty/').stdout==b'' and run('names','/folder name/empty/').stdout==b''
        run('list','/missing/',success=False)
        print('SFTP: complete/exact listing, hidden files, empty directory, batched statuses PASS',flush=True)
        # Mutations must never open or read a directory after initial listing.
        listed=server.counts[11];read_dirs=server.counts[12]
        run('mutation','/new folder','MKD ');assert (data/'new folder').is_dir()
        src=tmp/'source file';src.write_bytes(bytes(range(256))*1024)
        remote='/new folder/.hidden file';second='/new folder/zażółć.txt';third='/new folder/quote\"apostrophe\'.txt'
        run('uploadbatch',remote,src,second,src);run('upload',third,src)
        assert (data/remote[1:]).read_bytes()==src.read_bytes() and (data/second[1:]).read_bytes()==src.read_bytes() and (data/third[1:]).read_bytes()==src.read_bytes()
        p=run('chmodbatch',remote,'600',second,'640',third,'644')
        assert all(f'FTPCLIENT_STATUS_{i}:0'.encode() in p.stderr for i in range(3)),p.stderr
        assert [stat.S_IMODE((data/v[1:]).stat().st_mode) for v in (remote,second,third)]==[0o600,0o640,0o644]
        p=run('chmodbatch',remote,'600','/missing-mode-target','600',second,'604')
        assert b'FTPCLIENT_STATUS_0:0' in p.stderr and b'FTPCLIENT_STATUS_1:21' in p.stderr and b'FTPCLIENT_STATUS_2:0' in p.stderr,p.stderr
        assert stat.S_IMODE((data/second[1:]).stat().st_mode)==0o604
        print('SFTP grouped CHMOD: individual results, failure isolated, modes verified',flush=True)
        # Overwrite existing content; ensure stored data and mode are preserved.
        src.write_bytes(b'changed\0payload');run('upload',remote,src);assert (data/remote[1:]).read_bytes()==src.read_bytes();assert stat.S_IMODE((data/remote[1:]).stat().st_mode)==0o600
        run('mutation','/new folder','SITE CHMOD 750 ');assert stat.S_IMODE((data/'new folder').stat().st_mode)==0o750
        out1=tmp/'download one';out2=tmp/'download two';p=run('downloadbatch',remote,out1,second,out2);assert out1.read_bytes()==src.read_bytes() and out2.read_bytes()==bytes(range(256))*1024;assert b'FTPCLIENT_STATUS_0:0' in p.stderr and b'FTPCLIENT_STATUS_1:0' in p.stderr
        run('download',third,tmp/'third');assert (tmp/'third').read_bytes()==bytes(range(256))*1024
        run('mutation','/new folder','RMD ',success=False);assert (data/'new folder').is_dir()
        p=run('deletebatch',remote,second,third);assert all(f'FTPCLIENT_STATUS_{i}:0'.encode() in p.stderr for i in range(3));assert not list((data/'new folder').iterdir())
        run('delete',remote,success=False);run('mutation','/new folder','RMD ');assert not (data/'new folder').exists()
        assert server.counts[11]==listed and server.counts[12]==read_dirs,(server.counts,listed,read_dirs)
        print('SFTP: MKD, STOR, overwrite, CHMOD, RETR, DELE, RMD; byte equality, Unicode, spaces, quotes, mutation failures and zero post-mutation READDIR PASS',flush=True)
        assert not server.errors,server.errors
        print('SFTP protocol fixture: all assertions PASS',flush=True)
    finally:server.close()
