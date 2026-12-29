/*++

Module Name:

    BootDelayNotifier.h

Abstract:

    Says when the shell is ready after the phone was switched on, or earlier if there is a call.
    Object 180061c20 (120 bytes, table 18007bf20: slot 3 is 180061aa0, the notifications of the phone).

    The original has no interface for the two functions below, it calls them directly.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include "Controller.h"

struct __declspec(novtable) IBootDelayNotifier : IUnknown
{
    //
    // Calls back once, at once if the time is over, else on the worker thread.
    //
    virtual HRESULT STDMETHODCALLTYPE Advise(IBootDelayNotifierEvents *events) = 0; // 180061468

    //
    // Cancels the remaining waiters. An already dispatched callback can still arrive.
    //
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                               // 1800613c0
};

HRESULT CreateBootDelayNotifier(IBootDelayNotifier **notifier);                     // 180060eb8
