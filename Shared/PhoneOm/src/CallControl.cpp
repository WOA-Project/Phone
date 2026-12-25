/*++

Module Name:

    CallControl.cpp

Abstract:

    The buttons of the call window. Most of them only pass on to Windows.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneEnd(const int *call)
{
    return ForwardToInbox("PhoneEnd", call);
}

HRESULT STDAPICALLTYPE
PhoneRejectIncoming(const int *call)
{
    return ForwardToInbox("PhoneRejectIncoming", call);
}

HRESULT STDAPICALLTYPE
PhoneSetHold(const int *call,
             BOOL hold)
{
    return ForwardToInbox("PhoneSetHold", call, hold);
}

HRESULT STDAPICALLTYPE
PhoneSwap(const int *active,
          const int *held)
{
    return ForwardToInbox("PhoneSwap", active, held);
}

HRESULT STDAPICALLTYPE
PhoneFlash(const int *call)
{
    return ForwardToInbox("PhoneFlash", call);
}

HRESULT STDAPICALLTYPE
PhoneSetMute(BOOL on)
{
    return ForwardToInbox("PhoneSetMute", on);
}

HRESULT STDAPICALLTYPE
PhoneSetSpeaker(BOOL on)
{
    return ForwardToInbox("PhoneSetSpeaker", on);
}

HRESULT STDAPICALLTYPE
PhoneEnableBluetoothHandsFree(BOOL on)
{
    return ForwardToInbox("PhoneEnableBluetoothHandsFree", on);
}

HRESULT STDAPICALLTYPE
PhoneGetBluetoothHandsFreeState(int *state)
{
    return ForwardToInbox("PhoneGetBluetoothHandsFreeState", state);
}

HRESULT STDAPICALLTYPE
PhoneGetWiredHeadsetState(int *state)
{
    return ForwardToInbox("PhoneGetWiredHeadsetState", state);
}

HRESULT STDAPICALLTYPE
PhoneSendDTMF(const int *call,
              UINT_PTR tone,
              UINT_PTR length)
{
    return ForwardToInbox("PhoneSendDTMF", call, tone, length);
}

HRESULT STDAPICALLTYPE
PhoneSendDTMFStart(const int *call,
                   UINT_PTR tone,
                   UINT_PTR option)
{
    return ForwardToInbox("PhoneSendDTMFStart", call, tone, option);
}

HRESULT STDAPICALLTYPE
PhoneSendDTMFStop(const int *call,
                  UINT_PTR tone)
{
    return ForwardToInbox("PhoneSendDTMFStop", call, tone);
}

HRESULT STDAPICALLTYPE
PhoneExecutePendingDtmfWait(BOOL send)
{
    return ForwardToInbox("PhoneExecutePendingDtmfWait", send);
}

HRESULT STDAPICALLTYPE
PhoneWaitForAPIReady(DWORD milliseconds)
{
    return ForwardToInbox("PhoneWaitForAPIReady", milliseconds);
}

/*++

Routine Description:

    These answer yes or no. An error is a no.

--*/

BOOL STDAPICALLTYPE
PhoneIsDtmfWaitPending(const int *call)
{
    return InboxHas("PhoneIsDtmfWaitPending") && ForwardToInbox("PhoneIsDtmfWaitPending", call);
}

BOOL STDAPICALLTYPE
PhoneIsEmergencyNumber(const WCHAR *number)
{
    return InboxHas("PhoneIsEmergencyNumber") && ForwardToInbox("PhoneIsEmergencyNumber", number);
}

BOOL STDAPICALLTYPE
ShouldPlayCallWaitingTone(void *a)
{
    return InboxHas("ShouldPlayCallWaitingTone") && ForwardToInbox("ShouldPlayCallWaitingTone", a);
}

/*++

Routine Description:

    The parameters grew by a text at 16, which the callers of the old functions do not have.

--*/

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneAcceptIncomingEx(const void *parameters)
{
    PASS_TO_WINDOWS(PhoneAcceptIncomingEx, parameters);
    alignas(8) BYTE longer[2048] = {};
    if (!parameters)
    {
        return E_POINTER;
    }
    memcpy(longer, parameters, 16);
    return ForwardToInbox("PhoneAcceptIncomingEx", static_cast<const void *>(longer));
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneDropAcceptEx(const void *parameters)
{
    PASS_TO_WINDOWS(PhoneDropAcceptEx, parameters);
    alignas(8) BYTE longer[2048] = {};
    if (!parameters)
    {
        return E_POINTER;
    }
    memcpy(longer, parameters, 16);
    return ForwardToInbox("PhoneDropAcceptEx", static_cast<const void *>(longer));
}

/*++

Routine Description:

    Later services lost both. As before they return once the request is on its way; an event
    tells the result.

--*/

HRESULT STDAPICALLTYPE
PhoneConference(const int *active,
                const int *held)
{
    if (!active || !held)
    {
        return E_POINTER;
    }
    if (InboxIsRenumbered())
    {
        //
        // No id stands for the active and for the held call. The call window never gives any.
        //
        DWORD ids[2] = {static_cast<DWORD>(*active), static_cast<DWORD>(*held)};
        std::vector<BYTE> calls;
        if ((!ids[0] || !ids[1]) && SUCCEEDED(ReadCalls(calls)))
        {
            for (size_t i = 0; i < calls.size(); i += CallInfoSize)
            {
                const DWORD call = *reinterpret_cast<const DWORD *>(&calls[i + 3044]),
                            state = *reinterpret_cast<const DWORD *>(&calls[i + 3016]);
                if (state == 3 && !ids[0])
                {
                    ids[0] = call; // PH_CALLSTATE active
                }
                if (state == 4 && !ids[1])
                {
                    ids[1] = call; // held
                }
            }
        }
        if (!ids[0] || !ids[1])
        {
            return E_INVALIDARG; // nothing to join
        }
        ChannelReply reply;
        HRESULT hr = SendCommand(ChannelConference, nullptr, ids[0], ids[1], nullptr, reply);
        if (hr != ErrorNotFound)
        {
            return hr; // else a call of an app
        }
    }
    return ForwardToInbox("PhoneConference", active, held);
}

HRESULT STDAPICALLTYPE
PhonePrivate(const int *call)
{
    if (!call)
    {
        return E_POINTER;
    }
    if (!InboxIsComplete())
    {
        ChannelReply reply;
        HRESULT hr =
            SendCommand(ChannelPrivate, nullptr, static_cast<DWORD>(*call), 0, nullptr, reply);
        if (hr != ErrorNotFound)
        {
            return hr;
        }
    }
    return ForwardToInbox("PhonePrivate", call);
}

/*++

Routine Description:

    The caller frees the array with LocalFree.

--*/

HRESULT STDAPICALLTYPE
PhoneGetCallsInConference(const int *conference,
                          void **calls,
                          UINT *count)
{
    if (InboxHas("PhoneGetCallsInConference"))
    {
        HRESULT hr = ForwardToInbox("PhoneGetCallsInConference", conference, calls, count);
        if (FAILED(hr) || !*calls || !*count)
        {
            return hr;
        }
        BYTE first[CallInfoSize];
        BYTE *all = static_cast<BYTE *>(*calls);
        bool longer;
        if (SUCCEEDED(ReadCall(*reinterpret_cast<const int *>(all + 3044), first, &longer)) &&
            longer)
        {
            for (UINT i = 1; i < *count; i++)
            {
                memmove(all + i * CallInfoSize, all + i * LongCallInfoSize, CallInfoSize);
            }
        }
        return hr;
    }
    if (!conference || !calls || !count)
    {
        return E_POINTER;
    }
    std::vector<BYTE> found;
    *calls = nullptr;
    *count = 0;
    for (DWORD i = 0; i < 32; i++)
    {
        ChannelReply reply;
        HRESULT hr = SendCommand(ChannelGetConference, nullptr, *conference, i, nullptr, reply);
        if (FAILED(hr))
        {
            return hr;
        }
        if (hr == S_FALSE)
        {
            break;
        }
        BYTE call[CallInfoSize];
        hr = ReadCall(static_cast<int>(reply.A), call);
        if (hr == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH))
        {
            return hr;
        }
        if (FAILED(hr))
        {
            continue; // it just ended
        }
        *reinterpret_cast<int *>(call + 3048) = *conference;
        found.insert(found.end(), call, call + CallInfoSize);
    }
    if (found.empty())
    {
        return E_FAIL;
    }
    *calls = LocalAlloc(LMEM_FIXED, found.size());
    if (!*calls)
    {
        return E_OUTOFMEMORY;
    }
    memcpy(*calls, found.data(), found.size());
    *count = static_cast<UINT>(found.size() / CallInfoSize);
    return S_OK;
}
} // extern "C"
