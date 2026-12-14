#!/usr/bin/env python3
"""Exercise production caption geometry, frame flags and message routing with a Win32 boundary adapter."""
from pathlib import Path
import subprocess, tempfile, os
root=Path(__file__).resolve().parents[1]
s=(root/'ui/Theme.cpp').read_text(); h=(root/'ui/Theme.h').read_text()
# Check the production painting path: button pixels are composed before screen blit.
paint=s[s.index('void PaintMain('):]
buffered=paint[paint.index('if(backdropDC) {'):paint.index('} else {')]
assert buffered.index('PaintCaptionButtons(window,backdropDC') < buffered.index('BitBlt(dc,')
assert 'PaintCaptionButtons(window,dc,' not in buffered
part=s[s.index('constexpr int CaptionHeight'):s.index('void PaintCaptionButtons')]+s[s.index('void RefreshWindowBorder'):s.index('void InvalidateLayout')]
pre=r'''
#include <cassert>
#include <algorithm>
#include <iostream>
#include <cstdint>
using LONG=long;using DWORD=unsigned long;using HRESULT=long;using LPCVOID=const void*;using HMODULE=int;
#define WINAPI
#define _T(x) x
constexpr DWORD LOAD_LIBRARY_SEARCH_SYSTEM32=2048;
using HWND=int;using HMENU=int;using UINT=unsigned;using WPARAM=uintptr_t;using LPARAM=intptr_t;using LRESULT=intptr_t;using LONG_PTR=intptr_t;
struct RECT{long left,top,right,bottom;};struct POINT{long x,y;};struct NCCALCSIZE_PARAMS{RECT rgrc[3];};struct TRACKMOUSEEVENT{unsigned cbSize,dwFlags; HWND hwndTrack;unsigned dwHoverTime;};
constexpr int HTNOWHERE=0,HTCLIENT=1,HTCAPTION=2,HTSYSMENU=3,HTMINBUTTON=8,HTMAXBUTTON=9,HTCLOSE=20,HTTOP=12,HTLEFT=10,HTRIGHT=11,HTTOPLEFT=13,HTTOPRIGHT=14;
constexpr UINT SC_MINIMIZE=0xF020,SC_MAXIMIZE=0xF030,SC_CLOSE=0xF060,SC_RESTORE=0xF120,SC_MOVE=0xF010,SC_SIZE=0xF000,SC_KEYMENU=0xF100;
constexpr UINT WM_NCHITTEST=1,WM_NCMOUSEMOVE=2,WM_NCMOUSELEAVE=3,WM_NCLBUTTONDOWN=4,WM_NCLBUTTONDBLCLK=5,WM_NCRBUTTONUP=6,WM_SYSKEYDOWN=7,WM_SYSCHAR=8,WM_MOUSEMOVE=9,WM_LBUTTONUP=10,WM_NCLBUTTONUP=11,WM_CANCELMODE=12,WM_CAPTURECHANGED=13,WM_SYSCOMMAND=14,WM_NCCALCSIZE=15,WM_NCACTIVATE=16,WM_DWMCOMPOSITIONCHANGED=17;
constexpr unsigned TME_LEAVE=2,TME_NONCLIENT=16,SWP_NOMOVE=1,SWP_NOSIZE=2,SWP_NOZORDER=4,SWP_NOACTIVATE=8,SWP_FRAMECHANGED=16;
constexpr int VK_SPACE=32,GWL_STYLE=-16,MF_BYCOMMAND=0,MF_ENABLED=0,MF_GRAYED=1,TPM_RETURNCMD=256,TPM_RIGHTBUTTON=2,FALSE=0,TRUE=1;
constexpr LONG_PTR WS_CAPTION=0xC00000,WS_THICKFRAME=0x40000,WS_SYSMENU=0x80000,WS_MINIMIZEBOX=0x20000,WS_MAXIMIZEBOX=0x10000;
static const LONG_PTR base=WS_THICKFRAME|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX;
static bool metal=true,zoom=false,iconic=false;static int width=1120,cap=0,nativeHit=HTCLIENT,frameChanges=0,menus=0;static LONG_PTR style=base|WS_CAPTION;static UINT command=0,menuCommand=0;
bool IsMetal(){return metal;}bool IsIconic(HWND){return iconic;}bool IsZoomed(HWND){return zoom;}bool PtInRect(const RECT*r,POINT p){return p.x>=r->left&&p.x<r->right&&p.y>=r->top&&p.y<r->bottom;}
void ScreenToClient(HWND,POINT*){}void ClientToScreen(HWND,POINT*){}void GetClientRect(HWND,RECT*r){*r={0,0,width,700};}static int invalidations=0;static RECT dirty={};
void InvalidateRect(HWND,RECT* r,int erase){assert(!erase);dirty=*r;++invalidations;}
unsigned LOWORD(LPARAM v){return v&65535;}unsigned HIWORD(LPARAM v){return (v>>16)&65535;}
LPARAM pos(int x,int y){return (static_cast<unsigned>(y)&65535)<<16 | (static_cast<unsigned>(x)&65535);}
HMENU GetSystemMenu(HWND,bool reset){if(reset)++menus;return 1;}void EnableMenuItem(HMENU,UINT,UINT){}UINT TrackPopupMenu(HMENU,UINT,long,long,int,HWND,void*){return menuCommand;}
void PostMessage(HWND,UINT msg,WPARAM wp,LPARAM){assert(msg==WM_SYSCOMMAND);command=wp;}
HWND GetCapture(){return cap;}void ReleaseCapture(){cap=0;}void SetCapture(HWND h){cap=h;}void TrackMouseEvent(TRACKMOUSEEVENT*){}
LONG_PTR GetWindowLongPtr(HWND,int){return style;}void SetWindowLongPtr(HWND,int,LONG_PTR s){style=s;}void SetWindowPos(HWND,void*,int,int,int,int,unsigned flags){assert(flags==31);++frameChanges;}
static DWORD borderColor=0;static bool dwmAvailable=true;static int nativeInset=8;
HRESULT SetBorder(HWND,DWORD attr,LPCVOID value,DWORD size){assert(attr==34&&size==sizeof(DWORD));borderColor=*static_cast<const DWORD*>(value);return 0;}
HMODULE LoadLibraryEx(const char*,void*,DWORD){return dwmAvailable?1:0;}
void* GetProcAddress(HMODULE,const char*){return reinterpret_cast<void*>(&SetBorder);}void FreeLibrary(HMODULE){}
static int activationCalls=0;
LRESULT DefWindowProc(HWND,UINT msg,WPARAM wp,LPARAM lp){if(msg==WM_NCACTIVATE){assert(lp==-1);++activationCalls;return 1;}if(msg==WM_NCCALCSIZE){RECT* r=wp?&reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0]:reinterpret_cast<RECT*>(lp);r->top+=nativeInset;r->left+=nativeInset;r->right-=nativeInset;r->bottom-=nativeInset;return 0;}return nativeHit;}
'''
post=r'''
int main(){unsigned n=0;auto check=[&](bool v){assert(v);++n;};LRESULT r=0;
ApplyWindowFrame(1);check(style==base);check(frameChanges==1);check(borderColor==0xFFFFFFFEu);ApplyWindowFrame(1);check(frameChanges==1);
for(int w=990;w<=3840;w+=5){width=w;check(CaptionHit(w,{200,20})==HTCAPTION);check(CaptionHit(w,{20,20})==HTSYSMENU);check(CaptionHit(w,{200,53})==HTCLIENT);check(CaptionHit(w,{w-12-CaptionButtonsWidth-50,25})==HTCLIENT);for(int i=0;i<3;i++){auto b=CaptionButtonRect(w,i);check(b.left>=w-12-CaptionButtonsWidth);check(b.right<=w-12);check(CaptionHit(w,{b.left+1,20})==CaptionCodes[i]);check(HandleTitleBarMessage(1,WM_NCHITTEST,0,pos(b.left+1,20),r)&&r==CaptionCodes[i]);}}
width=1120;
for(WPARAM active:{0,1}){borderColor=0;check(HandleTitleBarMessage(1,WM_NCACTIVATE,active,0,r)&&r==1);check(borderColor==0xFFFFFFFEu);}
check(activationCalls==2);iconic=true;check(!HandleTitleBarMessage(1,WM_NCACTIVATE,1,0,r)&&activationCalls==2);iconic=false;
borderColor=0;check(!HandleTitleBarMessage(1,WM_DWMCOMPOSITIONCHANGED,0,0,r)&&borderColor==0xFFFFFFFEu);
// The smaller graphic does not shrink the original logo hit target.
check(LogoSize==34&&LogoHitSize==37);check(CaptionHit(width,{52,43})==HTSYSMENU);
// Repeated pointer movement within a button must not invalidate anything.
int before=invalidations;check(!HandleTitleBarMessage(1,WM_NCMOUSEMOVE,HTMINBUTTON,0,r));
check(invalidations==before+1);auto area=CaptionButtonsPaintRect(width);
check(dirty.left==area.left&&dirty.top==area.top&&dirty.right==area.right&&dirty.bottom==area.bottom);
check(area.left>width-CaptionButtonsWidth-12&&area.bottom<CaptionHeight);
for(int i=0;i<1000;++i)HandleTitleBarMessage(1,WM_NCMOUSEMOVE,HTMINBUTTON,0,r);
check(invalidations==before+1);HandleTitleBarMessage(1,WM_NCMOUSEMOVE,HTMAXBUTTON,0,r);check(invalidations==before+2);
HandleTitleBarMessage(1,WM_NCMOUSELEAVE,0,0,r);check(invalidations==before+3&&captionHot==HTNOWHERE);
for(int inset:{2,6,8,12,16}){nativeInset=inset;RECT rect={100,100,1240,800};check(HandleTitleBarMessage(1,WM_NCCALCSIZE,0,reinterpret_cast<LPARAM>(&rect),r));check(rect.top==100&&rect.left==100+inset&&rect.right==1240-inset&&rect.bottom==800-inset);check(topResizeInset==std::min(6,inset));NCCALCSIZE_PARAMS nc={};nc.rgrc[0]={100,100,1240,800};check(HandleTitleBarMessage(1,WM_NCCALCSIZE,1,reinterpret_cast<LPARAM>(&nc),r)&&nc.rgrc[0].top==100);check(HandleTitleBarMessage(1,WM_NCHITTEST,0,pos(500,1),r)&&r==HTTOP);check(HandleTitleBarMessage(1,WM_NCHITTEST,0,pos(1,1),r)&&r==HTTOPLEFT);check(HandleTitleBarMessage(1,WM_NCHITTEST,0,pos(width-1,1),r)&&r==HTTOPRIGHT);check(HandleTitleBarMessage(1,WM_NCHITTEST,0,pos(20,8),r)&&r==HTSYSMENU);}
zoom=true;RECT maxRect={0,0,1120,700};check(!HandleTitleBarMessage(1,WM_NCCALCSIZE,0,reinterpret_cast<LPARAM>(&maxRect),r));check(HandleTitleBarMessage(1,WM_NCHITTEST,0,pos(500,1),r)&&r==HTCAPTION);zoom=false;
dwmAvailable=false;ApplyDwmBorder(1,false);check(borderColor==0xFFFFFFFEu);dwmAvailable=true;
nativeHit=HTTOP;check(HandleTitleBarMessage(1,WM_NCHITTEST,0,pos(500,1),r)&&r==HTTOP);nativeHit=HTCLIENT;
for(bool z:{false,true}){zoom=z;for(int i=0;i<3;i++){auto b=CaptionButtonRect(width,i);command=0;check(HandleTitleBarMessage(1,WM_NCLBUTTONDOWN,CaptionCodes[i],pos(b.left+1,20),r)&&cap==1);check(HandleTitleBarMessage(1,WM_LBUTTONUP,0,pos(b.left+1,20),r)&&cap==0);check(command==CaptionCommand(CaptionCodes[i],z));command=0;HandleTitleBarMessage(1,WM_NCLBUTTONDOWN,CaptionCodes[i],0,r);HandleTitleBarMessage(1,WM_LBUTTONUP,0,pos(200,20),r);check(command==0&&cap==0);}}
command=0;HandleTitleBarMessage(1,WM_NCLBUTTONDOWN,HTCLOSE,0,r);HandleTitleBarMessage(1,WM_CANCELMODE,0,0,r);check(cap==0&&captionPressed==HTNOWHERE&&command==0);
zoom=false;check(!HandleTitleBarMessage(1,WM_NCLBUTTONDOWN,HTCAPTION,0,r));check(HandleTitleBarMessage(1,WM_NCLBUTTONDBLCLK,HTCAPTION,0,r)&&command==SC_MAXIMIZE);zoom=true;check(HandleTitleBarMessage(1,WM_NCLBUTTONDBLCLK,HTCAPTION,0,r)&&command==SC_RESTORE);
menuCommand=SC_CLOSE;command=0;check(HandleTitleBarMessage(1,WM_SYSKEYDOWN,VK_SPACE,1L<<29,r)&&command==SC_CLOSE);
metal=false;ApplyWindowFrame(1);check(style==(base|WS_CAPTION)&&frameChanges==2&&menus==1);check(borderColor==0xFFFFFFFFu&&topResizeInset==0);check(!HandleTitleBarMessage(1,WM_NCHITTEST,0,0,r));
std::cout<<"Caption geometry and message routing: "<<n<<" checks PASS\n";}
'''
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'caption.cpp'; exe=Path(d)/'caption_test';cpp.write_text(pre+h[h.index('constexpr int CaptionButtonsWidth'):h.index('void ApplyWindowFrame')]+s[s.index('constexpr int LogoSize'):s.index('constexpr UINT_PTR paintSubclass')]+part+post);subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
