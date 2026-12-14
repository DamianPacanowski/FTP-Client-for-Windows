#pragma once
#include "AppState.h"

std::basic_string<TCHAR> EncodeHex(const std::basic_string<TCHAR>& input);
std::basic_string<TCHAR> DecodeHex(const std::basic_string<TCHAR>& hex);
Text QuoteArg(const Text& arg);
std::basic_string<TCHAR> BuildCurlAuthAndUrl(const std::basic_string<TCHAR>& remoteSubPath,
                                              Text* commonOptions = nullptr, Text* quotedUrl = nullptr);
std::string SanitizeConnectTrace(const std::string& raw, const std::vector<std::string>& secrets);
bool IsSafeLocalName(const Text& name);
bool IsSafeRemoteName(const Text& name);
