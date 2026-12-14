#pragma once
#include "AppState.h"

void LogCurlFailure(const Text& stage, DWORD exitCode);
bool RunSystemCurl(const std::basic_string<TCHAR>& args, std::string& output,
                   const Text& stage = Text(), bool reportFailure = true,
                   ULONGLONG watchdogMs = 3660000ULL,
                   const std::vector<Text>* liveStages = nullptr,
                   DWORD* resultCode = nullptr,
                   std::string* diagnosticOutput = nullptr,
                   const std::vector<Text>* receiptPaths = nullptr,
                   bool cancelReadOnly = false);
bool SupportsCurlBatchStatus();
Text BatchSegment(const CurlJob& job, size_t index);
std::vector<int> ParseBatchStatuses(const std::string& raw, size_t count);
std::vector<bool> RunCurlJobs(const std::vector<CurlJob>& jobs);

DownloadCurlJob MakeDownloadCurlJob(const Text& remote, const Text& temp);
Text DownloadBatchPrefix(const Text& options);
Text DownloadBatchItem(const DownloadCurlJob& job);
bool RunOneDownload(const DownloadCurlJob& job);
std::vector<bool> RunDownloadJobs(const std::vector<DownloadCurlJob>& jobs);
bool RemoteCommand(const TCHAR* verb, const Text& path);

void SetSftpCurlExecutable(const Text& path);
bool SupportsSftp();

CurlJob RemoteMutationJob(const TCHAR* verb, const Text& path);
CurlJob RemoteModeJob(const Text& path, const Text& mode);
std::vector<bool> ApplyRemoteModes(const std::vector<std::pair<Text, Text>>& changes);
