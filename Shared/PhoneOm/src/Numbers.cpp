/*++

Module Name:

    Numbers.cpp

Abstract:

    Phone numbers: assisted dialing and the prefixes of international numbers.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

namespace
{
HRESULT
MapNumber(DWORD kind,
          bool international,
          const WCHAR *number,
          const WCHAR *operatorNumber,
          const WCHAR *country,
          WCHAR *result,
          UINT size)
{
    if (!number || !result || !size)
    {
        return E_POINTER;
    }
    std::wstring text;
    ChannelReply reply;
    *result = 0;
    Append(text, number);
    Append(text, operatorNumber ? operatorNumber : L"");
    Append(text, country, true);
    HRESULT hr = SendCommand(ChannelMapNumber, nullptr, kind, international, text.c_str(), reply);
    return FAILED(hr) ? hr : CopyText(result, size, reply.Text);
}

} // namespace

/*++

Routine Description:

    The parts are separated by line ends, so none can have one.

--*/

void
Append(std::wstring &text,
       const WCHAR *part,
       bool last)
{
    for (; *part; part++)
    {
        text += *part == L'\n' || *part == L'\r' ? L' ' : *part;
    }
    if (!last)
    {
        text += L'\n';
    }
}

/*++

Routine Description:

    Country code of the default line, or of the region of Windows.

--*/

std::wstring
DefaultCountry()
{
    ServiceInfo info = {};
    GUID none = GUID_NULL;
    if (SUCCEEDED(GetServiceInfo(&none, info)) && *info.Text(128) && wcscmp(info.Text(128), L"0"))
    {
        return std::wstring(info.Text(128), wcsnlen(info.Text(128), 4));
    }
    WCHAR region[8] = {};
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_ICOUNTRY, region, ARRAYSIZE(region));
    return region;
}

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneIsPhoneNumberInBlockList(const WCHAR *number,
                              int *blocked)
{
    TRY_INBOX(PhoneIsPhoneNumberInBlockList, number, blocked);
    if (!blocked)
    {
        return E_POINTER;
    }
    *blocked = 0;
    return S_OK;
}

HRESULT STDAPICALLTYPE
PhoneGetAssistedDialSetting(int *setting)
{
    TRY_INBOX(PhoneGetAssistedDialSetting, setting);
    return GetSetting(ChannelAssistedDial, setting);
}

HRESULT STDAPICALLTYPE
PhoneGetAssistedDialNumber(const WCHAR *number,
                           int international,
                           const WCHAR *operatorNumber,
                           const WCHAR *reserved,
                           WCHAR *result,
                           UINT size)
{
    TRY_INBOX(PhoneGetAssistedDialNumber, number, international, operatorNumber, reserved, result,
              size);
    return MapNumber(ChannelMapAssisted, international != 0, number, operatorNumber, L"", result,
                     size);
}

HRESULT STDAPICALLTYPE
PhoneMapIddPrefixToPlus(const WCHAR *number,
                        const WCHAR *operatorNumber,
                        const WCHAR *reserved,
                        WCHAR *result,
                        UINT size)
{
    TRY_INBOX(PhoneMapIddPrefixToPlus, number, operatorNumber, reserved, result, size);
    return MapNumber(ChannelMapIddToPlus, false, number, operatorNumber,
                     operatorNumber ? L"" : DefaultCountry().c_str(), result, size);
}

HRESULT STDAPICALLTYPE
PhoneMapPlusToDialingPrefix(const WCHAR *number,
                            const WCHAR *operatorNumber,
                            WCHAR *result,
                            UINT size)
{
    TRY_INBOX(PhoneMapPlusToDialingPrefix, number, operatorNumber, result, size);
    return MapNumber(ChannelMapPlusToPrefix, false, number, operatorNumber,
                     operatorNumber ? L"" : DefaultCountry().c_str(), result, size);
}
} // extern "C"
