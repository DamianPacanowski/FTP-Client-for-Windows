#!/usr/bin/env python3
"""Compile actual overlay lifecycle/geometry/routing against a Win32 boundary mock.
Native clipping, hit-test dispatch and GDI+ visuals still require Windows.
"""
from pathlib import Path
import os, re, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'ui/Theme.cpp').read_text(encoding='utf-8')
part=s[s.index('bool ReadScrollBar('):s.index('void PaintScrollBar(')]+s[s.index('struct ScrollOverlay {'):s.index('LRESULT CALLBACK ControlProc(')]
ids=sorted(set(re.findall(r'\b(?:WM|LVM|EM)_[A-Z0-9_]+\b',part)))
pre=r'''
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
using UINT=unsigned;using DWORD=unsigned;using LONG=long;using LONG_PTR=std::intptr_t;using WPARAM=std::uintptr_t;using LPARAM=std::intptr_t;using LRESULT=std::intptr_t;using UINT_PTR=std::uintptr_t;using DWORD_PTR=std::uintptr_t;
using TCHAR=char;using HINSTANCE=void*;using HDC=void*;
#define CALLBACK
#define _T(x) x
constexpr int TRUE=1,FALSE=0,HTTRANSPARENT=-1,MA_NOACTIVATE=3,HTVSCROLL=7,HTHSCROLL=6;
constexpr UINT_PTR scrollbarSubclass=0x54484D33;
constexpr DWORD WS_VSCROLL=1,WS_HSCROLL=2,WS_CLIPSIBLINGS=4,WS_CHILD=8,WS_EX_TRANSPARENT=32,WS_EX_LAYERED=64,LWA_ALPHA=2;
constexpr UINT SWP_NOACTIVATE=1,SWP_SHOWWINDOW=2,SWP_NOMOVE=4,SWP_NOSIZE=8,SWP_NOZORDER=16,SWP_FRAMECHANGED=32,RDW_INVALIDATE=1,RDW_FRAME=2;
constexpr int GWL_STYLE=1,GWLP_USERDATA=2,GA_ROOT=1,SW_HIDE=0,OBJID_VSCROLL=1,OBJID_HSCROLL=2;
constexpr DWORD STATE_SYSTEM_INVISIBLE=1,STATE_SYSTEM_OFFSCREEN=2,STATE_SYSTEM_HOTTRACKED=4;
struct RECT{long left,top,right,bottom;};struct POINT{long x,y;};struct SCROLLBARINFO{DWORD cbSize;RECT rcScrollBar;int dxyLineButton,xyThumbTop,xyThumbBottom,reserved;DWORD rgstate[6];};
struct Window;using HWND=Window*;using PROC=LRESULT(*)(HWND,UINT,WPARAM,LPARAM);struct WNDCLASS{PROC lpfnWndProc;HINSTANCE hInstance;const char* lpszClassName;};struct CREATESTRUCT{void* lpCreateParams;};struct PAINTSTRUCT{};
struct Window{HWND parent=nullptr;RECT r{};DWORD style=0,exStyle=0;LONG_PTR data=0;bool visible=true,valid=true;PROC proc=nullptr;SCROLLBARINFO v{},h{};bool hasV=true,hasH=true;};
#define HWND_TOP nullptr
static Window mainWindow;
static bool metal=true,iconic=false,allowCreate=true,allowSubclass=true,allowLayered=true;
static int layered=0,created=0,destroyed=0,invalidated=0,updates=0,painted=0,filled=0,subclassed=0,removed=0,forwarded=0,shown=0;
static PROC registered=nullptr;
static std::vector<Window*> allocated;
static void* inputBrush=reinterpret_cast<void*>(1);
'''+ '\n'.join(f'constexpr UINT {name}={i};' for i,name in enumerate(ids,100)) + r'''
int EqualRect(const RECT*a,const RECT*b){return a->left==b->left&&a->right==b->right&&a->top==b->top&&a->bottom==b->bottom;}
void OffsetRect(RECT*r,long x,long y){r->left+=x;r->right+=x;r->top+=y;r->bottom+=y;}
int MapWindowPoints(HWND,HWND to,POINT* p,int n){for(int i=0;i<n;++i){p[i].x-=to->r.left;p[i].y-=to->r.top;}return 0;}
bool IsMetal(){return metal;}bool IsWindow(HWND w){return w&&w->valid;}bool IsWindowVisible(HWND w){return w->visible;}bool IsIconic(HWND){return iconic;}HWND GetAncestor(HWND,int){return &mainWindow;}HWND GetParent(HWND w){return w->parent;}
int GetWindowRect(HWND w,RECT*r){*r=w->r;return 1;}int GetClientRect(HWND w,RECT*r){*r={0,0,w->r.right-w->r.left,w->r.bottom-w->r.top};return 1;}
LONG_PTR GetWindowLongPtr(HWND w,int i){return i==GWL_STYLE?w->style:w->data;}
LONG_PTR SetWindowLongPtr(HWND w,int i,LONG_PTR v){LONG_PTR old=GetWindowLongPtr(w,i);if(i==GWL_STYLE)w->style=v;else w->data=v;return old;}
int GetScrollBarInfo(HWND w,LONG id,SCROLLBARINFO*i){if(id==OBJID_VSCROLL&&!w->hasV)return 0;if(id==OBJID_HSCROLL&&!w->hasH)return 0;*i=id==OBJID_VSCROLL?w->v:w->h;return 1;}
HINSTANCE GetModuleHandle(const char*){return nullptr;}
int GetClassInfo(HINSTANCE,const char*,WNDCLASS*c){c->lpfnWndProc=registered;return registered!=nullptr;}
int RegisterClass(WNDCLASS*c){registered=c->lpfnWndProc;return 1;}
HWND CreateWindowEx(DWORD ex,const char*,const char*,DWORD style,int x,int y,int width,int height,HWND parent,void*,HINSTANCE,void* data){if(!allowCreate)return nullptr;auto*w=new Window;allocated.push_back(w);w->parent=parent;w->style=style;w->exStyle=ex;w->visible=false;w->proc=registered;w->r={parent->r.left+x,parent->r.top+y,parent->r.left+x+width,parent->r.top+y+height};CREATESTRUCT cs{data};assert(w->proc(w,WM_NCCREATE,0,reinterpret_cast<LPARAM>(&cs))==TRUE);++created;return w;}
int SetLayeredWindowAttributes(HWND w,DWORD key,unsigned char alpha,DWORD flags){assert(w->exStyle&WS_EX_LAYERED);assert(w->exStyle&WS_EX_TRANSPARENT);assert(key==0&&alpha==255&&flags==LWA_ALPHA);++layered;return allowLayered;}
int DestroyWindow(HWND w){assert(w->valid);if(w->proc)w->proc(w,WM_NCDESTROY,0,0);w->valid=false;++destroyed;return 1;}
int ShowWindow(HWND w,int command){assert(command==SW_HIDE);w->visible=false;return 1;}
int SetWindowPos(HWND w,HWND,int x,int y,int width,int height,UINT flags){assert(flags&SWP_NOACTIVATE);if(!(flags&SWP_NOMOVE)){w->r.left=w->parent->r.left+x;w->r.top=w->parent->r.top+y;}if(!(flags&SWP_NOSIZE)){w->r.right=w->r.left+width;w->r.bottom=w->r.top+height;}if(flags&SWP_SHOWWINDOW){w->visible=true;++shown;}return 1;}
int InvalidateRect(HWND,const RECT*,int erase){assert(!erase);++invalidated;return 1;}
int UpdateWindow(HWND w){++updates;assert(w->proc);w->proc(w,WM_PAINT,0,0);return 1;}
HDC BeginPaint(HWND,PAINTSTRUCT*){return reinterpret_cast<HDC>(1);}void EndPaint(HWND,PAINTSTRUCT*){}
int FillRect(HDC,const RECT*,void*){++filled;return 1;}void PaintScrollBar(HDC,const SCROLLBARINFO&i,bool){assert(i.rcScrollBar.left==0&&i.rcScrollBar.top==0&&i.rcScrollBar.right>0&&i.rcScrollBar.bottom>0);++painted;}
LRESULT DefWindowProc(HWND,UINT,WPARAM,LPARAM){return 9;}LRESULT DefSubclassProc(HWND,UINT,WPARAM,LPARAM){++forwarded;return 17;}
template<class T>int SetWindowSubclass(HWND,T,UINT_PTR,DWORD_PTR){++subclassed;return allowSubclass;}
template<class T>int RemoveWindowSubclass(HWND,T,UINT_PTR){++removed;return 1;}
int RedrawWindow(HWND,const void*,const void*,UINT){return 1;}
'''
post=r'''
int main(){int checks=0;auto check=[&](bool v){assert(v);++checks;};
 mainWindow.r={100,200,1100,900};Window local,remote,log,extra;
 auto setup=[&](Window&w,int x,int y,DWORD clip){w.parent=&mainWindow;w.r={x,y,x+400,y+200};w.style=WS_CHILD|WS_VSCROLL|WS_HSCROLL|clip;w.v.rcScrollBar={x+382,y+1,x+399,y+182};w.h.rcScrollBar={x+1,y+182,x+382,y+199};w.v.dxyLineButton=w.h.dxyLineButton=17;w.v.xyThumbTop=25;w.v.xyThumbBottom=80;w.h.xyThumbTop=30;w.h.xyThumbBottom=130;};
 setup(local,110,220,0);setup(remote,550,220,WS_CLIPSIBLINGS);setup(log,110,500,0);setup(extra,110,700,0);
 ApplyPanelScrollbar(&local,false);auto*p=FindPanelScrollbars(&local);check(p&&p->addedClip);check(created==3&&painted==2&&filled==1);check((local.style&WS_CLIPSIBLINGS)!=0);check(p->bars[0].visible&&p->bars[1].visible&&p->bars[2].visible);
 check(EqualRect(&p->bars[0].position,&(const RECT&){392,21,409,202}));
 check(p->bars[0].window->exStyle==(WS_EX_LAYERED|WS_EX_TRANSPARENT));check(layered==3);check((p->bars[0].window->style&(WS_CHILD|WS_CLIPSIBLINGS))==(WS_CHILD|WS_CLIPSIBLINGS));
 for(auto&o:p->bars){check(ScrollOverlayProc(o.window,WM_NCHITTEST,0,0)==HTTRANSPARENT);check(ScrollOverlayProc(o.window,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE);}
 int redraw=invalidated,move=shown;PaintPanelScrollbars(&local);check(invalidated==redraw&&shown==move&&created==3);
 local.v.rgstate[3]|=STATE_SYSTEM_HOTTRACKED;check(ScrollbarProc(&local,WM_NCMOUSEHOVER,0,0,scrollbarSubclass,0)==17);check(forwarded==1&&invalidated==redraw+1&&shown==move);check(p->bars[0].info.rgstate[3]&STATE_SYSTEM_HOTTRACKED);
 local.v.xyThumbTop=40;local.v.xyThumbBottom=95;ScrollbarProc(&local,WM_VSCROLL,0,0,scrollbarSubclass,0);check(p->bars[0].info.xyThumbTop==40&&p->bars[0].info.xyThumbBottom==95);check(invalidated==redraw+2);
 local.hasH=false;PaintPanelScrollbars(&local);check(p->bars[0].visible&&!p->bars[1].visible&&!p->bars[2].visible);check(!p->bars[1].window->visible);
 local.hasH=true;PaintPanelScrollbars(&local);check(p->bars[1].visible&&p->bars[2].visible&&created==3);
 local.v.rgstate[0]=STATE_SYSTEM_INVISIBLE;PaintPanelScrollbars(&local);check(!p->bars[0].visible&&!p->bars[2].visible);local.v.rgstate[0]=0;PaintPanelScrollbars(&local);check(p->bars[0].visible&&p->bars[2].visible);
 iconic=true;PaintPanelScrollbars(&local);for(auto&o:p->bars)check(!o.visible);iconic=false;PaintPanelScrollbars(&local);for(auto&o:p->bars)check(o.visible);
 OffsetRect(&local.r,10,20);OffsetRect(&local.v.rcScrollBar,10,20);OffsetRect(&local.h.rcScrollBar,10,20);PaintPanelScrollbars(&local);check(p->bars[0].position.left==402&&p->bars[0].position.top==41);check(created==3);
 ApplyPanelScrollbar(&remote,false);check(FindPanelScrollbars(&remote)&&!FindPanelScrollbars(&remote)->addedClip);ApplyPanelScrollbar(&log,true);check(FindPanelScrollbars(&log)!=nullptr&&created==9);ApplyPanelScrollbar(&extra,false);check(!FindPanelScrollbars(&extra)&&created==9);
 metal=false;ApplyPanelScrollbar(&local,false);ApplyPanelScrollbar(&remote,false);ApplyPanelScrollbar(&log,true);check(destroyed==9);check(!FindPanelScrollbars(&local)&&!FindPanelScrollbars(&remote)&&!FindPanelScrollbars(&log));check(!(local.style&WS_CLIPSIBLINGS)&&(remote.style&WS_CLIPSIBLINGS)&&!(log.style&WS_CLIPSIBLINGS));
 metal=true;ApplyPanelScrollbar(&local,false);check(created==12);check(ScrollbarProc(&local,WM_NCDESTROY,0,0,scrollbarSubclass,0)==17);check(!FindPanelScrollbars(&local)&&destroyed==12);
 allowSubclass=false;ApplyPanelScrollbar(&log,true);check(!FindPanelScrollbars(&log)&&!(log.style&WS_CLIPSIBLINGS));allowSubclass=true;
 allowCreate=false;ApplyPanelScrollbar(&log,true);check(FindPanelScrollbars(&log)&&!FindPanelScrollbars(&log)->bars[0].window);allowCreate=true;PaintPanelScrollbars(&log);check(FindPanelScrollbars(&log)->bars[0].visible&&created==15);metal=false;ApplyPanelScrollbar(&log,true);check(destroyed==15);
 // A failed compositor initialization must not hide a working native bar.
 metal=true;allowLayered=false;ApplyPanelScrollbar(&log,true);p=FindPanelScrollbars(&log);check(p&&created==18&&destroyed==18);for(auto&o:p->bars)check(!o.window&&!o.visible);
 allowLayered=true;PaintPanelScrollbars(&log);check(created==21);for(auto&o:p->bars)check(o.window&&o.visible&&(o.window->exStyle&WS_EX_LAYERED));
 metal=false;ApplyPanelScrollbar(&log,true);check(destroyed==21);check(!FindPanelScrollbars(&log));
 for(auto*w:allocated)delete w;
 std::cout<<"Scrollbar overlay lifecycle and routing: "<<checks<<" checks PASS\n";
}
'''.replace('check(EqualRect(&p->bars[0].position,&(const RECT&){392,21,409,202}));','const RECT expected{392,21,409,202};check(EqualRect(&p->bars[0].position,&expected));')
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'overlay.cpp';exe=Path(d)/'overlay';cpp.write_text(pre+part+post,encoding='utf-8')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
