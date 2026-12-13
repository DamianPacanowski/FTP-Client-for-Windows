#!/usr/bin/env python3
"""Compile actual Settings startup/validation bodies against a fake file/resource adapter.
Checks snapshot reuse and existing selection/fallback policy, not Windows APIs.
"""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'core/Settings.cpp').read_text(encoding='utf-8')
parts=[s[s.index('extern const char* const RequiredLanguageKeys[]'):s.index('Text activeLanguageFile;')],
       s[s.index('bool ParseLanguageBytes('):s.index('BOOL CALLBACK CollectLanguageResource(')],
       s[s.index('std::vector<std::wstring> LanguageCandidates('):s.index('// Keep every existing backup.')],
       s[s.index('// Keep every existing backup.'):s.index('// Write in the destination directory')],
       s[s.index('void PrepareBuiltinLanguages()'):s.index('// ==========================================\n// ZARZADZANIE PROFILAMI')]]
# Real validation and startup flow. Only platform boundaries are simulated.
with tempfile.TemporaryDirectory(prefix='ftp-language-test-') as tmp:
    temp=Path(tmp)
    (temp/'SettingsStartupTest.inc').write_text('\n'.join(parts),encoding='utf-8')
    exe=temp/('language_test.exe' if os.name=='nt' else 'language_test')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-I',str(temp),str(root/'tests/language_startup_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),str(root/'languages')],check=True)
