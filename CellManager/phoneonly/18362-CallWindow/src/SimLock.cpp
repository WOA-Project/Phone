/*++

Module Name:

    SimLock.cpp

Abstract:

    Check the SIM lock state at sign-in for the original SimSecUX app.
    The worker owns the COM apartment and all event subscriptions.

--*/

//
// Use the desktop mobile broadband interfaces declared in mbnapi.h.
//
#pragma warning(disable : 4995)

#include "SimLock.h"
#include "SimPrompt.h"
#include <shobjidl.h>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>

#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "shell32.lib")

namespace CallWindow
{
using namespace winrt;

namespace
{
std::wstring FindApp(const wchar_t *name, const std::stop_token& stop)
{
    try
    {
        for (auto const& package :
             Windows::Management::Deployment::PackageManager().FindPackagesForUser(L""))
        {
            if (stop.stop_requested())
            {
                break;
            }

            if (package.Id().Name() == name)
            {
                return std::wstring(package.Id().FamilyName()) + L"!App";
            }
        }
    }
    catch (hresult_error const&)
    {
        //
        // Check for the package again on the next notification.
        //
    }

    return {};
}

bool OpenApp(const std::wstring& app, const wchar_t *arguments, const std::stop_token& stop)
{
    com_ptr<IApplicationActivationManager> manager;
    if (stop.stop_requested() ||
        FAILED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
                                IID_PPV_ARGS(manager.put()))))
    {
        return false;
    }

    CoAllowSetForegroundWindow(manager.get(), nullptr);
    DWORD process;
    return !stop.stop_requested() &&
           SUCCEEDED(manager->ActivateApplication(app.c_str(), arguments, AO_NONE, &process));
}

std::wstring InterfaceId(IMbnInterface *item)
{
    BSTR id = nullptr;
    const HRESULT status = item->get_InterfaceID(&id);
    std::unique_ptr<wchar_t, decltype(&SysFreeString)> owner(id, SysFreeString);
    return SUCCEEDED(status) && id ? std::wstring(id, SysStringLen(id)) : std::wstring{};
}

std::wstring LockedInterface(IMbnInterfaceManager *manager, com_ptr<IMbnPinManager>& pins)
{
    SAFEARRAY *list = nullptr;
    if (FAILED(manager->GetInterfaces(&list)) || !list)
    {
        return {};
    }

    std::unique_ptr<SAFEARRAY, decltype(&SafeArrayDestroy)> owner(list, SafeArrayDestroy);
    LONG first = 0, last = -1;
    if (FAILED(SafeArrayGetLBound(list, 1, &first)) || FAILED(SafeArrayGetUBound(list, 1, &last)))
    {
        return {};
    }

    for (LONG i = first; i <= last; ++i)
    {
        com_ptr<::IUnknown> item;
        if (FAILED(SafeArrayGetElement(list, &i, item.put_void())) || !item)
        {
            continue;
        }

        const auto modem = item.try_as<IMbnInterface>();
        MBN_READY_STATE state;
        if (modem && SUCCEEDED(modem->GetReadyState(&state)) &&
            state == MBN_READY_STATE_DEVICE_LOCKED)
        {
            pins = item.try_as<IMbnPinManager>();
            if (pins)
            {
                return InterfaceId(modem.get());
            }
        }
    }

    return {};
}

//
// The sink owns the queue. An in-flight callback can finish after Unadvise
// without touching the worker or any object belonging to the UI thread.
//
struct Events :
    implements<Events, IMbnInterfaceEvents, IMbnInterfaceManagerEvents, IMbnPinManagerEvents>
{
    bool Wait(const std::stop_token& stop, std::vector<SimPrompt::Reply>& replies)
    {
        replies.clear();
        std::unique_lock lock(m_lock);

        if (!m_wake.wait(lock, stop, [&]
            {
                return m_changed || !m_replies.empty();
            }) || stop.stop_requested())
        {
            return false;
        }

        m_changed = false;
        replies.swap(m_replies);
        return true;
    }

    HRESULT Changed() noexcept
    try
    {
        {
            std::lock_guard lock(m_lock);
            m_changed = true;
        }

        m_wake.notify_one();
        return S_OK;
    }
    catch (...)
    {
        return to_hresult();
    }

    STDMETHODIMP OnReadyStateChange(IMbnInterface *) override
    {
        return Changed();
    }

    STDMETHODIMP OnInterfaceArrival(IMbnInterface *) override
    {
        return Changed();
    }

    STDMETHODIMP OnInterfaceRemoval(IMbnInterface *) override
    {
        return Changed();
    }

    //
    // The remaining interface notifications do not change the lock state.
    //
    STDMETHODIMP OnInterfaceCapabilityAvailable(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP OnSubscriberInformationChange(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP OnEmergencyModeChange(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP OnHomeProviderAvailable(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP OnPreferredProvidersChange(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP OnSetPreferredProvidersComplete(IMbnInterface *, ULONG, HRESULT) override
    {
        return S_OK;
    }

    STDMETHODIMP OnScanNetworkComplete(IMbnInterface *, ULONG, HRESULT) override
    {
        return S_OK;
    }

    STDMETHODIMP OnPinListAvailable(IMbnPinManager *) override
    {
        return S_OK;
    }

    STDMETHODIMP OnGetPinStateComplete(IMbnPinManager *sender, MBN_PIN_INFO pin,
                                       ULONG request, HRESULT status) override
    try
    {
        com_ptr<IMbnInterface> item;
        if (!sender || FAILED(sender->QueryInterface(IID_PPV_ARGS(item.put()))))
        {
            return S_OK;
        }

        auto id = InterfaceId(item.get());
        if (!id.empty())
        {
            {
                std::lock_guard lock(m_lock);
                m_replies.emplace_back(std::move(id), request, pin, status);
            }

            m_wake.notify_one();
        }

        return S_OK;
    }
    catch (...)
    {
        return to_hresult();
    }

private:
    std::mutex m_lock;
    std::condition_variable_any m_wake;
    bool m_changed = true; // initial check after all subscriptions are in place
    std::vector<SimPrompt::Reply> m_replies;
};

class Connection
{
public:
    Connection(IConnectionPointContainer *points, const GUID& id, ::IUnknown *sink)
    {
        check_hresult(points->FindConnectionPoint(id, m_point.put()));
        check_hresult(m_point->Advise(sink, &m_cookie));
    }

    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    ~Connection()
    {
        m_point->Unadvise(m_cookie);
    }

private:
    com_ptr<IConnectionPoint> m_point;
    DWORD m_cookie = 0;
};

//
// SimSecUX can finish installing after the sign-in task has started.
//
class Registration
{
public:
    explicit Registration(const com_ptr<Events>& events)
    {
        try
        {
            m_catalog = Windows::ApplicationModel::PackageCatalog::OpenForCurrentUser();
            m_installed = m_catalog.PackageInstalling(auto_revoke,
                [events](auto const&, auto const& args)
                {
                    if (args.IsComplete() && SUCCEEDED(args.ErrorCode()))
                    {
                        const auto package = args.Package();
                        if (package && package.Id().Name() == L"SimSecUX")
                        {
                            events->Changed();
                        }
                    }
                });
        }
        catch (hresult_error const&)
        {
            //
            // The initial check and modem notifications still work
            // when the package catalog is unavailable.
            //
        }
    }

private:
    Windows::ApplicationModel::PackageCatalog m_catalog{nullptr};
    Windows::ApplicationModel::PackageCatalog::PackageInstalling_revoker m_installed;
};

void Watch(std::stop_token stop) noexcept
try
{
    if (stop.stop_requested())
    {
        return;
    }

    init_apartment(apartment_type::multi_threaded);
    struct Apartment
    {
        ~Apartment()
        {
            uninit_apartment();
        }
    } apartment;

    const auto manager =
        create_instance<IMbnInterfaceManager>(__uuidof(MbnInterfaceManager), CLSCTX_ALL);
    const auto events = make_self<Events>();
    const auto points = manager.as<IConnectionPointContainer>();
    const auto sink = events.as<IMbnInterfaceEvents>();

    //
    // Subscribe before the first check so a change during enumeration
    // wakes the worker for another pass.
    //
    Connection state(points.get(), __uuidof(IMbnInterfaceEvents), sink.get());
    Connection adapters(points.get(), __uuidof(IMbnInterfaceManagerEvents), sink.get());
    Connection replies(points.get(), __uuidof(IMbnPinManagerEvents), sink.get());
    Registration registration(events);

    SimPrompt::Watcher prompt;
    std::vector<SimPrompt::Reply> batch;
    while (events->Wait(stop, batch))
    {
        com_ptr<IMbnPinManager> pins;
        const auto locked = LockedInterface(manager.get(), pins);
        if (stop.stop_requested())
        {
            break;
        }

        prompt.Update(locked, batch,
            [&](const wchar_t *name)
            {
                return FindApp(name, stop);
            },
            [&](ULONG& request)
            {
                return !stop.stop_requested() && pins && SUCCEEDED(pins->GetPinState(&request));
            },
            [&](const std::wstring& app, const wchar_t *args)
            {
                return OpenApp(app, args, stop);
            });
    }
}
catch (...)
{
    //
    // Mobile broadband is optional. Losing it must not close the call window.
    //
}
}

void SimWatcher::Start() noexcept
{
    if (!m_worker.joinable())
    {
        try
        {
            m_worker = std::jthread(Watch);
        }
        catch (...)
        {
            //
            // No worker was started.
            //
        }
    }
}
}
