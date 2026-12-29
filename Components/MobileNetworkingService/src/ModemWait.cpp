/*++

Module Name:

    ModemWait.cpp

Abstract:

    Waits until the WWAN service has a modem that is attached to a network. The Cell Manager that was in
    this service waited for the modem before mobile data was set up; this takes the place of that wait.

Environment:

    User mode, ARM64

--*/

#include "ModemWait.h"
#include "pch.h"

namespace
{
const DWORD CheckDelay = 5000;

BOOL
IsModemAttached()
{
    HANDLE client = NULL;
    DWORD version = 0;
    PWWAN_INTERFACE_INFO_LIST list = NULL;
    BOOL attached = FALSE;

    //
    // Fails as long as the WWAN service does not run
    //
    if (WwanOpenHandle(1, NULL, &version, &client) != ERROR_SUCCESS)
    {
        return FALSE;
    }

    if (WwanEnumerateInterfaces(client, NULL, &list) == ERROR_SUCCESS && list != NULL)
    {
        for (DWORD i = 0; i < list->dwNumberOfItems; ++i)
        {
            const WWAN_INTERFACE_STATE state = list->InterfaceInfo[i].InterfaceStatus.InterfaceState;

            if (state == WwanInterfaceStateAttached || state == WwanInterfaceStateActivated)
            {
                attached = TRUE;
            }
        }

        WwanFreeMemory(list);
    }

    WwanCloseHandle(client, NULL);
    return attached;
}
} // namespace

BOOL
WaitForModem(HANDLE StopEvent)
{
    while (!IsModemAttached())
    {
        if (StopEvent == NULL || WaitForSingleObject(StopEvent, CheckDelay) == WAIT_OBJECT_0)
        {
            return FALSE;
        }
    }

    return TRUE;
}