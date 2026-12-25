/*++

Module Name:

    Dial.cpp

Abstract:

    Dialing: numbers, service codes, and the app that asked for the call.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "AdapterObjects.h"
#include <objbase.h>
#include <stdio.h>
#include <stdarg.h>

namespace
{
const int dialVideo = 1; // PH_DIAL_PARAMETERS: 0 voice

//
// The service made a call for the code it was told to dial. The code is not a call, so it ends
// here.
//
struct CodeCall
{
    OldLineHost *Host;
    DWORD Id;
    OPERATION Op;
};

void CALLBACK
EndCodeCall(PTP_CALLBACK_INSTANCE,
            void *parameter)
{
    CodeCall *call = static_cast<CodeCall *>(parameter);
    OldCallUpdate *update = new OldCallUpdate();
    *reinterpret_cast<DWORD *>(update->Data) = call->Id;
    *reinterpret_cast<UINT64 *>(update->Data + 8) = 0x20;
    *reinterpret_cast<DWORD *>(update->Data + 760) = CallIdle;
    call->Host->OperationComplete(S_OK, call->Op);
    call->Host->OnCallsChanged(update, 1);
    call->Host->Release();
    delete update;
    delete call;
}

HRESULT
EndCodeCallLater(LineState *state,
                 DWORD id,
                 OPERATION op)
{
    OldLineHost *host = state->GetHost();
    if (!host)
    {
        return E_NOT_VALID_STATE;
    }
    CodeCall *call = new CodeCall{host, id, op};
    if (TrySubmitThreadpoolCallback(EndCodeCall, call, nullptr))
    {
        return S_OK;
    }
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    host->Release();
    delete call;
    return hr;
}

HRESULT
Dial(OldLine *line,
     OldCellularLine *cellular,
     EmergencyNumbers *emergency,
     LineState *state,
     const DWORD *callId,
     int options,
     LPCWSTR number,
     int flags,
     LPCWSTR text,
     bool asks,
     OPERATION op)
{
    //
    // The original passes no caller id flags with an emergency call.
    //
    if (emergency->Contains(number))
    {
        const bool serviceOff = !state->ServiceOn;
        HRESULT hr = cellular->DialEmergencyCall(callId, number, 0, op);
        if (SUCCEEDED(hr) && serviceOff)
        {
            PublishAirplaneModeEnded();
        }
        return hr;
    }
    //
    // Before the codes: a short text with # at the end is one as well.
    //
    DWORD place = 0;
    if (ParseSimShortcut(number, place))
    {
        AskSimShortcut(cellular, state->Id, number, place);
        return EndCodeCallLater(state, *callId, op);
    }
    ServiceCode code;
    int command = 0, party = 0;
    const bool inCall = state->HasCalls() && ParseInCallCode(number, command, party);
    if (inCall || ParseServiceCode(number, code))
    {
        HRESULT hr = inCall ? cellular->ExecuteInCallCommand(command, party)
                            : cellular->ExecuteServiceCode(&code.Action, 2);
        return FAILED(hr) ? hr : EndCodeCallLater(state, *callId, op);
    }
    if (asks && options == dialVideo && AskVideoCall(line, state->Id, number))
    {
        return EndCodeCallLater(state, *callId, op);
    }
    if (emergency->IsKnown())
    {
        DWORD reason = 0;
        if (!state->ServiceOn)
        {
            return HRESULT_FROM_WIN32(ERROR_NO_NETWORK);
        }
        if (FAILED(line->IsServiceBlocked(&reason)) || reason)
        {
            return E_ACCESSDENIED;
        }
    }
    //
    // Without a list nothing can be ruled out as an emergency call, so the network decides.
    //
    return line->Dial(callId, options, number, flags, text, op);
}

} // namespace

/*++

Routine Description:

    Dialling where the service can tell neither emergency numbers nor service codes apart, and
    does not say why a call failed.

--*/

HRESULT
DialNumber(OldLine *line,
           OldCellularLine *cellular,
           EmergencyNumbers *emergency,
           LineState *state,
           const DWORD *callId,
           int options,
           LPCWSTR number,
           int flags,
           LPCWSTR text,
           bool asks,
           OPERATION op)
{
    state->KeepDial(*callId, op);
    HRESULT hr = Dial(line, cellular, emergency, state, callId, options, number, flags, text,
                      asks, op);
    if (FAILED(hr))
    {
        state->KeepDialResult(hr, op);
    }
    return hr;
}

/*++

Routine Description:

    Which app owns the calls of a line. The service asks only lines that say they have such a
    policy, and of its own ones only the Bluetooth line does. A cellular line has no owner, so
    every app that may make calls may use it.

--*/

HRESULT
CheckOwner(LPCWSTR app,
           LPCWSTR user)
{
    return app && *app && user && *user ? S_OK : E_INVALIDARG;
}

HRESULT
GetOwner(void *app,
         DWORD *type)
{
    struct Text
    {
        WCHAR *Begin;
        WCHAR *End;
    }; // the string class of the service, which is never null

    if (!app || !type)
    {
        return E_POINTER;
    }
    Text *text = static_cast<Text *>(app);
    if (text->Begin)
    {
        text->End = text->Begin;
        *text->Begin = 0;
    }
    *type = 0;
    return S_OK;
}
