/*++

Module Name:

    Calls.cpp

Abstract:

    What is known about the current calls, and what can be done with them.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"
#include "CallOrigin.h"

namespace
{
/*++

Routine Description:

    What the later service has no place for. The adapter knows it for cellular calls only. The
    middle service only lost what the caller ID app says.

--*/

void
MergeDetails(int id,
             BYTE *call,
             bool middle = false)
{
    if (middle && InboxIsComplete())
    {
        return;
    }
    ChannelReply reply;
    ChannelCallDetails details;
    if (FAILED(
            SendCommand(ChannelGetCallDetails, nullptr, static_cast<DWORD>(id), 0, nullptr, reply)))
    {
        return;
    }
    reply.Text[ARRAYSIZE(reply.Text) - 1] = 0;
    MergeOrigin(reply, call);
    if (middle)
    {
        return;
    }
    memcpy(&details, reply.Text2, sizeof(details));
    details.Forwarded[ARRAYSIZE(details.Forwarded) - 1] =
        details.Text6298[ARRAYSIZE(details.Text6298) - 1] = 0;
    auto set = [&](size_t offset, const void *data, size_t size)
    { memcpy(call + offset, data, size); };
    set(864, details.Forwarded, sizeof(details.Forwarded));
    set(3048, &details.Conference, 4);
    set(3076, &details.Value3076, 4);
    *reinterpret_cast<DWORD *>(call + 3056) |= details.Flags;
    set(3248, &details.Upgrade, 4);
    set(3784, details.Values, sizeof(details.Values));
    set(5248, &details.Value5248, 4);
    set(5764, &details.RemoteHold, 4);
    set(5776, &details.Participant, 4);
    set(6298, details.Text6298, sizeof(details.Text6298));
    set(6576, &details.Value6576, 4);
    set(6584, &details.Value6584, 4);
}

//
// The later service forgets what the provider says about these: private, merge, and everything from
// "drop from the conference" on. Their actions have no number in the later PhoneOm.
//
const DWORD VerbPrivate = 0x40, VerbMerge = 0x80, FirstLateVerb = 14;

const UINT ActionCount = 39, LaterActionCount = 21;

/*++

Routine Description:

    As PhoneController::_UpdateVerbs of the old service. No id stands for all calls together.

--*/

DWORD
LostVerbs(int id)
{
    enum
    {
        Dialing,
        Incoming,
        Connecting,
        Active,
        Held,
        Ended,
        Other
    }; // PH_CALLSTATE

    std::vector<BYTE> calls;
    if (FAILED(ReadCalls(calls)))
    {
        return 0;
    }
    const size_t count = calls.size() / CallInfoSize;
    auto at = [&](size_t i, size_t offset)
    { return *reinterpret_cast<const DWORD *>(calls.data() + i * CallInfoSize + offset); };
    auto line = [&](size_t i)
    { return *reinterpret_cast<const GUID *>(calls.data() + i * CallInfoSize + 3060); };

    //
    // A conference counts as one call.
    //
    UINT running = 0, conferences = 0;
    size_t front = count;
    for (size_t i = 0; i < count; i++)
    {
        const DWORD state = at(i, 3016), conference = at(i, 3048);
        const bool isRunning = state == Dialing || state == Active || state == Other;
        if (front == count && isRunning)
        {
            front = i;
        }
        bool counted = false;
        for (size_t k = 0; conference && k < i; k++)
        {
            counted = counted || at(k, 3048) == conference;
        }
        if (counted)
        {
            continue;
        }
        if (isRunning || state == Held)
        {
            running++;
        }
        if (conference && state != Ended)
        {
            conferences++;
        }
    }
    for (size_t i = 0; i < count && front == count; i++)
    {
        if (at(i, 3016) == Connecting)
        {
            front = i;
        }
    }

    DWORD result = 0;
    for (size_t i = 0; i < count; i++)
    {
        ChannelReply reply;
        ChannelCallDetails details;
        const DWORD call = at(i, 3044);
        if ((id && static_cast<DWORD>(id) != call) || at(i, 3016) == Ended)
        {
            continue;
        }
        if (FAILED(SendCommand(ChannelGetCallDetails, nullptr, call, 0, nullptr, reply)))
        {
            continue; // not a cellular one
        }
        memcpy(&details, reply.Text2, sizeof(details));
        DWORD verbs = details.Verbs & (VerbPrivate | VerbMerge | ~((1u << FirstLateVerb) - 1));
        if (conferences && running > 1)
        {
            verbs &= ~VerbPrivate; // no place for one more
        }
        if (front != count && line(i) != line(front))
        {
            verbs &= ~VerbMerge; // not across lines
        }
        result |= verbs;
    }
    return result;
}

} // namespace

HRESULT
ReadCall(int id,
         BYTE (&call)[CallInfoSize],
         bool *longer)
{
    OutputBuffer buffer;
    HRESULT hr = ForwardToInbox("PhoneGetCallInfo", &id, static_cast<void *>(buffer.bytes));
    if (longer)
    {
        *longer = false;
    }
    if (FAILED(hr))
    {
        return hr;
    }
    if (buffer.EndsAt(LongCallInfoSize))
    {
        memcpy(call, buffer.bytes, CallInfoSize);
        MergeDetails(id, call, true);
        if (longer)
        {
            *longer = true;
        }
        return S_OK;
    }
    if (buffer.EndsAt(CallInfoSize))
    {
        memcpy(call, buffer.bytes, CallInfoSize);
        MergeDetails(id, call, true);
        return S_OK;
    }
    hr = ConvertLayout(buffer, call, CallInfoSize, 6124, CallInfoMoves);
    if (SUCCEEDED(hr))
    {
        MergeDetails(id, call);
    }
    return hr;
}

/*++

Routine Description:

    All calls, in the old structure. Items of an array have no guard behind them, so its size
    tells the layout.

--*/

HRESULT
ReadCalls(std::vector<BYTE> &calls)
{
    BYTE counts[OutputBufferSize];
    BYTE *items = nullptr;
    UINT count = 0;
    HRESULT hr = ForwardToInbox("PhoneGetState", &items, &count, static_cast<void *>(counts));
    calls.clear();
    if (FAILED(hr))
    {
        return hr;
    }
    const size_t size = items && count ? LocalSize(items) / count : CallInfoSize;
    if (size != CallInfoSize && size != LongCallInfoSize && size != 6124)
    {
        hr = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    if (SUCCEEDED(hr) && items)
    {
        calls.resize(count * CallInfoSize);
    }
    for (UINT i = 0; i * CallInfoSize < calls.size(); i++)
    {
        BYTE *call = calls.data() + i * CallInfoSize;
        if (size != 6124)
        {
            memcpy(call, items + i * size, CallInfoSize);
            MergeDetails(*reinterpret_cast<const int *>(call + 3044), call, true);
            continue;
        }
        for (const FieldMove &move : CallInfoMoves)
        {
            memcpy(call + move.to, items + i * size + move.from, move.size);
        }
        MergeDetails(*reinterpret_cast<const int *>(call + 3044), call);
    }
    LocalFree(items);
    return hr;
}

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneExplicitCallTransfer(const GUID *line)
{
    TRY_INBOX(PhoneExplicitCallTransfer, line);
    return line ? SendChange(ChannelTransfer, line, 0, 0, nullptr) : E_POINTER;
}

HRESULT STDAPICALLTYPE
PhoneReinitiateCallerIdLookup(const int *call)
{
    TRY_INBOX(PhoneReinitiateCallerIdLookup, call);
    ChannelReply reply;
    return call ? SendCommand(ChannelLookupCaller, nullptr, *call, 0, nullptr, reply) : E_POINTER;
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneGetCallInfo(const int *id,
                 void *info)
{
    PASS_TO_WINDOWS(PhoneGetCallInfo, id, info);
    BYTE call[CallInfoSize];
    if (!id || !info)
    {
        return E_POINTER;
    }
    HRESULT hr = ReadCall(*id, call);
    if (SUCCEEDED(hr))
    {
        memcpy(info, call, CallInfoSize);
    }
    return hr;
}

/*++

Routine Description:

    The caller frees the array with PhoneFreeCallInfo. The counts can be missing.

--*/

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneGetState(void **calls,
              UINT *count,
              void *counts)
{
    PASS_TO_WINDOWS(PhoneGetState, calls, count, counts);
    std::vector<BYTE> all;
    if (!calls || !count)
    {
        return E_POINTER;
    }
    *calls = nullptr;
    *count = 0;
    HRESULT hr = ReadCalls(all);
    if (SUCCEEDED(hr) && counts)
    {
        hr = PhoneGetCallCounts(counts);
    }
    if (FAILED(hr) || all.empty())
    {
        return hr;
    }
    *calls = LocalAlloc(LMEM_FIXED, all.size());
    if (!*calls)
    {
        return E_OUTOFMEMORY;
    }
    memcpy(*calls, all.data(), all.size());
    *count = static_cast<UINT>(all.size() / CallInfoSize);
    return S_OK;
}

void STDAPICALLTYPE
PhoneFreeCallInfo(void *calls,
                  UINT)
{
    LocalFree(calls);
}

/*++

Routine Description:

    One flag for every action. Later versions number them differently and know fewer.

--*/

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneGetAvailableActions(const int *id,
                         int *actions,
                         UINT *count)
{
    PASS_TO_WINDOWS(PhoneGetAvailableActions, id, actions, count);
    static const BYTE laterActions[LaterActionCount] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  11,  12,
                                                        13, 14, 15, 16, 17, 18, 19, 37, 38, 0xFF};
    int found[ActionCount] = {}, all[ActionCount] = {};
    UINT known = ActionCount;
    if (!id || !actions || !count)
    {
        return E_POINTER;
    }
    HRESULT hr = ForwardToInbox("PhoneGetAvailableActions", id, static_cast<int *>(found), &known);
    if (FAILED(hr))
    {
        return hr;
    }
    if (known == ActionCount)
    {
        memcpy(all, found, sizeof(all));
        if (!InboxIsComplete() && LostVerbs(*id) & VerbPrivate)
        {
            all[9] = 1;
        }
    }
    else if (known == LaterActionCount)
    {
        for (UINT i = 0; i < known; i++)
        {
            if (laterActions[i] < ActionCount)
            {
                all[laterActions[i]] = found[i];
            }
        }
        const DWORD verbs = LostVerbs(*id);
        if (verbs & VerbPrivate)
        {
            all[9] = 1;
        }
        if (verbs & VerbMerge)
        {
            all[10] = 1;
        }
        for (UINT i = FirstLateVerb; i < 30; i++)
        {
            if (verbs >> i & 1)
            {
                all[i + 7] = 1;
            }
        }
    }
    else
    {
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    *count = min(*count, ActionCount);
    memcpy(actions, all, *count * sizeof(int));
    return S_OK;
}
} // extern "C"
