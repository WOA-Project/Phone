/*++

Module Name:

    Calls.cpp

Abstract:

    Desktop host for the 19041 calling pages. The component creates the store
    wrapper on the UI thread. The host retains its own reference to the store
    until the pages and coordinator have been released.

--*/

#include "Page.h"
#include "Services.h"
#include "../../shared/ShellResources.h"
#include "SimLock.h"
#include "../../CallingShellPresenters/include/Wrapper.h"

#include <array>

namespace CallWindow
{
using namespace winrt;

namespace
{
constexpr int Phone = 0;
constexpr wchar_t ControlsName[] = L"WindowsInternal.ComposableShell.Experiences.CallingControls.dll";

struct __declspec(uuid("e71dab86-3da8-3728-b99c-4788952f96ed")) CoordinatorStatics : ::IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE GetForComposer(int composer, void **coordinator) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReleaseForComposer(int composer) = 0;
};

using GetFactory = HRESULT (WINAPI *)(HSTRING, ::IActivationFactory **);

//
// Load the calling component from the directory of this executable. XAML
// may retain its metadata until the process exits.
//
GetFactory LoadControls()
{
    std::wstring path(32768, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length == path.size())
    {
        throw_last_error();
    }

    path.resize(length);
    auto slash = path.find_last_of(L'\\');
    if (slash == std::wstring::npos)
    {
        throw_hresult(HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME));
    }
    path.resize(slash + 1);
    path += ControlsName;

    const auto module = LoadLibraryExW(path.c_str(), nullptr,
                                      LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module)
    {
        throw_last_error();
    }

    auto function = GetProcAddress(module, "DllGetActivationFactory");
    if (!function)
    {
        throw_last_error();
    }

    return reinterpret_cast<GetFactory>(function);
}

class Session
{
public:
    void Open(App& app)
    {
        auto wrapperFactory = Factory(CALLING L"CallingShellPresenterStoreWrapper");
        check_hresult(ActivateCallStoreWrapper(wrapperFactory.get(), m_wrapper.put(), m_store.put()));
        check_hresult(AttachCallServices(m_wrapper.get(), nullptr));
        m_attached = true;

        m_statics = Factory(CALLING L"CallingShellCoordinator").as<CoordinatorStatics>();
        check_hresult(m_statics->GetForComposer(Phone, put_abi(m_coordinator)));
        if (!m_coordinator)
        {
            throw_hresult(E_UNEXPECTED);
        }

        ConfigureViews(app, m_coordinator);

        com_ptr<IController> controller;
        check_hresult(m_store->GetController(controller.put()));
        if (!controller)
        {
            throw_hresult(E_UNEXPECTED);
        }

        WNDCLASSW cls = {};
        cls.lpfnWndProc = Page::Procedure;
        cls.lpszClassName = Page::ClassName;
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.hInstance = GetModuleHandleW(nullptr);
        check_bool(RegisterClassW(&cls) != 0);

        constexpr CallingView views[] =
        {
            CallingView::IncomingCallAnswerable,
            CallingView::VideoIncomingCallAnswerable,
            CallingView::CallProgressFull,
            CallingView::MinimizedCallProgressExtension
        };

        for (size_t i = 0; i < m_pages.size(); ++i)
        {
            m_pages[i] = std::make_unique<Page>(views[i]);
            m_pages[i]->Open(app, m_coordinator, controller.get());
        }
    }

    int Run()
    {
        MSG message = {};

        for (;;)
        {
            int result = GetMessageW(&message, nullptr, 0, 0);
            if (result == -1)
            {
                throw_last_error();
            }
            if (!result)
            {
                return static_cast<int>(message.wParam);
            }

            //
            // Give the islands the first opportunity to handle keyboard input.
            //
            bool handled = false;
            for (auto& page : m_pages)
            {
                if (page->Translate(message))
                {
                    handled = true;
                    break;
                }
            }

            if (!handled)
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }

    ~Session()
    {
        //
        // Pages use the coordinator. Keep the services attached until both
        // the pages and the coordinator have released their references.
        //
        for (auto& page : m_pages)
        {
            page.reset();
        }

        if (m_coordinator)
        {
            m_statics->ReleaseForComposer(Phone);
            m_coordinator = nullptr;
        }

        if (m_attached)
        {
            DetachCallServices();
        }

        if (m_store)
        {
            m_store->Shutdown();
        }
    }

private:
    com_ptr<ICallingShellPresenterStore> m_store;
    com_ptr<::IInspectable> m_wrapper;
    bool m_attached = false;
    com_ptr<CoordinatorStatics> m_statics;
    Object m_coordinator{nullptr};
    std::array<std::unique_ptr<Page>, 4> m_pages;
};
}

com_ptr<::IActivationFactory> Factory(std::wstring const& name)
{
    static const GetFactory getFactory = LoadControls();
    const hstring id(name);
    com_ptr<::IActivationFactory> factory;

    check_hresult(getFactory(static_cast<HSTRING>(get_abi(id)), factory.put()));
    if (!factory)
    {
        throw_hresult(E_UNEXPECTED);
    }

    return factory;
}

Object Create(std::wstring const& type)
{
    Object result{nullptr};
    check_hresult(Factory(CALLING + type)->ActivateInstance(
        reinterpret_cast<::IInspectable **>(put_abi(result))));
    if (!result)
    {
        throw_hresult(E_UNEXPECTED);
    }

    return result;
}

Xaml::Markup::IXamlMetadataProvider App::Types()
{
    if (!m_types)
    {
        m_types = Create(L"CallingControls_XamlTypeInfo.XamlMetaDataProvider")
                      .as<Xaml::Markup::IXamlMetadataProvider>();
    }

    return m_types;
}

Xaml::Markup::IXamlType App::GetXamlType(Xaml::Interop::TypeName const& type)
{
    return Types().GetXamlType(type);
}

Xaml::Markup::IXamlType App::GetXamlType(hstring const& name)
{
    return Types().GetXamlType(name);
}

Xaml::Markup::IXamlMember App::Member(std::wstring const& type, const wchar_t *property)
{
    auto info = GetXamlType(hstring(CALLING + type));
    if (!info)
    {
        throw_hresult(TYPE_E_ELEMENTNOTFOUND);
    }

    auto item = info.GetMember(property);
    if (!item)
    {
        throw_hresult(TYPE_E_ELEMENTNOTFOUND);
    }

    return item;
}

Object App::Get(Object const& value, std::wstring const& type, const wchar_t *property)
{
    if (!value)
    {
        throw_hresult(E_POINTER);
    }

    return Member(type, property).GetValue(value);
}

//
// Windows.UI.Xaml tears down asynchronously. Keep the STA, app and PRI
// manager alive while its remaining work runs, including on partial startup.
//
class XamlThread
{
    Xaml::Hosting::WindowsXamlManager m_manager =
        Xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();

public:
    HRESULT Close() noexcept
    {
        if (!m_manager)
        {
            return S_OK;
        }

        HRESULT result = S_OK;
        try
        {
            m_manager.Close();
        }
        catch (...)
        {
            result = to_hresult();
        }
        m_manager = nullptr;

        MSG message = {};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message != WM_QUIT)
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }

        return result;
    }

    ~XamlThread()
    {
        Close();
    }
};

int Run(bool logon)
{
    ShellHost::Resources resources;
    auto app = make_self<App>();
    XamlThread xaml;
    resources.Load(L"ShellComponents.Calling");

    //
    // Release the watcher and all calling pages before closing XAML.
    //
    int result;
    {
        Session owner;
        owner.Open(*app.get());

        SimWatcher watcher;
        if (logon)
        {
            watcher.Start();
        }

        result = owner.Run();
    }

    check_hresult(xaml.Close());
    return result;
}
}
