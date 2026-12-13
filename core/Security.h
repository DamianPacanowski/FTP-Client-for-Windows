#pragma once
#include "AppState.h"

std::basic_string<TCHAR> EncodeHex(const std::basic_string<TCHAR>& input);
std::basic_string<TCHAR> DecodeHex(const std::basic_string<TCHAR>& hex);
Text QuoteArg(const Text& arg);
std::basic_string<TCHAR> BuildCurlAuthAndUrl(const std::basic_string<TCHAR>& remoteSubPath,
                                              Text* commonOptions = nullptr, Text* quotedUrl = nullptr);
Text NormalizeMode(const Text& value);
Text ParseUnixMode(const std::string& perms);
Text LocalModeStream(const Text& path);
Text ReadLocalMode(const Text& path);
bool WriteLocalMode(const Text& path, const Text& requested);
std::string SanitizeConnectTrace(const std::string& raw, const std::vector<std::string>& secrets);
bool IsSafeLocalName(const Text& name);
bool IsSafeRemoteName(const Text& name);
bool ApplyRemoteMode(const Text& path, const Text& requested);
bool VerifyRemoteMode(const Text& path, bool directory, const Text& requested, RemoteListingCache* cache = nullptr);
bool SetRemoteMode(const Text& path, bool directory, const Text& requested);
bool SyncLocalMode(const Text& local, const Text& mode);

bool FinishUploadMode(const UploadWork& work, bool directory, std::map<Text, RemoteModeInfo>& snapshot);
