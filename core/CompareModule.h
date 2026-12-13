#pragma once
#include "AppState.h"

bool MatchesOperationPlan(const OperationTreePlan& plan, const Text& path,
                          const std::vector<TreeEntry>& actual);
// Read-only checks; never write, move or delete files, or change permissions.
void LogDownloadModeComparison(const DownloadPlan::Entry& entry, bool exists);
bool CompareStagedFile(const DownloadPlan& plan, const Text& localBase, size_t index,
                       const DownloadEntryState& state);
bool ComparePublishedSize(const DownloadPlan::Entry& entry);
bool CompareLocalMode(const DownloadPlan::Entry& entry);
bool CompareDirectorySafe(const DownloadPlan& plan, const Text& localBase, size_t index);
bool CompareDirectoryChildren(const DownloadPlan& plan, size_t index,
                              const std::vector<size_t>& childIndexes);
