#!/usr/bin/env python3
"""Exercise actual column fitting and refresh guards on a Win32 boundary adapter.
Native drawing and input dispatch still require Windows."""
from pathlib import Path
import subprocess, tempfile, os
root=Path(__file__).resolve().parents[1]
s=(root/'ui/Theme.cpp').read_text(encoding='utf-8')
assert 'GetWindowSubclass(' not in s, 'Avoid named import unsupported by Common Controls v5'
part=s[s.index('DWORD_PTR PaintKind(HWND hwnd)'):s.index('BOOL CALLBACK Attach(')]+s[s.index('void RefreshControl(HWND hwnd)'):s.index('LRESULT ListGrid(')]
pre=r'''
#include <algorithm>
#include <cassert>
#include <iostream>
#include <cstring>
#include <strings.h>
using HWND=int;using DWORD_PTR=unsigned long long;using DWORD=unsigned long;using COLORREF=unsigned long;
#define NULL 0
struct RECT {int left,top,right,bottom;};
static bool metal=true,visible=true,valid=true;
using TCHAR=char;
#define _T(x) x
#define _tcsicmp strcasecmp
#define WC_HEADER "SysHeader32"
#define WC_LISTVIEW "SysListView32"
constexpr int GWL_STYLE=-16,CBS_DROPDOWNLIST=3;
static const char* className="Button";
static int style=3;
int GetClassName(HWND,char* name,int size){std::strncpy(name,className,size-1);name[size-1]=0;return std::strlen(name);}
int GetWindowLongPtr(HWND,int){return style;}
static int viewport=480,changes=0,redraws=0,cols[5]={200,80,80,143,70},headerCount=5;
static bool shrinkOnChange=false;
static constexpr int RDW_INVALIDATE=1,RDW_UPDATENOW=2,RDW_NOERASE=4;
bool IsMetal(){return metal;}
bool IsWindow(HWND h){return valid&&h;}
bool IsWindowVisible(HWND){return visible;}
void RedrawWindow(HWND,const void*,const void*,int flags){assert(flags==7);++redraws;}
void GetClientRect(HWND,RECT* r){*r={0,0,viewport,500};}
HWND ListView_GetHeader(HWND){return 9;}
int Header_GetItemCount(HWND){return headerCount;}
int ListView_GetColumnWidth(HWND,int i){return cols[i];}
void ListView_SetColumnWidth(HWND,int i,int w){cols[i]=w;++changes;if(shrinkOnChange){viewport-=17;shrinkOnChange=false;}}
struct ListColors { HWND window=0; COLORREF background=0,text=0,textBackground=0; DWORD extended=0; int fittedWidth=-1; bool fitting=false; };
ListColors original[2]={{1},{2}};
'''.replace('#define NULL 0','')
post=r'''
int main(){int n=0;auto check=[&](bool v){assert(v);++n;};
for(int w=420;w<=2000;++w){viewport=w;FitListColumns(1,true);check(cols[0]+cols[1]+cols[2]+cols[3]+cols[4]==viewport);check(cols[1]==80&&cols[2]==80&&cols[3]==143&&cols[4]==70);int prev=changes;FitListColumns(1,false);check(changes==prev);}
// Manual column changes are not reset by unrelated repaints.
cols[0]-=5;int prev=changes;FitListColumns(1,false);check(changes==prev);
viewport=480;FitListColumns(1,false);check(cols[0]==107);
viewport=470;shrinkOnChange=true;FitListColumns(1,true);check(viewport==453);check(cols[0]==80);check(original[0].fittedWidth==453);
metal=false;prev=changes;FitListColumns(1,true);check(changes==prev);RefreshControl(1);check(redraws==0);
metal=true;headerCount=4;FitListColumns(1,true);check(changes==prev);headerCount=5;
RefreshControl(1);check(redraws==1);className="ComboBox";RefreshControl(1);check(redraws==2);
style=2;RefreshControl(1);check(redraws==2);style=3;className=WC_LISTVIEW;RefreshControl(1);check(redraws==2);
className=WC_HEADER;RefreshControl(1);check(redraws==3);
className="Button";visible=false;RefreshControl(1);check(redraws==3);visible=true;
className="Edit";RefreshControl(1);check(redraws==3);className="Button";valid=false;RefreshControl(1);check(redraws==3);
valid=true;RefreshControl(0);check(redraws==3);
std::cout<<"Theme column fitting and refresh guards: "<<n<<" checks PASS\n";
}
'''
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'theme_render.cpp';exe=Path(d)/'theme_render';cpp.write_text(pre+part+post,encoding='utf-8')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
