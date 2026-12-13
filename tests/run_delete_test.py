#!/usr/bin/env python3
"""Compile the real remote deletion coordinator, comparator and measurement against a deterministic clock and simulated server."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ftp-delete-test-') as tmp:
    temp=Path(tmp)
    source=(root/'core/OperationModule.cpp').read_text(encoding='utf-8')
    body=source.split('// BEGIN REMOTE DELETE COORDINATION',1)[1].split('// END REMOTE DELETE COORDINATION',1)[0]
    compare=(root/'core/CompareModule.cpp').read_text(encoding='utf-8').split('\n',1)[1].split('namespace {',1)[0]
    listing=(root/'core/Listing.cpp').read_text(encoding='utf-8')
    helpers=listing[listing.index('const std::vector<TreeEntry>* ReadDeleteChildren('):listing.index('namespace {\n// This pass is complete')]
    for forbidden in ('VerifyDeleteDirectory(', 'ReadRemoteChildren(', 'ReadRemoteListing(', 'PrefetchListingPair(', 'LoadRemoteDirectory('):
        assert forbidden not in body, forbidden
    entry=source[source.index('void DeleteFile(HWND'):source.index('void RunOperation(')]
    assert 'LoadRemoteDirectory(' not in entry and 'ReadDeleteSnapshot(' in entry and 'UpdateDeletePanelRows(' in entry
    (temp/'DeleteCoordinatorTest.inc').write_text(compare+helpers+body,encoding='utf-8')
    measurement=(root/'core/Measurement.cpp').read_text(encoding='utf-8').split('\n',1)[1]
    (temp/'Measurement.cpp').write_text('#include "DownloadTestAdapter.h"\n'+measurement,encoding='utf-8')
    rate=(root/'core/RateModel.cpp').read_text(encoding='utf-8')
    rate=rate.replace('RateTime RateClock() { FTP_TRACE(); return std::chrono::steady_clock::now(); }','')
    (temp/'RateModel.cpp').write_text(rate,encoding='utf-8')
    exe=temp/('delete_test.exe' if os.name=='nt' else 'delete_test')
    subprocess.run([os.environ.get('CXX','g++'),'-DFTP_PORTABLE_TEST','-DFTP_REAL_DELETE_TEST','-std=c++17','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-I',str(temp),'-I',str(root/'tests'),'-I',str(root/'core'),str(temp/'Measurement.cpp'),str(temp/'RateModel.cpp'),str(root/'tests/delete_coordinator_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
