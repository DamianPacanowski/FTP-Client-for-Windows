#!/usr/bin/env python3
"""Compile actual scrollbar geometry and message selection with fake Win32 constants.
The GDI+/Win32 painting and native thumb tracking require Windows testing.
"""
from pathlib import Path
import os, re, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'ui/Theme.cpp').read_text(encoding='utf-8')
geometry=s[s.index('struct ScrollParts'):s.index('void ScrollPiece(')]
routing=s[s.index('bool ScrollPaintMessage('):s.index('void ApplyPanelScrollbar(')]
ids=sorted(set(re.findall(r'\b(?:WM|LVM|EM|HT)_[A-Z0-9_]+\b|\bHT[HV]SCROLL\b',routing)))
pre='''#include <algorithm>
#include <cassert>
#include <iostream>
using UINT=unsigned;using WPARAM=unsigned long long;using LPARAM=long long;using LRESULT=long long;using UINT_PTR=unsigned long long;using DWORD_PTR=unsigned long long;using HWND=int;
#define CALLBACK
struct RECT {long left,top,right,bottom;};
static bool metal=true;static int nativeCalls=0,paintCalls=0,removeCalls=0,cleanupCalls=0;static LRESULT nativeResult=17;
bool IsMetal(){return metal;}
LRESULT DefSubclassProc(HWND,UINT,WPARAM,LPARAM){++nativeCalls;return nativeResult;}
void PaintPanelScrollbars(HWND){assert(nativeCalls>paintCalls);++paintCalls;}
void RemovePanelScrollbars(HWND,bool restore){assert(!restore);++cleanupCalls;}
template<class T> void RemoveWindowSubclass(HWND,T,UINT_PTR){++removeCalls;}
'''+ '\n'.join(f'constexpr UINT {name}={i};' for i,name in enumerate(ids,1))+'\n'
post=r'''
int main(){unsigned checks=0;auto check=[&](bool v){assert(v);++checks;};
for(bool v:{false,true})for(int length=1;length<=500;++length)for(int arrow:{0,1,16,30,999}){
    RECT bar=v?RECT{5,7,22,7+length}:RECT{5,7,5+length,24};
    const int b=std::min(arrow,length/2);auto p=ScrollGeometry(bar,v,arrow,-100,length+100,true);
    auto start=[&](RECT r){return v?r.top-bar.top:r.left-bar.left;};
    auto end=[&](RECT r){return v?r.bottom-bar.top:r.right-bar.left;};
    check(start(p.before)==0&&end(p.before)==b);
    check(start(p.after)==length-b&&end(p.after)==length);
    check(p.hasThumb==(length>2*b));
    if(p.hasThumb)check(start(p.thumb)==b&&end(p.thumb)==length-b);
    check(!ScrollGeometry(bar,v,arrow,0,length,false).hasThumb);
    check(!ScrollGeometry(bar,v,arrow,length,0,true).hasThumb);
}
for(bool v:{false,true}){RECT bar=v?RECT{0,0,17,100}:RECT{0,0,100,17};auto p=ScrollGeometry(bar,v,17,24,46,true);check(p.hasThumb);check(v?(p.thumb.top==24&&p.thumb.bottom==46):(p.thumb.left==24&&p.thumb.right==46));}
check(ScrollPaintMessage(WM_VSCROLL,0,false));check(ScrollPaintMessage(WM_NCPAINT,0,true));check(ScrollPaintMessage(WM_MOUSEWHEEL,0,true));
check(ScrollPaintMessage(WM_NCMOUSEMOVE,HTVSCROLL,false));check(!ScrollPaintMessage(WM_NCMOUSEMOVE,0,false));
check(!ScrollPaintMessage(WM_SETREDRAW,0,false));check(ScrollPaintMessage(WM_SETREDRAW,1,true));
check(ScrollPaintMessage(EM_REPLACESEL,0,true));check(!ScrollPaintMessage(EM_REPLACESEL,0,false));
check(ScrollPaintMessage(LVM_SCROLL,0,false));check(!ScrollPaintMessage(LVM_SCROLL,0,true));
check(ScrollbarProc(1,WM_PAINT,0,0,1,0)==17);check(nativeCalls==1&&paintCalls==1);
metal=false;check(ScrollbarProc(1,WM_PAINT,0,0,1,0)==17);check(nativeCalls==2&&paintCalls==1);
metal=true;check(ScrollbarProc(1,WM_NCDESTROY,0,0,1,0)==17);check(nativeCalls==3&&paintCalls==1&&removeCalls==1&&cleanupCalls==1);
std::cout<<"Scrollbar geometry and native forwarding: "<<checks<<" checks PASS\n";
}
'''
assert 'for(HWND h:lists) ApplyPanelScrollbar(h,false);' in s
assert 'ApplyPanelScrollbar(log,true);' in s
assert 'RemovePanelScrollbars(hwnd,true);' in s
assert 'case WM_NCHITTEST:return HTTRANSPARENT;' in s
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'scroll.cpp';exe=Path(d)/'scroll';cpp.write_text(pre+geometry+routing+post,encoding='utf-8')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
