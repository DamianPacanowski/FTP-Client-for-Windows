#include "AppState.h"

// Storage belongs to application state, not the operator or display.
std::map<Text, LanguageMap, LanguageFilenameLess> startupLanguageCache;

std::map<Text, BuiltinLanguage, LanguageFilenameLess> builtinLanguages;
LanguageMap activeLanguage;
const LanguageMap* activeLanguageView = nullptr;

// BEGIN LOG STORAGE
bool operationDiagnosticsEnabled = false;
std::vector<LogEntry> logEntries;
bool deferLogRendering = false, logDirty = false;
bool logRebuildPending = false, logMenuActive = false;
bool logViewportReady = false, logUserScrolled = false;
ULONGLONG lastLogRender = 0;
size_t renderedLogEntries = 0;
std::uint64_t nextLogCallId = 0, lostLogEntries = 0, totalLostLogEntries = 0;
