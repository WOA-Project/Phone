/*++

Module Name:

    ModemWait.h

Abstract:

    Waits until the WWAN service has a modem that is attached to a network.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <Windows.h>

//
// FALSE: the service has to stop, or there is no stop event and no modem yet
//
BOOL
WaitForModem(HANDLE StopEvent);