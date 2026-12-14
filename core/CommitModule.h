#pragma once
#include "AppState.h"

void PrepareDownloadTargets(const DownloadPlan& plan, const Text& localBase,
                            std::vector<DownloadEntryState>& states);
bool CommitDownloadedFile(const DownloadPlan::Entry& entry, DownloadEntryState& state);
bool CommitDownloadedMode(const DownloadPlan::Entry& entry, const DownloadEntryState& state);
bool DiscardDownloadStage(DownloadEntryState& state);
void CleanupDownloadStages(std::vector<DownloadEntryState>& states);

bool WriteLocalMode(const Text& path, const Text& requested);
bool SyncLocalMode(const Text& local, const Text& mode);
