#!/usr/bin/env python3
"""Compile the actual central logger against a fake console; not a Win32 UI test."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ftp-log-test-') as tmp:
    temp=Path(tmp)
    header=(root/'core/AppState.h').read_text(encoding='utf-8')
    (temp/'LogRecordTestTypes.h').write_text(header[header.index('enum class LogEventKind'):header.index('struct InputBoxState')],encoding='utf-8')
    storage=(root/'core/AppState.cpp').read_text(encoding='utf-8').split('// BEGIN LOG STORAGE',1)[1]
    (temp/'LogStorageTest.inc').write_text(storage,encoding='utf-8')
    source=(root/'core/OperationModule.cpp').read_text(encoding='utf-8')
    logger=source.split('// BEGIN CENTRAL LOG IMPLEMENTATION',1)[1].split('// END CENTRAL LOG IMPLEMENTATION',1)[0]
    # Start with the namespace rather than the comment continuation.
    logger=logger[logger.index('namespace {'):]
    (temp/'CentralLogTest.inc').write_text(logger,encoding='utf-8')
    export=source[source.index('void ExportOperationLog('):source.index('// BEGIN APPLICATION LIFECYCLE')]
    (temp/'LogExportTest.inc').write_text(export,encoding='utf-8')
    lifecycle=source.split('// BEGIN APPLICATION LIFECYCLE',1)[1].split('// END APPLICATION LIFECYCLE',1)[0]
    (temp/'ApplicationLifecycleTest.inc').write_text('#line 1 "core/OperationModule.cpp"\n'+lifecycle,encoding='utf-8')
    entry=(root/'main.cpp').read_text(encoding='utf-8').split('\n',1)[1]
    (temp/'ApplicationEntryTest.inc').write_text('#line 2 "main.cpp"\n'+entry,encoding='utf-8')
    interface=(root/'ui/Interface.cpp').read_text(encoding='utf-8')
    start=interface.index('    struct LogMenuGuard {')
    end=interface.index('} menuGuard(hwnd == hLog);',start)
    (temp/'LogMenuGuardTest.inc').write_text('#line 142 "ui/Interface.cpp"\n'+interface[start:end]+'};\n',encoding='utf-8')
    # Extract the actual eight additional scopes into a small fixture using
    # the real active logger; only their surrounding data are test doubles.
    import re
    sources={name:(root/name).read_text(encoding='utf-8') for name in (
        'core/CurlModule.cpp','core/Listing.cpp','core/Measurement.cpp',
        'core/OperationModule.cpp','core/Settings.cpp')}
    def extract(file, pattern):
        matches=re.findall(pattern,sources[file],re.S)
        assert len(matches)==1,(file,pattern,len(matches))
        return '#line 1 "'+file+'"\n'+matches[0]+'\n'
    curl=extract('core/CurlModule.cpp',r'(struct CurlVersionInfo \{.*?\n\};)')
    listing='core/Listing.cpp'
    # Each expression is copied verbatim; source line directives preserve
    # the recorded module identity in the simulated test.
    fixture=curl+'''
static bool TestAdditionalScopes() {
    FTP_TRACE_NAMED("TraceCoverageTest::parent");
    CurlVersionInfo cv{8,10,1,true};
    bool ok=cv.atLeast(8,10) && !cv.atLeast(8,11);
    struct TreeEntry { Text name; };
    struct SelectedEntry { Text name; };
    struct LanguageFile { Text filename; };
    struct Row { unsigned matches=0; std::string perms,size; };
    struct Snapshot { std::map<std::string,Row> rows; } snapshot;
    const Text name="one", exact="two", perms="-rw-r--r--", size="42";
    auto findName =
'''+extract(listing,r'(\[&\]\(const TreeEntry& child\)\{ FTP_TRACE_NAMED\("ReadRemoteChildren::findName"\);[^}]+\})')+''';
    auto findExact =
'''+extract(listing,r'(\[&\]\(const TreeEntry& entry\)\{ FTP_TRACE_NAMED\("ReadRemoteChildren::findExactEntry"\);[^}]+\})')+''';
    auto add =
'''+extract(listing,r'auto add = (\[&\]\(const std::string& name\) \{.*?\n        \})')+''';
    auto nonHidden =
'''+extract(listing,r'(\[\]\(const SelectedEntry& e\)\{\s*FTP_TRACE_NAMED\("VerifyRemoteSelection::nonHiddenName"\);.*?\})')+''';
    enum class OperationKind { Upload, Download, Delete };
    enum class DownloadPhase { Transfer, Listing };
    struct { OperationKind kind; DownloadPhase downloadPhase; } p{OperationKind::Upload,DownloadPhase::Transfer};
    auto eligible =
'''+extract('core/Measurement.cpp',r'const auto eligible = (\[&\]\(const Text& name\) \{.*?\n    \})')+''';
    auto compare =
'''+extract('core/Settings.cpp',r'(\[\]\(const LanguageFile& a, const LanguageFile& b\) \{ FTP_TRACE_NAMED\("InitLanguages::compareFilename"\);[^}]+\})')+''';
    ok = findName({"one"}) && !findName({"two"}) && findExact({"two"}) && !findExact({"one"}) && ok;
    add("x"); add("x");
    ok = snapshot.rows["x"].matches==2 && snapshot.rows["x"].perms==perms && snapshot.rows["x"].size==size && ok;
    ok = nonHidden({"file"}) && !nonHidden({".hidden"}) && !nonHidden({""}) && ok;
    ok = eligible("STOR x") && !eligible("LIST x") && ok;
    p.kind=OperationKind::Download;
    ok = eligible("RETR x") && !eligible("STOR x") && ok;
    p.downloadPhase=DownloadPhase::Listing;
    ok = !eligible("RETR x") && ok;
    p.kind=OperationKind::Delete;
    ok = eligible("DELE x") && eligible("RMD x") && !eligible("LIST x") && ok;
    ok = compare({"a"},{"b"}) && !compare({"b"},{"a"}) && !compare({"a"},{"a"}) && ok;
    return ok;
}
'''
    (temp/'AdditionalScopesTest.inc').write_text(fixture,encoding='utf-8')
    exe=temp/('log_test.exe' if os.name=='nt' else 'log_test')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-DFTP_PORTABLE_TEST','-DFTP_LOG_TEST','-I',str(temp),str(root/'tests/operation_log_test.cpp'),str(root/'core/RateModel.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
