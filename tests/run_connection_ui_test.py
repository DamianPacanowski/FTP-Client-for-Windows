#!/usr/bin/env python3
"""Exercise actual connection UI scope, busy message gate and pump using Win32 doubles.
Not a native Windows responsiveness or curl integration test.
"""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'ui/Interface.cpp').read_text(encoding='utf-8')
scope=s[s.index('struct ConnectionUiScope;'):s.index('ConnectionUiScope& operator=(const ConnectionUiScope&) = delete;')+len('ConnectionUiScope& operator=(const ConnectionUiScope&) = delete;')]+ '\n};\n'
pump=s[s.index('void PumpDownloadMessages()'):s.index('bool ConfirmDownloadOverwrite(')]
gate=s[s.index('    if (activeConnectionUi)\n    {\n        // Close only'):s.index('    LRESULT captionResult = 0;')]
assert 'ConnectionUiScope connectionUi(hwnd);\n            RunOperation(OperationRequest::Connect, hwnd);' in s
assert s.index('return Theme::ListGrid(')<s.index(gate)
assert s.index(gate)<s.index('    if (Theme::HandleTitleBarMessage(hwnd,message')
assert 'if (activeConnectionUi && activeConnectionUi->BlocksPanelInput(hwnd, msg)) return 0;' in s
curl=(root/'core/CurlModule.cpp').read_text(encoding='utf-8')
assert 'for (;;)\n    {\n        PumpDownloadMessages();' in curl
assert 'WaitForSingleObject(pi.hProcess, 25)' in curl
names='hHost hPort hProtocol hLogin hPassword hProfile hSaveProfile hDeleteProfile hConnect hDisconnect hUpload hDownload hLocalList hRemoteList hLog hTheme hLanguage hDiagnostics'.split()
pre=r'''
#include <cassert>
#include <vector>
#include <deque>
#include <array>
#include <iostream>
using HWND=int;using UINT=unsigned;using WPARAM=unsigned long;
constexpr int TRUE=1,FALSE=0,WM_CLOSE=16,WM_QUIT=18,WM_COMMAND=273,WM_NOTIFY=78,WM_CONTEXTMENU=123,WM_PAINT=15,WM_SIZE=5,WM_SYSCOMMAND=274,WM_TIMER=275,PM_REMOVE=1;
#define FTP_TRACE() ((void)0)
static bool isConnected=false, metal=false;
static int borderRefreshes=0;
namespace Theme { bool IsMetal(){return metal;} void RefreshWindowBorder(HWND){++borderRefreshes;} }
constexpr UINT WM_KEYFIRST=0x100,WM_KEYLAST=0x109,WM_MOUSEFIRST=0x200,WM_MOUSELAST=0x20e,WM_NCMOUSEMOVE=0xa0,WM_NCXBUTTONDBLCLK=0xad;
constexpr UINT WM_LBUTTONDOWN=0x201,WM_LBUTTONDBLCLK=0x203,WM_MOUSEWHEEL=0x20a,WM_KEYDOWN=0x100,WM_NCLBUTTONDOWN=0xa1;

static std::array<bool,32> enabled{};
static int closePosts=0,quitPosts=0,lastQuit=0;
bool IsWindow(HWND h){return h>0&&h<32;}
bool IsWindowEnabled(HWND h){return enabled.at(h);}
bool IsChild(HWND parent,HWND child){return (parent==13&&child==19)||(parent==14&&child==20);}
void EnableWindow(HWND h,int value){enabled.at(h)=value!=0;}
void PostQuitMessage(int code){++quitPosts;lastQuit=code;}
void PostMessage(HWND h,UINT m,int,int){assert(h==30&&m==WM_CLOSE);++closePosts;}
struct MSG {UINT message;WPARAM wParam; HWND hwnd=30;};
struct Progress {HWND dialog=31;bool quit=false;int quitCode=0;};
static Progress* activeDownload=nullptr;
static int updates=0,flushes=0,cancels=0,dialogMessages=0,paints=0,commands=0,other=0;
static std::deque<MSG> queue;
void UpdateDownloadProgress(){++updates;}
void FlushOperationLog(){++flushes;}
void CancelActiveDownload(){++cancels;}
bool PeekMessage(MSG* msg,void*,int,int,int){if(queue.empty())return false;*msg=queue.front();queue.pop_front();return true;}
bool IsDialogMessage(HWND,MSG* msg){++dialogMessages;return msg->message==WM_COMMAND;}
void TranslateMessage(MSG*){}
'''+ '\n'.join(f'constexpr HWND {n}={i};' for i,n in enumerate(names,1))+'\n'
# The production pump passes NULL as an HWND; adapt only the mocked API type.
body=pre+scope+'\nint Gate(UINT message){\n'+gate+'return 1;}\n'+r'''
void DispatchMessage(MSG* msg){if(!Gate(msg->message))return;if(msg->message==WM_PAINT)++paints;else if(msg->message==WM_COMMAND)++commands;else ++other;}
'''+pump+r'''
int main(){unsigned checks=0;auto check=[&](bool v){assert(v);++checks;};
enabled.fill(true);enabled[hDisconnect]=enabled[hUpload]=enabled[hDownload]=false;enabled[hLog]=false;
auto baseline=enabled;
queue.push_back({WM_PAINT,0});PumpDownloadMessages();check(queue.size()==1&&paints==0&&flushes==0);
{
ConnectionUiScope busy(30);check(activeConnectionUi==&busy);check(enabled[30]);for(int i=1;i<=18;++i)check(!enabled[i]);
queue.push_back({WM_COMMAND,0});queue.push_back({WM_NOTIFY,0});queue.push_back({WM_CONTEXTMENU,0});queue.push_back({WM_SIZE,0});queue.push_back({WM_TIMER,0});queue.push_back({WM_SYSCOMMAND,0});
PumpDownloadMessages();check(queue.empty()&&paints==1&&commands==0&&other==3&&updates==0&&dialogMessages==0&&flushes==1);
for(int i=0;i<100;++i){queue.push_back({WM_PAINT,0});}
PumpDownloadMessages();check(queue.size()==36);PumpDownloadMessages();check(queue.empty()&&paints==101);
queue.push_back({WM_CLOSE,0});PumpDownloadMessages();check(busy.closeRequested&&closePosts==0);
}
check(!activeConnectionUi&&enabled==baseline&&closePosts==1);
// Successful ConnectServer enables the connected controls before scope exit.
{
ConnectionUiScope busy(30);isConnected=true;for(int i=1;i<=12;++i)enabled[i]=i==hDisconnect||i==hUpload||i==hDownload;
}
check(!activeConnectionUi);for(int i=1;i<=12;++i)check(enabled[i]==(i==hDisconnect||i==hUpload||i==hDownload));for(int i=13;i<=18;++i)check(enabled[i]==baseline[i]);
{
ConnectionUiScope busy(30);queue.push_back({WM_QUIT,23});PumpDownloadMessages();check(busy.quit&&busy.quitCode==23&&quitPosts==0&&cancels==0);
}
check(quitPosts==1&&lastQuit==23&&!activeConnectionUi);
// Original transfer path: dialog routing, progress updates and cancellation.
Progress transfer;activeDownload=&transfer;queue.push_back({WM_COMMAND,0});queue.push_back({WM_PAINT,0});queue.push_back({WM_QUIT,7});PumpDownloadMessages();check(updates==1&&dialogMessages==2&&paints==102&&commands==0);check(transfer.quit&&transfer.quitCode==7&&cancels==1);activeDownload=nullptr;
check(Gate(WM_COMMAND)==1&&Gate(WM_CLOSE)==1);
// Metal ListViews keep their real enabled state, but their input (including
// header children and non-client mouse messages) is blocked during Connect.
metal=true;isConnected=false;enabled=baseline;enabled[hLog]=true;baseline=enabled;
int p0=paints,o0=other,c0=commands;
{
ConnectionUiScope busy(30);
check(enabled[hLocalList]&&enabled[hRemoteList]&&enabled[hLog]);check(enabled[30]);
for(int i=1;i<=18;++i)if(i!=hLocalList&&i!=hRemoteList&&i!=hLog)check(!enabled[i]);
for(HWND h:{hLocalList,hRemoteList,hLog,19,20}){
    for(UINT m:{WM_LBUTTONDOWN,WM_LBUTTONDBLCLK,WM_MOUSEWHEEL,WM_KEYDOWN,WM_NCLBUTTONDOWN,static_cast<UINT>(WM_CONTEXTMENU)}){
        check(busy.BlocksPanelInput(h,m));queue.push_back({m,0,h});
    }
    check(!busy.BlocksPanelInput(h,WM_PAINT));queue.push_back({WM_PAINT,0,h});
    check(!busy.BlocksPanelInput(h,WM_SIZE));queue.push_back({WM_SIZE,0,h});
}
check(!busy.BlocksPanelInput(30,WM_LBUTTONDOWN));queue.push_back({WM_LBUTTONDOWN,0,30});
queue.push_back({WM_COMMAND,0,30});queue.push_back({WM_CONTEXTMENU,0,30});
PumpDownloadMessages();check(queue.empty()&&paints==p0+5&&other==o0+6&&commands==c0);
}
check(enabled==baseline&&!activeConnectionUi&&borderRefreshes==1);
// Preserve an already-disabled panel; do not enable or recolor it by force.
enabled[hRemoteList]=false;auto disabledBaseline=enabled;
{ConnectionUiScope busy(30);check(enabled[hLocalList]&&!enabled[hRemoteList]);}
check(enabled==disabledBaseline&&borderRefreshes==2);
// After the scope the original panel input is dispatched again.
queue.push_back({WM_LBUTTONDOWN,0,hLocalList});PumpDownloadMessages();check(queue.size()==1);queue.clear();

std::cout<<"Connection UI scope and pump: "<<checks<<" checks PASS\n";
}
'''
# Keep fake APIs faithful to the null HWND accepted by the original call.
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'connection_ui.cpp';exe=Path(d)/'connection_ui';cpp.write_text(body)
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-Wno-error=conversion-null',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
