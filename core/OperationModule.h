#pragma once
#include <cstdint>

// Diagnostics report only call identity, monotonic timings and explicit safe
// numeric metadata. No argument dumps, URLs, credentials or file contents.
class OperationTraceScope {
public:
    OperationTraceScope(const char* file, const char* function, bool enabled = true) noexcept;
    ~OperationTraceScope() noexcept;
    OperationTraceScope(const OperationTraceScope&) = delete;
    OperationTraceScope& operator=(const OperationTraceScope&) = delete;
private:
    const char* file_;
    const char* function_;
    OperationTraceScope* parent_ = nullptr;
    std::uint64_t id_ = 0;
    long long started_ = 0;
    friend void OperationTraceValue(const char*, std::uint64_t) noexcept;
};
void OperationTraceValue(const char* label, std::uint64_t value) noexcept;
inline bool OperationTraceResult(bool value) noexcept
{
    OperationTraceValue("result", value ? 1 : 0);
    return value;
}

#if (defined(_WIN32) && !defined(FTP_PORTABLE_TEST)) || defined(FTP_LOG_TEST)
#define FTP_TRACE() OperationTraceScope operationTraceScope(__FILE__, __func__)
#define FTP_TRACE_NAMED(name) OperationTraceScope operationTraceScope(__FILE__, name)
#define FTP_TRACE_IF(condition) OperationTraceScope operationTraceScope(__FILE__, __func__, (condition))
#define FTP_TRACE_VALUE(label, value) OperationTraceValue(label, static_cast<std::uint64_t>(value))
#define FTP_TRACE_RESULT(value) OperationTraceResult(value)
#else
// Pure calculation and pipeline tests can run without a Windows console.
#define FTP_TRACE() ((void)0)
#define FTP_TRACE_NAMED(name) ((void)0)
#define FTP_TRACE_IF(condition) ((void)0)
#define FTP_TRACE_VALUE(label, value) ((void)0)
#define FTP_TRACE_RESULT(value) (value)
#endif

#if defined(_WIN32) && !defined(FTP_PORTABLE_TEST)
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <tchar.h>
#include <string>

// The sole gateway to the existing operations console.
void AddLog(const char* key, const std::basic_string<TCHAR>& value = std::basic_string<TCHAR>()) noexcept;
void NoteLogViewportInput() noexcept;
void RenderLog() noexcept; // rebuild after a language change
void FlushOperationLog(bool force = false) noexcept; // append only new records

// Application lifecycle coordinator, called immediately by WinMain.
int RunApplication(HINSTANCE hInstance, int nCmdShow);

enum class OperationRequest { Download, Upload, DeleteLocal, DeleteRemote,
    Connect, Disconnect, CreateLocalFile, CreateLocalFolder, CreateRemoteFolder,
    OpenLocalSelected, OpenLocalItem, OpenRemoteItem, ApplyProfile, SaveProfile,
    DeleteProfile, ChangeLanguage, FinishChmod, RefreshLocal, RefreshRemote, ExportLog };
void RunOperation(OperationRequest request, HWND hwnd, int argument = 0);
#endif
