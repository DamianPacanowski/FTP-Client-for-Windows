#include "../core/Modules.h"
#include <commdlg.h>
#include "Theme.h"

HWND hProfile, hSaveProfile, hDeleteProfile;

HWND hHost, hPort, hProtocol, hLogin, hPassword;

HWND hLocalList, hRemoteList, hLog;

HWND hConnect, hDisconnect, hUpload, hDownload;

HWND hLogLabel;

HWND hLocalTitle, hRemoteTitle;

HWND hConnectionLabel, hHostLabel, hPortLabel, hLoginLabel, hPasswordLabel;

HWND hLanguage;

namespace {
constexpr UINT DiagnosticsControlId = 0x1F10;
HWND hDiagnostics = NULL;
constexpr UINT ThemeControlId = 0x1F11;
HWND hTheme = NULL, hThemeLabel = NULL;

// Connection is synchronous, but its curl wait pumps the UI queue. Keep the
// main window enabled for paint/move/resize while preventing reentrant commands
// and changes to the inputs that the connection still reads.
struct ConnectionUiScope;
ConnectionUiScope* activeConnectionUi = nullptr;
struct ConnectionUiScope
{
    HWND owner;
    bool wasConnected = isConnected;
    const bool preservePanelAppearance = Theme::IsMetal();
    bool closeRequested = false, quit = false;
    int quitCode = 0;
    struct ControlState { HWND hwnd; bool enabled; bool connectionControl; };
    std::vector<ControlState> controls;

    explicit ConnectionUiScope(HWND window) : owner(window)
    {
        HWND connectionControls[] = {hHost, hPort, hProtocol, hLogin, hPassword,
            hProfile, hSaveProfile, hDeleteProfile, hConnect, hDisconnect, hUpload, hDownload};
        // A disabled native ListView can paint a gray background even in Metal.
        // Keep the Metal panels enabled for rendering; gate their input instead.
        HWND otherControls[] = {preservePanelAppearance ? HWND{} : hLocalList,
            preservePanelAppearance ? HWND{} : hRemoteList,
            preservePanelAppearance ? HWND{} : hLog, hTheme, hLanguage, hDiagnostics};
        for (HWND h : connectionControls) if (h) controls.push_back({h, IsWindowEnabled(h) != FALSE, true});
        for (HWND h : otherControls) if (h) controls.push_back({h, IsWindowEnabled(h) != FALSE, false});
        activeConnectionUi = this;
        for (const auto& c : controls) if (c.enabled) EnableWindow(c.hwnd, FALSE);
    }
    bool BlocksPanelInput(HWND target, UINT message) const
    {
        if (!preservePanelAppearance || !target) return false;
        const bool input = (message >= WM_KEYFIRST && message <= WM_KEYLAST) ||
            (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) ||
            (message >= WM_NCMOUSEMOVE && message <= WM_NCXBUTTONDBLCLK) ||
            message == WM_CONTEXTMENU;
        if (!input) return false;
        return (hLocalList && (target == hLocalList || IsChild(hLocalList, target))) ||
               (hRemoteList && (target == hRemoteList || IsChild(hRemoteList, target))) ||
               (hLog && (target == hLog || IsChild(hLog, target)));
    }
    ~ConnectionUiScope()
    {
        // ConnectServer updates connection controls itself on success. Never
        // restore their old disconnected state over that successful result.
        for (const auto& c : controls)
            if (IsWindow(c.hwnd) && (!c.connectionControl || wasConnected == isConnected))
                EnableWindow(c.hwnd, c.enabled ? TRUE : FALSE);
        activeConnectionUi = nullptr;
        if (preservePanelAppearance && IsWindow(owner)) Theme::RefreshWindowBorder(owner);
        if (quit) PostQuitMessage(quitCode);
        else if (closeRequested && IsWindow(owner)) PostMessage(owner, WM_CLOSE, 0, 0);
    }
    ConnectionUiScope(const ConnectionUiScope&) = delete;
    ConnectionUiScope& operator=(const ConnectionUiScope&) = delete;
};

}

HFONT interfaceFont = NULL;

FileKind GetItemKind(HWND list, int index)
{
    FTP_TRACE();
    LVITEM item = {};
    item.mask = LVIF_PARAM;
    item.iItem = index;
    return ListView_GetItem(list, &item) ? static_cast<FileKind>(item.lParam) : KIND_FILE;
}

void SetListText(HWND list, int row, int column, const TCHAR* text)
{
    FTP_TRACE();
    ListView_SetItemText(list, row, column, const_cast<LPTSTR>(text));
}

TCHAR szClassName[] = _T("FTPClientWindow");

// One owned font for all custom controls, released after the message loop.
HFONT InterfaceFont()
{
    FTP_TRACE();
    if (!interfaceFont)
    {
        HDC dc = GetDC(NULL);
        int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
        if (dc) ReleaseDC(NULL, dc);
        if (dpi <= 0) dpi = 96;
        LOGFONT lf = {};
        lf.lfHeight = -MulDiv(11, dpi, 72);
        lf.lfWeight = FW_NORMAL;
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfQuality = CLEARTYPE_QUALITY;
        StringCchCopy(lf.lfFaceName, LF_FACESIZE, _T("Segoe UI"));
        interfaceFont = CreateFontIndirect(&lf);
    }
    return interfaceFont ? interfaceFont : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
}

RECT MinimumWindowRect()
{
    FTP_TRACE();
    RECT minimum = {0, 0, MIN_CLIENT_WIDTH, Theme::IsMetal() ? 480 : MIN_CLIENT_HEIGHT};
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    if (Theme::IsMetal()) style &= ~static_cast<DWORD>(WS_CAPTION);
    AdjustWindowRectEx(&minimum, style, FALSE, 0);
    return minimum;
}

namespace {
void EnsureThemeWindowHeight(HWND hwnd)
{
    if (!Theme::IsMetal() || IsZoomed(hwnd) || IsIconic(hwnd)) return;
    RECT client={}, outer={};
    GetClientRect(hwnd,&client);
    if (client.bottom >= 480 || !GetWindowRect(hwnd,&outer)) return;
    SetWindowPos(hwnd,NULL,0,0,outer.right-outer.left,outer.bottom-outer.top+480-client.bottom,
                 SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
}
}

void FillLanguageCombo()
{
    FTP_TRACE();
    SendMessage(hLanguage, CB_RESETCONTENT, 0, 0);
    int dropWidth = 100;
    HDC dc = GetDC(hLanguage);
    HGDIOBJ oldFont = dc ? SelectObject(dc, InterfaceFont()) : NULL;
    for (size_t i = 0; i < languageFiles.size(); ++i)
    {
        Text label = CompactLanguageLabel(languageFiles[i]);
        if (dc && oldFont && oldFont != HGDI_ERROR)
        {
            SIZE extent = {};
            if (GetTextExtentPoint32(dc, label.c_str(), static_cast<int>(label.size()), &extent))
                dropWidth = (std::max)(dropWidth, static_cast<int>(extent.cx) + GetSystemMetrics(SM_CXVSCROLL) + 16);
        }
        LRESULT index = SendMessage(hLanguage, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (index >= 0)
        {
            SendMessage(hLanguage, CB_SETITEMDATA, index, static_cast<LPARAM>(i));
            if (languageFiles[i].filename == activeLanguageFile) SendMessage(hLanguage, CB_SETCURSEL, index, 0);
        }
    }
    if (dc)
    {
        if (oldFont && oldFont != HGDI_ERROR) SelectObject(dc, oldFont);
        ReleaseDC(hLanguage, dc);
    }
    SendMessage(hLanguage, CB_SETDROPPEDWIDTH, dropWidth, 0);
}

// ==========================================
// OKIENKO DIALOGOWE DO WPISANIA NAZWY
// ==========================================

void ApplySystemMenu(HWND hwnd)
{
    FTP_TRACE();
    HMENU menu = GetSystemMenu(hwnd, FALSE);
    if (!menu) return;
    struct Item { UINT id; const char* key; };
    const Item items[] = {{SC_RESTORE,"system.restore"},{SC_MOVE,"system.move"},{SC_SIZE,"system.size"},
                          {SC_MINIMIZE,"system.minimize"},{SC_MAXIMIZE,"system.maximize"},{SC_CLOSE,"system.close"}};
    for (const auto& item : items)
    {
        MENUITEMINFO info = {}; info.cbSize = sizeof(info); info.fMask = MIIM_STRING;
        info.dwTypeData = const_cast<LPTSTR>(Tr(item.key));
        SetMenuItemInfo(menu, item.id, FALSE, &info);
    }
    DrawMenuBar(hwnd);
}

LRESULT CALLBACK LocalizedEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    if (hwnd == hLog && activeConnectionUi && activeConnectionUi->BlocksPanelInput(hwnd, msg)) return 0;
    const bool traceMessage = msg == WM_CONTEXTMENU || msg == WM_NCDESTROY;
    FTP_TRACE_IF(traceMessage);
    if (traceMessage) FTP_TRACE_VALUE("message_id", msg);
    if (msg == WM_NCDESTROY) { RemoveWindowSubclass(hwnd, LocalizedEditProc, id); }
    // Ctrl+A is not implemented by every version of the standard EDIT control.
    if (hwnd == hLog && msg == WM_CHAR && wParam == 1)
    {
        SendMessage(hwnd, EM_SETSEL, 0, -1);
        return 0;
    }
    if (msg != WM_CONTEXTMENU)
    {
        const bool viewportInput = hwnd == hLog && (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL ||
            msg == WM_KEYDOWN || msg == WM_LBUTTONUP || msg == WM_NCLBUTTONUP);
        const LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
        if (viewportInput) NoteLogViewportInput();
        return result;
    }
    // TrackPopupMenu runs a nested message loop: a timer may fire while the
    // context menu is open. Keep the console snapshot stable until Copy ends.
    struct LogMenuGuard {
        bool previous;
        explicit LogMenuGuard(bool console) : previous(logMenuActive) { FTP_TRACE_NAMED("LogMenuGuard::LogMenuGuard"); if (console) logMenuActive = true; }
        ~LogMenuGuard() { FTP_TRACE_NAMED("LogMenuGuard::~LogMenuGuard"); logMenuActive = previous; }
    } menuGuard(hwnd == hLog);
    DWORD start = 0, end = 0; SendMessage(hwnd, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    bool editable = !(style & ES_READONLY), password = (style & ES_PASSWORD) != 0, selection = end > start;
    HMENU menu = CreatePopupMenu(); if (!menu) return 0;
    auto add = [&](UINT cmd, const char* key, bool enabled) { FTP_TRACE_NAMED("LocalizedEditProc::add"); AppendMenu(menu, MF_STRING | (enabled ? MF_ENABLED : MF_GRAYED), cmd, Tr(key)); };
    add(1, "edit.undo", editable && SendMessage(hwnd, EM_CANUNDO, 0, 0));
    AppendMenu(menu, MF_SEPARATOR, 0, NULL);
    add(2, "edit.cut", editable && selection && !password);
    add(3, "edit.copy", selection && !password);
    add(4, "edit.paste", editable && (IsClipboardFormatAvailable(CF_UNICODETEXT) || IsClipboardFormatAvailable(CF_TEXT)));
    add(5, "edit.delete", editable && selection);
    AppendMenu(menu, MF_SEPARATOR, 0, NULL);
    add(6, "edit.select_all", GetWindowTextLength(hwnd) > 0);
    if (hwnd == hLog) {
        AppendMenu(menu, MF_SEPARATOR, 0, NULL);
        add(7, "edit.export_log", !activeDownload);
    }
    POINT p = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    if (p.x == -1 && p.y == -1) { p.x = 4; p.y = 4; ClientToScreen(hwnd, &p); }
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd, NULL);
    DestroyMenu(menu);
    switch (cmd)
    {
        case 1: SendMessage(hwnd, EM_UNDO, 0, 0); break;
        case 2: SendMessage(hwnd, WM_CUT, 0, 0); break;
        case 3: SendMessage(hwnd, WM_COPY, 0, 0); break;
        case 4: SendMessage(hwnd, WM_PASTE, 0, 0); break;
        case 5: SendMessage(hwnd, WM_CLEAR, 0, 0); break;
        case 6: SendMessage(hwnd, EM_SETSEL, 0, -1); break;
        case 7: if (hwnd == hLog) RunOperation(OperationRequest::ExportLog, GetParent(hwnd)); break;
    }
    return 0;
}

bool ChooseLogExportPath(HWND hwnd, Text& path)
{
    FTP_TRACE();
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    TCHAR name[MAX_PATH] = {};
    if (FAILED(StringCchPrintf(name, MAX_PATH, _T("FTP-log-%04u%02u%02u-%02u%02u%02u-%03u.txt"),
        static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth), static_cast<unsigned>(now.wDay),
        static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds)))) return FTP_TRACE_RESULT((false));
    OPENFILENAME dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd;
    dialog.lpstrFilter = _T("Text (*.txt)\0*.txt\0\0");
    dialog.lpstrFile = name;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = _T("txt");
    dialog.lpstrTitle = Tr("edit.export_log");
    dialog.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetSaveFileName(&dialog)) {
        const DWORD error = CommDlgExtendedError();
        FTP_TRACE_VALUE("save_dialog_error", error);
        if (error) ReportLogExport(hwnd, false);
        return FTP_TRACE_RESULT((false));
    }
    path = name;
    return FTP_TRACE_RESULT((true));
}

void ReportLogExport(HWND hwnd, bool ok)
{
    FTP_TRACE();
    MessageBox(hwnd, Tr(ok ? "log.export_ok" : "log.export_failed"), Tr("edit.export_log"),
        MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
}

void LocalizeEdit(HWND edit) { FTP_TRACE(); if (edit) { FTP_TRACE_NAMED("LocalizeEdit::SetWindowSubclass"); FTP_TRACE_VALUE("control_id", GetDlgCtrlID(edit)); const BOOL ok = SetWindowSubclass(edit, LocalizedEditProc, 1, 0); FTP_TRACE_VALUE("result", ok != FALSE); } }

LRESULT CALLBACK InputBoxProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    const bool traceMessage = msg == WM_CREATE || msg == WM_COMMAND || msg == WM_CLOSE || msg == WM_DESTROY;
    FTP_TRACE_IF(traceMessage);
    if (traceMessage) FTP_TRACE_VALUE("message_id", msg);
    InputBoxState* state = (InputBoxState*)GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg)
    {
    case WM_CREATE:
    {
        CREATESTRUCT* cs = (CREATESTRUCT*)lParam;
        state = (InputBoxState*)cs->lpCreateParams;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)state);

        HFONT font = InterfaceFont();

        HWND hLbl = CreateWindow(_T("STATIC"), state->prompt,
            WS_CHILD | WS_VISIBLE | SS_NOPREFIX, 15, 12, 420, 36, hwnd, NULL, NULL, NULL);
        SendMessage(hLbl, WM_SETFONT, (WPARAM)font, TRUE);

        HWND hEdit = CreateWindow(_T("EDIT"), state->result,
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            15, 52, 420, 24, hwnd, (HMENU)10, NULL, NULL);
        SendMessage(hEdit, WM_SETFONT, (WPARAM)font, TRUE);
        LocalizeEdit(hEdit);
        ApplySystemMenu(hwnd);

        HWND hOk = CreateWindow(_T("BUTTON"), Tr("ui.ok"),
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            235, 88, 95, 26, hwnd, (HMENU)IDOK, NULL, NULL);
        SendMessage(hOk, WM_SETFONT, (WPARAM)font, TRUE);

        HWND hCancel = CreateWindow(_T("BUTTON"), Tr("ui.cancel"),
            WS_CHILD | WS_VISIBLE,
            340, 88, 95, 26, hwnd, (HMENU)IDCANCEL, NULL, NULL);
        SendMessage(hCancel, WM_SETFONT, (WPARAM)font, TRUE);

        Theme::ApplyDialog(hwnd);
        SetFocus(hEdit);
        SendMessage(hEdit, EM_SETSEL, 0, -1);
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK && state)
        {
            GetDlgItemText(hwnd, 10, state->result, MAX_PATH);
            state->accepted = true;
            DestroyWindow(hwnd);
        }
        else if (LOWORD(wParam) == IDCANCEL)
        {
            DestroyWindow(hwnd);
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        break;
    default:
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

bool PromptForName(HWND parent, const TCHAR* title, const TCHAR* prompt, TCHAR* outName, size_t maxLen)
{
    FTP_TRACE();
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEX wc = {};
        wc.cbSize = sizeof(WNDCLASSEX);
        wc.lpfnWndProc = InputBoxProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = _T("FTPInputBoxClass");
        if (!RegisterClassEx(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return FTP_TRACE_RESULT((false));
        registered = true;
    }

    InputBoxState state = {};
    state.prompt = prompt;
    state.accepted = false;
    _tcscpy_s(state.result, outName);

    RECT rcParent;
    GetWindowRect(parent, &rcParent);
    int w = 465, h = 175;
    int x = rcParent.left + (rcParent.right - rcParent.left - w) / 2;
    int y = rcParent.top + (rcParent.bottom - rcParent.top - h) / 2;

    HWND hDlg = CreateWindowEx(
        WS_EX_DLGMODALFRAME, _T("FTPInputBoxClass"), title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        x, y, w, h, parent, NULL, GetModuleHandle(NULL), &state
    );

    if (!hDlg) return FTP_TRACE_RESULT((false));
    EnableWindow(parent, FALSE);
    ShowWindow(hDlg, SW_SHOW);

    MSG msg = {};
    BOOL messageResult = 1;
    while (IsWindow(hDlg) && (messageResult = GetMessage(&msg, NULL, 0, 0)) > 0)
    {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
            SendMessage(hDlg, WM_COMMAND, IDOK, 0);
        else if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
            SendMessage(hDlg, WM_COMMAND, IDCANCEL, 0);
        else
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    if (messageResult == 0) PostQuitMessage(static_cast<int>(msg.wParam));
    if (IsWindow(hDlg)) DestroyWindow(hDlg);
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);

    if (state.accepted && _tcslen(state.result) > 0)
    {
        _tcscpy_s(outName, maxLen, state.result);
        return FTP_TRACE_RESULT((true));
    }
    return FTP_TRACE_RESULT((false));
}

INT_PTR CALLBACK ConfirmProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    const bool traceMessage = msg == WM_INITDIALOG || msg == WM_COMMAND || msg == WM_CLOSE;
    FTP_TRACE_IF(traceMessage);
    if (traceMessage) FTP_TRACE_VALUE("message_id", msg);
    if (msg == WM_INITDIALOG)
    {
        const ConfirmState* state = reinterpret_cast<const ConfirmState*>(lParam);
        SetWindowText(dlg, state->title.c_str());
        ApplySystemMenu(dlg);
        RECT r = {}; GetClientRect(dlg, &r);
        HFONT font = InterfaceFont();
        HWND label = CreateWindow(_T("STATIC"), state->prompt.c_str(), WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
                                  12, 12, r.right - 24, r.bottom - 60, dlg, NULL, NULL, NULL);
        HWND yes = CreateWindow(_T("BUTTON"), Tr("ui.yes"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                r.right - 218, r.bottom - 38, 100, 26, dlg, (HMENU)IDYES, NULL, NULL);
        HWND no = CreateWindow(_T("BUTTON"), Tr("ui.no"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                               r.right - 112, r.bottom - 38, 100, 26, dlg, (HMENU)IDNO, NULL, NULL);
        for (HWND h : {label, yes, no}) SendMessage(h, WM_SETFONT, (WPARAM)font, TRUE);
        Theme::ApplyDialog(dlg);
        SendMessage(dlg, DM_SETDEFID, IDNO, 0);
        SetFocus(no);
        return FALSE;
    }
    if (msg == WM_COMMAND)
    {
        int id = LOWORD(wParam);
        if (id == IDYES || id == IDNO || id == IDCANCEL || id == IDOK)
        { EndDialog(dlg, id == IDYES ? IDYES : IDNO); return TRUE; }
    }
    if (msg == WM_CLOSE) { EndDialog(dlg, IDNO); return TRUE; }
    return FALSE;
}

bool Confirm(HWND parent, const char* titleKey, const char* promptKey, const Text& value)
{
    FTP_TRACE();
    // Empty native dialog template, with custom localized controls added at WM_INITDIALOG.
    alignas(DWORD) WORD buffer[32] = {};
    DLGTEMPLATE* t = reinterpret_cast<DLGTEMPLATE*>(buffer);
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
    t->cdit = 0; t->x = 0; t->y = 0; t->cx = 300; t->cy = 106;
    ConfirmState state = {Tr(titleKey), Format(promptKey, {value})};
    return FTP_TRACE_RESULT((DialogBoxIndirectParam(GetModuleHandle(NULL), t, parent, ConfirmProc,
                                  reinterpret_cast<LPARAM>(&state)) == IDYES));
}

DownloadProgress* activeDownload = nullptr;

void CancelActiveDownload()
{
    FTP_TRACE();
    if (!activeDownload) return;
    auto& p = *activeDownload;
    p.cancelled = true;
    p.statusPaint.valid = false; // cancellation writes status directly
    if (p.cancel) EnableWindow(p.cancel, FALSE);
    if (p.status) SetWindowText(p.status, Tr(p.kind == OperationKind::Download ?
        "download.progress_canceling" : "operation.progress_stopping"));
}

INT_PTR CALLBACK DownloadProgressProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    const bool traceMessage = msg == WM_INITDIALOG || msg == WM_COMMAND || msg == WM_CLOSE;
    FTP_TRACE_IF(traceMessage);
    if (traceMessage) FTP_TRACE_VALUE("message_id", msg);
    if (msg == WM_INITDIALOG)
    {
        auto* p = reinterpret_cast<DownloadProgress*>(lParam);
        p->dialog = dlg;
        SetWindowText(dlg, Tr(p->kind == OperationKind::Upload ? "upload.progress_title" :
            p->kind == OperationKind::Delete ? "delete.progress_title" : "download.progress_title"));
        ApplySystemMenu(dlg);
        RECT r = {}; GetClientRect(dlg, &r);
        if (r.bottom < 340 || r.right < 560)
        {
            RECT outer = {}; GetWindowRect(dlg, &outer);
            SetWindowPos(dlg, NULL, 0, 0, outer.right - outer.left + (std::max)(0L, 560L - r.right),
                outer.bottom - outer.top + (std::max)(0L, 340L - r.bottom), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            GetClientRect(dlg, &r);
        }
        p->status = CreateWindow(_T("STATIC"), Tr(p->kind == OperationKind::Download ? "download.progress_wait" : "operation.progress_wait"), WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
            12, 12, r.right - 24, 66, dlg, NULL, NULL, NULL);
        p->counts = CreateWindow(_T("STATIC"), _T(""), WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
            12, 83, r.right - 24, 48, dlg, NULL, NULL, NULL);
        p->progressTotal = CreateWindow(_T("STATIC"), _T(""), WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
            12, 134, r.right - 24, 26, dlg, NULL, NULL, NULL);
        p->speed = CreateWindow(_T("STATIC"), _T(""), WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
            12, 164, r.right - 24, 26, dlg, NULL, NULL, NULL);
        p->progressBar = CreateWindow(PROGRESS_CLASS, _T(""), WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
            12, 198, r.right - 24, 22, dlg, NULL, NULL, NULL);
        p->overallTotal = CreateWindow(_T("STATIC"), Tr("operation.progress_scanning"), WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
            12, 229, r.right - 24, 30, dlg, NULL, NULL, NULL);
        p->overallBar = CreateWindow(PROGRESS_CLASS, _T(""), WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
            12, 263, r.right - 24, 22, dlg, NULL, NULL, NULL);
        if (p->overallBar) SendMessage(p->overallBar, PBM_SETRANGE32, 0, 1000);
        if (p->progressBar) SendMessage(p->progressBar, PBM_SETRANGE32, 0, 1000);
        p->cancel = CreateWindow(_T("BUTTON"), Tr(p->kind == OperationKind::Download ? "ui.cancel" : "operation.stop"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            r.right - 122, r.bottom - 42, 110, 30, dlg, (HMENU)IDCANCEL, NULL, NULL);
        for (HWND h : {p->status, p->counts, p->progressTotal, p->speed, p->overallTotal, p->cancel}) SendMessage(h, WM_SETFONT, (WPARAM)InterfaceFont(), TRUE);
        Theme::ApplyDialog(dlg);
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && (LOWORD(wParam) == IDCANCEL || LOWORD(wParam) == IDOK)))
    { CancelActiveDownload(); return TRUE; }
    return FALSE;
}

bool OperationStopRequested() { FTP_TRACE(); return FTP_TRACE_RESULT((activeDownload && activeDownload->cancelled)); }

// Mutating commands are never killed by the Stop button. Finish the current
// batch and permission verification before respecting the stop request.
bool DownloadCancelled() { FTP_TRACE(); return FTP_TRACE_RESULT((OperationStopRequested() && activeDownload->kind == OperationKind::Download)); }

void PumpDownloadMessages()
{
    FTP_TRACE();
    if (!activeDownload && !activeConnectionUi) return;
    if (activeDownload) UpdateDownloadProgress();
    FlushOperationLog();
    MSG msg = {};
    // Bound a single pump so a flood of mouse messages cannot starve the pipe.
    for (unsigned i = 0; i < 64 && PeekMessage(&msg, NULL, 0, 0, PM_REMOVE); ++i)
    {
        if (msg.message == WM_QUIT)
        {
            if (activeDownload)
            {
                activeDownload->quit = true; activeDownload->quitCode = static_cast<int>(msg.wParam);
                CancelActiveDownload();
            }
            else if (activeConnectionUi)
            {
                activeConnectionUi->quit = true;
                activeConnectionUi->quitCode = static_cast<int>(msg.wParam);
            }
            break;
        }
        if (activeConnectionUi && activeConnectionUi->BlocksPanelInput(msg.hwnd, msg.message))
            continue;
        if (!activeDownload || !activeDownload->dialog || !IsDialogMessage(activeDownload->dialog, &msg))
        { TranslateMessage(&msg); DispatchMessage(&msg); }
    }
}

bool ConfirmDownloadOverwrite(const Text& path)
{
    FTP_TRACE();
    if (!activeDownload) return FTP_TRACE_RESULT((Confirm(GetParent(hLocalList), "dialog.overwrite_title", "dialog.overwrite", path)));
    auto& p = *activeDownload;
    if (p.cancelled) return FTP_TRACE_RESULT((false));
    if (p.overwrite) return FTP_TRACE_RESULT((p.overwrite == 1));
    // Explicit, once per operation: Yes = replace all existing files;
    // No = skip all existing files; Cancel = cancel the entire download.
    int answer = MessageBox(p.dialog, Format("download.overwrite_all", {path}).c_str(),
        Tr("dialog.overwrite_title"), MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
    if (answer == IDYES) { p.overwrite = 1; return FTP_TRACE_RESULT((true)); }
    if (answer == IDNO) p.overwrite = 2;
    else CancelActiveDownload();
    return FTP_TRACE_RESULT((false));
}

HWND chmodEditor = NULL;

LRESULT CALLBACK FileListProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    // Also protect directly sent input messages, not just queued mouse/key input.
    if (activeConnectionUi && activeConnectionUi->BlocksPanelInput(hwnd, msg)) return 0;
    const bool traceMessage = msg == WM_CONTEXTMENU || msg == WM_KEYDOWN || msg == WM_LBUTTONDBLCLK || msg == WM_NCDESTROY;
    FTP_TRACE_IF(traceMessage);
    if (traceMessage) FTP_TRACE_VALUE("message_id", msg);
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK)
    {
        LVHITTESTINFO hit = {};
        hit.pt.x = static_cast<short>(LOWORD(lParam));
        hit.pt.y = static_cast<short>(HIWORD(lParam));
        int row = ListView_SubItemHitTest(hwnd, &hit);
        if (hit.iSubItem == CHMOD_COLUMN && row > 0 &&
            !(wParam & (MK_CONTROL | MK_SHIFT)))
        {
            if (chmodEditor) RunOperation(OperationRequest::FinishChmod, NULL, 1);
            row = ListView_SubItemHitTest(hwnd, &hit);
            if (row > 0 && hit.iSubItem == CHMOD_COLUMN) BeginChmodEdit(hwnd, row);
            return 0;
        }
        if (chmodEditor) RunOperation(OperationRequest::FinishChmod, NULL, 1);
    }
    if (chmodEditor && (msg == WM_RBUTTONDOWN || msg == WM_HSCROLL || msg == WM_VSCROLL ||
        msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL || msg == WM_SIZE)) RunOperation(OperationRequest::FinishChmod, NULL, 1);
    if (msg == WM_KEYDOWN && wParam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000))
    {
        if (ListView_GetItemCount(hwnd) <= 1) return 0;
        ListView_SetItemState(hwnd, -1, LVIS_SELECTED, LVIS_SELECTED);
        ListView_SetItemState(hwnd, 0, 0, LVIS_SELECTED);
        if (ListView_GetItemCount(hwnd) > 1 && ListView_GetNextItem(hwnd, -1, LVNI_FOCUSED) <= 0)
            ListView_SetItemState(hwnd, 1, LVIS_FOCUSED, LVIS_FOCUSED);
        return 0;
    }
    if (msg == WM_CHAR && wParam == 1) return 0;
    if (msg == WM_RBUTTONDOWN)
    {
        LVHITTESTINFO hit = {};
        hit.pt.x = static_cast<short>(LOWORD(lParam));
        hit.pt.y = static_cast<short>(HIWORD(lParam));
        int row = ListView_SubItemHitTest(hwnd, &hit);
        SetFocus(hwnd);
        if (row < 0 || !(ListView_GetItemState(hwnd, row, LVIS_SELECTED) & LVIS_SELECTED))
        {
            ListView_SetItemState(hwnd, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
            if (row >= 0) ListView_SetItemState(hwnd, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        }
        SetCapture(hwnd);
        return 0;
    }
    if (msg == WM_RBUTTONUP)
    {
        if (GetCapture() == hwnd) ReleaseCapture();
        POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        RECT bounds = {};
        GetClientRect(hwnd, &bounds);
        if (PtInRect(&bounds, pt))
        {
            ClientToScreen(hwnd, &pt);
            // Open outside the list's mouse/notification call stack.
            PostMessage(GetParent(hwnd), WM_CONTEXTMENU, reinterpret_cast<WPARAM>(hwnd), MAKELPARAM(pt.x, pt.y));
        }
        return 0;
    }
    if (msg == WM_CANCELMODE && GetCapture() == hwnd) ReleaseCapture();
    if (msg == WM_CONTEXTMENU)
    {
        // Also supports Shift+F10 / the keyboard context-menu key.
        PostMessage(GetParent(hwnd), WM_CONTEXTMENU, reinterpret_cast<WPARAM>(hwnd), lParam);
        return 0;
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(hwnd, FileListProc, id);
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void CreateControls(HWND hwnd)
{
    FTP_TRACE();
    HFONT font = InterfaceFont();
    auto create = [](const TCHAR* klass, const TCHAR* title, DWORD style, int x, int y, int w, int h,
                     HWND parent, HMENU menu, HINSTANCE instance, LPVOID param) {
        FTP_TRACE_NAMED("CreateControls::CreateWindow");
        FTP_TRACE_VALUE("control_id", reinterpret_cast<UINT_PTR>(menu));
        FTP_TRACE_VALUE("class_atom", IS_INTRESOURCE(klass) ? reinterpret_cast<UINT_PTR>(klass) : 0);
        FTP_TRACE_VALUE("class_kind", IS_INTRESOURCE(klass) ? 0 : _tcscmp(klass,_T("STATIC")) == 0 ? 1 : _tcscmp(klass,_T("EDIT")) == 0 ? 2 : _tcscmp(klass,_T("BUTTON")) == 0 ? 3 : _tcscmp(klass,_T("COMBOBOX")) == 0 ? 4 : _tcscmp(klass,WC_LISTVIEW) == 0 ? 5 : 6);
        HWND result = CreateWindow(klass,title,style,x,y,w,h,parent,menu,instance,param);
        FTP_TRACE_VALUE("created", result != NULL);
        if (!result) FTP_TRACE_VALUE("win_error", GetLastError());
        return result;
    };
    auto send = [](HWND h, UINT msg, WPARAM w, LPARAM l) {
        FTP_TRACE_NAMED("CreateControls::SendMessage");
        FTP_TRACE_VALUE("message_id", msg);
        FTP_TRACE_VALUE("control_id", GetDlgCtrlID(h));
        const LRESULT result = SendMessage(h,msg,w,l);
        FTP_TRACE_VALUE("result_bits", static_cast<UINT_PTR>(result));
        return result;
    };
    auto subclass = [](HWND h, SUBCLASSPROC proc, UINT_PTR id, DWORD_PTR data) {
        FTP_TRACE_NAMED("CreateControls::SetWindowSubclass");
        FTP_TRACE_VALUE("control_id", GetDlgCtrlID(h));
        const BOOL result = SetWindowSubclass(h,proc,id,data);
        FTP_TRACE_VALUE("result", result != FALSE);
        return result;
    };
    auto add = [&](HWND h) { FTP_TRACE_NAMED("CreateControls::add"); if (h) send(h, WM_SETFONT, (WPARAM)font, TRUE); };

    hConnectionLabel = create(_T("STATIC"), Tr("ui.connection"),
        WS_CHILD | WS_VISIBLE, 10, 14, 75, 22, hwnd, NULL, NULL, NULL);

    hProfile = create(_T("COMBOBOX"), _T(""),
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        90, 10, 300, 200, hwnd, (HMENU)6, NULL, NULL);

    hSaveProfile = create(_T("BUTTON"), Tr("ui.save"),
        WS_CHILD | WS_VISIBLE, 390, 10, 95, 25, hwnd, (HMENU)7, NULL, NULL);

    hDeleteProfile = create(_T("BUTTON"), Tr("ui.delete"),
        WS_CHILD | WS_VISIBLE, 490, 10, 90, 25, hwnd, (HMENU)8, NULL, NULL);

    hHostLabel = create(_T("STATIC"), Tr("ui.host"),
        WS_CHILD | WS_VISIBLE, 10, 48, 35, 22, hwnd, NULL, NULL, NULL);

    hHost = create(_T("EDIT"), Tr("default.host"),
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        45, 44, 155, 25, hwnd, NULL, NULL, NULL);

    hPortLabel = create(_T("STATIC"), Tr("ui.port"),
        WS_CHILD | WS_VISIBLE, 208, 48, 32, 22, hwnd, NULL, NULL, NULL);

    hPort = create(_T("EDIT"), Tr("default.port"),
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        242, 44, 42, 25, hwnd, NULL, NULL, NULL);

    hProtocol = create(_T("COMBOBOX"), _T(""),
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        292, 44, 125, 100, hwnd, (HMENU)5, NULL, NULL);

    send(hProtocol, CB_ADDSTRING, 0, (LPARAM)Tr("protocol.ftp"));
    send(hProtocol, CB_ADDSTRING, 0, (LPARAM)Tr("protocol.ftps"));
    send(hProtocol, CB_ADDSTRING, 0, (LPARAM)Tr("protocol.sftp"));
    send(hProtocol, CB_SETCURSEL, 1, 0);

    hLoginLabel = create(_T("STATIC"), Tr("ui.login"),
        WS_CHILD | WS_VISIBLE, 425, 48, 38, 22, hwnd, NULL, NULL, NULL);

    hLogin = create(_T("EDIT"), _T(""),
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        465, 44, 150, 25, hwnd, NULL, NULL, NULL);

    hPasswordLabel = create(_T("STATIC"), Tr("ui.password"),
        WS_CHILD | WS_VISIBLE, 620, 48, 80, 22, hwnd, NULL, NULL, NULL);

    hPassword = create(_T("EDIT"), _T(""),
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_PASSWORD | ES_AUTOHSCROLL,
        691, 44, 150, 25, hwnd, NULL, NULL, NULL);

    hConnect = create(_T("BUTTON"), Tr("ui.connect"),
        WS_CHILD | WS_VISIBLE, 845, 44, 75, 27, hwnd, (HMENU)1, NULL, NULL);

    hDisconnect = create(_T("BUTTON"), Tr("ui.disconnect"),
        WS_CHILD | WS_VISIBLE, 925, 44, 75, 27, hwnd, (HMENU)2, NULL, NULL);

    hLocalTitle = create(_T("STATIC"), Tr("ui.local"),
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX, 10, 88, 500, 22, hwnd, NULL, NULL, NULL);

    hRemoteTitle = create(_T("STATIC"), Tr("ui.remote"),
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX, 550, 88, 400, 22, hwnd, NULL, NULL, NULL);

    hLocalList = create(WC_LISTVIEW, _T(""),
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS | WS_TABSTOP,
        10, 113, 490, 350, hwnd, (HMENU)101, NULL, NULL);

    hRemoteList = create(WC_LISTVIEW, _T(""),
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS | WS_TABSTOP,
        550, 113, 490, 350, hwnd, (HMENU)102, NULL, NULL);

    hUpload = create(_T("BUTTON"), Tr("ui.upload"),
        WS_CHILD | WS_VISIBLE, 420, 478, 100, 30, hwnd, (HMENU)3, NULL, NULL);

    hDownload = create(_T("BUTTON"), Tr("ui.download"),
        WS_CHILD | WS_VISIBLE, 530, 478, 100, 30, hwnd, (HMENU)4, NULL, NULL);

    hLogLabel = create(_T("STATIC"), Tr("ui.console"),
        WS_CHILD | WS_VISIBLE, 10, 520, 600, 22, hwnd, NULL, NULL, NULL);

    hLog = create(_T("EDIT"), _T(""),
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
        10, 545, 1030, 115, hwnd, NULL, NULL, NULL);

    send(hLog, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);

    hLanguage = create(_T("COMBOBOX"), _T(""),
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        1010, 10, 100, 240, hwnd, (HMENU)9, NULL, NULL);

    hDiagnostics = create(_T("BUTTON"), Tr("settings.diagnostics"),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        825, 10, 175, 32, hwnd, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(DiagnosticsControlId)), NULL, NULL);
    if (hDiagnostics) send(hDiagnostics, BM_SETCHECK, OperationDiagnosticsEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);

    hThemeLabel = create(_T("STATIC"), Tr("settings.theme"), WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 60, 25, hwnd, NULL, NULL, NULL);
    hTheme = create(_T("COMBOBOX"), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
        0, 0, 120, 160, hwnd, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(ThemeControlId)), NULL, NULL);
    send(hTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(_T("Metal")));
    send(hTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(_T("Native")));
    send(hTheme, CB_SETCURSEL, static_cast<int>(Theme::Current()), 0);
    HWND controls[] = {
        hProfile, hSaveProfile, hDeleteProfile,
        hHost, hPort, hProtocol, hLogin, hPassword,
        hConnect, hDisconnect, hUpload, hDownload,
        hLocalList, hRemoteList, hLog, hLogLabel, hLocalTitle, hRemoteTitle,
        hConnectionLabel, hHostLabel, hPortLabel, hLoginLabel, hPasswordLabel, hLanguage, hDiagnostics, hThemeLabel, hTheme
    };
    for (HWND h : controls) add(h);
    for (HWND combo : {hProfile, hProtocol, hLanguage, hTheme})
    {
        send(combo, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), 24);
        send(combo, CB_SETITEMHEIGHT, 0, 24);
    }
    for (HWND h : {hHost,hPort,hLogin,hPassword,hLog}) LocalizeEdit(h);
    subclass(hLocalList, FileListProc, 1, 0);
    subclass(hRemoteList, FileListProc, 1, 0);
}

// ==========================================
// KOLUMNY LISTY PLIKOW
// ==========================================

void SetupFileColumns(HWND hList)
{
    FTP_TRACE();
    ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

    LVCOLUMN col = {};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    const TCHAR* nameCol = Tr("column.name");
    const TCHAR* sizeCol = Tr("column.size");
    const TCHAR* typeCol = Tr("column.type");
    const TCHAR* dateCol = Tr("column.date");

    col.pszText = const_cast<LPTSTR>(nameCol); col.cx = 200; ListView_InsertColumn(hList, 0, &col);
    col.pszText = const_cast<LPTSTR>(sizeCol); col.cx = 80; col.iSubItem = 1; ListView_InsertColumn(hList, 1, &col);
    col.pszText = const_cast<LPTSTR>(typeCol); col.cx = 80; col.iSubItem = 2; ListView_InsertColumn(hList, 2, &col);
    col.pszText = const_cast<LPTSTR>(dateCol); col.cx = 125; col.iSubItem = 3; ListView_InsertColumn(hList, 3, &col);
    col.pszText = const_cast<LPTSTR>(Tr("column.chmod")); col.cx = 65; col.iSubItem = CHMOD_COLUMN;
    col.fmt = LVCFMT_CENTER; col.mask |= LVCF_FMT; ListView_InsertColumn(hList, CHMOD_COLUMN, &col);
}

void ApplyLanguage(HWND hwnd)
{
    FTP_TRACE();
    SetWindowText(hwnd, Format("window.version_title", {Tr("window.title"), FromBytes(FTP_VERSION_STRING)}).c_str());
    ApplySystemMenu(hwnd);
    int protocol = static_cast<int>(SendMessage(hProtocol, CB_GETCURSEL, 0, 0));
    SendMessage(hProtocol, CB_RESETCONTENT, 0, 0);
    SendMessage(hProtocol, CB_ADDSTRING, 0, (LPARAM)Tr("protocol.ftp"));
    SendMessage(hProtocol, CB_ADDSTRING, 0, (LPARAM)Tr("protocol.ftps"));
    SendMessage(hProtocol, CB_ADDSTRING, 0, (LPARAM)Tr("protocol.sftp"));
    SendMessage(hProtocol, CB_SETCURSEL, protocol < 0 ? 1 : protocol, 0);
    struct Caption { HWND control; const char* key; };
    const Caption captions[] = {
        {hConnectionLabel,"ui.connection"},{hSaveProfile,"ui.save"},{hDeleteProfile,"ui.delete"},
        {hHostLabel,"ui.host"},{hPortLabel,"ui.port"},{hLoginLabel,"ui.login"},{hPasswordLabel,"ui.password"},
        {hConnect,"ui.connect"},{hDisconnect,"ui.disconnect"},{hUpload,"ui.upload"},{hDownload,"ui.download"},
        {hLogLabel,"ui.console"},{hDiagnostics,"settings.diagnostics"},{hThemeLabel,"settings.theme"}
    };
    for (const auto& caption : captions) SetWindowText(caption.control, Tr(caption.key));
    const char* keys[] = {"column.name","column.size","column.type","column.date","column.chmod"};
    HWND lists[] = {hLocalList, hRemoteList};
    for (HWND list : lists)
    {
        for (int i = 0; i < 5; ++i)
        {
            LVCOLUMN column = {};
            column.mask = LVCF_TEXT;
            column.pszText = const_cast<LPTSTR>(Tr(keys[i]));
            ListView_SetColumn(list, i, &column);
        }
        for (int i = 0; i < ListView_GetItemCount(list); ++i)
        {
            if (i == 0) SetListText(list, i, 0, Tr("type.parent"));
            FileKind kind = GetItemKind(list, i);
            if (kind == KIND_FOLDER) SetListText(list, i, 2, Tr("type.folder"));
            else if (kind == KIND_FILE) SetListText(list, i, 2, Tr("type.file"));
            else if (kind == KIND_UNSUPPORTED) SetListText(list, i, 2, Tr("type.unsupported"));
            const auto& data = list == hLocalList ? localDisplay : remoteDisplay;
            if (static_cast<size_t>(i) < data.size()) RenderFileData(list, i, data[i]);
        }
    }
    UpdatePanelTitles();
    RenderLog();
    ResizeControls(hwnd);
}

void ChangeLanguage(HWND hwnd)
{
    FTP_TRACE();
    LRESULT selected = SendMessage(hLanguage, CB_GETCURSEL, 0, 0);
    if (selected == CB_ERR) return;
    LRESULT index = SendMessage(hLanguage, CB_GETITEMDATA, selected, 0);
    if (index < 0 || static_cast<size_t>(index) >= languageFiles.size()) return;
    if (!ActivateLanguage(languageFiles[index].filename))
    {
        AddLog("log.lang_missing");
        FillLanguageCombo();
        return;
    }
    activeLanguageFile = languageFiles[index].filename;
    ApplyLanguage(hwnd);
    if (!WritePrivateProfileString(_T("Interface"), _T("Language"), activeLanguageFile.c_str(), SettingsPath().c_str()))
        AddLog("log.lang_save_failed");
    AddLog("log.language_changed");
}

void ResizeControls(HWND hwnd)
{
    FTP_TRACE();
    if (!hLocalList || !hLanguage) return;
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w < 100 || h < 100) return;
    const bool metal = Theme::IsMetal();
    const int top = metal ? 66 : 0;
    const int m = metal ? 12 : 10, gap = metal ? 16 : 10;
    auto move = [](HWND control, int x, int y, int width, int height) { FTP_TRACE_NAMED("ResizeControls::move");
        if (control) MoveWindow(control, x, y, (std::max)(1, width), (std::max)(1, height), TRUE);
    };
    // Keep the existing controls and tab/event paths. Reserve space for the theme selector.
    const int languageWidth = 100, diagnosticsWidth = 175, themeWidth = 112, themeLabelWidth = 58;
    const int diagnosticsX = w-m-languageWidth-gap-diagnosticsWidth;
    const int themeX = diagnosticsX-gap-themeWidth;
    const int themeLabelX = themeX-themeLabelWidth;
    int profileWidth = (std::max)(120, (std::min)(themeLabelX-m-104-5-97-92-gap, (w-680)/2+190));
    int x = m;
    move(hConnectionLabel,x,16+top,100,24); x += 104;
    move(hProfile,x,10+top,profileWidth,220); x += profileWidth + 5;
    move(hSaveProfile,x,10+top,92,32); x += 97;
    move(hDeleteProfile,x,10+top,92,32);
    // Metal places the selectors beside the version in the header.
    // Keep the profile and diagnostics positions, and the Native layout, unchanged.
    const int languageRight = w-m-(metal ? Theme::CaptionButtonsWidth : 0);
    const int selectorX = metal ? languageRight-languageWidth-gap-themeWidth : themeX;
    const int selectorTop = metal ? 0 : top;
    move(hThemeLabel,selectorX-themeLabelWidth,16+selectorTop,themeLabelWidth,24);
    if (hThemeLabel) ShowWindow(hThemeLabel, metal ? SW_HIDE : SW_SHOWNA);
    move(hTheme,selectorX,10+selectorTop,themeWidth,160);
    move(hLanguage,languageRight-languageWidth,10+selectorTop,languageWidth,220);
    move(hDiagnostics,diagnosticsX,10+top,diagnosticsWidth,32);
    int extra = (std::max)(0, w - MIN_CLIENT_WIDTH), hostWidth = 125 + extra/3;
    int loginWidth = 105 + extra/3, passWidth = 105 + extra - 2*(extra/3);
    x = m;
    move(hHostLabel,x,54+top,43,24); x += 43;
    move(hHost,x,48+top,hostWidth,31); x += hostWidth+6;
    move(hPortLabel,x,54+top,38,24); x += 38;
    move(hPort,x,48+top,48,31); x += 54;
    move(hProtocol,x,48+top,140,150); x += 146;
    int passwordLabelWidth = 80;
    if (metal)
    {
        HDC dc = GetDC(hPasswordLabel);
        if (dc)
        {
            HGDIOBJ oldFont = SelectObject(dc, InterfaceFont());
            if (oldFont && oldFont != HGDI_ERROR)
            {
                const TCHAR* caption = Tr("ui.password");
                SIZE extent = {};
                if (GetTextExtentPoint32(dc, caption, static_cast<int>(_tcslen(caption)), &extent))
                    passwordLabelWidth = (std::min)(80, (std::max)(1, static_cast<int>(extent.cx) + 4));
                SelectObject(dc, oldFont);
            }
            ReleaseDC(hPasswordLabel, dc);
        }
        // Anchor the password edit and the remaining controls in their existing positions.
        x += 80 - passwordLabelWidth;
    }
    move(hLoginLabel,x,54+top,47,24); x += 47;
    move(hLogin,x,48+top,loginWidth,31); x += loginWidth+6;
    move(hPasswordLabel,x,54+top,passwordLabelWidth,24); x += passwordLabelWidth;
    move(hPassword,x,48+top,passWidth,31); x += passWidth+6;
    move(hConnect,x,48+top,90,32); x += 95;
    move(hDisconnect,x,48+top,w-m-x,32);
    int left = (w-2*m-gap)/2, right = w-2*m-gap-left;
    int rightX = m+left+gap;
    int logHeight = (std::max)(100, (std::min)(220, h/5));
    int logTop = h-m-logHeight;
    int logLabelY = logTop-26;
    int buttonY = logLabelY-(metal?48:42);
    int listTop = 118+top+(metal?7:0);
    int listHeight = (std::max)(1, buttonY-10-listTop);
    move(hLocalTitle,m, listTop-28,left,25);
    move(hRemoteTitle,rightX,listTop-28,right,25);
    move(hLocalList,m,listTop,left,listHeight);
    move(hRemoteList,rightX,listTop,right,listHeight);
    move(hUpload,w/2-145,buttonY,140,32);
    move(hDownload,w/2+5,buttonY,140,32);
    move(hLogLabel,m,logLabelY,w-2*m,24);
    move(hLog,m,logTop,w-2*m,logHeight);
    Theme::InvalidateLayout();
    InvalidateRect(hwnd,NULL,TRUE);
    HWND lists[] = {hLocalList,hRemoteList};
    for (HWND list : lists)
    {
        if (metal) { Theme::FitListColumns(list,true); continue; }
        RECT lr = {};
        GetClientRect(list, &lr);
        int available = lr.right - GetSystemMetrics(SM_CXVSCROLL);
        ListView_SetColumnWidth(list, 0, (std::max)(85,available-373));
        ListView_SetColumnWidth(list, 1, 80);
        ListView_SetColumnWidth(list, 2, 80);
        ListView_SetColumnWidth(list, 3, 143);
        ListView_SetColumnWidth(list, CHMOD_COLUMN, 70);
    }
}

void OpenLocalItem(int index)
{
    FTP_TRACE();
    if (index < 0) return;
    TCHAR name[MAX_PATH] = {};
    ListView_GetItemText(hLocalList, index, 0, name, MAX_PATH);

    TCHAR target[MAX_PATH];
    if (index == 0)
    {
        _tcscpy_s(target, currentLocalPath);
        TCHAR* lastSlash = _tcsrchr(target, _T('\\'));
        if (lastSlash != NULL)
        {
            if (lastSlash - target == 2 && target[1] == _T(':'))
                *(lastSlash + 1) = _T('\0');
            else
                *lastSlash = _T('\0');
        }
    }
    else
    {
        if (FAILED(StringCchCopy(target, MAX_PATH, BuildLocalFullPath(name).c_str()))) { AddLog("log.invalid_name"); return; }
    }

    DWORD attrs = GetFileAttributes(target);
    if (attrs == INVALID_FILE_ATTRIBUTES) return;

    if (attrs & FILE_ATTRIBUTE_DIRECTORY)
    {
        _tcscpy_s(currentLocalPath, target);
        LoadLocalDirectory();
        RememberConnectedLocalPath();
    }
    else
    {
        // Otwarcie pliku lokalnego w domyslnym programie Windows
        HINSTANCE res = ShellExecute(NULL, _T("open"), target, NULL, currentLocalPath, SW_SHOWNORMAL);
        if ((INT_PTR)res <= 32)
            AddLog("log.open_failed");
        else
            AddLog("log.opened", name);
    }
}

std::vector<SelectedEntry> SelectedEntries(HWND list)
{
    FTP_TRACE();
    std::vector<SelectedEntry> entries;
    for (int i = ListView_GetNextItem(list, -1, LVNI_SELECTED); i >= 0;
         i = ListView_GetNextItem(list, i, LVNI_SELECTED))
    {
        if (i == 0) continue; // Parent navigation is never a file operation target.
        TCHAR name[MAX_PATH] = {};
        ListView_GetItemText(list, i, 0, name, MAX_PATH);
        entries.push_back({name, GetItemKind(list, i), i});
    }
    return entries;
}

bool CanOpenLocalSelection(const std::vector<SelectedEntry>& entries)
{
    FTP_TRACE();
    if (entries.empty()) return FTP_TRACE_RESULT((false));
    if (entries.size() == 1) return FTP_TRACE_RESULT((true));
    for (const auto& entry : entries) if (entry.kind == KIND_FOLDER) return FTP_TRACE_RESULT((false));
    return FTP_TRACE_RESULT((true));
}

void OpenLocalSelected()
{
    FTP_TRACE();
    auto entries = SelectedEntries(hLocalList);
    if (!CanOpenLocalSelection(entries)) return;
    if (entries.size() == 1) { OpenLocalItem(entries.front().index); return; }
    for (const auto& entry : entries)
    {
        if (!IsSafeLocalName(entry.name)) { AddLog("log.invalid_name"); continue; }
        Text path = BuildLocalFullPath(entry.name.c_str());
        DWORD attrs = GetFileAttributes(path.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) { AddLog("log.open_failed", entry.name); continue; }
        HINSTANCE res = ShellExecute(NULL, _T("open"), path.c_str(), NULL, currentLocalPath, SW_SHOWNORMAL);
        AddLog((INT_PTR)res <= 32 ? "log.open_failed" : "log.opened", entry.name);
    }
}

void CreateLocalFile(HWND hwnd)
{
    FTP_TRACE();
    TCHAR fileName[MAX_PATH] = {};
    StringCchCopy(fileName, MAX_PATH, Tr("default.file"));
    if (!PromptForName(hwnd, Tr("dialog.new_file"), Tr("dialog.new_file_prompt"), fileName, MAX_PATH))
        return;

    if (!IsSafeLocalName(fileName)) { AddLog("log.invalid_name"); return; }
    std::basic_string<TCHAR> fullPath = BuildLocalFullPath(fileName);
    HANDLE hFile = CreateFile(fullPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle(hFile);
        LoadLocalDirectory();
        AddLog("log.local_file_created", fileName);
    }
    else
    {
        AddLog("log.create_file_failed");
    }
}

void CreateLocalFolder(HWND hwnd)
{
    FTP_TRACE();
    TCHAR dirName[MAX_PATH] = {};
    StringCchCopy(dirName, MAX_PATH, Tr("default.folder"));
    if (!PromptForName(hwnd, Tr("dialog.new_folder"), Tr("dialog.new_folder_prompt"), dirName, MAX_PATH))
        return;

    if (!IsSafeLocalName(dirName)) { AddLog("log.invalid_name"); return; }
    std::basic_string<TCHAR> fullPath = BuildLocalFullPath(dirName);
    if (CreateDirectory(fullPath.c_str(), NULL))
    {
        LoadLocalDirectory();
        AddLog("log.local_folder_created", dirName);
    }
    else
    {
        AddLog("log.local_folder_failed");
    }
}

// ==========================================
// OPERACJE NA SERWERZE (NAWIGACJA, TWORZENIE, USUWANIE)
// ==========================================

void OpenRemoteItem(int index)
{
    FTP_TRACE();
    if (!isConnected || index < 0) return;

    TCHAR nameT[MAX_PATH] = {};
    ListView_GetItemText(hRemoteList, index, 0, nameT, MAX_PATH);

    if (GetItemKind(hRemoteList, index) != KIND_FOLDER) return;

    if (index != 0 && !IsSafeRemoteName(nameT)) { AddLog("log.invalid_name"); return; }
    std::basic_string<TCHAR> oldPath = currentRemotePath;
    if (index == 0)
    {
        if (currentRemotePath.length() > 1)
        {
            size_t slash = currentRemotePath.rfind(_T('/'));
            if (slash == 0) currentRemotePath = _T("/");
            else if (slash != std::basic_string<TCHAR>::npos) currentRemotePath = currentRemotePath.substr(0, slash);
        }
    }
    else
    {
        if (currentRemotePath == _T("/")) currentRemotePath += nameT;
        else currentRemotePath += _T("/") + std::basic_string<TCHAR>(nameT);
    }

    if (!LoadRemoteDirectory())
    {
        currentRemotePath = oldPath;
    }
    UpdatePanelTitles();
}

void CreateRemoteFolder(HWND hwnd)
{
    FTP_TRACE();
    if (!isConnected) { AddLog("log.connect_first"); return; }

    TCHAR dirName[MAX_PATH] = {};
    StringCchCopy(dirName, MAX_PATH, Tr("default.folder"));
    if (!PromptForName(hwnd, Tr("dialog.remote_folder"), Tr("dialog.remote_folder_prompt"), dirName, MAX_PATH))
        return;

    if (!IsSafeRemoteName(dirName)) { AddLog("log.invalid_name"); return; }
    std::basic_string<TCHAR> fullRemotePath = (currentRemotePath == _T("/") ? _T("/") : currentRemotePath + _T("/")) + dirName;
    if (IsSftpSession())
    {
        std::map<Text, RemoteModeInfo> snapshot; std::vector<PanelRow> panel;
        if (!ReadSftpEditSnapshot(currentRemotePath, {dirName}, snapshot, panel) ||
            !snapshot.count(dirName) || snapshot.at(dirName).exists)
        { AddLog("log.remote_folder_failed"); return; }
        if (!RemoteCommand(_T("MKD "), fullRemotePath)) { AddLog("log.remote_folder_failed"); return; }
        RecordSftpEditRow(panel, dirName, true, true, true, Text());
        RenderPanelRows(hRemoteList, panel, remoteDisplay);
        AddLog("log.remote_folder_created", dirName);
        return;
    }
    if (RemoteCommand(_T("MKD "), fullRemotePath))
    {
        AddLog("log.remote_folder_created", dirName);
        LoadRemoteDirectory();
    }
    else
    {
        AddLog("log.remote_folder_failed");

    }
}

ChmodEditState chmodState;

void RefreshChmodPanel(HWND list, const std::vector<SelectedEntry>& selected, const std::vector<PanelRow>* snapshot)
{
    FTP_TRACE();
    int top = ListView_GetTopIndex(list);
    if (list == hRemoteList)
    {
        if (snapshot) RenderPanelRows(hRemoteList, *snapshot, remoteDisplay);
        else if (!LoadRemoteDirectory())
        {
            for (const auto& entry : selected)
                if (entry.index > 0 && static_cast<size_t>(entry.index) < remoteDisplay.size())
                {
                    remoteDisplay[entry.index].mode.clear();
                    SetListText(list, entry.index, CHMOD_COLUMN, _T("-"));
                }
            AddLog("log.chmod_refresh_failed");
            return;
        }
    }
    else LoadLocalDirectory();
    int last = ListView_GetItemCount(list);
    if (top > 0 && last > 0)
    {
        RECT item = {};
        if (ListView_GetItemRect(list, 0, &item, LVIR_BOUNDS))
            ListView_Scroll(list, 0, (std::min)(top, last - 1) * (item.bottom - item.top));
    }
    bool focused = false;
    for (int i = 1; i < last; ++i)
    {
        TCHAR name[MAX_PATH] = {};
        ListView_GetItemText(list, i, 0, name, MAX_PATH);
        for (const auto& entry : selected)
            if (entry.name == name)
            {
                ListView_SetItemState(list, i, LVIS_SELECTED | (focused ? 0 : LVIS_FOCUSED), LVIS_SELECTED | LVIS_FOCUSED);
                focused = true;
                break;
            }
    }
}

void FinishChmodEdit(bool commit)
{
    FTP_TRACE();
    if (!chmodEditor) return;
    HWND edit = chmodEditor;
    ChmodEditState state = chmodState;
    TCHAR input[32] = {};
    GetWindowText(edit, input, 32);
    bool modified = SendMessage(edit, EM_GETMODIFY, 0, 0) != FALSE;
    chmodEditor = NULL; // WM_KILLFOCUS / destruction may re-enter this routine.
    chmodState = ChmodEditState();
    DestroyWindow(edit);
    if (!commit || !modified) return;
    Text mode = NormalizeMode(input);
    if (mode.empty()) { AddLog("log.chmod_invalid"); return; }
    bool remote = state.list == hRemoteList;
    if (remote ? (!isConnected || state.directory != currentRemotePath) : state.directory != currentLocalPath) return;
    if (remote)
    {
        std::vector<Text> names;
        for (const auto& entry : state.entries) if (entry.kind != KIND_UNSUPPORTED) names.push_back(entry.name);
        std::map<Text, RemoteModeInfo> snapshot; std::vector<PanelRow> panel;
        if (!ReadRemoteEditSnapshot(state.directory, names, snapshot, panel))
        { AddLog("log.remote_listing_unsafe"); return; }
        std::vector<std::pair<Text, Text>> changes;
        std::vector<size_t> changeIndexes;
        std::vector<bool> results(state.entries.size(), false);
        for (size_t i = 0; i < state.entries.size(); ++i)
        {
            const auto& entry = state.entries[i];
            const auto before = snapshot.find(entry.name);
            if (entry.kind == KIND_UNSUPPORTED || before == snapshot.end() || !before->second.exists ||
                before->second.directory != (entry.kind == KIND_FOLDER)) continue;
            const auto decision = CHMOD(mode, before->second.mode, true);
            if (decision.applyRemote)
            { changes.emplace_back(JoinPath(state.directory, entry.name, _T('/')), decision.desired); changeIndexes.push_back(i); }
            else results[i] = !decision.desired.empty();
        }
        const auto acknowledged = ApplyRemoteModes(changes);
        for (size_t j = 0; j < changeIndexes.size(); ++j)
        {
            const size_t i = changeIndexes[j]; results[i] = acknowledged[j];
            const auto& entry = state.entries[i];
            RecordSftpEditRow(panel, entry.name, entry.kind == KIND_FOLDER, false, results[i], mode);
        }
        for (size_t i = 0; i < state.entries.size(); ++i)
            AddLog(results[i] ? "log.chmod_remote_ok" : "log.chmod_remote_failed",
                JoinPath(state.directory, state.entries[i].name, _T('/')) + _T(" = ") + mode);
        RefreshChmodPanel(state.list, state.entries, &panel);
        return;
    }
    std::vector<std::pair<Text, ModeDecision>> decisions;
    for (const auto& entry : state.entries)
    {
        if (entry.kind == KIND_UNSUPPORTED || !IsSafeLocalName(entry.name))
        { AddLog("log.chmod_local_failed", entry.name); continue; }
        Text path = JoinPath(state.directory, entry.name, _T('\\'));
        decisions.emplace_back(path, CHMOD(mode, ReadLocalMode(path), false));
    }
    for (const auto& item : decisions)
    {
        const bool ok = !item.second.desired.empty() && (!item.second.writeLocal || WriteLocalMode(item.first, item.second.desired));
        AddLog(ok ? "log.chmod_local_ok" : "log.chmod_local_failed", item.first + _T(" = ") + mode);
    }
    RefreshChmodPanel(state.list, state.entries);
}

LRESULT CALLBACK ChmodEditProc(HWND edit, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    const bool traceMessage = msg == WM_KEYDOWN || msg == WM_KILLFOCUS || msg == WM_NCDESTROY;
    FTP_TRACE_IF(traceMessage);
    if (traceMessage) FTP_TRACE_VALUE("message_id", msg);
    if (msg == WM_GETDLGCODE) return DefSubclassProc(edit, msg, wParam, lParam) | DLGC_WANTALLKEYS;
    if (msg == WM_KEYDOWN && (wParam == VK_RETURN || wParam == VK_ESCAPE))
    {
        HWND list = chmodState.list;
        RunOperation(OperationRequest::FinishChmod, NULL, wParam == VK_RETURN);
        if (list && IsWindow(list)) SetFocus(list);
        return 0;
    }
    if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) return 0;
    if (msg == WM_KILLFOCUS)
    {
        LRESULT result = DefSubclassProc(edit, msg, wParam, lParam);
        RunOperation(OperationRequest::FinishChmod, NULL, 1);
        return result;
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(edit, ChmodEditProc, id);
    return DefSubclassProc(edit, msg, wParam, lParam);
}

void BeginChmodEdit(HWND list, int row)
{
    FTP_TRACE();
    if (row <= 0 || (list == hRemoteList && !isConnected) || GetItemKind(list, row) == KIND_UNSUPPORTED) return;
    if (!(ListView_GetItemState(list, row, LVIS_SELECTED) & LVIS_SELECTED))
    {
        ListView_SetItemState(list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_SetItemState(list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    std::vector<SelectedEntry> entries = SelectedEntries(list);
    if (entries.empty()) return;
    RECT cell = {}, bounds = {};
    if (!ListView_GetSubItemRect(list, row, CHMOD_COLUMN, LVIR_BOUNDS, &cell) ||
        !GetClientRect(list, &bounds)) return;
    cell.left = (std::max)(cell.left, bounds.left);
    cell.right = (std::min)(cell.right, bounds.right);
    if (cell.right - cell.left < 20) return;
    const auto& display = list == hRemoteList ? remoteDisplay : localDisplay;
    Text mode;
    if (static_cast<size_t>(row) < display.size()) mode = display[row].mode;
    for (const auto& entry : entries)
        if (static_cast<size_t>(entry.index) >= display.size() || display[entry.index].mode != mode)
        { mode.clear(); break; }
    HWND edit = CreateWindowEx(0, _T("EDIT"), mode.c_str(),
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER | ES_AUTOHSCROLL,
        cell.left, cell.top, cell.right - cell.left, cell.bottom - cell.top,
        list, NULL, GetModuleHandle(NULL), NULL);
    if (!edit) return;
    if (!SetWindowSubclass(edit, ChmodEditProc, 1, 0)) { DestroyWindow(edit); return; }
    chmodState.list = list;
    chmodState.directory = list == hRemoteList ? currentRemotePath : Text(currentLocalPath);
    chmodState.entries = entries;
    chmodEditor = edit;
    SendMessage(edit, WM_SETFONT, SendMessage(list, WM_GETFONT, 0, 0), TRUE);
    SendMessage(edit, EM_SETLIMITTEXT, 24, 0); // Reject invalid input instead of truncating it to a valid mode.
    SendMessage(edit, EM_SETMODIFY, FALSE, 0);
    SetFocus(edit);
    SendMessage(edit, EM_SETSEL, 0, -1);
}

// ==========================================
// OPERACJE FTP/FTPS (POLACZ, ROZLACZ, TRANSFER)
// ==========================================

void UpdateConnectionControls()
{
    FTP_TRACE();
    HWND inputs[] = {hHost, hPort, hProtocol, hLogin, hPassword, hProfile, hSaveProfile, hDeleteProfile};
    for (HWND h : inputs) EnableWindow(h, !isConnected);
    EnableWindow(hConnect, !isConnected);
    EnableWindow(hDisconnect, isConnected);
    EnableWindow(hUpload, isConnected);
    EnableWindow(hDownload, isConnected);
}

// ==========================================
// PROCEDURA OKNA I PUNKT WEJSCIA
// ==========================================

void ShowFileContextMenu(HWND owner, HWND list, LPARAM position)
{
    FTP_TRACE();
    if (activeDownload || !IsWindowEnabled(owner)) return;
    if (list != hLocalList && list != hRemoteList) return;
    if (list == hRemoteList && !isConnected) return;

    POINT pt = {static_cast<short>(LOWORD(position)), static_cast<short>(HIWORD(position))};
    if (position == static_cast<LPARAM>(-1))
    {
        int row = ListView_GetNextItem(list, -1, LVNI_FOCUSED);
        RECT item = {};
        if (row >= 0 && ListView_GetItemRect(list, row, &item, LVIR_BOUNDS))
        { pt.x = item.left + 8; pt.y = item.top + (item.bottom - item.top) / 2; }
        else { pt.x = 8; pt.y = 8; }
        ClientToScreen(list, &pt);
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const auto entries = SelectedEntries(list);
    if (list == hLocalList)
    {
        if (CanOpenLocalSelection(entries)) AppendMenu(menu, MF_STRING, ID_CTX_LOCAL_OPEN, Tr("menu.open"));
        AppendMenu(menu, MF_STRING, ID_CTX_LOCAL_NEWFILE, Tr("menu.new_file"));
        AppendMenu(menu, MF_STRING, ID_CTX_LOCAL_NEWDIR, Tr("menu.new_folder"));
        if (!entries.empty())
        {
            AppendMenu(menu, MF_SEPARATOR, 0, NULL);
            AppendMenu(menu, MF_STRING, ID_CTX_LOCAL_DELETE, Tr("menu.delete"));
        }
    }
    else
    {
        AppendMenu(menu, MF_STRING, ID_CTX_REMOTE_NEWDIR, Tr("menu.remote_folder"));
        if (!entries.empty())
        {
            AppendMenu(menu, MF_SEPARATOR, 0, NULL);
            AppendMenu(menu, MF_STRING, ID_CTX_REMOTE_DELETE, Tr("menu.remote_delete"));
        }
    }
    if (GetCapture() == list) ReleaseCapture();
    SetForegroundWindow(owner);
    SetFocus(list);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, owner, NULL);
    DestroyMenu(menu);
    // Dispatch after the popup has finished, not while its message loop is active.
    if (cmd) PostMessage(owner, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
}

namespace { constexpr UINT_PTR OperationLogTimer = 0x4654; }

LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    const bool traceMessage = message == WM_CREATE || message == WM_COMMAND || message == WM_CONTEXTMENU || message == WM_CLOSE || message == WM_ENDSESSION || message == WM_DESTROY || message == WM_SIZE ||
        (message == WM_NOTIFY && !activeDownload && lParam && (reinterpret_cast<LPNMHDR>(lParam)->code == NM_DBLCLK ||
          reinterpret_cast<LPNMHDR>(lParam)->code == NM_RCLICK || reinterpret_cast<LPNMHDR>(lParam)->code == LVN_KEYDOWN));
    FTP_TRACE_IF(traceMessage);
    if (traceMessage)
    {
        FTP_TRACE_VALUE("message_id", message);
        if (message == WM_COMMAND) { FTP_TRACE_VALUE("command_id", LOWORD(wParam)); FTP_TRACE_VALUE("notification_code", HIWORD(wParam)); }
        if (message == WM_SIZE) { FTP_TRACE_VALUE("size_type", wParam); FTP_TRACE_VALUE("width", LOWORD(lParam)); FTP_TRACE_VALUE("height", HIWORD(lParam)); }
        if (message == WM_NOTIFY && lParam) FTP_TRACE_VALUE("notification_code_u32", static_cast<unsigned>(reinterpret_cast<LPNMHDR>(lParam)->code));
    }
    // Rendering notifications must work even while transfer input is blocked.
    if (Theme::IsMetal() && message == WM_NOTIFY && lParam)
    {
        const auto* header = reinterpret_cast<LPNMHDR>(lParam);
        if (header->code == NM_CUSTOMDRAW && (header->hwndFrom == hLocalList || header->hwndFrom == hRemoteList))
            return Theme::ListGrid(reinterpret_cast<NMLVCUSTOMDRAW*>(lParam));
    }
    if (message == WM_COMMAND && lParam) Theme::RefreshControl(reinterpret_cast<HWND>(lParam));
    if (activeDownload)
    {
        if (message == WM_CLOSE) { CancelActiveDownload(); return 0; }
        if (message == WM_COMMAND || message == WM_NOTIFY) return 0;
    }
    if (activeConnectionUi)
    {
        // Close only after the synchronous connection has unwound; otherwise
        // its remaining code would access destroyed controls and resources.
        if (message == WM_CLOSE) { activeConnectionUi->closeRequested = true; return 0; }
        if (message == WM_COMMAND || message == WM_NOTIFY || message == WM_CONTEXTMENU) return 0;
    }
    LRESULT captionResult = 0;
    if (Theme::HandleTitleBarMessage(hwnd,message,wParam,lParam,captionResult)) return captionResult;
    switch (message)
    {
    case WM_CREATE:
        Theme::Initialize();
        CreateControls(hwnd);
        AddLog("log.ready");
        for (const auto& notice : startupNotices) AddLog(notice.key, notice.filename);
        SetupFileColumns(hLocalList);
        SetupFileColumns(hRemoteList);
        GetCurrentDirectory(MAX_PATH, currentLocalPath);
        LoadLocalDirectory();
        LoadProfilesFromFile();
        RunOperation(OperationRequest::ApplyProfile, hwnd);
        FillLanguageCombo();
        ApplyLanguage(hwnd);
        UpdateConnectionControls();
        Theme::ApplyWindowFrame(hwnd);
        ResizeControls(hwnd);
        Theme::ApplyMain(hwnd,hLocalList,hRemoteList,hLog);
        SetTimer(hwnd, OperationLogTimer, 1000, NULL);
        FlushOperationLog(true);
        break;

    case WM_PAINT:
        if (Theme::IsMetal()) { Theme::PaintMain(hwnd,hLocalList,hRemoteList,hLog,hDisconnect,hThemeLabel); return 0; }
        return DefWindowProc(hwnd,message,wParam,lParam);
    case WM_ERASEBKGND:
        if (Theme::IsMetal()) return 1;
        return DefWindowProc(hwnd,message,wParam,lParam);
    case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORBTN:
        if (HBRUSH b=Theme::ControlColor(message,reinterpret_cast<HDC>(wParam),reinterpret_cast<HWND>(lParam))) return reinterpret_cast<LRESULT>(b);
        return DefWindowProc(hwnd,message,wParam,lParam);
    case WM_TIMER:
        if (wParam == OperationLogTimer) { FlushOperationLog(true); return 0; }
        return DefWindowProc(hwnd, message, wParam, lParam);

    case WM_COMMAND:
        if (chmodEditor && reinterpret_cast<HWND>(lParam) != chmodEditor &&
            (LOWORD(wParam) >= 1 && LOWORD(wParam) <= 9)) RunOperation(OperationRequest::FinishChmod, NULL, 1);
        switch (LOWORD(wParam))
        {
        case 1:
        {
            ConnectionUiScope connectionUi(hwnd);
            RunOperation(OperationRequest::Connect, hwnd);
            break;
        }
        case 2: RunOperation(OperationRequest::Disconnect, hwnd); break;
        case 3: RunOperation(OperationRequest::Upload, hwnd); break;
        case 4: RunOperation(OperationRequest::Download, hwnd); break;
        case 5:
            if (HIWORD(wParam) == CBN_SELCHANGE)
            {
                TCHAR port[16] = {}; GetWindowText(hPort, port, 16);
                const bool ssh = IsSftpSession();
                if (ssh && (Text(port) == _T("21") || Text(port) == _T("990") || !port[0])) SetWindowText(hPort, _T("22"));
                else if (!ssh && Text(port) == _T("22")) SetWindowText(hPort, _T("21"));
            }
            break;
        case 6:
            if (HIWORD(wParam) == CBN_SELCHANGE)
                RunOperation(OperationRequest::ApplyProfile, hwnd);
            break;
        case 7: RunOperation(OperationRequest::SaveProfile, hwnd); break;
        case 8: RunOperation(OperationRequest::DeleteProfile, hwnd); break;
        case 9: if (HIWORD(wParam) == CBN_SELCHANGE) RunOperation(OperationRequest::ChangeLanguage, hwnd); break;
        case ThemeControlId:
            if (HIWORD(wParam) == CBN_SELCHANGE && hTheme && reinterpret_cast<HWND>(lParam) == hTheme)
            {
                LRESULT selected = SendMessage(hTheme,CB_GETCURSEL,0,0);
                if (selected == 0 || selected == 1)
                {
                    if (!Theme::Select(static_cast<Theme::Style>(selected)))
                        MessageBox(hwnd,Tr("settings.theme_save_failed"),Tr("settings.title"),MB_OK|MB_ICONWARNING);
                    SendMessage(hTheme,CB_SETCURSEL,static_cast<int>(Theme::Current()),0);
                    Theme::ApplyWindowFrame(hwnd);
                    EnsureThemeWindowHeight(hwnd);
                    ResizeControls(hwnd);
                    Theme::ApplyMain(hwnd,hLocalList,hRemoteList,hLog);
                }
            }
            break;
        case DiagnosticsControlId:
            if (HIWORD(wParam) == BN_CLICKED && hDiagnostics && reinterpret_cast<HWND>(lParam) == hDiagnostics)
            {
                const bool enabled = SendMessage(hDiagnostics, BM_GETCHECK, 0, 0) == BST_CHECKED;
                if (!SaveDiagnosticSettings(enabled))
                    MessageBox(hwnd, Tr("settings.diagnostics_save_failed"), Tr("settings.title"), MB_OK | MB_ICONWARNING);
                SendMessage(hDiagnostics, BM_SETCHECK, OperationDiagnosticsEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
                FlushOperationLog(true);
            }
            break;

        // Polecenia menu kontekstowego
        case ID_CTX_LOCAL_OPEN:
            RunOperation(OperationRequest::OpenLocalSelected, hwnd);
            break;
        case ID_CTX_LOCAL_NEWFILE:
            RunOperation(OperationRequest::CreateLocalFile, hwnd);
            break;
        case ID_CTX_LOCAL_NEWDIR:
            RunOperation(OperationRequest::CreateLocalFolder, hwnd);
            break;
        case ID_CTX_LOCAL_DELETE:
            RunOperation(OperationRequest::DeleteLocal, hwnd);
            break;
        case ID_CTX_REMOTE_NEWDIR:
            RunOperation(OperationRequest::CreateRemoteFolder, hwnd);
            break;
        case ID_CTX_REMOTE_DELETE:
            RunOperation(OperationRequest::DeleteRemote, hwnd);
            break;
        }
        break;

    case WM_CONTEXTMENU:
    {
        HWND list = reinterpret_cast<HWND>(wParam);
        if (list == hLocalList || list == hRemoteList)
        {
            ShowFileContextMenu(hwnd, list, lParam);
            return 0;
        }
        return DefWindowProc(hwnd, message, wParam, lParam);
    }

    case WM_NOTIFY:
    {
        LPNMHDR nmhdr = (LPNMHDR)lParam;
        if (nmhdr->code == NM_DBLCLK)
        {
            LPNMITEMACTIVATE itemAct = (LPNMITEMACTIVATE)lParam;
            if (itemAct->iSubItem == CHMOD_COLUMN) break;
            if (nmhdr->hwndFrom == hLocalList)
                RunOperation(OperationRequest::OpenLocalItem, hwnd, itemAct->iItem);
            else if (nmhdr->hwndFrom == hRemoteList)
                RunOperation(OperationRequest::OpenRemoteItem, hwnd, itemAct->iItem);
        }
        else if (nmhdr->code == NM_RCLICK)
        {
            // Fallback for a native notification (e.g. if subclassing failed).
            HWND list = nmhdr->hwndFrom;
            if (list == hLocalList || list == hRemoteList)
            {
                auto* clicked = reinterpret_cast<LPNMITEMACTIVATE>(lParam);
                if (clicked->iItem >= 0 && !(ListView_GetItemState(list, clicked->iItem, LVIS_SELECTED) & LVIS_SELECTED))
                {
                    ListView_SetItemState(list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
                    ListView_SetItemState(list, clicked->iItem, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                }
                POINT pt = clicked->ptAction;
                ClientToScreen(list, &pt);
                PostMessage(hwnd, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(list), MAKELPARAM(pt.x, pt.y));
                return TRUE;
            }
        }
        else if (nmhdr->code == LVN_KEYDOWN)
        {
            LPNMLVKEYDOWN keyDown = (LPNMLVKEYDOWN)lParam;
            if (keyDown->wVKey == VK_DELETE)
            {
                if (nmhdr->hwndFrom == hLocalList)
                    RunOperation(OperationRequest::DeleteLocal, hwnd);
                else if (nmhdr->hwndFrom == hRemoteList)
                    RunOperation(OperationRequest::DeleteRemote, hwnd);
            }
        }
        break;
    }

    case WM_SIZE:
        if (wParam == SIZE_MAXIMIZED) lastWindowMaximized = true;
        else if (wParam == SIZE_RESTORED) lastWindowMaximized = false;
        if (chmodEditor) RunOperation(OperationRequest::FinishChmod, NULL, 1);
        if (wParam != SIZE_MINIMIZED) ResizeControls(hwnd);
        break;

    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lParam);
        RECT minimum = MinimumWindowRect();
        info->ptMinTrackSize.x = minimum.right - minimum.left;
        info->ptMinTrackSize.y = minimum.bottom - minimum.top;
        break;
    }

    case WM_CLOSE:
        if (chmodEditor) RunOperation(OperationRequest::FinishChmod, NULL, 1);
        if (!SaveMainWindowPlacement(hwnd))
            MessageBox(hwnd, Tr("log.window_save_failed"), Tr("window.title"), MB_OK | MB_ICONWARNING);
        FlushOperationLog(true);
        DestroyWindow(hwnd);
        break;

    case WM_ENDSESSION:
        if (wParam) SaveMainWindowPlacement(hwnd);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, OperationLogTimer);
        connectedProfileIndex = -1;
        isConnected = false;
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProc(hwnd, message, wParam, lParam);
    }
    return 0;
}

DownloadSession::DownloadSession(HWND owner, OperationKind kind)
    {
        FTP_TRACE_NAMED("DownloadSession::DownloadSession");
        progress.kind = kind;
        progress.owner = owner; progress.started = progress.stageStarted = RateClock();
        activeDownload = &progress;
        deferLogRendering = true;
        alignas(DWORD) WORD buffer[32] = {};
        auto* t = reinterpret_cast<DLGTEMPLATE*>(buffer);
        t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
        t->cdit = 0; t->cx = 365; t->cy = 235;
        progress.dialog = CreateDialogIndirectParam(GetModuleHandle(NULL), t, owner,
            DownloadProgressProc, reinterpret_cast<LPARAM>(&progress));
        if (!progress.dialog || !progress.status || !progress.counts || !progress.cancel || !progress.progressBar || !progress.progressTotal || !progress.speed || !progress.overallTotal || !progress.overallBar) return;
        EnableWindow(owner, FALSE);
        ShowWindow(progress.dialog, SW_SHOW);
        UpdateDownloadProgress(true);
        SetForegroundWindow(progress.dialog);
    }

bool DownloadSession::ready() const { FTP_TRACE_NAMED("DownloadSession::ready"); return FTP_TRACE_RESULT((progress.dialog && progress.status && progress.counts && progress.cancel && progress.progressBar && progress.progressTotal && progress.speed && progress.overallTotal && progress.overallBar)); }

DownloadSession::~DownloadSession()
    {
        FTP_TRACE_NAMED("DownloadSession::~DownloadSession");
        // Restore the owner before destroying the active modeless dialog, as
        // for a modal dialog. Keep the download guard until cleanup completes.
        if (IsWindow(progress.owner)) EnableWindow(progress.owner, TRUE);
        if (progress.dialog && IsWindow(progress.dialog)) DestroyWindow(progress.dialog);
        activeDownload = nullptr;
        deferLogRendering = false;
        FlushOperationLog(true);
        if (IsWindow(progress.owner))
        {
            SetForegroundWindow(progress.owner);
            SetActiveWindow(progress.owner);
            HWND focus = progress.kind == OperationKind::Upload ? hLocalList : hRemoteList;
            if (IsWindow(focus) && IsWindowEnabled(focus)) SetFocus(focus);
        }
        if (progress.quit) PostQuitMessage(progress.quitCode);
    }

// Controller: fetch data from Listing, hand it to Display.
void LoadLocalDirectory()
{
    FTP_TRACE();
    const auto rows = ReadLocalPanelRows(Text(currentLocalPath));
    UpdatePanelTitles();
    RenderPanelRows(hLocalList, rows, localDisplay);
}
bool LoadRemoteDirectory(bool allowPassiveFallback)
{
    FTP_TRACE();
    std::vector<PanelRow> rows;
    if (!ReadRemotePanelRows(currentRemotePath, allowPassiveFallback, rows)) return FTP_TRACE_RESULT((false));
    RenderPanelRows(hRemoteList, rows, remoteDisplay);
    return FTP_TRACE_RESULT((true));
}

// Application lifecycle: specialized WinAPI work requested by OperationModule.
void ShowStartupLanguageError()
{
    FTP_TRACE();
    // Last-resort diagnostic: no readable language source exists at all.
    MessageBoxW(NULL, L"No valid language files or RCDATA resources. Check the ftp_version.rc build and the languages directory.", L"FTP / FTPS", MB_OK | MB_ICONERROR);
}

bool RegisterMainWindow(HINSTANCE hInstance)
{
    FTP_TRACE();
    INITCOMMONCONTROLSEX icex = {};
    icex.dwSize = sizeof(INITCOMMONCONTROLSEX);
    icex.dwICC = ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS;
    const BOOL controlsInitialized = InitCommonControlsEx(&icex);
    FTP_TRACE_VALUE("common_controls_initialized", controlsInitialized != FALSE);

    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.lpfnWndProc = WindowProcedure;
    wc.hInstance = hInstance;
    wc.hIcon = (HICON)LoadImage(hInstance, MAKEINTRESOURCE(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    wc.hIconSm = (HICON)LoadImage(hInstance, MAKEINTRESOURCE(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = szClassName;
    const ATOM registered = RegisterClassEx(&wc);
    if (!registered) FTP_TRACE_VALUE("register_error", GetLastError());
    return FTP_TRACE_RESULT(registered != 0);
}

HWND CreateMainWindow(HINSTANCE hInstance)
{
    FTP_TRACE();
    HWND hwnd = CreateWindowEx(
        0, szClassName, Format("window.version_title", {Tr("window.title"), FromBytes(FTP_VERSION_STRING)}).c_str(),
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1120, 735,
        NULL, NULL, hInstance, NULL
    );
    if (!hwnd) FTP_TRACE_VALUE("create_window_error", GetLastError());
    FTP_TRACE_VALUE("window_created", hwnd != NULL);
    return hwnd;
}

void ShowMainWindow(HWND hwnd, int nCmdShow)
{
    FTP_TRACE();
    bool savedMaximized = false;
    if (RestoreMainWindowPlacement(hwnd, savedMaximized))
    {
        // The first ShowWindow can honor STARTUPINFO instead of its argument.
        // Explicitly enforce the persisted state afterwards if necessary.
        ShowWindow(hwnd, savedMaximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
        if (savedMaximized && !IsZoomed(hwnd)) ShowWindow(hwnd, SW_MAXIMIZE);
        if (!savedMaximized && (IsZoomed(hwnd) || IsIconic(hwnd))) ShowWindow(hwnd, SW_RESTORE);
    }
    else ShowWindow(hwnd, nCmdShow);
    EnsureThemeWindowHeight(hwnd);
    UpdateWindow(hwnd);
}

int RunMainMessageLoop()
{
    FTP_TRACE();
    MSG msg = {};
    BOOL messageResult;
    while ((messageResult = GetMessage(&msg, NULL, 0, 0)) > 0)
    {
        if (chmodEditor && msg.hwnd != chmodEditor && !IsChild(chmodEditor, msg.hwnd) &&
            (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN || msg.message == WM_MBUTTONDOWN ||
             msg.message == WM_NCLBUTTONDOWN || msg.message == WM_NCRBUTTONDOWN || msg.message == WM_NCMBUTTONDOWN))
            RunOperation(OperationRequest::FinishChmod, NULL, 1);
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    FTP_TRACE_VALUE("message_loop_error", messageResult == -1);
    if (messageResult == -1) FTP_TRACE_VALUE("get_message_error", GetLastError());
    // Keep the existing return convention, including the GetMessage error path.
    return (int)msg.wParam;
}

void ReleaseInterfaceResources()
{
    FTP_TRACE();
    Theme::Shutdown();
    if (interfaceFont) DeleteObject(interfaceFont);
}


namespace {
bool ChooseSftpLocalFile(HWND parent, const TCHAR* title, const TCHAR* filter, Text& path)
{
    FTP_TRACE();
    TCHAR file[MAX_PATH] = {};
    OPENFILENAME ofn = {};
    ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = parent;
    ofn.lpstrTitle = title; ofn.lpstrFilter = filter;
    ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileName(&ofn)) return FTP_TRACE_RESULT((false));
    path = file;
    return FTP_TRACE_RESULT((true));
}
}
bool ChooseSftpCurl(HWND parent, Text& executable)
{
    FTP_TRACE();
    return FTP_TRACE_RESULT((ChooseSftpLocalFile(parent, Tr("sftp.backend_title"), _T("curl.exe\0curl.exe\0\0"), executable)));
}
bool ConfigureSftpConnection(HWND parent, Text& fingerprint, Text& privateKey)
{
    FTP_TRACE();
    fingerprint.clear(); privateKey.clear();
    TCHAR input[MAX_PATH] = {};
    if (!PromptForName(parent, Tr("sftp.host_title"), Tr("sftp.host_prompt"), input, MAX_PATH)) return FTP_TRACE_RESULT((false));
    Text pin(input);
    if (!SftpFingerprint(pin)) { AddLog("log.sftp_pin_invalid"); return FTP_TRACE_RESULT((false)); }
    const int choice = MessageBox(parent, Tr("sftp.auth_prompt"), Tr("sftp.auth_title"), MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
    if (choice == IDCANCEL || choice == 0) return FTP_TRACE_RESULT((false));
    if (choice == IDYES && !ChooseSftpLocalFile(parent, Tr("sftp.key_title"), _T("*.*\0*.*\0\0"), privateKey)) return FTP_TRACE_RESULT((false));
    fingerprint = pin;
    FTP_TRACE_VALUE("sftp_key_auth", !privateKey.empty());
    return FTP_TRACE_RESULT((true));
}
