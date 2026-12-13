#pragma once
#include "../core/AppState.h"

FileKind GetItemKind(HWND list, int index);
void SetListText(HWND list, int row, int column, const TCHAR* text);
HFONT InterfaceFont();
RECT MinimumWindowRect();
void FillLanguageCombo();
void ApplySystemMenu(HWND hwnd);
LRESULT CALLBACK LocalizedEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR);
void LocalizeEdit(HWND edit);
LRESULT CALLBACK InputBoxProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
bool PromptForName(HWND parent, const TCHAR* title, const TCHAR* prompt, TCHAR* outName, size_t maxLen);
INT_PTR CALLBACK ConfirmProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam);
bool Confirm(HWND parent, const char* titleKey, const char* promptKey, const Text& value);
void CancelActiveDownload();
INT_PTR CALLBACK DownloadProgressProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam);
bool OperationStopRequested();
bool DownloadCancelled();
void PumpDownloadMessages();
bool ConfirmDownloadOverwrite(const Text& path);
LRESULT CALLBACK FileListProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR);
bool ChooseLogExportPath(HWND hwnd, Text& path);
void ReportLogExport(HWND hwnd, bool ok);
void CreateControls(HWND hwnd);
void SetupFileColumns(HWND hList);
void ApplyLanguage(HWND hwnd);
void ChangeLanguage(HWND hwnd);
void ResizeControls(HWND hwnd);
void OpenLocalItem(int index);
std::vector<SelectedEntry> SelectedEntries(HWND list);
bool CanOpenLocalSelection(const std::vector<SelectedEntry>& entries);
void OpenLocalSelected();
void CreateLocalFile(HWND hwnd);
void CreateLocalFolder(HWND hwnd);
void OpenRemoteItem(int index);
void CreateRemoteFolder(HWND hwnd);
void RefreshChmodPanel(HWND list, const std::vector<SelectedEntry>& selected, const std::vector<PanelRow>* snapshot = nullptr);
void FinishChmodEdit(bool commit);
LRESULT CALLBACK ChmodEditProc(HWND edit, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR);
void BeginChmodEdit(HWND list, int row);
void UpdateConnectionControls();
void ShowFileContextMenu(HWND owner, HWND list, LPARAM position);
LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

void LoadLocalDirectory();
bool LoadRemoteDirectory(bool allowPassiveFallback = false);

// Window lifecycle, invoked by the application coordinator.
void ShowStartupLanguageError();
bool RegisterMainWindow(HINSTANCE hInstance);
HWND CreateMainWindow(HINSTANCE hInstance);
void ShowMainWindow(HWND hwnd, int nCmdShow);
int RunMainMessageLoop();
void ReleaseInterfaceResources();

bool ConfigureSftpConnection(HWND parent, Text& fingerprint, Text& privateKey);
bool ChooseSftpCurl(HWND parent, Text& executable);
