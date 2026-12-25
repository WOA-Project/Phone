/*++

Module Name:

    ChannelVideo.cpp

Abstract:

    Asks the network whether somebody can take video calls.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "ChannelInternal.h"
#include <sddl.h>
#include <wtsapi32.h>

namespace
{
struct CapabilityQuery
{
    DWORD Operation;
    std::wstring Number, Country;
};

void CALLBACK
AskCapabilities(PTP_CALLBACK_INSTANCE instance,
                void *parameter)
{
    CallbackMayRunLong(instance);
    CapabilityQuery *query = static_cast<CapabilityQuery *>(parameter);
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    WCHAR uri[64] = {};
    DWORD value = 0;
    auto getUri = reinterpret_cast<HRESULT(STDAPICALLTYPE *)(LPCWSTR, LPCWSTR, LPWSTR, UINT)>(
        PhoneUtilFunction("GetTelUriFromDialString"));
    HRESULT hr = getUri ? getUri(query->Number.c_str(), query->Country.c_str(), uri, ARRAYSIZE(uri))
                        : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    if (SUCCEEDED(hr))
    {
        hr = GetVideoCapabilities(uri, value);
    }
    if (FAILED(hr))
    {
        Log("video capabilities: %08lx", hr);
    }
    if (SUCCEEDED(apartment))
    {
        CoUninitialize();
    }
    {
        Guard guard;
        Operation &o = g_operations[query->Operation % ARRAYSIZE(g_operations)];
        if (o.Id == query->Operation)
        {
            o.Value = value;
            o.Result = FAILED(hr) ? hr : S_OK;
        }
    }
    delete query;
}

} // namespace

/*++

Routine Description:

    As in the original nobody is asked when the feature is off or the user does not share the
    own capabilities. The answer is then 1, so that a video call can still be tried.

--*/

HRESULT
QueryCapabilities(const WCHAR *text,
                  ChannelReply &reply)
{
    const WCHAR *end = wcschr(text, L'\n');
    const std::wstring number(text, end ? end - text : wcslen(text));
    if (number.empty())
    {
        return E_INVALIDARG;
    }
    reply.A = 1;
    if (!VideoFeature())
    {
        return S_OK;
    }
    IUnknown *line = nullptr;
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (e.Line && !line)
            {
                (line = e.Line)->AddRef();
            }
        }
    }
    OldCellularLine *cellular = nullptr;
    int sharing = 0;
    UINT second = 0;
    if (line &&
        SUCCEEDED(line->QueryInterface(IID_CellularLine, reinterpret_cast<void **>(&cellular))) &&
        FAILED(cellular->GetVideoCapabilitySharingSettings(&sharing, &second)))
    {
        sharing = 0;
    }
    SafeRelease(cellular);
    SafeRelease(line);
    if (!sharing)
    {
        return S_OK;
    }
    CapabilityQuery *query =
        new CapabilityQuery{NewOperation(0, GUID()), number, end ? end + 1 : L""};
    reply.A = 0;
    reply.B = query->Operation;
    if (TrySubmitThreadpoolCallback(AskCapabilities, query, nullptr))
    {
        return S_OK;
    }
    delete query;
    return HRESULT_FROM_WIN32(GetLastError());
}
