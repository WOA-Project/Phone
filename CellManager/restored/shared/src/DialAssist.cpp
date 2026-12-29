/*++

Module Name:

    DialAssist.cpp

Abstract:

    What the phone service answered with the help of PhoneUtil.dll and the registry: numbers for
    calls to and from other countries, the numbers of the voicemail, the name to show for a line,
    and what the phone can do. The PhoneUtil.dll of Windows lost most of it, so that of 23595
    beside this module does the work.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneFront.h"
#include "DialCodes.h"

namespace
{
const HRESULT NoFunction = HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
const size_t CountrySize = 8;
const int BrandingKind = 5;
const WCHAR ProviderKey[] = L"Service\\CellularProvider\\";

struct DialAssist : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetAssistedDial(PCWSTR number,
                    int international,
                    PCWSTR country,
                    PWSTR result,
                    UINT size,
                    int *a,
                    int *b) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    GetIncomingAssistedDialNumber(PCWSTR number,
                                  PCWSTR country,
                                  PWSTR result,
                                  UINT size) = 0; // 4
};

struct BrandingInfo : IUnknown
{
    virtual PCWSTR STDMETHODCALLTYPE GetText() = 0; // 3
    virtual PCWSTR STDMETHODCALLTYPE GetLogo() = 0; // 4, a path
    virtual void STDMETHODCALLTYPE Unused5() = 0;
    virtual void STDMETHODCALLTYPE Unused6() = 0;
    virtual HRESULT STDMETHODCALLTYPE
    Initialize(int kind,
               const LineInfo *info,
               const LineServiceInfo *service,
               int severalLines) = 0; // 7
};

using GetCountryCode = HRESULT(STDAPICALLTYPE *)(PCWSTR operatorNumber, PWSTR country, UINT size);

template <class Interface>
HRESULT Create(PCSTR name, ComPtr<Interface>& object)
{
    const auto create = PhoneUtilFunction<HRESULT(STDAPICALLTYPE *)(Interface **)>(name);
    return (create != nullptr) ? create(object.ReleaseAndGetAddressOf()) : NoFunction;
}

HRESULT CountryOf(PCWSTR operatorNumber, WCHAR (&country)[CountrySize])
{
    const auto function = PhoneUtilFunction<GetCountryCode>("GetCountryCodeFromOperatorNum");
    return (function != nullptr) ? function(operatorNumber, country, CountrySize) : NoFunction;
}

HRESULT CopyText(PWSTR target, UINT size, PCWSTR text)
{
    return (wcsncpy_s(target, size, text, _TRUNCATE) == 0) ? S_OK : HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
}

//
// VideoCallingSupportedData: whether the PC has a service for the presence of contacts
//
bool HasPresenceService()
{
    const SC_HANDLE manager = OpenSCManagerW(nullptr, SERVICES_ACTIVE_DATABASEW, SC_MANAGER_CONNECT);
    if (manager == nullptr)
    {
        return false;
    }
    bool found = false;
    for (PCWSTR name : {L"QcRcsPresSvc", L"FakePresenceSvc"})
    {
        const SC_HANDLE service = found ? nullptr : OpenServiceW(manager, name, SERVICE_QUERY_CONFIG);
        if (service != nullptr)
        {
            found = true;
            CloseServiceHandle(service);
        }
    }
    CloseServiceHandle(manager);
    return found;
}
}

HRESULT ReadVoicemailNumbers(PCWSTR line, PWSTR number, UINT numberSize, PWSTR own, UINT ownSize, int *overridden)
{
    if ((*line == 0) || (wcspbrk(line, L"\\/") != nullptr))
    {
        return E_INVALIDARG;
    }
    const std::wstring key = std::wstring(ProviderKey) + line;
    *overridden = static_cast<int>(ReadPhoneNumber(key.c_str(), L"OverrideVoicemailNumberEnabled", 0));
    const HRESULT hr = CopyText(number, numberSize, ReadPhoneText(key.c_str(), L"DefaultVoicemailNumber").c_str());
    return SUCCEEDED(hr) ? CopyText(own, ownSize, ReadPhoneText(key.c_str(), L"OverrideVoicemailNumber").c_str())
                         : hr;
}

//
// PhoneRpcMapIddPrefixToPlus, and for the other way PhoneMapPlusToDialingPrefix, which the client
// did by itself. The first gives an empty text if the settings of assisted dialing are off
//
HRESULT MapDialPrefix(bool toPlus, PCWSTR number, PCWSTR operatorNumber, PCWSTR country, PWSTR result, UINT size)
{
    WCHAR code[CountrySize] = L"";
    ComPtr<DialAssist> assist;
    HRESULT hr = (operatorNumber != nullptr) ? CountryOf(operatorNumber, code) : CopyText(code, CountrySize, country);
    if (!toPlus)
    {
        const auto function =
            PhoneUtilFunction<HRESULT(STDAPICALLTYPE *)(PCWSTR, PCWSTR, PWSTR, size_t)>("MapPlusToDialingPrefix");
        return FAILED(hr) ? hr : (function != nullptr) ? function(number, code, result, size) : NoFunction;
    }
    if (SUCCEEDED(hr))
    {
        hr = Create("CreateDialAssist", assist);
    }
    return SUCCEEDED(hr) ? assist->GetIncomingAssistedDialNumber(number, code, result, size) : hr;
}

HRESULT GetAssistedDialNumber(PCWSTR number, int international, PCWSTR operatorNumber, PWSTR result, UINT size)
{
    WCHAR code[CountrySize] = L"";
    ComPtr<DialAssist> assist;
    HRESULT hr = Create("CreateDialAssist", assist);
    if (SUCCEEDED(hr))
    {
        hr = CountryOf(operatorNumber, code);
    }
    int a = 0;
    int b = 0;
    return SUCCEEDED(hr) ? assist->GetAssistedDial(number, international, code, result, size, &a, &b) : hr;
}

HRESULT GetTelUri(PCWSTR number, PCWSTR country, PWSTR uri, UINT size)
{
    const auto function =
        PhoneUtilFunction<HRESULT(STDAPICALLTYPE *)(PCWSTR, PCWSTR, PWSTR, UINT)>("GetTelUriFromDialString");
    return (function != nullptr) ? function(number, country, uri, size) : NoFunction;
}

HRESULT GetAssistedDialSetting(int *setting)
{
    DWORD value = 0;
    const bool found = HasPhoneNumber(SettingsKey, L"AssistedDialSetting", value);
    *setting = static_cast<int>(value);
    return found ? S_OK : HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND); // it has no default
}

HRESULT CreatePlaceText(DWORD which, const LineInfo& info, const LineServiceInfo& service, PWSTR text, UINT size)
{
    ComPtr<BrandingInfo> branding;
    HRESULT hr = Create("CreateBrandingInfo", branding);
    if (SUCCEEDED(hr))
    {
        hr = branding->Initialize(which & LinePlaceMask, &info, &service, (which & LinePlaceSeveral) != 0);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    PCWSTR found = ((which & LinePlaceLogo) != 0) ? branding->GetLogo() : branding->GetText();
    return CopyText(text, size, (found != nullptr) ? found : L"");
}

HRESULT CreateBrandingText(const LineInfo& info, const LineServiceInfo& service, PWSTR text, UINT size)
{
    ComPtr<BrandingInfo> branding;
    const HRESULT hr = Create("CreateBrandingInfo", branding);
    if (FAILED(hr))
    {
        return hr;
    }
    branding->Initialize(BrandingKind, &info, &service, 0); // the original does not look at the result
    PCWSTR found = branding->GetText();
    return CopyText(text, size, (found != nullptr) ? found : L"");
}

int AskPhone(DWORD question)
{
    switch (question)
    {
    case DeviceSupportsVideoCalling:
        return (ReadPhoneNumber(SettingsKey, L"EnableIR94Feature", 0) != 0) && HasPresenceService();
    case DeviceTextCallsOn:
    {
        const DWORD feature = ReadPhoneNumber(SettingsKey, L"RTTCallFeature", 0);
        return (feature == 1) || (feature == 2);
    }
    case DeviceTextCallsAutomatic:
        return ReadPhoneNumber(SettingsKey, L"RTTCallFeature", 0) == 2;
    default:
        return 0;
    }
}

bool IsTextPhoneOn()
{
    const auto function = PhoneUtilFunction<BOOL (*)()>("IsTTYEnabled");
    return (function != nullptr) && function();
}
