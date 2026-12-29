/*++

Module Name:

    Dialer.h

Abstract:

    Checks whether the user can add a call. Opens the dial pad for the current
    line or the phone settings page on the phone and on the desktop.

Environment:

    User mode, ARM64

--*/

#pragma once

#include "PhoneApi.h"
#include "Text.h"

namespace Calling
{
//
// The desktop provider may report Dial only when asked about all calls.
// Keep the individual call's answer for Hold, Swap and the other actions.
//
template<class Query>
HRESULT ReadActions(bool desktop, PhoneCallId id, int *actions, UINT *count, Query query)
{
    const HRESULT hr = query(&id, actions, count);
    if (SUCCEEDED(hr) && desktop && id && *count && !actions[PhoneActionDial])
    {
        PhoneCallId all = 0;
        int available[PhoneActionCount] = {};
        UINT returned = PhoneActionCount;

        if (SUCCEEDED(query(&all, available, &returned)) && returned && returned <= PhoneActionCount)
        {
            actions[PhoneActionDial] = available[PhoneActionDial];
        }
    }

    return hr;
}

template<class OpenUri, class OpenApp>
HRESULT OpenDialer(
    bool desktop,
    PCWSTR phoneApplication,
    PCWSTR arguments,
    OpenUri openUri,
    OpenApp openApp)
{
    if (!desktop)
    {
        return openApp(phoneApplication, arguments);
    }

    //
    // The local Phone app registers ms-call. Pass the original escaped LineId
    // and InitialPivotId query to the handler the user chose in Windows.
    //
    if (!arguments || arguments[0] != L'?')
    {
        return E_INVALIDARG;
    }

    Text uri;
    if (!uri.Assign(L"ms-call:") || !uri.Append(arguments))
    {
        return E_OUTOFMEMORY;
    }

    return openUri(uri.Get());
}

//
// Only the phone settings button uses the desktop application. Other links,
// including help links from the network, still use the original handler.
//
template<class OpenUri, class HideView>
HRESULT OpenSettings(bool desktop, OpenUri openUri, HideView hide)
{
    const HRESULT launch = openUri(desktop ? L"duowoa-phonesettings:phone" : L"ms-settings:phone");
    if (desktop && FAILED(launch))
    {
        return launch;
    }

    const HRESULT hr = hide();
    return FAILED(hr) ? hr : S_OK;
}
}
