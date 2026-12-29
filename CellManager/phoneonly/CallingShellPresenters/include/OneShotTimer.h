/*++

Module Name:

    OneShotTimer.h

Abstract:

    The timer of PhoneUtil.dll

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

struct IOneShotTimer;

struct __declspec(novtable) IOneShotTimerEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnTimer(IOneShotTimer *timer) = 0;    //  3
};

struct __declspec(novtable) IOneShotTimer : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Start() = 0;                          //  3
    virtual HRESULT STDMETHODCALLTYPE Stop() = 0;                           //  4
};

//
// The timer calls events on a thread of its own. unknown is 0 everywhere in the presenters.
//
extern "C" HRESULT STDAPICALLTYPE OneShotTimer_CreateInstance(DWORD milliseconds, IOneShotTimerEvents *events,
                                                              ULONG_PTR unknown, IOneShotTimer **timer);
