#include "core/OperationModule.h"

int WINAPI _tWinMain(HINSTANCE hInstance, HINSTANCE, LPTSTR, int nCmdShow)
{
    FTP_TRACE(); // First application event, before any initialization.
    return RunApplication(hInstance, nCmdShow);
}
