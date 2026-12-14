#include "Modules.h"

// BEGIN TRANSFER TIMING DIAGNOSTICS (independent of CommandClock and results).
namespace {
struct CurlVersionInfo {
    unsigned major = 0, minor = 0, patch = 0;
    bool known = false;
    bool atLeast(unsigned a, unsigned b) const {
        FTP_TRACE_NAMED("CurlVersionInfo::atLeast");
        return known && (major > a || (major == a && minor >= b));
    }
};
CurlVersionInfo curlVersion;
bool curlVersionChecked = false;
Text sftpCurlExecutable;

CurlVersionInfo ParseCurlVersionInfo(const std::string& raw)
{
    FTP_TRACE();
    CurlVersionInfo info;
    std::string name, version;
    std::istringstream line(raw);
    if (!(line >> name >> version) || name != "curl") return info;
    std::istringstream ver(version);
    char dot = 0;
    if (!(ver >> info.major >> dot >> info.minor) || dot != '.') return CurlVersionInfo{};
    info.known = true;
    if (ver.peek() == '.') { ver.get(); ver >> info.patch; }
    return info;
}

unsigned TransferTimingKind(const Text& stage)
{
    FTP_TRACE();
    if (stage.compare(0, 5, _T("STOR ")) == 0) return 1;
    if (stage.compare(0, 5, _T("RETR ")) == 0) return 2;
    return 0;
}

Text TransferTimingMarker(const Text& index, bool posttransfer)
{
    FTP_TRACE();
    // Numeric fields only. Separate prefix: never interpreted as a status marker.
    return _T("%{stderr}\\nFTPCLIENT_TIMING_") + index +
        _T(":%{exitcode}|%{time_namelookup}|%{time_connect}|%{time_appconnect}|%{time_pretransfer}|%{time_starttransfer}|") +
        (posttransfer ? _T("%{time_posttransfer}") : _T("NA")) +
        _T("|%{time_total}|%{size_upload}|%{size_download}|%{num_connects}\\n");
}

bool TimingUnsigned(const std::string& field, std::uint64_t& value)
{
    FTP_TRACE();
    if (field.empty() || field.size() > 20) return false;
    value = 0;
    for (char c : field) {
        if (c < '0' || c > '9') return false;
        unsigned digit = static_cast<unsigned>(c - '0');
        if (value > ((std::numeric_limits<std::uint64_t>::max)() - digit) / 10) return false;
        value = value * 10 + digit;
    }
    return true;
}

bool TimingMicroseconds(const std::string& field, std::uint64_t& value)
{
    FTP_TRACE();
    const size_t dot = field.find('.');
    std::uint64_t whole = 0, fraction = 0;
    if (!TimingUnsigned(field.substr(0, dot), whole)) return false;
    if (dot != std::string::npos) {
        const std::string digits = field.substr(dot + 1);
        if (digits.size() > 6 || !TimingUnsigned(digits, fraction)) return false;
        for (size_t i = digits.size(); i < 6; ++i) fraction *= 10;
    }
    if (whole > ((std::numeric_limits<std::uint64_t>::max)() - fraction) / 1000000) return false;
    value = whole * 1000000 + fraction;
    return true;
}

struct TransferTimingRecord {
    // 0 missing, 1 valid, 2 malformed or duplicated.
    unsigned state = 0;
    bool postAvailable = false;
    std::array<std::uint64_t, 11> fields{};
};

std::vector<TransferTimingRecord> ParseTransferTimings(const std::string& raw, size_t count, bool posttransfer)
{
    FTP_TRACE();
    std::vector<TransferTimingRecord> result(count);
    std::istringstream lines(raw);
    std::string line;
    const std::string prefix = "FTPCLIENT_TIMING_";
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, prefix.size(), prefix) != 0) continue;
        const size_t colon = line.find(':', prefix.size());
        std::uint64_t id = 0;
        if (colon == std::string::npos || !TimingUnsigned(line.substr(prefix.size(), colon - prefix.size()), id) || id >= count) continue;
        auto& record = result[static_cast<size_t>(id)];
        if (record.state) { record.state = 2; continue; }
        record.state = 2;
        // A killed process may leave a partially written final marker.
        if (lines.eof()) continue; // require the terminating newline
        std::istringstream values(line.substr(colon + 1));
        std::array<std::string, 11> fields;
        bool ok = true;
        for (auto& field : fields) if (!std::getline(values, field, '|')) { ok = false; break; }
        if (!ok || values.peek() != std::char_traits<char>::eof() || line.back() == '|') continue;
        for (size_t i = 0; i < fields.size(); ++i) {
            if (i == 6 && !posttransfer) { ok = fields[i] == "NA"; }
            else if (i >= 1 && i <= 7) ok = TimingMicroseconds(fields[i], record.fields[i]);
            else ok = TimingUnsigned(fields[i], record.fields[i]);
            if (!ok) break;
        }
        if (!ok || record.fields[0] > 999) continue;
        record.postAvailable = posttransfer;
        record.state = 1;
    }
    return result;
}

void LogCurlTransferDiagnostics(const std::string& raw, const Text& stage,
                                const std::vector<Text>* liveStages, bool enabled,
                                bool posttransfer, DWORD processExit)
{
    FTP_TRACE();
    const size_t count = liveStages ? liveStages->size() : 1;
    FTP_TRACE_VALUE("timing_enabled", enabled);
    FTP_TRACE_VALUE("timing_posttransfer_supported", posttransfer);
    FTP_TRACE_VALUE("timing_process_exit", processExit);
    if (!enabled) return;
    try {
        const auto records = ParseTransferTimings(raw, count, posttransfer);
        size_t expected = 0, valid = 0;
        for (size_t i = 0; i < count; ++i) {
            const unsigned kind = TransferTimingKind(liveStages ? (*liveStages)[i] : stage);
            if (!kind) continue;
            ++expected;
            const auto& r = records[i];
            FTP_TRACE_VALUE("timing_job_index", i);
            FTP_TRACE_VALUE("timing_kind", kind);
            FTP_TRACE_VALUE("timing_record_state", r.state);
            if (r.state != 1) continue;
            ++valid;
            FTP_TRACE_VALUE("timing_exit_code", r.fields[0]);
            FTP_TRACE_VALUE("time_namelookup_us", r.fields[1]);
            FTP_TRACE_VALUE("time_connect_us", r.fields[2]);
            FTP_TRACE_VALUE("time_appconnect_us", r.fields[3]);
            FTP_TRACE_VALUE("time_pretransfer_us", r.fields[4]);
            FTP_TRACE_VALUE("time_starttransfer_us", r.fields[5]);
            FTP_TRACE_VALUE("time_posttransfer_available", r.postAvailable);
            if (r.postAvailable) FTP_TRACE_VALUE("time_posttransfer_us", r.fields[6]);
            FTP_TRACE_VALUE("time_total_us", r.fields[7]);
            FTP_TRACE_VALUE("size_upload_bytes", r.fields[8]);
            FTP_TRACE_VALUE("size_download_bytes", r.fields[9]);
            FTP_TRACE_VALUE("num_connects", r.fields[10]);
        }
        FTP_TRACE_VALUE("timing_expected_records", expected);
        FTP_TRACE_VALUE("timing_valid_records", valid);
    } catch (...) {
        // Diagnostics must not change success, retry, or confirmation semantics.
        FTP_TRACE_VALUE("timing_parse_exception", 1);
    }
}
} // namespace
// END TRANSFER TIMING DIAGNOSTICS


void LogCurlFailure(const Text& stage, DWORD exitCode)
{
    FTP_TRACE();
    if (exitCode != 0)
    {
        if (!stage.empty()) AddLog("curl.error.stage", stage);
        const char* key = "curl.error.other";
        switch (exitCode)
        {
            case 5: case 6: key = "curl.error.dns"; break;
            case 7: key = "curl.error.connect"; break;
            case 9: case 67: key = "curl.error.access"; break;
            case 18: key = "curl.error.partial"; break;
            case 23: case 26: key = "curl.error.io"; break;
            case 28: key = "curl.error.timeout"; break;
            case 35: case 60: case 77: key = "curl.error.tls"; break;
            case 51: case 79: case 90: key = IsSftpSession() ? "curl.error.ssh" : "curl.error.other"; break;
            case 55: case 56: key = "curl.error.network"; break;
            case 78: key = "curl.error.not_found"; break;
        }
        AddLog(key, FromBytes(std::to_string(exitCode)));
    }
}

bool RunSystemCurl(const std::basic_string<TCHAR>& args, std::string& output,
                   const Text& stage, bool reportFailure,
                   ULONGLONG watchdogMs,
                   const std::vector<Text>* liveStages,
                   DWORD* resultCode,
                   std::string* diagnosticOutput,
                   const std::vector<Text>* receiptPaths,
                   bool cancelReadOnly)
{
    FTP_TRACE();
    FTP_TRACE_VALUE("sftp_transport", IsSftpSession());
    FTP_TRACE_VALUE("batch_jobs", liveStages ? liveStages->size() : 1);
    FTP_TRACE_VALUE("command_payload_bytes", args.size() * sizeof(TCHAR));
    FTP_TRACE_VALUE("watchdog_ms", watchdogMs);
    FTP_TRACE_VALUE("report_failure", reportFailure);
    FTP_TRACE_VALUE("receipt_paths", receiptPaths ? receiptPaths->size() : 0);
    FTP_TRACE_VALUE("cancel_read_only", cancelReadOnly);
    if (resultCode) *resultCode = 1; // No process result on early failure.
    const bool timingTransfer = OperationDiagnosticsEnabled() && TransferTimingKind(stage) != 0;
    if (timingTransfer && !liveStages && !diagnosticOutput) SupportsCurlBatchStatus();
    const bool timingEnabled = timingTransfer && !diagnosticOutput && curlVersion.atLeast(7, 75);
    const bool timingPosttransfer = timingEnabled && curlVersion.atLeast(8, 10);
    const RateTime callStart = RateClock();
    DownloadReceiptObserver receipt(receiptPaths);
    output.clear();
    if (diagnosticOutput) diagnosticOutput->clear();
    PumpDownloadMessages();
    if (DownloadCancelled() || (cancelReadOnly && OperationStopRequested())) return FTP_TRACE_RESULT((false));
    if (activeDownload && !stage.empty()) SetDownloadStage(stage);
    const bool transferMeter = activeDownload && activeDownload->rate.started &&
        (stage.compare(0, 5, _T("RETR ")) == 0 || stage.compare(0, 5, _T("STOR ")) == 0);
    const bool deleteMeter = activeDownload && activeDownload->kind == OperationKind::Delete &&
        stage.compare(0, 5, _T("DELE ")) == 0;
    const DeleteLiveCounts deleteBase = deleteMeter ? activeDownload->deleteLive : DeleteLiveCounts{};
    std::vector<int> deleteCodes(deleteMeter && liveStages ? liveStages->size() : 0, -1);
    auto publishDelete = [&](const std::vector<int>& codes, bool final) { FTP_TRACE_NAMED("RunSystemCurl::publishDelete");
        if (!deleteMeter || !activeDownload) return;
        const auto counts = CountDeleteMarkers(codes, final);
        activeDownload->deleteLive = {deleteBase.saved + counts.saved, deleteBase.failed + counts.failed};
        UpdateDownloadProgress(true);
    };
    size_t liveLineStart = 0;
    std::vector<bool> countedStages(activeDownload && liveStages ? liveStages->size() : 0, false);
    auto reportLive = [&]() { FTP_TRACE_NAMED("RunSystemCurl::reportLive");
        if (!activeDownload || !liveStages) return;
        size_t end;
        const std::string prefix = "FTPCLIENT_STATUS_";
        while ((end = output.find('\n', liveLineStart)) != std::string::npos)
        {
            std::string line = output.substr(liveLineStart, end - liveLineStart);
            liveLineStart = end + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.compare(0, prefix.size(), prefix) != 0) continue;
            size_t colon = line.find(':', prefix.size());
            if (colon == std::string::npos) continue;
            std::string id = line.substr(prefix.size(), colon - prefix.size());
            std::string code = line.substr(colon + 1);
            if (id.empty() || id.size() > 5 || id.find_first_not_of("0123456789") != std::string::npos ||
                code.empty() || code.size() > 3 || code.find_first_not_of("0123456789") != std::string::npos) continue;
            size_t i = static_cast<size_t>(std::strtoul(id.c_str(), NULL, 10));
            if (i >= liveStages->size()) continue;
            if (i < countedStages.size() && !countedStages[i])
            {
                countedStages[i] = true;
                ++activeDownload->completedCommands;
            }
            if (receiptPaths) receipt.completed(i);
            if (deleteMeter)
            {
                ObserveDeleteMarker(deleteCodes, i, static_cast<int>(std::strtoul(code.c_str(), NULL, 10)));
                publishDelete(deleteCodes, false);
            }
            if (code != "0" || OperationCommandLogEnabled())
                AddLog(IsSftpSession() ? "log.sftp_operation_result" : "log.operation_result", (*liveStages)[i] + _T(" | curl: ") + FromBytes(code));
            if (i + 1 < liveStages->size()) SetDownloadStage((*liveStages)[i+1]);
        }
        if (receiptPaths) receipt.publish();
    };

    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;

    HANDLE hReadPipe = NULL, hWritePipe = NULL;
    if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0))
    { AddLog("log.curl_failed"); return FTP_TRACE_RESULT((false)); }

    SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFO si = {};
    si.cb = sizeof(STARTUPINFO);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWritePipe;
    si.hStdError = hWritePipe;

    PROCESS_INFORMATION pi = {};

    TCHAR systemDir[MAX_PATH] = {};
    UINT length = GetSystemDirectory(systemDir, MAX_PATH);
    if (!length || length >= MAX_PATH) { CloseHandle(hReadPipe); CloseHandle(hWritePipe); AddLog("log.curl_failed"); return FTP_TRACE_RESULT((false)); }
    Text curlPath = Text(systemDir) + _T("\\curl.exe");
    if (GetFileAttributes(curlPath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        BOOL wow64 = FALSE;
        TCHAR windowsDir[MAX_PATH] = {};
        if (IsWow64Process(GetCurrentProcess(), &wow64) && wow64 &&
            GetWindowsDirectory(windowsDir, MAX_PATH) > 0)
        {
            Text nativeCurl = Text(windowsDir) + _T("\\Sysnative\\curl.exe");
            if (GetFileAttributes(nativeCurl.c_str()) != INVALID_FILE_ATTRIBUTES) curlPath = nativeCurl;
        }
    }
    if (IsSftpSession() && !sftpCurlExecutable.empty()) curlPath = sftpCurlExecutable;
    HANDLE hInput = CreateFile(_T("NUL"), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hInput == INVALID_HANDLE_VALUE) { CloseHandle(hReadPipe); CloseHandle(hWritePipe); AddLog("log.curl_failed"); return FTP_TRACE_RESULT((false)); }
    si.hStdInput = hInput;
    // Initial LIST diagnostics only: keep verbose stderr separate from the
    // listing stdout, so neither parser input nor ordinary transfer jobs change.
    HANDLE hDiagRead = NULL, hDiagWrite = NULL;
    if (diagnosticOutput)
    {
        if (!CreatePipe(&hDiagRead, &hDiagWrite, &sa, 0) ||
            !SetHandleInformation(hDiagRead, HANDLE_FLAG_INHERIT, 0))
        {
            if (hDiagRead) CloseHandle(hDiagRead);
            if (hDiagWrite) CloseHandle(hDiagWrite);
            CloseHandle(hInput); CloseHandle(hReadPipe); CloseHandle(hWritePipe);
            AddLog("log.curl_failed"); return FTP_TRACE_RESULT((false));
        }
        si.hStdError = hDiagWrite;
    }
    Text cmdLine = QuoteArg(curlPath) + _T(" -q -s -S --globoff ") +
        (diagnosticOutput && OperationDiagnosticsEnabled() ? _T("--verbose ") : _T("")) + args;
    // Batch format is already embedded by the builders. A single STOR/RETR has no write-out.
    if (timingEnabled && !liveStages)
        cmdLine += _T(" --write-out ") + QuoteArg(TransferTimingMarker(_T("0"), timingPosttransfer));
    std::vector<TCHAR> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back(_T('\0'));

    const RateTime commandStart = RateClock();
    BOOL success = CreateProcess(
        curlPath.c_str(), cmdBuf.data(), NULL, NULL, TRUE,
        CREATE_NO_WINDOW, NULL, NULL, &si, &pi
    );

    CloseHandle(hWritePipe);
    CloseHandle(hInput);
    if (hDiagWrite) CloseHandle(hDiagWrite);

    if (!success)
    {
        if (hDiagRead) CloseHandle(hDiagRead);
        CloseHandle(hReadPipe);
        AddLog("log.curl_failed");
        return FTP_TRACE_RESULT((false));
    }

    bool measuredCommand = BeginCommandMeasurement(stage, liveStages, commandStart);
    const auto finishMeasuredCommand = [&]() {
        FTP_TRACE_NAMED("RunSystemCurl::finishMeasuredCommand");
        if (measuredCommand) { EndCommandMeasurement(RateClock()); measuredCommand = false; }
    };

    // Drain the pipe without an unbounded blocking ReadFile/Wait. A stalled
    // connection is also bounded by curl's own per-transfer timeouts.
    char buffer[4096];
    const ULONGLONG started = GetTickCount64();
    bool timedOut = false, cancelled = false;
    const size_t diagnosticLimit = 128 * 1024;
    bool diagnosticTruncated = false;
    auto drainDiagnostic = [&]() -> bool { FTP_TRACE_NAMED("RunSystemCurl::drainDiagnostic");
        if (!hDiagRead) return false;
        DWORD available = 0, count = 0;
        if (!PeekNamedPipe(hDiagRead, NULL, 0, NULL, &available, NULL) || !available) return false;
        if (!ReadFile(hDiagRead, buffer, (std::min)(available, static_cast<DWORD>(sizeof(buffer))), &count, NULL) || !count)
            return false;
        size_t keep = (std::min)(static_cast<size_t>(count), diagnosticLimit - diagnosticOutput->size());
        diagnosticOutput->append(buffer, keep);
        if (keep < count) diagnosticTruncated = true;
        return true;
    };
    for (;;)
    {
        PumpDownloadMessages();
        if (receiptPaths) receipt.poll();
        if (DownloadCancelled() || (cancelReadOnly && OperationStopRequested()))
        {
            cancelled = true;
            TerminateProcess(pi.hProcess, 42);
            WaitForSingleObject(pi.hProcess, 2000);
            // Preserve any complete write-out markers already in the pipe.
            DWORD pending = 0;
            while (PeekNamedPipe(hReadPipe, NULL, 0, NULL, &pending, NULL) && pending)
            {
                DWORD read = 0;
                if (!ReadFile(hReadPipe, buffer, (std::min)(pending, static_cast<DWORD>(sizeof(buffer))), &read, NULL) || !read) break;
                output.append(buffer, read);
            }
            break;
        }
        if (GetTickCount64() - started >= watchdogMs)
        {
            timedOut = true;
            TerminateProcess(pi.hProcess, 28);
            WaitForSingleObject(pi.hProcess, 2000);
            break;
        }
        const bool diagnosticRead = drainDiagnostic();
        DWORD available = 0;
        if (PeekNamedPipe(hReadPipe, NULL, 0, NULL, &available, NULL) && available)
        {
            DWORD bytesRead = 0;
            DWORD amount = available < sizeof(buffer) ? available : static_cast<DWORD>(sizeof(buffer));
            if (ReadFile(hReadPipe, buffer, amount, &bytesRead, NULL) && bytesRead)
            { output.append(buffer, bytesRead); reportLive(); continue; }
        }
        if (diagnosticRead) continue;
        DWORD wait = WaitForSingleObject(pi.hProcess, 25);
        if (wait == WAIT_OBJECT_0)
        {
            // The first observed exit stops the execution clock. Any remaining
            // pipe output and final byte confirmation use the frozen timestamp.
            if (measuredCommand) finishMeasuredCommand();
            // Output may have arrived just before the process exited.
            if (PeekNamedPipe(hReadPipe, NULL, 0, NULL, &available, NULL) && available) continue;
            if (drainDiagnostic()) continue;
            break;
        }
        if (wait == WAIT_FAILED) { TerminateProcess(pi.hProcess, 1); break; }
    }
    // Stop before final payload observations, verification and status rendering.
    if (measuredCommand) finishMeasuredCommand();
    DWORD exitCode = 1;
    if (cancelled) exitCode = 42;
    else if (timedOut) exitCode = 28;
    else if (!GetExitCodeProcess(pi.hProcess, &exitCode)) exitCode = 1;

    if (transferMeter) reportLive(); // includes complete markers drained on cancellation
    if (receiptPaths) receipt.finish();

    if (deleteMeter)
    {
        // Use the same final status parser as the mutation runner. Missing or
        // duplicate status markers are never counted as successful deletes.
        if (liveStages) publishDelete(ParseBatchStatuses(output, liveStages->size()), true);
        else publishDelete(std::vector<int>{static_cast<int>(exitCode)}, true);
    }

    if (hDiagRead)
    {
        // Also collect the last error text after a timeout or cancellation.
        while (drainDiagnostic()) {}
        CloseHandle(hDiagRead);
        if (diagnosticTruncated) *diagnosticOutput += "\n[trace truncated]\n";
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hReadPipe);

    if (activeDownload)
    {
        if (!stage.empty() && !liveStages && !cancelled) ++activeDownload->completedCommands;
        const auto elapsed = RateClock() - callStart;
        if (stage.compare(0, 5, _T("RETR ")) == 0)
        { ++activeDownload->retrProcesses; activeDownload->retrDuration += elapsed; }
        else if (stage.compare(0, 4, _T("LIST")) == 0 || stage.compare(0, 4, _T("NLST")) == 0 || stage.compare(0, 4, _T("MLSD")) == 0)
        { ++activeDownload->listingProcesses; activeDownload->listingDuration += elapsed; }
        else if (stage.compare(0, 5, _T("STOR ")) == 0 || stage.compare(0, 5, _T("DELE ")) == 0 ||
                 stage.compare(0, 4, _T("MKD ")) == 0 || stage.compare(0, 4, _T("RMD ")) == 0 ||
                 stage.compare(0, 10, _T("SITE CHMOD")) == 0)
        { ++activeDownload->mutationProcesses; activeDownload->mutationDuration += elapsed; }
    }
    // Run after the execution clock and existing receipt/status handling are complete.
    // Do not feed these fields to Measurement, nor alter the result code.
    if (timingTransfer) LogCurlTransferDiagnostics(output, stage, liveStages, timingEnabled, timingPosttransfer, exitCode);
    if (activeDownload && !stage.empty() && !liveStages && !cancelled &&
        (exitCode != 0 || OperationCommandLogEnabled()))
        AddLog(IsSftpSession() ? "log.sftp_operation_result" : "log.operation_result", stage + _T(" | curl: ") + FromBytes(std::to_string(exitCode)));
    FTP_TRACE_VALUE("curl_exit_code", exitCode);
    FTP_TRACE_VALUE("response_bytes", output.size());
    if (resultCode) *resultCode = exitCode;
    if (reportFailure && !cancelled) LogCurlFailure(stage, exitCode);
    return FTP_TRACE_RESULT((exitCode == 0));
}

// Below CreateProcess's 32767-character limit.

void SetSftpCurlExecutable(const Text& path)
{
    FTP_TRACE();
    if (sftpCurlExecutable != path) { sftpCurlExecutable = path; curlVersionChecked = false; curlVersion = CurlVersionInfo{}; }
}

bool SupportsSftp()
{
    FTP_TRACE();
    std::string raw;
    if (!RunSystemCurl(_T("--version"), raw, Text(), false, 15000)) return FTP_TRACE_RESULT((false));
    curlVersion = ParseCurlVersionInfo(raw); curlVersionChecked = true;
    const bool supported = curlVersion.atLeast(7, 80) && CurlAdvertisesSftp(raw);
    FTP_TRACE_VALUE("sftp_supported", supported);
    return FTP_TRACE_RESULT((supported));
}

bool SupportsCurlBatchStatus()
{
    FTP_TRACE();
    if (!curlVersionChecked) {
        std::string raw;
        if (!RunSystemCurl(_T("--version"), raw, Text(), false, 15000)) {
            if (!DownloadCancelled()) curlVersionChecked = true;
            FTP_TRACE_VALUE("curl_version_probe_failed", 1);
            return FTP_TRACE_RESULT((false));
        }
        curlVersion = ParseCurlVersionInfo(raw);
        curlVersionChecked = true;
        FTP_TRACE_VALUE("curl_version_known", curlVersion.known);
        FTP_TRACE_VALUE("curl_version_major", curlVersion.major);
        FTP_TRACE_VALUE("curl_version_minor", curlVersion.minor);
        FTP_TRACE_VALUE("curl_version_patch", curlVersion.patch);
        FTP_TRACE_VALUE("curl_timing_supported", curlVersion.atLeast(7, 75));
        FTP_TRACE_VALUE("curl_posttransfer_supported", curlVersion.atLeast(8, 10));
    }
    return FTP_TRACE_RESULT((curlVersion.atLeast(7, 75))); // %{exitcode} since 7.75.0.
}

Text BatchSegment(const CurlJob& job, size_t index)
{
    FTP_TRACE();
    Text marker = _T("%{stderr}\\n");
    marker += _T("FTPCLIENT_STATUS_") + FromBytes(std::to_string(index)) + _T(":%{exitcode}\\n");
    if (OperationDiagnosticsEnabled() && TransferTimingKind(job.stage) && curlVersion.atLeast(7, 75))
        marker += TransferTimingMarker(FromBytes(std::to_string(index)), curlVersion.atLeast(8, 10));
    return _T("--globoff --write-out ") + QuoteArg(marker) + _T(" ") + job.args;
}

std::vector<int> ParseBatchStatuses(const std::string& raw, size_t count)
{
    FTP_TRACE();
    // -1: missing, -2: duplicate or invalid. Never treat missing as success.
    std::vector<int> codes(count, -1);
    std::istringstream lines(raw);
    std::string line;
    const std::string prefix = "FTPCLIENT_STATUS_";
    while (std::getline(lines, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, prefix.size(), prefix) != 0) continue;
        size_t colon = line.find(':', prefix.size());
        if (colon == std::string::npos) continue;
        std::string id = line.substr(prefix.size(), colon - prefix.size()), code = line.substr(colon + 1);
        if (id.empty() || id.size() > 5 || id.find_first_not_of("0123456789") != std::string::npos) continue;
        size_t index = static_cast<size_t>(std::strtoul(id.c_str(), NULL, 10));
        if (index >= count) continue;
        if (codes[index] != -1 || code.empty() || code.size() > 3 || code.find_first_not_of("0123456789") != std::string::npos)
            codes[index] = -2;
        else codes[index] = static_cast<int>(std::strtoul(code.c_str(), NULL, 10));
    }
    return codes;
}

std::vector<bool> RunCurlJobs(const std::vector<CurlJob>& jobs)
{
    FTP_TRACE();
    std::vector<bool> results(jobs.size(), false);
    const bool batch = jobs.size() > 1 && SupportsCurlBatchStatus();
    FTP_TRACE_VALUE("jobs", jobs.size());
    FTP_TRACE_VALUE("batching", batch);
    for (size_t first = 0; first < jobs.size();)
    {
        if (jobs[first].args.empty()) { AddLog("log.invalid_name", jobs[first].stage); ++first; continue; }
        size_t end = first + 1; // Finish the already scheduled mutation batch.
        Text command;
        if (batch)
        {
            command = BatchSegment(jobs[first], 0);
            while (end < jobs.size() && end - first < CURL_BATCH_LIMIT && !jobs[end].args.empty())
            {
                Text segment = _T(" --next ") + BatchSegment(jobs[end], end - first);
                if (command.size() + segment.size() > CURL_BATCH_COMMAND_LIMIT) break;
                command += segment;
                ++end;
            }
        }
        std::string raw;
        if (end == first + 1)
            results[first] = RunSystemCurl(jobs[first].args, raw, jobs[first].stage, true, jobs[first].watchdogMs);
        else
        {
            // No --fail-early: collect an independent result for each item.
            ULONGLONG watchdogMs = 0;
            for (size_t i = first; i < end; ++i) watchdogMs += jobs[i].watchdogMs;
            std::vector<Text> stages;
            for (size_t i = first; i < end; ++i) stages.push_back(jobs[i].stage);
            RunSystemCurl(command, raw, jobs[first].stage, false, watchdogMs, &stages);
            auto codes = ParseBatchStatuses(raw, end - first);
            for (size_t i = first; i < end; ++i)
            {
                const int code = codes[i - first];
                results[i] = code == 0;
                if (code != 0 && !DownloadCancelled()) LogCurlFailure(jobs[i].stage, code < 0 ? 1 : static_cast<DWORD>(code));
            }

        }
        first = end;
    }
    return results;
}


DownloadCurlJob MakeDownloadCurlJob(const Text& remote, const Text& temp)
{
    FTP_TRACE();
    DownloadCurlJob job;
    Text auth = BuildCurlAuthAndUrl(remote, &job.options, &job.url);
    job.output = QuoteArg(temp);
    job.tempPath = temp;
    job.original = {_T("-o ") + job.output + _T(" ") + auth, _T("RETR ") + remote, 3660000ULL};
    return job;
}

Text DownloadBatchPrefix(const Text& options)
{
    FTP_TRACE();
    Text marker = _T("%{stderr}\\nFTPCLIENT_STATUS_%{urlnum}:%{exitcode}\\n");
    if (OperationDiagnosticsEnabled() && curlVersion.atLeast(7, 75)) marker += TransferTimingMarker(_T("%{urlnum}"), curlVersion.atLeast(8, 10));
    return (options.compare(0, 13, _T("--proto =sftp")) == 0 ? Text(_T("--fail-early --write-out ")) : Text(_T("--fail-early --ftp-method singlecwd --write-out "))) + QuoteArg(marker) + _T(" ") + options;
}

Text DownloadBatchItem(const DownloadCurlJob& job)
{
    FTP_TRACE();
    return _T(" --url ") + job.url + _T(" -o ") + job.output;
}

namespace {
// A failed attempt can leave a partial output. Reset before retrying so a
// fresh receipt ledger observes only bytes received by this invocation.
bool ResetDownloadOutput(const Text& path)
{
    FTP_TRACE();
    HANDLE h = CreateFile(path.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                          FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) return FTP_TRACE_RESULT((false));
    BY_HANDLE_FILE_INFORMATION info = {};
    bool ok = GetFileInformationByHandle(h, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) && SetEndOfFile(h);
    CloseHandle(h);
    return FTP_TRACE_RESULT((ok));
}
}

bool RunOneDownload(const DownloadCurlJob& job)
{
    FTP_TRACE();
    if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
    const std::vector<Text> paths{job.tempPath};
    std::string raw;
    if (!ResetDownloadOutput(job.tempPath)) { AddLog("log.temp_failed", job.tempPath); return FTP_TRACE_RESULT((false)); }
    if (IsSftpSession()) return FTP_TRACE_RESULT((RunSystemCurl(job.original.args, raw, job.original.stage, true,
                               job.original.watchdogMs, nullptr, nullptr, nullptr, &paths)));
    // One CWD for the full parent path rather than one CWD per component.
    // A server that rejects this method gets the unchanged 1.0.9 command.
    FTP_TRACE_VALUE("fast_cwd_allowed", !activeDownload || activeDownload->fastCwdAllowed);
    if (!activeDownload || activeDownload->fastCwdAllowed)
    {
        if (RunSystemCurl(_T("--ftp-method singlecwd ") + job.original.args, raw,
                          job.original.stage, false, job.original.watchdogMs,
                          nullptr, nullptr, nullptr, &paths)) return FTP_TRACE_RESULT((true));
        if (DownloadCancelled()) return FTP_TRACE_RESULT((false));
        if (activeDownload) activeDownload->fastCwdAllowed = false;
        AddLog("log.download_cwd_fallback");
        if (!ResetDownloadOutput(job.tempPath)) { AddLog("log.temp_failed", job.tempPath); return FTP_TRACE_RESULT((false)); }
    }
    return FTP_TRACE_RESULT((RunSystemCurl(job.original.args, raw, job.original.stage, true, job.original.watchdogMs,
                         nullptr, nullptr, nullptr, &paths)));
}

std::vector<bool> RunDownloadJobs(const std::vector<DownloadCurlJob>& jobs)
{
    FTP_TRACE();
    std::vector<bool> results(jobs.size(), false);
    bool batching = jobs.size() > 1 && (!activeDownload ||
        (activeDownload->batchDownloadAllowed && activeDownload->fastCwdAllowed)) && SupportsCurlBatchStatus();
    FTP_TRACE_VALUE("jobs", jobs.size());
    FTP_TRACE_VALUE("batching", batching);
    for (size_t first = 0; first < jobs.size() && !DownloadCancelled();)
    {
        size_t end = first;
        Text command;
        if (batching)
        {
            command = DownloadBatchPrefix(jobs[first].options);
            while (end < jobs.size() && end - first < CURL_BATCH_LIMIT && jobs[end].options == jobs[first].options)
            {
                Text item = DownloadBatchItem(jobs[end]);
                if (command.size() + item.size() > CURL_BATCH_COMMAND_LIMIT) break;
                command += item;
                ++end;
            }
        }
        FTP_TRACE_VALUE("batch_size", end - first);
        if (end - first < 2)
        {
            results[first] = RunOneDownload(jobs[first]);
            if (activeDownload && !activeDownload->fastCwdAllowed) batching = false;
            ++first;
            continue;
        }
        std::string raw;
        ULONGLONG watchdog = 0;
        for (size_t i = first; i < end; ++i) watchdog += jobs[i].original.watchdogMs;
        std::vector<Text> stages, paths;
        for (size_t i = first; i < end; ++i) { stages.push_back(jobs[i].original.stage); paths.push_back(jobs[i].tempPath); }
        bool processOk = RunSystemCurl(command, raw, jobs[first].original.stage + _T(" ... (x") +
            FromBytes(std::to_string(end-first)) + _T(")"), false, watchdog, &stages, nullptr, nullptr, &paths);
        auto codes = ParseBatchStatuses(raw, end - first);
        bool allOk = processOk;
        for (size_t i = first; i < end; ++i)
        {
            int code = codes[i-first];
            results[i] = code == 0;
            if (!results[i]) allOk = false;
            // Missing markers after --fail-early mean not attempted, not failed.
            if (code > 0 && !DownloadCancelled()) LogCurlFailure(jobs[i].original.stage, static_cast<DWORD>(code));
        }
        FTP_TRACE_VALUE("batch_all_ok", allOk);
        if (!allOk && !DownloadCancelled())
        {
            batching = false;
            if (activeDownload) activeDownload->batchDownloadAllowed = false;
            AddLog("log.download_batch_fallback");
            for (size_t i = first; i < end && !DownloadCancelled(); ++i)
                if (!results[i]) results[i] = RunOneDownload(jobs[i]);
        }
        first = end;
    }
    return results;
}

// BEGIN REMOTE MUTATION JOB
CurlJob RemoteMutationJob(const TCHAR* verb, const Text& path)
{
    FTP_TRACE();
    if (path.size() <= 1 || path[0] != _T('/')) return {};
    if (IsSftpSession())
    {
        const Text command = SftpMutation(verb, path);
        if (command.empty()) return {};
        return {_T("--head -o NUL -Q ") + QuoteArg(command) + _T(" ") + BuildCurlAuthAndUrl(_T("/")), Text(verb) + path, 135000};
    }
    return {_T("--head -Q ") + QuoteArg(Text(verb) + path.substr(1)) + _T(" ") + BuildCurlAuthAndUrl(_T("/")), Text(verb) + path, 135000};
}

CurlJob RemoteModeJob(const Text& path, const Text& mode)
{
    FTP_TRACE();
    // Mode has already been decided by CompareModule. Validate wire syntax only.
    if ((mode.size() != 3 && mode.size() != 4) || mode.find_first_not_of(_T("01234567")) != Text::npos) return {};
    const Text verb = _T("SITE CHMOD ") + mode + _T(" ");
    return RemoteMutationJob(verb.c_str(), path);
}
// END REMOTE MUTATION JOB

bool RemoteCommand(const TCHAR* verb, const Text& path)
{
    FTP_TRACE();
    auto job = RemoteMutationJob(verb, path);
    if (job.args.empty()) return FTP_TRACE_RESULT(false);
    std::string output;
    return FTP_TRACE_RESULT(RunSystemCurl(job.args, output, job.stage, true, job.watchdogMs));
}

std::vector<bool> ApplyRemoteModes(const std::vector<std::pair<Text, Text>>& changes)
{
    FTP_TRACE();
    std::vector<CurlJob> jobs;
    jobs.reserve(changes.size());
    for (const auto& change : changes) jobs.push_back(RemoteModeJob(change.first, change.second));
    return RunCurlJobs(jobs);
}
