/*++

Module Name:

    PresenterSupport.h

Abstract:

    Small things the store, the incoming call window and the lists have in common

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <wrl/client.h>
#include "EventSinks.h"
#include "Text.h"

inline bool IsEqual(const Text &first, const Text &second)
{
    return first.Length() == second.Length() &&
           memcmp(first.Get(), second.Get(), first.Length() * sizeof(WCHAR)) == 0;
}

//
// Calls all listeners. What they answer does not matter.
//
template <typename Events, typename Function>
HRESULT SendToAll(CriticalSection &section, const EventSinks<Events> &sinks, Function function)
{
    ScopedLock lock(section);
    typename EventSinks<Events>::List listeners;
    HRESULT hr = sinks.Copy(&listeners);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const Microsoft::WRL::ComPtr<Events> &listener : listeners)
    {
        function(listener.Get());
    }
    return S_OK;
}
