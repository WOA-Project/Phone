/*++

Module Name:

    SessionSignal.h

Abstract:

    The events through which services ask for something in the session of the user.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>

//
// The number of the session is added to the name.
//
HANDLE
CreateSessionSignal(const wchar_t *name);
