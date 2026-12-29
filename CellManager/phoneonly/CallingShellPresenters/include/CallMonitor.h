/*++

Module Name:

    CallMonitor.h

Abstract:

    Follows the calls of the phone and sorts them into what the call window shows: up to two ringing
    calls, the call in front and the one behind it. Object 18005dd48 (240 bytes), tables 18007bc70
    and, for the notifications of the phone, 18007bc48 (slot 3 is 18005cf10).

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include "CallInfoItem.h"
#include "Controller.h"
#include "DeferredCall.h"
#include "Text.h"

struct IVideoCallAgent;

struct __declspec(uuid("319220da-8fd6-4b89-bbe6-382bd1d9e46a")) __declspec(novtable) ICallMonitor : IUnknown
{
    //
    // Also shuts the dispatcher down. No listener may be left. Needed before the last Release.
    //
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                               //  3  18005a600

    //
    // Listeners hear that other calls are shown now. Changes within a call come from ICallInfoItem.
    //
    virtual HRESULT STDMETHODCALLTYPE Advise(ICallMonitorEvents *events) = 0;                       //  4  18005a6e0
    virtual HRESULT STDMETHODCALLTYPE Unadvise(ICallMonitorEvents *events) = 0;                     //  5  18005a7f0

    //
    // Every argument may be null, every call too. count: how many of current and other have not ended.
    //
    virtual HRESULT STDMETHODCALLTYPE GetCalls(ICallInfoItem **firstIncoming, ICallInfoItem **secondIncoming,
                                               ICallInfoItem **current, ICallInfoItem **other,
                                               DWORD *count) = 0;                                   //  6  18005aab0

    //
    // agent is null if the call has no video. Returns nothing in the original, S_OK here.
    //
    virtual HRESULT STDMETHODCALLTYPE GetVideoCallAgent(ICallInfoItem *call, IVideoCallAgent **agent) = 0; //  7  18005d4a0

    //
    // Of the current call, which has to be there
    //
    virtual HRESULT STDMETHODCALLTYPE AppendLocalText(const Text *text) = 0;                        //  8  18005d620
    virtual HRESULT STDMETHODCALLTYPE AppendReceivedText() = 0;                                     //  9  18005d6b0
};

//
// Changes are worked off on the dispatcher. 180059e90
//
HRESULT CreateCallMonitor(IPresenterDispatcher *dispatcher, ICallMonitor **monitor);
