#pragma once
#include "../core/AppState.h"

bool FinalizeUploadMode(const Text& local, const Text& remote, bool directory,
                        const RemoteModeInfo& before, const Text& localMode,
                        RemoteListingCache* afterCache, RemoteModeInfo* observedAfter = nullptr);
std::vector<bool> UploadGroup(const Text& localParent, const Text& remoteParent,
                              const std::vector<TreeEntry>& entries, const OperationTreePlan& plan, unsigned depth = 0, bool parentAlreadyExisted = true);
void UploadFile();
