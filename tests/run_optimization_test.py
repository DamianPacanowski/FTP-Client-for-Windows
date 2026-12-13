#!/usr/bin/env python3
"""Compile actual read-only listing batching and progress rendering with simulated platform boundaries."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ftp-optimization-test-') as tmp:
    temp=Path(tmp)
    listing=(root/'operations/DownloadModule.cpp').read_text(encoding='utf-8')
    body=listing[listing.index('Text BuildRemoteListingUrl('):listing.index('// END REMOTE LISTING TRANSPORT')]
    (temp/'ListingBatchTest.inc').write_text(body,encoding='utf-8')
    app=(root/'core/AppState.h').read_text(encoding='utf-8')
    (temp/'ProgressStateTest.inc').write_text(app[app.index('enum class OperationKind'):app.index('class DownloadSession')].replace('NULL','nullptr'),encoding='utf-8')
    display=(root/'ui/Display.cpp').read_text(encoding='utf-8')
    (temp/'ProgressPaintTest.inc').write_text(display[display.index('Text FormatRateNumber('):display.index('void SetDownloadStage(')],encoding='utf-8')
    rate=(root/'core/RateModel.cpp').read_text(encoding='utf-8')
    rate=rate.replace('RateTime RateClock() { FTP_TRACE(); return std::chrono::steady_clock::now(); }','')
    (temp/'RateModel.cpp').write_text(rate,encoding='utf-8')
    exe=temp/('optimization_test.exe' if os.name=='nt' else 'optimization_test')
    subprocess.run([os.environ.get('CXX','g++'),'-DFTP_PORTABLE_TEST','-std=c++17','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-I',str(temp),'-I',str(root/'core'),str(temp/'RateModel.cpp'),str(root/'tests/optimization_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
