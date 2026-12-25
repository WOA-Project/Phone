/*++

Module Name:

    Branding.cpp

Abstract:

    The name and the colour of the operator.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

namespace
{
/*++

Routine Description:

    Which values and texts BrandingInfo in Phoneutil.dll reads. The adapter puts them back in
    their places.

--*/

HRESULT
GetBranding(const LineInfo &line,
            const ServiceInfo &service,
            std::wstring &name)
{
    std::wstring text;
    ChannelReply reply;
    for (int value : {line.At(1456), line.At(1736), service.At(140), service.At(144),
                      service.At(280), service.At(292)})
    {
        Append(text, std::to_wstring(value).c_str());
    }
    Append(text, line.Text(416));
    Append(text, line.Text(1480));
    Append(text, service.Text(152), true);
    HRESULT hr = SendCommand(ChannelGetBranding, nullptr, 0, 0, text.c_str(), reply);
    if (SUCCEEDED(hr))
    {
        name = reply.Text;
    }
    return hr;
}

HRESULT
GetBranding(const GUID *line,
            LineInfo &info,
            std::wstring &name)
{
    ServiceInfo service = {};
    HRESULT hr = PhoneGetProviderLineInfo(line, info.Bytes);
    if (SUCCEEDED(hr))
    {
        hr = PhoneGetProviderLineServiceInfo(line, service.Bytes);
    }
    return FAILED(hr) ? hr : GetBranding(info, service, name);
}

} // namespace

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneGetBrandingText(const GUID *line,
                     WCHAR *text,
                     UINT size)
{
    TRY_INBOX(PhoneGetBrandingText, line, text, size);
    LineInfo info = {};
    std::wstring name;
    if (!line || !text || !size)
    {
        return E_POINTER;
    }
    *text = 0;
    HRESULT hr = GetBranding(line, info, name);
    return FAILED(hr) ? hr : CopyText(text, size, name.c_str());
}

/*++

Routine Description:

    The line the phone app shows. Later services still take it but do not tell it, so the
    adapter keeps it too.

--*/

HRESULT STDAPICALLTYPE
PhoneSetForegroundLine(const GUID *line)
{
    HRESULT hr = ForwardToInbox("PhoneSetForegroundLine", line);
    ChannelReply reply;
    if (SUCCEEDED(hr) && !InboxHas("PhoneGetAggregateBranding"))
    {
        SendCommand(ChannelSetForegroundLine, line, 0, 0, nullptr, reply);
    }
    return hr;
}

/*++

Routine Description:

    Of the line in front. If no program said which one that is, it is the one with a call, or
    the default line.

--*/

HRESULT STDAPICALLTYPE
PhoneGetAggregateBranding(AggregateBranding *branding)
{
    TRY_INBOX(PhoneGetAggregateBranding, branding);
    LineInfo info = {};
    std::wstring name;
    GUID line = GUID_NULL;
    if (!branding)
    {
        return E_POINTER;
    }
    *branding = {};
    branding->Color = -1;
    ChannelReply front;
    const bool told =
        SUCCEEDED(SendCommand(ChannelGetForegroundLine, nullptr, 0, 0, nullptr, front)) &&
        front.A && SUCCEEDED(CLSIDFromString(front.Text, &line));
    if ((!told && FAILED(PhoneGetDefaultOutgoingLine(&line))) || line == GUID_NULL)
    {
        return S_OK;
    }
    HRESULT hr = GetBranding(&line, info, name);
    if (FAILED(hr))
    {
        return hr;
    }
    branding->Known = 1;
    branding->Color = info.At(1476);
    return CopyText(branding->Text, ARRAYSIZE(branding->Text), name.c_str());
}
} // extern "C"
