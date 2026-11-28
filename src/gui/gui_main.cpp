#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>

#include "gui/main_window.h"
#include "gui/strings.h"

namespace {

constexpr const wchar_t* kSingleInstanceMutex = L"Local\\RemotePad.Gui.SingleInstance";

void activateExistingInstance() {
    HWND existing = FindWindowW(MainWindow::kClassName, nullptr);
    if (existing) {
        ShowWindow(existing, SW_SHOW);
        ShowWindow(existing, SW_RESTORE);
        SetForegroundWindow(existing);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE /*previous*/, PWSTR /*cmdLine*/, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ui::initLanguage();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    HANDLE mutex = CreateMutexW(nullptr, TRUE, kSingleInstanceMutex);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        activateExistingInstance();
        CloseHandle(mutex);
        return 0;
    }

    int exitCode = 0;
    {
        MainWindow window(instance);
        if (!window.create(nCmdShow)) {
            MessageBoxW(nullptr, ui::text(ui::Str::CreateFailed), L"RemotePad", MB_OK | MB_ICONERROR);
            exitCode = 1;
        } else {
            MSG msg{};
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            exitCode = static_cast<int>(msg.wParam);
        }
    }

    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return exitCode;
}
