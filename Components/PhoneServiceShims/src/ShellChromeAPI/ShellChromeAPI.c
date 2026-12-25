/*++

Module Name:

    ShellChromeAPI.c

Abstract:

    Calls into the phone's shell.

    The callers log a failure and carry on. UtkService opens the SIM Toolkit app this way. A
    service cannot start an app in the user's session, so InCallHost.exe /logon does it: it owns
    an event that this file sets. Other applications of the phone do not exist on desktop.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include <windows.h>
#include "SimToolkitEvent.h"

#define SHELL_E_NOT_AVAILABLE HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)

#define SIM_TOOLKIT_URI L"app://5B04B775-356B-4AA0-AAF8-6491FFEA562C/Default"

/*++

Routine Description:

    The event of the user at the display, or NULL if InCallHost does not run there.

--*/

static HANDLE
OpenSimToolkitEvent(void)
{
    WCHAR Name[ARRAYSIZE(SIM_TOOLKIT_EVENT) + 10] = SIM_TOOLKIT_EVENT;
    WCHAR Digits[10];
    DWORD Session = WTSGetActiveConsoleSessionId();
    UINT Length = ARRAYSIZE(SIM_TOOLKIT_EVENT) - 1;
    UINT Count = 0;

    if (Session == 0xFFFFFFFF)
    {
        return NULL;
    }

    do
    {
        Digits[Count++] = (WCHAR)(L'0' + Session % 10);
        Session /= 10;
    } while (Session != 0);

    while (Count != 0)
    {
        Name[Length++] = Digits[--Count];
    }
    Name[Length] = L'\0';

    return OpenEventW(EVENT_MODIFY_STATE, FALSE, Name);
}

HRESULT WINAPI
Shell_LaunchSessionByUriEx(const WCHAR *Uri)
{
    HANDLE Event;
    HRESULT Result;

    if (CompareStringOrdinal(Uri, -1, SIM_TOOLKIT_URI, -1, TRUE) != CSTR_EQUAL)
    {
        return SHELL_E_NOT_AVAILABLE;
    }

    Event = OpenSimToolkitEvent();
    if (Event == NULL)
    {
        return SHELL_E_NOT_AVAILABLE;
    }

    Result = SetEvent(Event) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(Event);
    return Result;
}

/*++

Routine Description:

    On a locked phone UtkService shows a toast instead, with texts from a folder that only
    phones have. InCallHost waits for the unlock itself, so the answer is yes whenever it is
    there.

--*/

BOOL WINAPI
Shell_IsUnlockedNormal(void)
{
    HANDLE Event = OpenSimToolkitEvent();

    if (Event == NULL)
    {
        return FALSE;
    }

    CloseHandle(Event);
    return TRUE;
}

HRESULT WINAPI
Shell_RegisterButtonPressCallback(UINT Button,
                                  void *Callback)
{
    UNREFERENCED_PARAMETER(Button);
    UNREFERENCED_PARAMETER(Callback);
    return SHELL_E_NOT_AVAILABLE;
}

HRESULT WINAPI
Shell_UnregisterButtonPressCallback(UINT Button,
                                    void *Callback)
{
    UNREFERENCED_PARAMETER(Button);
    UNREFERENCED_PARAMETER(Callback);
    return SHELL_E_NOT_AVAILABLE;
}

/*++

Routine Description:

    Turning the screen on has a Windows equivalent. Turning it off does not.

--*/

HRESULT WINAPI
Shell_TurnScreenOn(BOOL On)
{
    if (!On)
    {
        return SHELL_E_NOT_AVAILABLE;
    }

    return SetThreadExecutionState(ES_DISPLAY_REQUIRED) != 0 ? S_OK : E_FAIL;
}

/*++

Routine Description:

    Shl::ActionDialog::ActionDialog::Create, for a dialog on part of the screen.

--*/

HRESULT WINAPI
ActionDialogCreate(int Importance,
                   const void *Config,
                   void **Dialog)
{
    UNREFERENCED_PARAMETER(Importance);
    UNREFERENCED_PARAMETER(Config);
    *Dialog = NULL;
    return SHELL_E_NOT_AVAILABLE;
}
