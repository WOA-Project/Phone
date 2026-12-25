/*++

Module Name:

    CompatView.cpp

Abstract:

    The view and the UI thread that the pages expect of a Windows app, and the resources they
    load their texts from.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "CompatInternal.h"

namespace
{
//
// The UI thread
// The original asks CoreApplication.MainView.CoreWindow.Dispatcher for it. A desktop process has no
// application view, but XAML makes a CoreWindow for the thread, and that is all that is wanted from
// the view.
//

struct Application : Static // ICoreImmersiveApplication
{
    virtual HRESULT __stdcall
    get_Views(void **)
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    CreateNewView(HSTRING,
                  HSTRING,
                  void **)
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    get_MainView(void **view)
    {
        *view = &g_view;
        return S_OK;
    }
} g_application;

const GUID IID_ICoreImmersiveApplication = {
    0x1ADA0E3E, 0xE4A2, 0x4123, {0xB4, 0x51, 0xDC, 0x96, 0xBF, 0x80, 0x04, 0x19}};

//
// Texts
// They are loaded through an internal interface of ResourceManager: slot 7 is the manager of the
// system profile, 6 a second choice. Both fail once XAML has made the manager of the application
// profile, as a process can only have one. That one has the same texts here.
//

const GUID IID_ResourceManagerInternal = {
    0x4a8eac58, 0xb652, 0x459d, {0x8d, 0xe1, 0x23, 0x94, 0x71, 0xe8, 0xb2, 0x2b}};

struct ResourceManagerStatics : ::IInspectable
{
    explicit ResourceManagerStatics(::IInspectable *real) : m_real(real)
    {
    }

    HRESULT __stdcall
    QueryInterface(REFIID id,
                   void **object) override
    {
        if (id != IID_ResourceManagerInternal && id != __uuidof(::IUnknown))
        {
            return m_real->QueryInterface(id, object);
        }
        AddRef();
        *object = this;
        return S_OK;
    }

    ULONG __stdcall
    AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    ULONG __stdcall
    Release() override
    {
        const LONG left = InterlockedDecrement(&m_references);
        if (!left)
        {
            m_real->Release();
            delete this;
        }
        return left;
    }

    HRESULT __stdcall
    GetIids(ULONG *count,
            IID **ids) override
    {
        return m_real->GetIids(count, ids);
    }

    HRESULT __stdcall
    GetRuntimeClassName(HSTRING *name) override
    {
        return m_real->GetRuntimeClassName(name);
    }

    HRESULT __stdcall
    GetTrustLevel(TrustLevel *level) override
    {
        return m_real->GetTrustLevel(level);
    }

    virtual HRESULT __stdcall
    Second(void **manager)
    {
        return Get(6, manager);
    }

    virtual HRESULT __stdcall
    System(void **manager)
    {
        return Get(7, manager);
    }

  private:
    HRESULT
    Get(int slot,
        void **manager)
    {
        typedef HRESULT(__stdcall * Function)(void *, void **);
        HRESULT hr = reinterpret_cast<Function>((*reinterpret_cast<void ***>(m_real))[slot])(
            m_real, manager);
        if (SUCCEEDED(hr))
        {
            return hr;
        }
        try
        {
            *manager = winrt::detach_abi(
                winrt::Windows::ApplicationModel::Resources::Core::ResourceManager::Current());
            return S_OK;
        }
        catch (...)
        {
            return winrt::to_hresult();
        }
    }

    ::IInspectable *m_real;
    LONG m_references = 1;
};

} // namespace

View g_view;

HRESULT WINAPI
GetFactory(HSTRING name,
           REFIID id,
           void **factory)
{
    if (g_view.Window && id == IID_ICoreImmersiveApplication)
    {
        *factory = &g_application;
        return S_OK;
    }
    if (GetLinkFactory(name, id, factory))
    {
        return S_OK;
    }
    HRESULT hr = RoGetActivationFactory(name, id, factory);
    if (FAILED(hr) || wcscmp(WindowsGetStringRawBuffer(name, nullptr),
                             L"Windows.ApplicationModel.Resources.Core.ResourceManager"))
    {
        return hr;
    }
    ::IInspectable *internal = nullptr;
    if (FAILED(static_cast<::IUnknown *>(*factory)->QueryInterface(
            IID_ResourceManagerInternal, reinterpret_cast<void **>(&internal))))
    {
        return hr;
    }
    static_cast<::IUnknown *>(*factory)->Release();
    *factory = new ResourceManagerStatics(internal);
    return S_OK;
}
