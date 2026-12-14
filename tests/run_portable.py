#!/usr/bin/env python3
"""Compile real pure C++ modules and the staged download against a TEST adapter.
Requires Python 3 and a host C++17 compiler. Does not test Windows/curl/TLS.
"""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
cc=os.environ.get('CXX','g++')
flags=['-DFTP_PORTABLE_TEST','-std=c++17','-O2','-Wall','-Wextra','-Wpedantic','-Werror']
with tempfile.TemporaryDirectory(prefix='ftp-model-test-') as tmp:
    temp=Path(tmp)
    exe=temp/('rate_test.exe' if os.name=='nt' else 'rate_test')
    subprocess.run([cc,*flags,str(root/'core/RateModel.cpp'),str(root/'tests/rate_model_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
    # The Windows adapters are replaced for testing. The actual new orchestration,
    # comparison and manifest function bodies, and actual measurement module, stay unchanged.
    sources=[]
    for name in ['operations/DownloadModule.cpp','core/OperationModule.cpp','core/CompareModule.cpp','core/CommitModule.cpp','core/Listing.cpp','core/Measurement.cpp']:
        text=(root/name).read_text(encoding='utf-8')
        if name.endswith('Listing.cpp'):
            text=text[text.index('namespace {\n// Listing owns traversal'):text.index('// BEGIN INDEXED MODE LOOKUP')]+text[text.index('namespace {\n// This pass is complete'):text.index('// BEGIN LOCAL MODE IO')]
        elif name.endswith('DownloadModule.cpp'):
            text=text.split('// BEGIN REMOTE LISTING TRANSPORT',1)[0].split('\n',1)[1]
        elif name.endswith('CompareModule.cpp'):
            text=text.split('\n',1)[1]; a=text.index('// BEGIN UPLOAD MODE PREPARATION'); b=text.index('// END UPLOAD MODE PREPARATION'); text=text[:a]+text[b:]
        elif name.endswith('CommitModule.cpp'):
            text=text.split('\n',1)[1].split('// BEGIN LOCAL MODE COMMIT IO',1)[0]
        elif name.endswith('OperationModule.cpp'):
            text=text.split('// END APPLICATION LIFECYCLE',1)[1]
            # Existing pipeline uses mutation test doubles, not real deletion.
            first=text.index('// BEGIN REMOTE DELETE COORDINATION'); last=text.index('// END REMOTE DELETE COORDINATION')
            text=text[:first]+text[last:]
            first=text.index('// BEGIN UPLOAD COORDINATION'); last=text.index('// END UPLOAD COORDINATION')
            text=text[:first]+text[last:]
        else:
            text=text.split('\n',1)[1]
        file=temp/Path(name).name
        adapter = '#include "DownloadTestAdapter.h"\n'
        if name.endswith('OperationModule.cpp'):
            adapter += """
class TestPreparingScope {
    bool active = !OperationDiagnosticsEnabled();
public:
    ~TestPreparingScope() { Finish(); }
    void Finish() { if (active) { active=false; AddLog("log.preparing", "..."); } }
};
#define OperationPreparingScope TestPreparingScope
"""
        file.write_text(adapter+text,encoding='utf-8')
        sources.append(str(file))
    exe=temp/('pipeline_test.exe' if os.name=='nt' else 'pipeline_test')
    subprocess.run([cc,*flags,'-I',str(root/'tests'),'-I',str(root/'core'),str(root/'core/RateModel.cpp'),*sources,str(root/'tests/download_pipeline_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),str(temp/'target')],check=True)
