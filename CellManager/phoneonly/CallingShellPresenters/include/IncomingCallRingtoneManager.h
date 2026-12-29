/*++

Module Name:

    IncomingCallRingtoneManager.h

Abstract:

    Lets a call ring: waits until it is known who calls, chooses the sound and plays it. Object
    180060de0 (2008 bytes), tables 18007be20, 18007bee0 (listener of the call, slot 3 is 18005f130)
    and 18007bf00 (timer, slot 3 is 18005f400).

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include "CallInfoItem.h"
#include "Controller.h"
#include "DeferredCall.h"

struct __declspec(uuid("643586b1-8346-4ac2-8674-5605e8f55626")) __declspec(novtable) IRingtoneManager : IUnknown
{
    //
    // Stops the sound. No listener may be left at the last Release.
    //
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                               //  3  18005e960

    //
    // Calls back at once if the call rings already
    //
    virtual HRESULT STDMETHODCALLTYPE Advise(IRingtoneManagerEvents *events) = 0;   //  4  18005ec90
    virtual HRESULT STDMETHODCALLTYPE Unadvise(IRingtoneManagerEvents *events) = 0; //  5  18005ee20
    virtual HRESULT STDMETHODCALLTYPE Stop() = 0;                                   //  6  18005ea60

    //
    // The call in front of which the other one rings, may be null
    //
    virtual HRESULT STDMETHODCALLTYPE SetCurrentCall(ICallInfoItem *call) = 0;      //  7  18005eaf0

    //
    // Also after Stop(), and when only the listeners were told
    //
    virtual BOOL STDMETHODCALLTYPE IsRinging() = 0;                                 //  8  18005ec10

    //
    // Another call rings instead
    //
    virtual HRESULT STDMETHODCALLTYPE Ring(ICallInfoItem *call) = 0;                //  9  18005f100
};

//
// incoming rings from now on. 18005e0b8
//
HRESULT CreateRingtoneManager(ICallInfoItem *incoming, ICallInfoItem *current, IPresenterDispatcher *dispatcher,
                              IRingtoneManager **manager);
