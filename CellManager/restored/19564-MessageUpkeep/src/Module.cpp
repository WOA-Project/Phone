/*++

Module Name:

    Module.cpp

Abstract:

    Makes the object for Windows.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#include "MessageProvider.h"

volatile LONG g_objects;

namespace
{
DWORD GetBuild()
{
    using GetVersion = LONG(NTAPI *)(OSVERSIONINFOW *);
    OSVERSIONINFOW version = {sizeof(version)};
    const auto getVersion =
        reinterpret_cast<GetVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    return ((getVersion != nullptr) && (getVersion(&version) == 0)) ? version.dwBuildNumber : 0;
}

class Factory : public Object<IClassFactory>
{
public:
    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        return Object::QueryInterface((iid == __uuidof(IClassFactory)) ? __uuidof(IUnknown) : iid, object);
    }

    STDMETHODIMP CreateInstance(IUnknown *outer, REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (outer != nullptr)
        {
            return CLASS_E_NOAGGREGATION;
        }
        const auto provider = new (std::nothrow) MessageProvider;
        if (provider == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        const HRESULT hr = provider->QueryInterface(iid, object);
        if (SUCCEEDED(hr))
        {
            provider->Start(GetBuild());
        }
        provider->Release();
        return hr;
    }

    STDMETHODIMP LockServer(BOOL lock) override
    {
        lock ? InterlockedIncrement(&g_objects) : InterlockedDecrement(&g_objects);
        return S_OK;
    }
};
}

STDAPI DllGetClassObject(REFCLSID classId, REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }
    *object = nullptr;
    if (classId != CLSID_MessagingNotificationProvider)
    {
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    const auto factory = new (std::nothrow) Factory;
    if (factory == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    const HRESULT hr = factory->QueryInterface(iid, object);
    factory->Release();
    return hr;
}

STDAPI DllCanUnloadNow()
{
    return (g_objects == 0) ? S_OK : S_FALSE;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
