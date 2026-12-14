#include "core/OperationModule.h"
#include "core/Settings.h"

int WINAPI _tWinMain(HINSTANCE hInstance, HINSTANCE, LPTSTR, int nCmdShow)
{
    LoadDiagnosticSettings();
    FTP_TRACE(); // First application event, if diagnostics are enabled.
    return RunApplication(hInstance, nCmdShow);
}
