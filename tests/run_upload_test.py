#!/usr/bin/env python3
"""Compile actual Upload coordinator, transport builder, CHMOD and indexed lookup.
The server/filesystem/GUI are deterministic test doubles, not Windows APIs.
"""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ftp-upload-test-') as tmp:
    temp=Path(tmp)
    app=(root/'core/AppState.h').read_text()
    types=app[app.index("enum FileKind"):app.index("struct FtpProfile")]+app[app.index('struct SelectedEntry'):app.index('// The editor is a native EDIT')]+app[app.index('struct ModeDecision'):app.index('extern HWND hProfile')]
    (temp/'UploadTypes.inc').write_text(types)
    listing=(root/'core/Listing.cpp').read_text()
    transport=(root/'operations/DownloadModule.cpp').read_text()
    helper=transport[transport.index('Text BuildRemoteListingUrl('):transport.index('void PrefetchListingPair(')]
    reader=helper+transport[transport.index('bool ReadRemoteListing('):transport.index('// Retry only a read-only initial LIST.')]
    lookup=listing[listing.index('// BEGIN INDEXED MODE LOOKUP'):listing.index('bool VerifyRemoteSelection(')]
    panel=listing[listing.index("namespace {\nvoid ParseRemotePanelRows"):listing.index("bool ReadRemotePanelRows(")]
    delete_snapshot=listing[listing.index('bool ReadDeleteSnapshot('):listing.index('namespace {\n// This pass is complete')]
    tree=listing[listing.index('bool IsEmptyUnixListing('):listing.index('// BEGIN INDEXED MODE LOOKUP')]
    (temp/'UploadListing.inc').write_text(reader+panel+lookup+tree+delete_snapshot)
    compareSource=(root/'core/CompareModule.cpp').read_text()
    decision=compareSource[compareSource.index('// BEGIN CHMOD DECISION'):compareSource.index('// END CHMOD DECISION')]
    (temp/'UploadSecurity.inc').write_text(listing[listing.index('Text ParseUnixMode('):listing.index('Text LocalModeStream(')])
    (temp/'UploadMode.inc').write_text(decision+compareSource[compareSource.index('// BEGIN UPLOAD MODE PREPARATION'):compareSource.index('// END UPLOAD MODE PREPARATION')])
    curl=(root/'core/CurlModule.cpp').read_text()
    (temp/'UploadCurl.inc').write_text(curl[curl.index('// BEGIN REMOTE MUTATION JOB'):curl.index('// END REMOTE MUTATION JOB')]+curl[curl.index('std::vector<bool> ApplyRemoteModes('):])
    coordinator=(root/'core/OperationModule.cpp').read_text().split('// BEGIN UPLOAD COORDINATION',1)[1].split('// END UPLOAD COORDINATION',1)[0]
    for forbidden in ('PrepareUploadVerification(', 'LookupRemoteMode(', 'ReadRemoteListing(', 'PrefetchListingPair(', 'VerifyRemoteMode('):
        assert forbidden not in coordinator, forbidden
    entry=(root/'core/OperationModule.cpp').read_text().split('void UploadFile()',1)[1].split('// DeleteFile',1)[0]
    assert 'LoadRemoteDirectory(' not in entry and 'UpdateUploadPanelRows(' in entry
    compare=(root/'core/CompareModule.cpp').read_text().split('\n',1)[1].split('namespace {',1)[0]
    upload=(root/'operations/UploadModule.cpp').read_text().split('\n',1)[1]
    (temp/'UploadCoordinator.inc').write_text(compare+upload+coordinator)
    exe=temp/('upload_test.exe' if os.name=='nt' else 'upload_test')
    subprocess.run([os.environ.get('CXX','g++'),'-DFTP_PORTABLE_TEST','-std=c++17','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-I',str(temp),'-I',str(root/'core'),str(root/'core/RateModel.cpp'),str(root/'tests/upload_coordinator_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
