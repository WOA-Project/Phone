/*++

Module Name:

    LineState.cpp

Abstract:

    What the adapter remembers of a line: its configuration, its calls and the values that later
    services no longer ask for.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "AdapterObjects.h"
#include <objbase.h>
#include <stdio.h>
#include <stdarg.h>

void
LineState::Keep(const OldLineConfig &config)
{
    //
    // The first field says which of the others are valid.
    //
    const DWORD valid = *reinterpret_cast<const DWORD *>(config.Data);
    Lock lock(Section);
    if (valid & 4)
    {
        Forwarding = *reinterpret_cast<const DWORD *>(config.Data + 1176);
    }
    if (valid & 0x10)
    {
        wcsncpy_s(ForwardingNumber, reinterpret_cast<const WCHAR *>(config.Data + 1180), _TRUNCATE);
    }
    if (valid & 0x1000)
    {
        wcsncpy_s(VoicemailNumber, reinterpret_cast<const WCHAR *>(config.Data + 2604), _TRUNCATE);
    }
    if (valid & 0x4000)
    {
        InterlockedExchange(&Country, *reinterpret_cast<const LONG *>(config.Data + 2740));
    }
}

void
LineState::KeepVoicemail(int count,
                         int announce,
                         LPCWSTR text)
{
    {
        Lock lock(Section);
        VoicemailKnown = 1;
        VoicemailCount = count;
        VoicemailUrgent = announce;
    }
    //
    // Not with the section held: the channel takes its lock first and then this section.
    //
    ReportChange(ChangeLine, Id);
    if (announce)
    {
        PublishVoicemail(Id, count, text);
    }
}

void
LineState::KeepDial(DWORD callId,
                    OPERATION op)
{
    Lock lock(Section);
    m_dialled = callId;
    m_dialling = op;
}

void
LineState::KeepDialResult(HRESULT result,
                          OPERATION op)
{
    {
        Lock lock(Section);
        if (!m_dialled || m_dialling != op)
        {
            return;
        }
        const DWORD call = m_dialled;
        m_dialled = 0;
        if (SUCCEEDED(result) || m_failed == call)
        {
            return;
        }
        m_failed = call;
    }
    ShowCallError(ErrorOfDialResult(result, ServiceOn != 0), Id);
}

void
LineState::KeepProvisioning(int state)
{
    {
        Lock lock(Section);
        Provisioning = state;
    }
    ReportChange(ChangeLine, Id);
    //
    // Only one line has visual voicemail at a time.
    //
    if (state == 3 || state == 4)
    {
        StopOtherVoicemail(Id);
    }
}

void
LineState::KeepConnectivity(int state)
{
    {
        Lock lock(Section);
        Connectivity = state;
    }
    ReportChange(ChangeVoicemailConnectivity, Id);
}

void
LineState::KeepValues(const int (&values)[9])
{
    bool emergency; // begins or ends
    {
        Lock lock(Section);
        emergency = !values[2] != !Values[2];
        CopyMemory(Values, values, sizeof(Values));
        ValuesKnown = true;
    }
    if (emergency)
    {
        ShowEmergencyMode();
    }
}

void
LineState::KeepCalls(const OldCallUpdate *updates,
                     UINT count)
{
    DWORD endReason = 0;
    CallError error = CallErrorNone;
    bool started = false, transferred = false, busy = false;
    std::vector<CallRecord> asked, dismissed; // see CallerId.cpp
    {
        Lock lock(Section);
        for (UINT i = 0; updates && i < count; i++)
        {
            const BYTE *data = updates[i].Data;
            const DWORD id = *reinterpret_cast<const DWORD *>(data);
            const UINT64 valid = *reinterpret_cast<const UINT64 *>(data + 8);
            size_t place = 0;
            while (place < Calls.size() && Calls[place].Id != id)
            {
                place++;
            }
            const bool created = place == Calls.size();
            if (created)
            {
                Calls.emplace_back();
                Calls.back().Id = id;
            }
            CallRecord &call = Calls[place];
            const DWORD before = call.State;
            auto text = [&](size_t offset, size_t size)
            {
                const WCHAR *p = reinterpret_cast<const WCHAR *>(data + offset);
                return std::wstring(p, wcsnlen(p, size));
            };
            if (valid & 1)
            {
                call.Conference = *reinterpret_cast<const DWORD *>(data + 16);
            }
            if (valid & 4)
            {
                call.Name = text(24, 80);
            }
            if (valid & 8)
            {
                call.Number = text(184, 64);
            }
            if (valid & 0x20)
            {
                call.State = *reinterpret_cast<const DWORD *>(data + 760);
            }
            if (valid & 0x40)
            {
                call.EndReason = *reinterpret_cast<const DWORD *>(data + 764);
            }
            started = started || (created && call.State != CallIdle);
            transferred =
                transferred || (before == CallTransferring && call.State != CallTransferring);
            if (valid & 0x80)
            {
                call.Direction = *reinterpret_cast<const DWORD *>(data + 768);
            }
            if (valid & 0x20000)
            {
                CopyMemory(&call.Started, data + 780, sizeof(call.Started));
            }
            //
            // What the structure of the reduced service lost, see ChannelCallDetails.
            //
            ChannelCallDetails &details = call.Details;
            auto keep = [&](int bit, size_t offset, DWORD &value)
            {
                if (valid >> bit & 1)
                {
                    value = *reinterpret_cast<const DWORD *>(data + offset);
                }
            };
            keep(1, 20, details.Verbs);
            keep(25, 2524, details.Value3076);
            if (valid >> 26 & 1)
            {
                details.Flags = (details.Flags & ~0x80u) |
                                (*reinterpret_cast<const DWORD *>(data + 2528) ? 0x80 : 0);
            }
            for (int k = 0; k < ARRAYSIZE(details.Values); k++)
            {
                keep(34 + k, 2540 + k * 4, details.Values[k]);
            }
            keep(44, 2576, details.Value5248);
            keep(46, 3092, details.Participant);
            keep(49, 3872, details.Value6576);
            if (valid >> 49 & 1)
            {
                wcsncpy_s(details.Text6298, text(3614, ARRAYSIZE(details.Text6298)).c_str(),
                          _TRUNCATE);
            }
            keep(50, 3880, details.Value6584);
            if (created && call.State == CallIncoming && m_forwardedAt &&
                GetTickCount64() - m_forwardedAt <= 10000)
            {
                wcsncpy_s(details.Forwarded, m_forwarded.c_str(), _TRUNCATE);
                details.Flags |= 0x200;
                m_forwardedAt = 0;
            }
            if (!call.AskedCallerId && WantsCallerId(call))
            {
                call.AskedCallerId = true;
                asked.push_back(call);
            }
            if (call.State == CallIdle)
            {
                if (before == CallIncoming && !created)
                {
                    dismissed.push_back(call);
                }
                endReason = call.EndReason;
                if (m_failed != id)
                {
                    error = ErrorOfEndReason(endReason, ServiceOn != 0);
                    m_failed = error ? id : m_failed;
                }
                Calls.erase(Calls.begin() + place);
            }
        }
        for (const CallRecord &call : Calls)
        {
            busy = busy || call.State == CallIncoming || call.State == CallDialing;
        }
    }
    //
    // The sounds of CallProgress of the old service. A new call ends that of the last one.
    //
    if (started || busy)
    {
        StopEndSound();
    }
    else if (endReason)
    {
        PlayEndSound(endReason, Country);
    }
    if (transferred)
    {
        PlayTransferSound();
    }
    FollowRecordings(false);
    ShowCallError(error, Id);
    for (const CallRecord &call : asked)
    {
        AskCallerIdApp(call);
    }
    for (const CallRecord &call : dismissed)
    {
        ReportDismissed(Id, call, DismissReason(call.EndReason));
    }
}

/*++

Routine Description:

    Notes of the network about a call, as PhoneController of the old service took them. Other
    codes are not for this.

--*/

void
LineState::KeepSupplementary(DWORD code,
                             IUnknown *result)
{
    const DWORD held = 0x80356, retrieved = 0x80357, conference = 0x80358, forwarded = 0x80F84,
                incomingForwarded = 0x80F85;
    const GUID IID_CallNote = {
        0xcd82a40a, 0x657c, 0x482e, {0x9e, 0x42, 0x55, 0x96, 0x4c, 0xd0, 0x94, 0x42}};

    struct CallNote
    {
        BYTE Reserved[56];
        DWORD Call;
        DWORD Reserved2;
        const WCHAR *Number;
    };

    CallNote *note = nullptr;
    if (code != held && code != retrieved && code != conference && code != forwarded &&
        code != incomingForwarded)
    {
        return;
    }
    if (FAILED(result->QueryInterface(IID_CallNote, reinterpret_cast<void **>(&note))) || !note)
    {
        return;
    }
    {
        Lock lock(Section);
        CallRecord *call = nullptr;
        for (CallRecord &c : Calls)
        {
            if (c.Id == note->Call)
            {
                call = &c;
            }
        }
        if (code == incomingForwarded)
        {
            //
            // It comes before the call, which has ten seconds to follow.
            //
            m_forwarded = note->Number ? note->Number : L"";
            m_forwardedAt = GetTickCount64();
        }
        else if (code == forwarded)
        {
            if (!call && Calls.size() == 1)
            {
                call = &Calls[0];
            }
            if (call)
            {
                wcsncpy_s(call->Details.Forwarded, note->Number ? note->Number : L"", _TRUNCATE);
                call->Details.Flags |= 0x200;
            }
        }
        else if (call && code == conference)
        {
            call->Details.Participant = 1;
        }
        else if (call)
        {
            call->Details.RemoteHold = code == held;
        }
    }
    reinterpret_cast<IUnknown *>(note)->Release();
    ReportChange(ChangeCall, Id);
}

/*++

Routine Description:

    The app gets a minute to take the call. Without an app line nothing can be moved.

--*/

DWORD
LineState::UpgradeStateOf(const CallRecord &call)
{
    const DWORD now = call.Details.Upgrade;
    if (now == UpgradeEnded || now == UpgradeConfirming ||
        (now == UpgradeRunning && GetTickCount64() - call.UpgradeStarted < 60000))
    {
        return now;
    }
    if (call.Conference || ReadPhoneText(L"PreferredCallUpgradeLineId").empty())
    {
        return UpgradeNotPossible;
    }
    return call.State == CallActive ? UpgradePossible
           : call.State == CallHeld ? UpgradeNotActive
                                    : UpgradeNotPossible;
}

bool
LineState::HasCalls()
{
    Lock lock(Section);
    return !Calls.empty();
}

void
LineState::SetHost(OldLineHost *host)
{
    OldLineHost *old;
    if (host)
    {
        host->AddRef();
    }
    {
        Lock lock(Section);
        old = Host;
        Host = host;
        if (!host)
        {
            Calls.clear();
        }
    }
    if (old)
    {
        old->Release();
    }
}

OldLineHost *
LineState::GetHost()
{
    Lock lock(Section);
    if (Host)
    {
        Host->AddRef();
    }
    return Host;
}

/*++

Routine Description:

    The service has no method for this any more, but it takes the value from the line state.

--*/

HRESULT
LineState::ChangeCapabilities(DWORD capabilities,
                              bool add)
{
    int v[9];
    {
        Lock lock(Section);
        if (!ValuesKnown || !Host)
        {
            return E_NOT_VALID_STATE;
        }
        CopyMemory(v, Values, sizeof(v));
    }
    v[8] = static_cast<int>(add ? v[8] | capabilities : v[8] & ~capabilities);
    OldLineHost *host = GetHost();
    if (!host)
    {
        return E_NOT_VALID_STATE;
    }
    HRESULT hr = host->OnLineStateChanged(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]);
    host->Release();
    return hr;
}

/*++

Routine Description:

    Sends the number of the call again. The service then looks for the caller once more.

--*/

HRESULT
LineState::LookupCaller(DWORD callId)
{
    OldCallUpdate *update = new OldCallUpdate();
    bool found = false;
    {
        Lock lock(Section);
        for (const CallRecord &call : Calls)
        {
            if (call.Id != callId)
            {
                continue;
            }
            *reinterpret_cast<DWORD *>(update->Data) = callId;
            *reinterpret_cast<UINT64 *>(update->Data + 8) = 8;
            wcsncpy_s(reinterpret_cast<WCHAR *>(update->Data + 184), 64, call.Number.c_str(),
                      _TRUNCATE);
            found = true;
        }
    }
    OldLineHost *host = found ? GetHost() : nullptr;
    HRESULT hr = host ? host->OnCallsChanged(update, 1) : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (host)
    {
        host->Release();
    }
    delete update;
    return hr;
}

/*++

Routine Description:

    Keeps what the caller ID app said, and gives the name to the phone service. Without a new name
    the service gets the old one, so that programs read the call again.

--*/

HRESULT
LineState::SetOrigin(DWORD callId,
                     LPCWSTR text,
                     DWORD parts)
{
    OldCallUpdate *update = new OldCallUpdate();
    HRESULT hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    {
        Lock lock(Section);
        for (CallRecord &call : Calls)
        {
            if (call.Id != callId)
            {
                continue;
            }
            CallOrigin origin = call.Origin;
            if (!ReadCallOrigin(text, parts, origin))
            {
                hr = E_INVALIDARG;
                break;
            }
            origin.Parts |= parts & (OriginPicture * 2 - 1);
            call.Origin = origin;
            *reinterpret_cast<DWORD *>(update->Data) = callId;
            *reinterpret_cast<UINT64 *>(update->Data + 8) = 4;
            wcsncpy_s(reinterpret_cast<WCHAR *>(update->Data + 24), 80,
                      (call.Name.empty() ? origin.Name : call.Name).c_str(), _TRUNCATE);
            hr = S_OK;
        }
    }
    OldLineHost *host = SUCCEEDED(hr) ? GetHost() : nullptr;
    if (SUCCEEDED(hr))
    {
        hr = host ? host->OnCallsChanged(update, 1) : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    if (host)
    {
        host->Release();
    }
    delete update;
    return hr;
}
