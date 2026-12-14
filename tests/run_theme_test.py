#!/usr/bin/env python3
"""Compile the actual layout and theme selection with fake Win32 boundaries.
Does not validate Windows/GDI+ rendering or native event dispatch.
"""
from pathlib import Path
import os, subprocess, tempfile, re
root=Path(__file__).resolve().parents[1]
interface=(root/'ui/Interface.cpp').read_text(encoding='utf-8')
source=(root/'ui/Theme.cpp').read_text(encoding='utf-8')
layout=interface[interface.index('void ResizeControls(HWND hwnd)'):interface.index('void OpenLocalItem(int index)')]
select=source[source.index('bool Select(Style style)'):source.index('namespace {\nconstexpr int CaptionHeight')]
assert "RECT version={68,8,210,47}" in source
assert "DrawText(dc,v.c_str(),-1,&version,DT_LEFT|DT_VCENTER|DT_SINGLELINE)" in source
startup=re.search(r'current=GetPrivateProfileInt\([^\n]+;',source).group(0)
names=sorted(set(re.findall(r'move\((h\w+),',layout)))
pre='''#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>
using HWND=int; using Text=std::string;
struct RECT {int left,top,right,bottom;};
struct SIZE {long cx,cy;};
using HDC=int; using HGDIOBJ=int; using TCHAR=char;
constexpr int HGDI_ERROR=-1;
#define _tcslen std::strlen
static int captionWidth=42; static bool measureOK=true;
HDC GetDC(HWND){return 1;}
HGDIOBJ SelectObject(HDC,HGDIOBJ){return 1;}
HGDIOBJ InterfaceFont(){return 1;}
const TCHAR* Tr(const char*){return "Password:";}
bool GetTextExtentPoint32(HDC,const TCHAR*,int,SIZE* extent){extent->cx=captionWidth;return measureOK;}
void ReleaseDC(HWND,HDC){}
constexpr int MIN_CLIENT_WIDTH=990, CHMOD_COLUMN=4, SM_CXVSCROLL=0;
#define FTP_TRACE() ((void)0)
#define FTP_TRACE_NAMED(x) ((void)0)
#define TRUE 1
#define _T(x) x
static RECT client; static std::map<int,RECT> boxes;
constexpr int SW_HIDE=0, SW_SHOWNA=8;
static std::map<int,bool> shown;
void ShowWindow(HWND h,int command){shown[h]=command!=SW_HIDE;}
void GetClientRect(HWND h,RECT* r){if(!h)*r=client;else{auto b=boxes[h];*r={0,0,b.right-b.left,b.bottom-b.top};}}
void MoveWindow(HWND h,int x,int y,int w,int ht,int){boxes[h]={x,y,x+w,y+ht};}
void InvalidateRect(HWND,const void*,int){}
int GetSystemMetrics(int){return 17;}
void ListView_SetColumnWidth(HWND,int,int){}
std::string SettingsPath(){return "settings.ini";}
static bool writable=true;static int saved=-1;
int GetPrivateProfileInt(const char*,const char*,int fallback,const char*){return saved<0?fallback:saved;}
bool WritePrivateProfileString(const char*,const char*,const char* value,const char*){if(!writable)return false;saved=value[0]-'0';return true;}
namespace Theme {constexpr int CaptionButtonsWidth=132;enum class Style{Metal=0,Native=1}; Style current=Style::Metal; int gdipToken=1,darkBrush=1,inputBrush=1;bool IsMetal(){return current==Style::Metal;}void ReleaseBackdrop(){}void InvalidateLayout(){}void FitListColumns(HWND,bool){}\n'''+select+'\nvoid Read(){'+startup+'}\n}\n'+ '\n'.join(f'constexpr HWND {n}={i};' for i,n in enumerate(names,1))+'\n'
# Avoid treating combo dropdown extent as closed-control extent.
post='''int main(){using namespace Theme;unsigned n=0; auto check=[&](bool v){assert(v);++n;};
Read();check(current==Style::Metal);check(Select(Style::Native));check(saved==1);Read();check(current==Style::Native);check(Select(Style::Metal));check(saved==0);Read();check(current==Style::Metal);writable=false;check(!Select(Style::Native));check(current==Style::Metal);writable=true;gdipToken=0;check(!Select(Style::Metal));check(Select(Style::Native));gdipToken=1;
for(auto style:{Style::Metal,Style::Native}){current=style;for(int w:{990,1000,1120,1280,1920,2560,3840})for(int h:{400,480,600,735,1080,2160}){if(style==Style::Metal&&h<480)continue;client={0,0,w,h};boxes.clear();ResizeControls(0);
for(auto control:{hLanguage,hProfile,hProtocol,hTheme}) boxes[control].bottom=boxes[control].top+30;
for(auto [id,b]:boxes){(void)id;check(b.left>=0&&b.top>=0&&b.right<=w&&b.bottom<=h&&b.left<b.right&&b.top<b.bottom);}
std::vector<std::vector<int>> groups={{hHostLabel,hHost,hPortLabel,hPort,hProtocol,hLoginLabel,hLogin,hPasswordLabel,hPassword,hConnect,hDisconnect},{hLocalList,hRemoteList},{hUpload,hDownload}};
if(style==Style::Metal){
    groups.push_back({hConnectionLabel,hProfile,hSaveProfile,hDeleteProfile,hDiagnostics});
    groups.push_back({hTheme,hLanguage});
    check(!shown[hThemeLabel]);
    check(boxes[hThemeLabel].top==16);check(boxes[hTheme].top==10);check(boxes[hLanguage].top==10);
    check(210<=boxes[hTheme].left);check(boxes[hLanguage].right==w-12-CaptionButtonsWidth);
    check(boxes[hDiagnostics].left==w-12-100-16-175);check(boxes[hDiagnostics].top==76);
    check(boxes[hTheme].bottom<=52&&boxes[hLanguage].bottom<=52);
}else{
    groups.push_back({hConnectionLabel,hProfile,hSaveProfile,hDeleteProfile,hThemeLabel,hTheme,hDiagnostics,hLanguage});
    check(shown[hThemeLabel]);
    check(boxes[hTheme].left==w-10-100-10-175-10-112);
    check(boxes[hThemeLabel].top==16);check(boxes[hLanguage].top==10);
}
for(auto row:groups) for(size_t i=1;i<row.size();++i)check(boxes[row[i-1]].right<=boxes[row[i]].left);
check(boxes[hLocalList].bottom<=boxes[hUpload].top);check(boxes[hUpload].bottom<=boxes[hLogLabel].top);check(boxes[hLocalTitle].bottom<=boxes[hLocalList].top);check(boxes[hLogLabel].bottom<=boxes[hLog].top);
}}
// Check the actual layout against the original 80 px label allocation.
for(auto style:{Style::Metal,Style::Native}){current=style;for(int w:{990,1120,1920,3840}){
client={0,0,w,735};measureOK=false;boxes.clear();ResizeControls(0);auto baseline=boxes;
measureOK=true;
for(int width:{42,68,90}){captionWidth=width;boxes.clear();ResizeControls(0);
int shift=style==Style::Metal?80-std::min(80,width+4):0;
for(auto [id,b]:baseline){auto actual=boxes[id];
int dx=id==hLoginLabel||id==hLogin||id==hPasswordLabel?shift:0;
check(actual.left==b.left+dx);check(actual.right==b.right+(id==hPasswordLabel?0:dx));
check(actual.top==b.top&&actual.bottom==b.bottom);
}
}
}}
std::cout<<"Theme settings and layout: "<<n<<" checks PASS\\n";
}'''
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'theme.cpp'; exe=Path(d)/'theme_test';cpp.write_text(pre+layout+post,encoding='utf-8')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-Wno-error=cpp',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
