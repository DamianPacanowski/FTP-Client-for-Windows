#pragma once
#include "AppState.h"

bool MatchesOperationPlan(const OperationTreePlan& plan, const Text& path,
                          const std::vector<TreeEntry>& actual);

// Called only after the RETR phase has ended. No FTP commands are issued.
void CompareDownloadedTree(const DownloadPlan& plan, const Text& localBase, std::vector<DownloadEntryState>& states);
