/*++

Module Name:

    Video.cpp

Abstract:

    Video calls.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneRefreshVideoCallingSetting(const GUID *line)
{
    TRY_INBOX(PhoneRefreshVideoCallingSetting, line);
    return SendCommand(ChannelRefreshVideoSetting, line);
}

HRESULT STDAPICALLTYPE
PhoneModifyVideoCallingSetting(const GUID *line,
                               int on)
{
    TRY_INBOX(PhoneModifyVideoCallingSetting, line, on);
    return line ? SendChange(ChannelSetVideoSetting, line, on != 0, 0, nullptr) : E_POINTER;
}

HRESULT STDAPICALLTYPE
PhoneIsVideoCallingEnabled(const GUID *line,
                           int *enabled)
{
    TRY_INBOX(PhoneIsVideoCallingEnabled, line, enabled);
    ServiceInfo info = {};
    if (!enabled)
    {
        return E_POINTER;
    }
    *enabled = 0;
    HRESULT hr = GetServiceInfo(line, info);
    if (SUCCEEDED(hr))
    {
        *enabled = info.At(304) >> 8 & 1;
    }
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneIsVideoCallingSwitchActionable(const GUID *line,
                                    int *actionable)
{
    TRY_INBOX(PhoneIsVideoCallingSwitchActionable, line, actionable);
    ServiceInfo info = {};
    ChannelReply reply;
    GUID id;
    int feature;
    if (!actionable)
    {
        return E_POINTER;
    }
    *actionable = 0;
    HRESULT hr = GetSetting(ChannelVideoFeature, &feature);
    if (FAILED(hr) || !feature)
    {
        return hr;
    }
    hr = ResolveLine(line, id);
    if (SUCCEEDED(hr))
    {
        hr = PhoneGetProviderLineServiceInfo(&id, info.Bytes);
    }
    if (FAILED(hr) || !(info.At(284) & 8))
    {
        return hr; // the line has no video calls
    }
    hr = SendCommand(ChannelGetVideoState, &id, 0, 0, nullptr, reply);
    if (SUCCEEDED(hr))
    {
        *actionable = reply.A != 0;
    }
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneGetVideoCapabilitySharingSettings(const GUID *line,
                                       int *on,
                                       int *second)
{
    TRY_INBOX(PhoneGetVideoCapabilitySharingSettings, line, on, second);
    ChannelReply reply;
    if (!line || !on || !second)
    {
        return E_POINTER;
    }
    HRESULT hr = SendCommand(ChannelGetVideoSharing, line, 0, 0, nullptr, reply);
    *on = SUCCEEDED(hr) ? reply.A : 0;
    *second = SUCCEEDED(hr) ? reply.B : 0;
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneSetVideoCapabilitySharingSettings(const GUID *line,
                                       int on)
{
    TRY_INBOX(PhoneSetVideoCapabilitySharingSettings, line, on);
    return SendCommand(ChannelSetVideoSharing, line, on != 0);
}

HRESULT STDAPICALLTYPE
PhoneGetVideoCapabilities(const WCHAR *number,
                          int *capabilities)
{
    TRY_INBOX(PhoneGetVideoCapabilities, number, capabilities);
    ChannelReply reply = {};
    if (!number || !capabilities)
    {
        return E_POINTER;
    }
    *capabilities = 0;
    std::wstring text;
    Append(text, number);
    Append(text, DefaultCountry().c_str(), true);
    HRESULT hr = *number
                     ? SendCommand(ChannelGetVideoCapabilities, nullptr, 0, 0, text.c_str(), reply)
                     : E_INVALIDARG;
    //
    // The network is asked; that takes up to ten seconds unless the registry says something
    // else.
    //
    const DWORD operation = SUCCEEDED(hr) ? reply.B : 0;
    for (int i = 0; operation && i < 250; i++)
    {
        hr = SendCommand(ChannelGetOperation, nullptr, operation, 0, nullptr, reply);
        if (hr != E_PENDING)
        {
            break;
        }
        Sleep(100);
    }
    if (hr == E_PENDING)
    {
        hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }
    if (SUCCEEDED(hr))
    {
        *capabilities = reply.A;
    }
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneGetDeviceSupportsVideoCalling(int *supported)
{
    TRY_INBOX(PhoneGetDeviceSupportsVideoCalling, supported);
    return GetSetting(ChannelVideoCalling, supported);
}

HRESULT STDAPICALLTYPE
PhoneAddVideo(const int *call)
{
    TRY_INBOX(PhoneAddVideo, call);
    return SendCallCommand(ChannelVideoCall, call, ChannelVideoAdd);
}

HRESULT STDAPICALLTYPE
PhoneDropVideo(const int *call)
{
    TRY_INBOX(PhoneDropVideo, call);
    return SendCallCommand(ChannelVideoCall, call, ChannelVideoDrop);
}

HRESULT STDAPICALLTYPE
PhoneAcceptVideo(const int *call)
{
    TRY_INBOX(PhoneAcceptVideo, call);
    return SendCallCommand(ChannelVideoCall, call, ChannelVideoAccept);
}

HRESULT STDAPICALLTYPE
PhoneRejectVideo(const int *call)
{
    TRY_INBOX(PhoneRejectVideo, call);
    return SendCallCommand(ChannelVideoCall, call, ChannelVideoReject);
}

HRESULT STDAPICALLTYPE
PhoneSetLocalVideo(const int *call,
                   int on)
{
    TRY_INBOX(PhoneSetLocalVideo, call, on);
    return SendCallCommand(ChannelVideoCall, call, on ? ChannelVideoLocalOn : ChannelVideoLocalOff);
}

HRESULT STDAPICALLTYPE
PhoneSetVideoPaused(const int *call,
                    int paused)
{
    TRY_INBOX(PhoneSetVideoPaused, call, paused);
    return SendCallCommand(ChannelVideoCall, call, ChannelVideoPause, nullptr, paused != 0);
}
} // extern "C"
