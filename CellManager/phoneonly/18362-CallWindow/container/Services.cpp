/*++

Module Name:

    Services.cpp

Abstract:

    Application-local WinRT classes for the 19041 calling pages. The factories
    have no caller state. The container and its two services belong to one
    attachment on the XAML thread. Previously issued interfaces are retired
    on detach and cannot reach a later attachment.

--*/

#include "Services.h"
#include "PageServices.h"
#include <activation.h>
#include <winstring.h>
#pragma warning(push)
#pragma warning(disable: 4324) // SDK 28000 WRL aligns InProc module storage on ARM64.
#include <wrl/module.h>
#pragma warning(pop)
#include <wrl/wrappers/corewrappers.h>
#include <cwchar>

namespace
{
using namespace CallWindow;
using namespace Microsoft::WRL;

template<size_t N>
bool Equals(HSTRING value, const wchar_t (&expected)[N])
{
    UINT32 length = 0;
    const auto text = WindowsGetStringRawBuffer(value, &length);
    return length == N - 1 && std::wmemcmp(text, expected, N - 1) == 0;
}

//
// Non-agile instances are only used by the XAML thread. In particular the
// native store wrapper is never marshalled or accessed from another thread.
//
using PageFlags = RuntimeClassFlags<WinRt | InhibitWeakReference | InhibitFtmBase>;

class Display final : public RuntimeClass<PageFlags, IDisplayController>
{
public:
    explicit Display(CallDisplayCallback callback) : m_callback(callback) {}

    IFACEMETHODIMP GetRuntimeClassName(HSTRING *name) override
    {
        if (!name)
        {
            return E_POINTER;
        }
        *name = nullptr;
        return S_OK;
    }

    IFACEMETHODIMP GetTrustLevel(TrustLevel *level) override
    {
        if (!level)
        {
            return E_POINTER;
        }
        *level = BaseTrust;
        return S_OK;
    }

    IFACEMETHODIMP SetCallView(boolean visible) override
    {
        if (GetCurrentThreadId() != m_thread)
        {
            return RPC_E_WRONG_THREAD;
        }
        if (m_closed)
        {
            return RO_E_CLOSED;
        }
        if (auto callback = m_callback)
        {
            callback(visible);
        }
        return S_OK;
    }

    void Close()
    {
        m_closed = true;
        m_callback = nullptr;
    }

private:
    const DWORD m_thread = GetCurrentThreadId();
    CallDisplayCallback m_callback;
    bool m_closed = false;
};

class Container final : public RuntimeClass<PageFlags, IContainer>
{
    InspectableClass(ContainerName, BaseTrust)

public:
    Container(IInspectable *wrapper, Display *display) : m_wrapper(wrapper), m_display(display) {}

    bool OnOwnerThread() const
    {
        return m_thread == GetCurrentThreadId();
    }

    IFACEMETHODIMP GetService(HSTRING name, IInspectable **service) override
    {
        if (!service)
        {
            return E_POINTER;
        }
        *service = nullptr;
        if (!OnOwnerThread())
        {
            return RPC_E_WRONG_THREAD;
        }
        if (!m_wrapper)
        {
            return RO_E_CLOSED;
        }
        if (Equals(name, L"CallingShellPresenterStore"))
        {
            return m_wrapper.CopyTo(service);
        }
        if (Equals(name, L"DisplayController"))
        {
            return m_display.CopyTo(service);
        }
        return E_NOINTERFACE;
    }

    void Close()
    {
        m_display->Close();
        m_wrapper.Reset();
    }

private:
    const DWORD m_thread = GetCurrentThreadId();
    ComPtr<IInspectable> m_wrapper;
    ComPtr<Display> m_display;
};

//
// Current owns one reference. Keep COM calls into the original wrapper and
// callbacks outside this lock, including destruction during detach.
//
SRWLOCK currentLock = SRWLOCK_INIT;
Container *current = nullptr;

template<class Interface>
class StaticFactory : public AgileActivationFactory<Interface>
{
public:
    IFACEMETHODIMP GetTrustLevel(TrustLevel *level) override
    {
        if (!level)
        {
            return E_POINTER;
        }
        *level = BaseTrust;
        return S_OK;
    }

    IFACEMETHODIMP ActivateInstance(IInspectable **instance) override
    {
        if (!instance)
        {
            return E_POINTER;
        }
        *instance = nullptr;
        return E_NOTIMPL;
    }
};

class ContainerFactory final : public StaticFactory<IContainerStatics>
{
public:
    IFACEMETHODIMP GetCurrent(IContainer **result) override
    {
        if (!result)
        {
            return E_POINTER;
        }
        *result = nullptr;
        AcquireSRWLockShared(&currentLock);
        HRESULT hr = RO_E_CLOSED;
        if (current)
        {
            hr = RPC_E_WRONG_THREAD;
            if (current->OnOwnerThread())
            {
                current->AddRef();
                *result = current;
                hr = S_OK;
            }
        }
        ReleaseSRWLockShared(&currentLock);
        return hr;
    }
};

class FunctionsFactory final : public StaticFactory<IBindableFunctions>
{
public:
    IFACEMETHODIMP NotToVisibility(boolean flag, INT32 *visibility) override
    {
        if (!visibility)
        {
            return E_POINTER;
        }
        *visibility = flag ? 1 : 0;
        return S_OK;
    }

    IFACEMETHODIMP IsNotEmptyToVisibility(HSTRING text, INT32 *visibility) override
    {
        if (!visibility)
        {
            return E_POINTER;
        }
        *visibility = WindowsIsStringEmpty(text) ? 1 : 0;
        return S_OK;
    }

    IFACEMETHODIMP ToGridLength(double amount, GridLength *length) override
    {
        if (!length)
        {
            return E_POINTER;
        }
        *length = {amount, 1}; // GridUnitType.Pixel
        return S_OK;
    }
};

class UtilsFactory final : public StaticFactory<IUtils>
{
public:
    IFACEMETHODIMP GetHostView(IInspectable *, IInspectable **view) override
    {
        if (!view)
        {
            return E_POINTER;
        }
        // A XAML island does not have a ComposableShell host view.
        *view = nullptr;
        return S_OK;
    }
};

template<class Factory>
HRESULT CreateFactory(IActivationFactory **result)
{
    auto factory = Make<Factory>();
    if (!factory)
    {
        return E_OUTOFMEMORY;
    }
    *result = factory.Detach();
    return S_OK;
}
}

extern "C" HRESULT WINAPI AttachCallServices(IInspectable *wrapper, CallDisplayCallback onDisplay)
{
    if (!wrapper)
    {
        return E_POINTER;
    }

    // Reject a bare store and unrelated objects before publishing a service.
    ComPtr<IStoreWrapper> native;
    HRESULT hr = wrapper->QueryInterface(IID_PPV_ARGS(&native));
    if (FAILED(hr))
    {
        return hr;
    }
    Wrappers::HString name;
    hr = native->GetRuntimeClassName(name.GetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    if (!Equals(name.Get(), WrapperName))
    {
        return E_NOINTERFACE;
    }

    Module<InProc>::Create();
    auto display = Make<Display>(onDisplay);
    if (!display)
    {
        return E_OUTOFMEMORY;
    }
    auto container = Make<Container>(native.Get(), display.Get());
    if (!container)
    {
        return E_OUTOFMEMORY;
    }

    AcquireSRWLockExclusive(&currentLock);
    if (current)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
    }
    else
    {
        current = container.Detach();
        hr = S_OK;
    }
    ReleaseSRWLockExclusive(&currentLock);
    return hr;
}

extern "C" HRESULT WINAPI DetachCallServices()
{
    ComPtr<Container> old;
    AcquireSRWLockExclusive(&currentLock);
    HRESULT hr = S_FALSE;
    if (current)
    {
        hr = RPC_E_WRONG_THREAD;
        if (current->OnOwnerThread())
        {
            old.Attach(current);
            current = nullptr;
            hr = S_OK;
        }
    }
    ReleaseSRWLockExclusive(&currentLock);
    if (old)
    {
        old->Close();
    }
    return hr;
}

extern "C" HRESULT WINAPI DllGetActivationFactory(HSTRING name, IActivationFactory **result)
{
    if (!result)
    {
        return E_POINTER;
    }
    *result = nullptr;
    Module<InProc>::Create();
    if (Equals(name, FunctionsName))
    {
        return CreateFactory<FunctionsFactory>(result);
    }
    if (Equals(name, UtilsName))
    {
        return CreateFactory<UtilsFactory>(result);
    }
    if (Equals(name, ContainerName))
    {
        return CreateFactory<ContainerFactory>(result);
    }
    return CLASS_E_CLASSNOTAVAILABLE;
}

extern "C" HRESULT WINAPI DllCanUnloadNow()
{
    return Module<InProc>::Create().GetObjectCount() == 0 ? S_OK : S_FALSE;
}
