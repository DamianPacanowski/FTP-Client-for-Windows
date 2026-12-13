#pragma once
#include "../core/AppState.h"

bool DeleteLocalTree(const Text& path, bool directory, unsigned depth = 0);
bool ConfirmDeletion(HWND hwnd, bool remote, const std::vector<SelectedEntry>& entries);
void DeleteLocalSelected(HWND hwnd);
CurlJob RemoteDeleteJob(const Text& path);
std::vector<bool> DeleteRemoteGroup(const Text& parent, const std::vector<TreeEntry>& entries, const OperationTreePlan& plan, unsigned depth = 0);
void DeleteRemoteSelected(HWND hwnd);
