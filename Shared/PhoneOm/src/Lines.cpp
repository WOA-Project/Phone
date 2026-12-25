/*++

Module Name:

    Lines.cpp

Abstract:

    Lines, the settings of a line and the apps that are chosen for calls.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

volatile LONG g_initialized;

extern "C"
{
/*++

Routine Description:

    Same on both sides.

--*/

HRESULT STDAPICALLTYPE
PhoneAPIInitialize()
{
    HRESULT hr = ForwardToInbox("PhoneAPIInitialize");
    if (SUCCEEDED(hr))
    {
        InterlockedIncrement(&g_initialized);
    }
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneAPIUninitialize()
{
    HRESULT hr = ForwardToInbox("PhoneAPIUninitialize");
    if (SUCCEEDED(hr) && InterlockedDecrement(&g_initialized) < 0)
    {
        InterlockedIncrement(&g_initialized);
    }
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneGetLines(GUID **lines,
              UINT *count)
{
    return ForwardToInbox("PhoneGetLines", lines, count);
}

HRESULT STDAPICALLTYPE
PhoneIsVoiceRoamingRestrictionActive(const GUID *line,
                                     int *active)
{
    TRY_INBOX(PhoneIsVoiceRoamingRestrictionActive, line, active);
    ChannelReply reply;
    if (!active)
    {
        return E_POINTER;
    }
    *active = 0;
    HRESULT hr = SendCommand(ChannelGetVoiceRoaming, line, 0, 0, nullptr, reply);
    if (SUCCEEDED(hr))
    {
        *active = reply.A != 0;
    }
    return hr;
}

/*++

Routine Description:

    PIN2 travels from the app that asks for it to the SIM contacts through the phone service. The
    calls of the service are gone, and no build at hand shows how they worked. The callers give up
    on the fixed dialing numbers and carry on.

--*/

HRESULT STDAPICALLTYPE
PhoneSimGetPin2(void *async,
                const GUID *line,
                BOOL ask,
                WCHAR *pin2,
                UINT size)
{
    TRY_INBOX(PhoneSimGetPin2, async, line, ask, pin2, size);
    if (pin2 && size)
    {
        *pin2 = 0;
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}

HRESULT STDAPICALLTYPE
PhoneSimNotifyPin2Available(const GUID *line,
                            UINT request,
                            const WCHAR *pin2)
{
    TRY_INBOX(PhoneSimNotifyPin2Available, line, request, pin2);
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}

HRESULT STDAPICALLTYPE
PhoneGetLinesEx(DWORD capabilities,
                GUID **lines,
                UINT *count)
{
    return ForwardToInbox("PhoneGetLinesEx", capabilities, lines, count);
}

HRESULT STDAPICALLTYPE
PhoneGetDefaultOutgoingLine(GUID *line)
{
    return ForwardToInbox("PhoneGetDefaultOutgoingLine", line);
}

HRESULT STDAPICALLTYPE
PhoneGetProviderLineLockInfo(const GUID *line,
                             void *info)
{
    return ForwardToInbox("PhoneGetProviderLineLockInfo", line, info);
}

/*++

Routine Description:

    Which modem, slot and SIM a line belongs to. The export is still there, but the reduced
    service refuses it for every line. CallsSettings.dll then shows errors for voicemail and
    never gets past asking for call forwarding.

--*/

HRESULT STDAPICALLTYPE
PhoneGetCellularApiComponentInfo(const GUID *line,
                                 void *info)
{
    if (!line || !info)
    {
        return E_POINTER;
    }
    HRESULT hr = ForwardToInbox("PhoneGetCellularApiComponentInfo", line, info);
    if (SUCCEEDED(hr) || InboxIsComplete())
    {
        return hr;
    }
    ChannelReply reply;
    if (FAILED(SendCommand(ChannelGetComponentInfo, line, 0, 0, nullptr, reply)))
    {
        return hr;
    }
    CopyMemory(info, reply.Text2, channelComponentInfo);
    return S_OK;
}

HRESULT STDAPICALLTYPE
PhoneModifyCallerIdSetting(const GUID *line,
                           int setting)
{
    return ForwardToInbox("PhoneModifyCallerIdSetting", line, setting);
}

HRESULT STDAPICALLTYPE
PhoneGetAppListByType(int type,
                      void **apps,
                      UINT *count)
{
    return ForwardToInbox("PhoneGetAppListByType", type, apps, count);
}

HRESULT STDAPICALLTYPE
PhoneGetActiveAppByType(int type,
                        void *app)
{
    return ForwardToInbox("PhoneGetActiveAppByType", type, app);
}

HRESULT STDAPICALLTYPE
PhoneSetActiveAppByType(int type,
                        const void *app)
{
    return ForwardToInbox("PhoneSetActiveAppByType", type, app);
}

HRESULT STDAPICALLTYPE
PhoneGetActiveSpamFilterApp(int *type,
                            void *app)
{
    return ForwardToInbox("PhoneGetActiveSpamFilterApp", type, app);
}

HRESULT STDAPICALLTYPE
PhoneSetActiveSpamFilterApp(int type,
                            const void *app)
{
    return ForwardToInbox("PhoneSetActiveSpamFilterApp", type, app);
}

/*++

Routine Description:

    Same call, different structure.

--*/

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneGetProviderLineInfo(const GUID *line,
                         void *info)
{
    PASS_TO_WINDOWS(PhoneGetProviderLineInfo, line, info);
    OutputBuffer buffer;
    HRESULT hr =
        ForwardToInbox("PhoneGetProviderLineInfo", line, static_cast<void *>(buffer.bytes));
    if (FAILED(hr))
    {
        return hr;
    }
    const bool middle = ConvertNewLayout(buffer, info, LineInfoSize, 1616, MiddleLineInfoMoves);
    if (!middle)
    {
        hr = ConvertLayout(buffer, info, LineInfoSize, 1480, LineInfoMoves);
    }
    if (FAILED(hr) || buffer.EndsAt(LineInfoSize))
    {
        return hr;
    }
    BYTE *bytes = static_cast<BYTE *>(info);
    if (!middle)
    {
        *reinterpret_cast<int *>(bytes + 1736) = -1; // "not set", as the old service starts with
    }
    *reinterpret_cast<int *>(bytes + 412) = 4; // visual voicemail not connected
    ChannelReply state;
    if (FAILED(SendCommand(ChannelGetLineState, line, 0, 0, nullptr, state)))
    {
        return S_OK;
    }
    wcsncpy_s(reinterpret_cast<WCHAR *>(bytes + 128), 64, state.Text2, _TRUNCATE);
    if (state.D & 1)
    {
        *reinterpret_cast<DWORD *>(bytes + 272) = state.B;
    }
    if (!middle)
    {
        *reinterpret_cast<DWORD *>(bytes + 276) = state.A;
        wcsncpy_s(reinterpret_cast<WCHAR *>(bytes + 280), 64, state.Text, _TRUNCATE);
    }
    *reinterpret_cast<DWORD *>(bytes + 408) = state.D >> 8 & 0xFF;
    *reinterpret_cast<DWORD *>(bytes + 412) = state.D >> 16 & 0xFF;
    return S_OK;
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneGetProviderLineServiceInfo(const GUID *line,
                                void *info)
{
    PASS_TO_WINDOWS(PhoneGetProviderLineServiceInfo, line, info);
    OutputBuffer buffer;
    HRESULT hr =
        ForwardToInbox("PhoneGetProviderLineServiceInfo", line, static_cast<void *>(buffer.bytes));
    if (SUCCEEDED(hr))
    {
        hr = ConvertLayout(buffer, info, ServiceInfoSize, 312, ServiceInfoMoves);
    }
    //
    // Bit 2 says the line supports call forwarding. CallsSettings.dll then calls
    // PhoneRefreshCallForwardingState, and gives up on every setting of the SIM if that fails.
    // Without the channel, the line does not support it.
    //
    ChannelReply state;
    if (SUCCEEDED(hr) && InboxIsRenumbered() &&
        FAILED(SendCommand(ChannelGetLineState, line, 0, 0, nullptr, state)))
    {
        *reinterpret_cast<DWORD *>(static_cast<BYTE *>(info) + 284) &= ~4u;
    }
    return hr;
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneGetCallCounts(void *counts)
{
    PASS_TO_WINDOWS(PhoneGetCallCounts, counts);
    OutputBuffer buffer;
    HRESULT hr = ForwardToInbox("PhoneGetCallCounts", static_cast<void *>(buffer.bytes));
    return FAILED(hr) ? hr : ConvertLayout(buffer, counts, 48, 44, CallCountMoves);
}
} // extern "C"

/*++

Routine Description:

    No line stands for the default one in some functions.

--*/

HRESULT
ResolveLine(const GUID *line,
            GUID &id)
{
    if (!line)
    {
        return E_POINTER;
    }
    id = *line;
    return id == GUID_NULL ? PhoneGetDefaultOutgoingLine(&id) : S_OK;
}

HRESULT
GetServiceInfo(const GUID *line,
               ServiceInfo &info)
{
    GUID id;
    HRESULT hr = ResolveLine(line, id);
    return FAILED(hr) ? hr : PhoneGetProviderLineServiceInfo(&id, info.Bytes);
}

bool
CanTakeCalls(const ServiceInfo &info)
{
    return (info.At(304) & 0x18) != 0;
}
