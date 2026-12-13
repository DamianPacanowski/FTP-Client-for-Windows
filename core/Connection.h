#pragma once
#include "AppState.h"

bool ReadInitialListingWithTrace(const Text& dirPath, std::string& rawOutput, DWORD& code);
void ConnectServer();
void DisconnectServer();

bool IsSftpSession();
extern Text sftpPrivateKey, sftpHostFingerprint;
