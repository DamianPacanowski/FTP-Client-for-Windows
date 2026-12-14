#pragma once
#include "../core/AppState.h"

// Rendering only: no control recreation, operation dispatch or FTP state changes.
namespace Theme {
enum class Style { Metal = 0, Native = 1 };
Style Current();
bool IsMetal();
void Initialize();
void Shutdown();
bool Select(Style style);
void InvalidateLayout();
// Caption controls share the existing Metal header; keep the OS resize frame.
constexpr int CaptionButtonsWidth = 132;
void ApplyWindowFrame(HWND window);
void RefreshWindowBorder(HWND window);
bool HandleTitleBarMessage(HWND window, UINT message, WPARAM wp, LPARAM lp, LRESULT& result);
void RefreshControl(HWND control);
void FitListColumns(HWND list, bool force);
LRESULT ListGrid(NMLVCUSTOMDRAW* draw);
void ApplyMain(HWND window, HWND localList, HWND remoteList, HWND log);
void ApplyDialog(HWND window);
void PaintMain(HWND window, HWND localList, HWND remoteList, HWND log, HWND connectionBottom, HWND themeLabel);
HBRUSH ControlColor(UINT message, HDC dc, HWND control);
}
