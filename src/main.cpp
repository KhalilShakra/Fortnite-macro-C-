#include "MainWindow.h"
#include <timeapi.h>

// RAII wrapper for the multimedia timer resolution.
// Default Windows scheduler tick is ~15.6 ms, which means Sleep(1) actually
// waits 15+ ms. C# WinForms quietly raises the system to 1 ms on UI startup;
// we must do the same explicitly or every short delay in the macro stalls.
struct HighResTimerScope {
    bool active = false;
    HighResTimerScope() {
        if (timeBeginPeriod(1) == TIMERR_NOERROR) active = true;
    }
    ~HighResTimerScope() {
        if (active) timeEndPeriod(1);
    }
};

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/,
                   LPSTR /*lpCmdLine*/, int /*nCmdShow*/) {
    HighResTimerScope timerRes;

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    if (!MainWindow::RegisterWindowClass(hInstance)) {
        MessageBoxA(nullptr, "Failed to register window class.", "Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    MainWindow* wnd = MainWindow::Create(hInstance);
    if (!wnd) {
        MessageBoxA(nullptr, "Failed to create main window.", "Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    int exitCode = wnd->Run();
    delete wnd;
    return exitCode;
}
