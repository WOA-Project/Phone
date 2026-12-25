/*++

Module Name:

    SimToolkit.cpp

Abstract:

    UtkService runs as LocalService and cannot start an app in the session of the user.
    ShellChromeAPI.dll of ..\PhoneServiceShims, which it calls for that, sets an event instead,
    and this opens the SIM Toolkit app of Andromeda, packed by ..\PhoneExperiences. Without that
    package nothing happens.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <wtsapi32.h>
#include <string>
#include "Package.h"
#include "SessionSignal.h"
#include "SimToolkit.h"
#include "SimToolkitEvent.h"
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "wtsapi32.lib")

namespace
{
bool g_wanted, g_locked; // both only on the thread below
void (*g_open)();

void
OpenMenu()
{
    const std::wstring app = FindApp(L"SimToolkit");
    if (!app.empty())
    {
        OpenApp(app, nullptr, L"ms-simtoolkit:");
    }
}

bool
IsLocked()
{
    WTSINFOEXW *info = nullptr;
    DWORD size;
    if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION,
                                     WTSSessionInfoEx, reinterpret_cast<LPWSTR *>(&info), &size) ||
        !info)
    {
        return false;
    }
    const bool locked =
        info->Level == 1 && info->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK;
    WTSFreeMemory(info);
    return locked;
}

void
OpenIfWanted()
{
    if (!g_wanted || g_locked)
    {
        return;
    }
    g_wanted = false; // however often it was asked for while it was locked
    g_open();
}

LRESULT CALLBACK
WindowProcedure(HWND window,
                UINT message,
                WPARAM w,
                LPARAM l)
{
    if (message != WM_WTSSESSION_CHANGE)
    {
        return DefWindowProcW(window, message, w, l);
    }
    if (w == WTS_SESSION_LOCK || w == WTS_SESSION_UNLOCK)
    {
        g_locked = w == WTS_SESSION_LOCK;
    }
    OpenIfWanted();
    return 0;
}

DWORD WINAPI
Watch(void *signal)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"InCallHostSimToolkit";
    RegisterClassW(&windowClass);
    HWND window = CreateWindowExW(0, windowClass.lpszClassName, nullptr, WS_POPUP, 0, 0, 0, 0,
                                  nullptr, nullptr, windowClass.hInstance, nullptr);
    if (window)
    {
        WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
    }
    g_locked = IsLocked();
    for (;;)
    {
        const DWORD reason = MsgWaitForMultipleObjects(1, &signal, FALSE, INFINITE, QS_ALLINPUT);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            DispatchMessageW(&message);
        }
        if (reason == WAIT_FAILED)
        {
            return 1;
        }
        if (reason == WAIT_OBJECT_0)
        {
            g_wanted = true;
            OpenIfWanted();
        }
    }
}
} // namespace

void
WatchSimToolkit(void (*open)())
{
    g_open = open ? open : OpenMenu;
    HANDLE signal = CreateSessionSignal(SIM_TOOLKIT_EVENT);
    if (!signal)
    {
        return;
    }
    if (HANDLE thread = CreateThread(nullptr, 0, Watch, signal, 0, nullptr))
    {
        CloseHandle(thread);
    }
    else
    {
        CloseHandle(signal);
    }
}
