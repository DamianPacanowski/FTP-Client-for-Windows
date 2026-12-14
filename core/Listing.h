#pragma once
#include "AppState.h"

std::vector<PanelRow> ReadLocalPanelRows(const Text& path);
bool ReadRemotePanelRows(const Text& path, bool allowPassiveFallback, std::vector<PanelRow>& rows);
std::basic_string<TCHAR> BuildLocalFullPath(const TCHAR* name);
Text JoinPath(const Text& parent, const Text& name, TCHAR separator);
bool ReadLocalChildren(const Text& path, std::vector<TreeEntry>& entries);
bool IsEmptyUnixListing(const std::string& raw);
bool ReadRemoteChildren(const Text& path, std::vector<TreeEntry>& children, RemoteListingCache* cache = nullptr);
// Source snapshot only; readSizes requests local file size metadata.
bool BuildOperationTree(const Text& parent, const std::vector<TreeEntry>& entries,
                        bool remote, bool readSizes, OperationTreePlan& plan);
bool LookupRemoteModeListing(const Text& parent, const Text& name, bool all, RemoteModeInfo& info, RemoteListingCache* cache);
bool LookupRemoteMode(const Text& path, RemoteModeInfo& info, RemoteListingCache* cache = nullptr);
// One read-only initial snapshot; the optional panel is decoded from the same raw reply.
bool ReadUploadSnapshot(const Text& localParent, const Text& remoteParent,
                        const std::vector<TreeEntry>& entries, const OperationTreePlan& plan,
                        std::map<Text, RemoteModeInfo>& snapshot, std::vector<PanelRow>* panel = nullptr);
bool ReadUploadBefore(const Text& path, bool parentAlreadyExisted,
                      const std::map<Text, RemoteModeInfo>& snapshot, RemoteModeInfo& before);
bool ReadUploadSourceSize(const Text& path, ByteCount& bytes);
// Mutation acknowledgements update the operation-local model without FTP reads.
void RecordUploadFileResult(std::map<Text, RemoteModeInfo>& snapshot, const Text& path,
                            bool sent, ByteCount bytes, bool bytesKnown, const RemoteModeInfo& before);
void RecordUploadDirectoryResult(std::map<Text, RemoteModeInfo>& snapshot, const Text& path,
                                 bool created, const RemoteModeInfo& before);
void RecordUploadModeResult(std::map<Text, RemoteModeInfo>& snapshot, const Text& path,
                            bool acknowledged, const Text& mode);
void UpdateUploadPanelRows(const Text& parent, const std::map<Text, RemoteModeInfo>& snapshot,
                           std::vector<PanelRow>& rows);
bool VerifyRemoteSelection(const std::vector<SelectedEntry>& entries, RemoteListingCache* cache = nullptr,
                           std::map<Text, ByteCount>* fileSizes = nullptr);

// Delete: one initial snapshot, then a journal of acknowledged removals.
bool ReadDeleteSnapshot(const Text& parent, const std::vector<SelectedEntry>& entries,
                        OperationTreePlan& plan, std::vector<size_t>& indexes,
                        std::vector<PanelRow>& panel);
const std::vector<TreeEntry>* ReadDeleteChildren(const OperationTreePlan& plan, const Text& path);
void RecordDeleteResult(std::vector<Text>& removed, const Text& path, bool acknowledged);
void UpdateDeletePanelRows(const Text& parent, const std::vector<Text>& removed, std::vector<PanelRow>& panel);

// Read-only manifest of all selected remote objects. No local writes.
bool BuildDownloadPlan(const Text& remoteParent, const Text& localParent,
                       const std::vector<SelectedEntry>& selected, DownloadPlan& plan);


bool ReadSftpEditSnapshot(const Text& parent, const std::vector<Text>& names,
                          std::map<Text, RemoteModeInfo>& snapshot, std::vector<PanelRow>& panel);
void RecordSftpEditRow(std::vector<PanelRow>& panel, const Text& name, bool directory,
                        bool created, bool acknowledged, const Text& mode);

Text ParseUnixMode(const std::string& perms);
Text LocalModeStream(const Text& path);
Text ReadLocalMode(const Text& path);

bool ReadRemoteEditSnapshot(const Text& parent, const std::vector<Text>& names, std::map<Text, RemoteModeInfo>& snapshot, std::vector<PanelRow>& panel);
