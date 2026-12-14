#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <codecvt>
#include <locale>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include "../ftp_version.h"
using Text=std::string; using TCHAR=char; using DWORD=unsigned long; using LONG_PTR=std::intptr_t; using HANDLE=void*;
#define _T(x) x
#define MAX_PATH 260
#define MAKEINTRESOURCEW(x) (x)
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
constexpr DWORD INVALID_FILE_ATTRIBUTES=0xfffffffful, FILE_ATTRIBUTE_DIRECTORY=16,FILE_ATTRIBUTE_REPARSE_POINT=1024,ERROR_FILE_NOT_FOUND=2,ERROR_PATH_NOT_FOUND=3;
constexpr unsigned CP_UTF8=65001,MB_ERR_INVALID_CHARS=8;
using LanguageMap=std::map<std::string,Text>;
using Version=std::array<unsigned,3>;
struct LanguageFile {Text filename,label,code;};
struct BuiltinLanguage {LanguageMap strings;bool preferBuiltin=false;};
static int _tcsicmp(const char* a,const char* b){while(*a&&*b){int d=std::tolower(static_cast<unsigned char>(*a))-std::tolower(static_cast<unsigned char>(*b));if(d)return d;++a;++b;}return *a-*b;}
#define _tcschr std::strchr
struct LanguageFilenameLess {bool operator()(const Text&a,const Text&b)const{return _tcsicmp(a.c_str(),b.c_str())<0;}};
struct StartupNotice {const char* key;Text filename;};
struct BuiltinLanguageSpec {std::wstring resource;Text filename,code;};
static std::map<Text,LanguageMap,LanguageFilenameLess> startupLanguageCache;
static std::vector<LanguageFile> languageFiles;
static std::map<Text,BuiltinLanguage,LanguageFilenameLess> builtinLanguages;
static LanguageMap activeLanguage;
static const LanguageMap* activeLanguageView=nullptr;
bool ReadLanguageFile(const Text&, LanguageMap&, const LanguageMap** = nullptr);
static Text activeLanguageFile;
static std::map<Text,std::string> disk,resources;
static std::map<Text,DWORD> attributes;
static std::map<std::string,unsigned> calls;
static bool installAllowed=true,backupAllowed=true,dirWritable=true;
static unsigned writes=0,backups=0,checks=0;
static Text savedChoice;static std::wstring windowsTag=L"pl-PL";
#define FTP_TRACE() (++calls[__func__])
#define FTP_TRACE_NAMED(name) (++calls[name])
#define FTP_TRACE_VALUE(label,value) ((void)(value))
#define FTP_TRACE_RESULT(value) (value)
static size_t _tcslen(const char* p){return std::strlen(p);}
static Text AppDirectory(){return "";}
static Text SettingsPath(){return "settings.ini";}
static Text FromBytes(const std::string& bytes){++calls["FromBytes"];return bytes;}
static int MultiByteToWideChar(unsigned,unsigned,const char* p,int n,wchar_t*,int){try{std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv;return static_cast<int>(cv.from_bytes(p,p+n).size());}catch(...){return 0;}}
static bool ReadLanguageBytes(const Text& path,std::string& bytes){++calls["ReadLanguageBytes"];auto it=disk.find(path);if(it==disk.end())return false;bytes=it->second;return true;}
static bool ReadBuiltinBytes(const std::wstring& name,std::string& bytes){++calls["ReadBuiltinBytes"];auto it=resources.find(Text(name.begin(),name.end()));if(it==resources.end())return false;bytes=it->second;return true;}
constexpr DWORD ERROR_FILE_EXISTS=80, ERROR_ALREADY_EXISTS=183;
static DWORD simulatedError=ERROR_FILE_NOT_FOUND;
struct SYSTEMTIME { unsigned wYear=2026,wMonth=12,wDay=13,wHour=11,wMinute=17,wSecond=12,wMilliseconds=345; };
static void GetLocalTime(SYSTEMTIME* now){*now=SYSTEMTIME{};}
static unsigned long GetCurrentProcessId(){return 1234;}
#define FAILED(x) ((x)<0)
static int StringCchPrintf(char* out,size_t len,const char* fmt,...){va_list args;va_start(args,fmt);int n=std::vsnprintf(out,len,fmt,args);va_end(args);return n<0||static_cast<size_t>(n)>=len?-1:0;}
static std::map<Text,Text> backupCopies;
static bool CopyFile(const char* from,const char* to,int failIfExists){++backups;if(!backupAllowed||!disk.count(from)){simulatedError=5;return false;}if(failIfExists&&backupCopies.count(to)){simulatedError=ERROR_FILE_EXISTS;return false;}backupCopies[to]=disk.at(from);return true;}
constexpr int TRUE=1;
static bool InstallLanguageBytes(const Text&,const Text& path,const std::string& bytes,bool){++writes;if(!installAllowed)return false;disk[path]=bytes;return true;}
static void CreateDirectory(const char*,void*){}
static DWORD GetFileAttributes(const char* path){if(Text(path)=="languages")return dirWritable?FILE_ATTRIBUTE_DIRECTORY:INVALID_FILE_ATTRIBUTES;auto it=attributes.find(path);if(it!=attributes.end())return it->second;return disk.count(path)?0:INVALID_FILE_ATTRIBUTES;}
static DWORD GetLastError(){return simulatedError;}
static void* GetModuleHandleW(void*){return nullptr;}
static void CollectLanguageResource(){}
static void EnumResourceNamesW(void*,int,void(*)(),LONG_PTR param){auto& files=*reinterpret_cast<std::vector<BuiltinLanguageSpec>*>(param);for(const auto& item:resources){const Text& code=item.first;files.push_back({std::wstring(code.begin(),code.end()),code+".lang",code});}}
struct WIN32_FIND_DATA{DWORD dwFileAttributes=0;char cFileName[MAX_PATH]={};};
static std::vector<Text> fileNames;static size_t fileIndex;
static void SetFind(WIN32_FIND_DATA* fd){std::strcpy(fd->cFileName,fileNames[fileIndex].c_str());fd->dwFileAttributes=GetFileAttributes(("languages\\"+fileNames[fileIndex]).c_str());}
static HANDLE FindFirstFile(const char*,WIN32_FIND_DATA* fd){fileNames.clear();for(const auto& item:disk){const auto& k=item.first;if(k.rfind("languages\\",0)==0&&k.size()>5&&k.substr(k.size()-5)==".lang")fileNames.push_back(k.substr(10));}fileIndex=0;if(fileNames.empty())return INVALID_HANDLE_VALUE;SetFind(fd);return reinterpret_cast<HANDLE>(1);}
static bool FindNextFile(HANDLE,WIN32_FIND_DATA* fd){if(++fileIndex>=fileNames.size())return false;SetFind(fd);return true;}
static void FindClose(HANDLE){}
static void GetPrivateProfileString(const char*,const char*,const char*,char* out,int,const char*){std::strcpy(out,savedChoice.c_str());}
static std::wstring WindowsDisplayLanguage(){return windowsTag;}
#include "SettingsStartupTest.inc"
static void check(bool b,const char* label){++checks;if(!b){std::cerr<<"FAIL "<<label<<'\n';std::exit(1);}}
static std::string load(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
static std::string replace(std::string s,const std::string& from,const std::string& to){auto pos=s.find(from);assert(pos!=std::string::npos);s.replace(pos,from.size(),to);return s;}
static void reset(){disk.clear();backupCopies.clear();simulatedError=ERROR_FILE_NOT_FOUND;attributes.clear();calls.clear();writes=backups=0;installAllowed=backupAllowed=dirWritable=true;savedChoice.clear();windowsTag=L"pl-PL";activeLanguageView=nullptr;activeLanguage.clear();activeLanguageFile.clear();}
static void standardDisk(){disk["languages\\en.lang"]=resources.at("en");disk["languages\\pl.lang"]=resources.at("pl");}
int main(int argc,char** argv){assert(argc==2);resources["en"]=load(std::filesystem::path(argv[1])/"en.lang");resources["pl"]=load(std::filesystem::path(argv[1])/"pl.lang");
 reset();standardDisk();check(InitLanguages(),"normal startup");check(activeLanguageFile=="pl.lang","Windows fallback pl");check(calls["ParseLanguageBytes"]==2,"exactly two parses");check(calls["ReadLanguageBytes"]==2,"exactly two disk reads");check(calls["ValidateLanguage"]==2,"exactly two validations");check(startupLanguageCache.empty(),"startup cache released");check(writes==0&&backups==0,"unchanged files");check(activeLanguageView==&builtinLanguages.at("pl.lang").strings&&activeLanguage.empty(),"borrowed builtin, no copy");
 reset();standardDisk();savedChoice="EN.LANG";disk["languages\\en.lang"]=replace(resources.at("en"),"language.name=English","language.name=Modified English");check(InitLanguages(),"saved external");check(activeLanguageView->at("language.name")=="Modified English","selected validated disk content");check(activeLanguageFile=="en.lang","case insensitive saved choice");check(calls["ParseLanguageBytes"]==3,"saved no repeated parsing");
 disk["languages\\en.lang"]=replace(resources.at("en"),"language.name=English","language.name=Changed later");LanguageMap manual;check(ReadLanguageFile("en.lang",manual),"manual reread");check(manual.at("language.name")=="Changed later","manual sees newer contents");check(calls["ParseLanguageBytes"]==4,"manual fresh parse");check(ActivateLanguage("en.lang")&&activeLanguageView==&activeLanguage&&activeLanguageView->at("language.name")=="Changed later","manual owned external");disk.erase("languages\\en.lang");check(ActivateLanguage("en.lang")&&activeLanguageView==&builtinLanguages.at("en.lang").strings&&activeLanguage.empty(),"manual fallback borrowed");check(!ActivateLanguage("missing.lang")&&activeLanguageView==&builtinLanguages.at("en.lang").strings,"failed switch preserves active");
 reset();check(InitLanguages(),"missing disk files installed");check(writes==2&&disk.size()==2,"installed both");check(calls["ParseLanguageBytes"]==2&&calls["ReadLanguageBytes"]==0,"no reread installed bytes");
 reset();dirWritable=false;check(InitLanguages(),"read only directory fallback");check(writes==0&&builtinLanguages.at("pl.lang").preferBuiltin,"builtin preferred");check(activeLanguageFile=="pl.lang","fallback active");
 reset();standardDisk();disk["languages\\pl.lang"]=replace(resources.at("pl"),"language.version=1.0.49","language.version=1.0.1");check(InitLanguages(),"older file upgrade");check(writes==1&&backups==1,"backup before upgrade");check(activeLanguageView->at("language.version")=="1.0.49","upgraded active");
 reset();standardDisk();disk["languages\\pl.lang"]=replace(resources.at("pl"),"language.version=1.0.49","language.version=1.0.1");backupAllowed=false;check(InitLanguages(),"backup failed fallback");check(writes==0&&builtinLanguages.at("pl.lang").preferBuiltin,"no replacement without backup");
 reset();standardDisk();disk["languages\\pl.lang"]=replace(resources.at("pl"),"language.schema=1","language.schema=2");check(InitLanguages(),"future schema fallback");check(writes==0&&backups==0&&builtinLanguages.at("pl.lang").preferBuiltin,"future file untouched");
 reset();standardDisk();attributes["languages\\pl.lang"]=FILE_ATTRIBUTE_REPARSE_POINT;check(InitLanguages(),"reparse point fallback");check(calls["ReadLanguageBytes"]==1&&writes==0,"no reparse read or replace");
 reset();standardDisk();disk["languages\\custom.lang"]=replace(resources.at("pl"),"language.name=Polski","language.name=Custom");savedChoice="custom.lang";check(InitLanguages(),"custom language");check(languageFiles.size()==3&&activeLanguageView->at("language.name")=="Custom","custom chosen");check(calls["ParseLanguageBytes"]==3,"custom parsed once");
 reset();standardDisk();disk["languages\\bad.lang"]="language.name=Broken\n";savedChoice="bad.lang";check(InitLanguages(),"invalid custom fallback");check(languageFiles.size()==2&&activeLanguageFile=="pl.lang","invalid excluded");
 reset();standardDisk();windowsTag=L"xx-YY";check(InitLanguages(),"English default");check(activeLanguageFile=="en.lang","English selected");
 reset();standardDisk();disk["languages\\en.lang"]=replace(resources.at("en"),"language.name=English","language.name=ABCDEFG");savedChoice="en.lang";check(InitLanguages(),"same-length changed language");check(activeLanguageView->at("language.name")=="ABCDEFG","byte equality not length");check(calls["ParseLanguageBytes"]==3,"different bytes parsed");
 LanguageMap parsed;check(ParseLanguageBytes("\xEF\xBB\xBF# comment\r\n; comment\nfoo=a\\nb\\rc\\\\d\r\nbar=\nlast=x",parsed),"BOM CRLF escapes no final newline");check(parsed.size()==3&&parsed.at("foo")=="a\nb\rc\\d"&&parsed.at("bar").empty()&&parsed.at("last")=="x","parser values");check(!ParseLanguageBytes("a=x\na=y",parsed),"duplicate rejected");check(!ParseLanguageBytes(std::string("a=x\0z",5),parsed),"NUL rejected");
 activeLanguageView=&activeLanguage;activeLanguage["test"]="{0}-{1}-{0}-{8}-{{0}}";check(Format("test",{"A","B"})=="A-B-A-{8}-{A}","format unchanged placeholders");
 reset();disk["en.lang"]="original";
 for(int i=0;i<1000;++i)backupCopies["en.lang.bak"+(i?"."+std::to_string(i):"")]="old";
 check(BackupLanguage("en.lang")&&backups==1,"one attempt with 1000 legacy backups");
 const Text first="en.lang.bak.20261213-111712-345-1234";
 check(backupCopies.at(first)=="original"&&backupCopies.at("en.lang.bak")=="old","new name and old copy intact");
 disk["en.lang"]="next";check(BackupLanguage("en.lang")&&backups==3,"timestamp collision retries once");
 check(backupCopies.at(first)=="original"&&backupCopies.at(first+".1")=="next","collision never overwrites");
 backupAllowed=false;check(!BackupLanguage("en.lang")&&backups==4,"noncollision error stops immediately");
 backupAllowed=true;Text longPath(245,'a');disk[longPath]="long";check(BackupLanguage(longPath)&&backupCopies.at(longPath+".bak")=="long","legacy fallback for long path");
 std::cout<<"Language startup and validation: "<<checks<<" checks PASS\n";
}
