#pragma once
#include "AppState.h"

Text AppDirectory();
Text SettingsPath();
bool ParseSavedWindowPlacement(const Text& value, SavedWindowPlacement& saved);
bool SaveMainWindowPlacement(HWND hwnd);
bool RestoreMainWindowPlacement(HWND hwnd, bool& maximized);
Text FromBytes(const std::string& input);
std::string ToUtf8(const Text& input);
bool ReadLanguageBytes(const Text& path, std::string& bytes);
bool ParseLanguageBytes(const std::string& bytes, LanguageMap& parsed);
bool ValidateLanguage(const LanguageMap& parsed);
bool ParseVersion(const Text& text, Version& version);
Text LanguageValue(const LanguageMap& lang, const char* key);
bool CompatibleLanguage(const LanguageMap& lang);
std::wstring NormalizeLanguageCode(std::wstring tag);
bool ValidLanguageCode(const std::wstring& tag);
Text LanguageCodeText(const std::wstring& code);
bool SameLanguageCode(const Text& a, const Text& b);
BOOL CALLBACK CollectLanguageResource(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR parameter);
bool ReadBuiltinBytes(const std::wstring& resource, std::string& bytes);
std::wstring WindowsDisplayLanguage();
std::vector<std::wstring> LanguageCandidates(std::wstring tag);
bool BackupLanguage(const Text& path);
bool InstallLanguageBytes(const Text& directory, const Text& path, const std::string& bytes, bool replace);
void PrepareBuiltinLanguages();
bool ReadLanguageFile(const Text& filename, LanguageMap& result, const LanguageMap** borrowed = nullptr);
bool ActivateLanguage(const Text& filename);
const TCHAR* Tr(const char* key);
Text Format(const char* key, std::initializer_list<Text> values);
bool SelectStartupLanguage(const Text& saved, const std::wstring& windowsTag);
bool InitLanguages();
std::basic_string<TCHAR> GetProfilesFilePath();
void RefreshProfileCombo(int selectIndex = -1);
void WriteProfileRecord(std::basic_ostream<TCHAR>& file, const FtpProfile& p);
bool ParseProfileRecord(Text line, FtpProfile& p);
bool SaveProfilesToFile();
void LoadProfilesFromFile();
bool SameProfileEndpoint(const FtpProfile& p, const Text& host, const Text& port,
                         int protocol, const Text& user);
int FindConnectingProfile(const Text& host, const Text& port, int protocol);
bool IsUsableProfileLocalPath(const Text& path);
void RememberConnectedLocalPath();
void ApplySelectedProfile();
void SaveCurrentProfile();
void DeleteSelectedProfile();
Text AnsiToTChar(const std::string& str);
