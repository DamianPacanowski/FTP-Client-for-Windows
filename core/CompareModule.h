#pragma once
#include "AppState.h"

bool MatchesOperationPlan(const OperationTreePlan& plan, const Text& path,
                          const std::vector<TreeEntry>& actual);
// Read-only checks; never write, move or delete files, or change permissions.
bool CompareStagedFile(const DownloadPlan& plan, const Text& localBase, size_t index,
                       const DownloadEntryState& state);
bool ComparePublishedSize(const DownloadPlan::Entry& entry);
bool CompareLocalMode(const DownloadPlan::Entry& entry);
bool CompareDirectorySafe(const DownloadPlan& plan, const Text& localBase, size_t index);
bool CompareDirectoryChildren(const DownloadPlan& plan, size_t index,
                              const std::vector<size_t>& childIndexes);

Text NormalizeMode(const Text& value);
ModeDecision CHMOD(OperationKind operation, bool directory, bool exists, const Text& local, const Text& remote);
ModeDecision CHMOD(const Text& requested, const Text& previous, bool remote);
bool PrepareUploadModes(const Text& localParent, const Text& remoteParent,
                        const std::vector<TreeEntry>& entries, const OperationTreePlan& plan,
                        const std::map<Text, RemoteModeInfo>& snapshot, std::map<Text, UploadWork>& prepared,
                        unsigned depth = 0, bool parentExisted = true);
bool PrepareDownloadModes(const DownloadPlan& plan, std::vector<DownloadEntryState>& states);
