/*++

Module Name:

    ShellStates.h

Abstract:

    Tells an object about three states of the shell: if it is ready, the lock of the phone and the
    screen. Objects 180059d58 (32 bytes, table 18007bb20) and 180059df0 (80 bytes, table 18007bb58),
    which are one here. Neither has slots after Release that others call.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

struct __declspec(uuid("842d042a-2f36-489c-a5b0-622c796404a4")) __declspec(novtable) IShellStates : IUnknown
{
};

//
// Called on a thread of the system
//
typedef void (*ShellReadyCallback)(void *context);
typedef void (*DeviceLockCallback)(void *context, DWORD flags);
typedef void (*ScreenCallback)(void *context, BOOL on);

//
// Only the states with a callback are watched. onReady may be called before this returns. context is
// passed on as it is, no reference is taken. 1800591e8
//
HRESULT CreateShellStates(void *context, ShellReadyCallback onReady, DeviceLockCallback onLock,
                          ScreenCallback onScreen, IShellStates **states);

//
// Waits until no callback runs any more. Without it the object stays alive. 180059438
//
void StopShellStates(IShellStates *states);
