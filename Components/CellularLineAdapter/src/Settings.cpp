/*++

Module Name:

    Settings.cpp

Abstract:

    Phone settings, number rules and operator names: what the old service did with the settings
    in the registry and the functions of the private Phoneutil.dll, which the inbox one no
    longer has.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"

namespace
{
const WCHAR settingsKey[] = L"Software\\Microsoft\\Phone\\Settings";

//
// Objects of Phoneutil.dll 19564
//
struct DialAssist : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetAssistedDialNumber(LPCWSTR number,
                          int international,
                          LPCWSTR country,
                          LPWSTR result,
                          UINT size,
                          DWORD *flags,
                          int *rule) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    GetIncomingAssistedDialNumber(LPCWSTR number,
                                  LPCWSTR country,
                                  LPWSTR result,
                                  UINT size) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    GetAssistedGlobalDialNumber(LPCWSTR number,
                                LPCWSTR country,
                                LPWSTR result,
                                UINT size) = 0; // 5
};

struct BrandingInfo : IUnknown
{
    virtual LPCWSTR STDMETHODCALLTYPE
    GetBrandingText() = 0; // 3
    virtual LPCWSTR STDMETHODCALLTYPE
    GetBrandingImage() = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    GetIsEmergencyCallsOnlyBranding() = 0; // 5
    virtual void STDMETHODCALLTYPE
    ClearOperatorBranding() = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    SetOperatorBranding(UINT kind,
                        const void *line,
                        const void *service,
                        int reserved) = 0; // 7
};

template <class F>
bool
Find(const char *name,
     F &function)
{
    function = reinterpret_cast<F>(PhoneUtilFunction(name));
    return function != nullptr;
}

bool
ServiceExists(LPCWSTR name)
{
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    SC_HANDLE service = manager ? OpenServiceW(manager, name, SERVICE_QUERY_STATUS) : nullptr;
    const bool exists = service || (manager && GetLastError() == ERROR_ACCESS_DENIED);
    if (service)
    {
        CloseServiceHandle(service);
    }
    if (manager)
    {
        CloseServiceHandle(manager);
    }
    return exists;
}

/*++

Routine Description:

    Splits a text at its line ends. False if there are not exactly as many parts.

--*/

template <size_t N>
bool
Split(LPCWSTR text,
      std::wstring (&parts)[N])
{
    for (size_t i = 0; i < N; i++)
    {
        const WCHAR *end = wcschr(text, L'\n');
        if (!end != (i == N - 1))
        {
            return false;
        }
        parts[i].assign(text, end ? end - text : wcslen(text));
        text = end ? end + 1 : text;
    }
    return true;
}
} // namespace

DWORD
ReadPhoneSetting(LPCWSTR name,
                 DWORD fallback)
{
    DWORD value, size = sizeof(value);
    return RegGetValueW(HKEY_LOCAL_MACHINE, settingsKey, name, RRF_RT_REG_DWORD, nullptr, &value,
                        &size)
               ? fallback
               : value;
}

std::wstring
ReadPhoneText(LPCWSTR name)
{
    WCHAR value[260];
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_LOCAL_MACHINE, settingsKey, name, RRF_RT_REG_SZ, nullptr, value, &size)
               ? std::wstring()
               : std::wstring(value);
}

HRESULT
WritePhoneSetting(LPCWSTR name,
                  DWORD value)
{
    return HRESULT_FROM_WIN32(
        RegSetKeyValueW(HKEY_LOCAL_MACHINE, settingsKey, name, REG_DWORD, &value, sizeof(value)));
}

HRESULT
WritePhoneText(LPCWSTR name,
               LPCWSTR value)
{
    return HRESULT_FROM_WIN32(
        RegSetKeyValueW(HKEY_LOCAL_MACHINE, settingsKey, name, REG_SZ, value,
                        static_cast<DWORD>((wcslen(value) + 1) * sizeof(WCHAR))));
}

bool
VideoFeature()
{
    return ReadPhoneSetting(L"EnableIR94Feature", 0) != 0;
}

bool
DeviceVideoCalling()
{
    return VideoFeature() && (ServiceExists(L"QcRcsPresSvc") || ServiceExists(L"FakePresenceSvc"));
}

/*++

Routine Description:

    text: number, network number of the operator, country code, one per line. The country is
    only needed without an operator.

--*/

HRESULT
MapNumber(NumberMap kind,
          bool international,
          LPCWSTR text,
          LPWSTR result,
          UINT size)
{
    HRESULT(STDAPICALLTYPE * create)(DialAssist **);
    HRESULT(STDAPICALLTYPE * country)(LPCWSTR, LPWSTR, size_t);
    HRESULT(STDAPICALLTYPE * plus)(LPCWSTR, LPCWSTR, LPWSTR, size_t);
    std::wstring parts[3];
    WCHAR code[8] = {};
    *result = 0;
    if (!Split(text, parts) || parts[0].empty())
    {
        return E_INVALIDARG;
    }
    if (!Find("CreateDialAssist", create) || !Find("GetCountryCodeFromOperatorNum", country) ||
        !Find("MapPlusToDialingPrefix", plus))
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    //
    // The comparison with the table reads three digits.
    //
    if (parts[1].size() >= 3)
    {
        HRESULT hr = country(parts[1].c_str(), code, ARRAYSIZE(code));
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else if (!parts[2].empty() && parts[2].size() < ARRAYSIZE(code))
    {
        wcscpy_s(code, parts[2].c_str());
    }
    else
    {
        return E_INVALIDARG;
    }
    if (kind == NumberPlusToPrefix)
    {
        return plus(parts[0].c_str(), code, result, size);
    }

    DialAssist *assist = nullptr;
    HRESULT hr = create(&assist);
    if (FAILED(hr))
    {
        return hr;
    }
    DWORD flags = 0;
    int rule = 0;
    hr = kind == NumberAssisted
             ? assist->GetAssistedDialNumber(parts[0].c_str(), international, code, result, size,
                                             &flags, &rule)
             : assist->GetIncomingAssistedDialNumber(parts[0].c_str(), code, result, size);
    assist->Release();
    return hr;
}

/*++

Routine Description:

    text: the values that BrandingInfo reads from the line and service information of 19564, see
    PhoneOm.cpp.

--*/

HRESULT
GetBranding(LPCWSTR text,
            LPWSTR result,
            UINT size)
{
    HRESULT(STDAPICALLTYPE * create)(BrandingInfo **);

    static const struct
    {
        bool Service;
        WORD Offset;
    } numbers[] = {{false, 1456}, {false, 1736}, {true, 140},
                   {true, 144},   {true, 280},   {true, 292}};

    alignas(8) BYTE line[1760] = {}, service[320] = {};
    std::wstring parts[9];
    *result = 0;
    if (!Split(text, parts) || parts[6].size() >= 260 || parts[7].size() >= 128 ||
        parts[8].size() >= 64)
    {
        return E_INVALIDARG;
    }
    if (!Find("CreateBrandingInfo", create))
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    for (int i = 0; i < ARRAYSIZE(numbers); i++)
    {
        *reinterpret_cast<int *>((numbers[i].Service ? service : line) + numbers[i].Offset) =
            _wtoi(parts[i].c_str());
    }
    wcscpy_s(reinterpret_cast<WCHAR *>(line + 416), 260, parts[6].c_str());
    wcscpy_s(reinterpret_cast<WCHAR *>(line + 1480), 128, parts[7].c_str());
    wcscpy_s(reinterpret_cast<WCHAR *>(service + 152), 64, parts[8].c_str());
    BrandingInfo *branding = nullptr;
    HRESULT hr = create(&branding);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = branding->SetOperatorBranding(5, line, service, 0);
    const WCHAR *name = SUCCEEDED(hr) ? branding->GetBrandingText() : nullptr;
    if (name)
    {
        wcsncpy_s(result, size, name, _TRUNCATE);
    }
    branding->Release();
    return hr;
}
