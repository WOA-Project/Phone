/*++

Module Name:

    Service.cpp

Abstract:

    Starting to use the functions, and two that need no line

Environment:

    User mode, ARM64

--*/

#include "Client.h"
#include <new>

namespace
{
volatile LONG g_users;

class DtmfModeListener : public IDtmfModeListener
{
    volatile LONG m_references = 1;
    int m_used = 0;

public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override
    {
        *object = (iid == IID_IUnknown) ? static_cast<IUnknown *>(this) : nullptr;
        if (*object == nullptr)
        {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const LONG left = InterlockedDecrement(&m_references);
        if (left == 0)
        {
            delete this;
        }
        return left;
    }

    int STDMETHODCALLTYPE IsContinuousDTMFEnabled() override
    {
        DWORD enabled = 1;
        DWORD size = sizeof(enabled);
        const LSTATUS status = RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Phone\\Settings",
                                            L"ContinuousDTMFEnabled", RRF_RT_REG_DWORD, nullptr, &enabled, &size);
        return (status == ERROR_SUCCESS) ? static_cast<int>(enabled) : 1;
    }

    int STDMETHODCALLTYPE GetContinuousModeUsed() override
    {
        return m_used;
    }

    void STDMETHODCALLTYPE SetContinuousModeUsed(int used) override
    {
        m_used = used;
    }
};
}

bool IsInitialized()
{
    return g_users > 0;
}

HRESULT STDAPICALLTYPE PhoneAPIInitialize()
{
    static const auto windowsFunction = WindowsFunction<decltype(&PhoneAPIInitialize)>("PhoneAPIInitialize");
    const HRESULT hr = (windowsFunction != nullptr) ? windowsFunction() : S_OK;
    if (SUCCEEDED(hr))
    {
        InterlockedIncrement(&g_users);
    }
    return hr;
}

HRESULT STDAPICALLTYPE PhoneAPIUninitialize()
{
    static const auto windowsFunction = WindowsFunction<decltype(&PhoneAPIUninitialize)>("PhoneAPIUninitialize");
    const HRESULT hr = (windowsFunction != nullptr) ? windowsFunction() : S_OK;
    if (SUCCEEDED(hr))
    {
        InterlockedDecrement(&g_users);
    }
    return hr;
}

HRESULT STDAPICALLTYPE DTMFModeListener_CreateInstance(IDtmfModeListener **listener)
{
    RETURN_IF_WINDOWS_HAS(DTMFModeListener_CreateInstance, listener);
    *listener = new (std::nothrow) DtmfModeListener;
    return (*listener != nullptr) ? S_OK : E_OUTOFMEMORY;
}

//
// What the user answered to a notice that the caller shows as one of the phone service. The original knows only one error for an
// id without an answer.
//
HRESULT STDAPICALLTYPE RetrieveSystemNotificationCallbackPayload(PCWSTR id, PWSTR *arguments, void **input,
                                                                 ULONG *count)
{
    RETURN_IF_WINDOWS_HAS(RetrieveSystemNotificationCallbackPayload, id, arguments, input, count);
    *arguments = nullptr;
    *input = nullptr;
    *count = 0;
    if (!IsInitialized())
    {
        return NotInitialized;
    }
    const HRESULT hr = AskInternal(FrontTakeNoticeAnswer, id, arguments, count, reinterpret_cast<FRONT_INPUT **>(input));
    return (hr == NotFound) ? E_FAIL : hr;
}
