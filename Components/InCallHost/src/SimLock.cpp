/*++

Module Name:

    SimLock.cpp

Abstract:

    Opens the SIM PIN page of Andromeda (SimSecUX, packed by ..\PhoneExperiences) when the SIM
    is locked. On the phone the shell did that; desktop Windows only asks once somebody
    connects. Without that package nothing happens.

Environment:

    User mode, ARM64

--*/

#pragma warning(disable : 4995) // mbnapi.h calls itself deprecated, but desktop programs have
                                // nothing else for the PIN
#include <windows.h>
#include <mbnapi.h>
#include <memory>
#include <mutex>
#include <string>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include "Package.h"
#include "SimLock.h"
#include "SimPrompt.h"
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

using namespace winrt;

namespace
{
HANDLE g_changed;

std::wstring
InterfaceId(IMbnInterface *item)
{
    BSTR id = nullptr;
    const HRESULT status = item->get_InterfaceID(&id);
    std::unique_ptr<wchar_t, decltype(&SysFreeString)> owner(id, SysFreeString);
    return SUCCEEDED(status) && id ? std::wstring(id, SysStringLen(id)) : std::wstring{};
}

//
// The calls come on threads of COM. They only wake the thread below, except for the answer to its
// question.
//
struct Events
    : implements<Events, IMbnInterfaceEvents, IMbnInterfaceManagerEvents, IMbnPinManagerEvents>
{
    std::mutex Lock;
    std::vector<SimPrompt::Reply> Replies;

    std::vector<SimPrompt::Reply>
    TakeReplies()
    {
        std::vector<SimPrompt::Reply> replies;
        std::lock_guard<std::mutex> guard(Lock);
        replies.swap(Replies);
        return replies;
    }

    HRESULT
    Changed()
    {
        SetEvent(g_changed);
        return S_OK;
    }

    STDMETHODIMP
    OnInterfaceCapabilityAvailable(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnSubscriberInformationChange(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnReadyStateChange(IMbnInterface *) override
    {
        return Changed();
    }

    STDMETHODIMP
    OnEmergencyModeChange(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnHomeProviderAvailable(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnPreferredProvidersChange(IMbnInterface *) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnSetPreferredProvidersComplete(IMbnInterface *,
                                    ULONG,
                                    HRESULT) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnScanNetworkComplete(IMbnInterface *,
                          ULONG,
                          HRESULT) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnInterfaceArrival(IMbnInterface *) override
    {
        return Changed();
    }

    STDMETHODIMP
    OnInterfaceRemoval(IMbnInterface *) override
    {
        return Changed();
    }

    STDMETHODIMP
    OnPinListAvailable(IMbnPinManager *) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnGetPinStateComplete(IMbnPinManager *sender,
                          MBN_PIN_INFO pin,
                          ULONG request,
                          HRESULT status) override
    try
    {
        com_ptr<IMbnInterface> item;
        if (!sender || FAILED(sender->QueryInterface(IID_PPV_ARGS(item.put()))))
        {
            return S_OK;
        }
        auto id = InterfaceId(item.get());
        if (id.empty())
        {
            return S_OK;
        }
        {
            std::lock_guard<std::mutex> guard(Lock);
            Replies.emplace_back(std::move(id), request, pin, status);
        }
        return Changed();
    }
    catch (...)
    {
        return to_hresult();
    }
};

std::wstring
LockedInterface(IMbnInterfaceManager *manager,
                com_ptr<IMbnPinManager> &pins)
{
    SAFEARRAY *list = nullptr;
    if (FAILED(manager->GetInterfaces(&list)) || !list)
    {
        return {}; // no modem
    }
    std::unique_ptr<SAFEARRAY, decltype(&SafeArrayDestroy)> owner(list, SafeArrayDestroy);
    LONG last = -1;
    SafeArrayGetUBound(list, 1, &last);
    for (LONG i = 0; i <= last; i++)
    {
        com_ptr<::IUnknown> item;
        MBN_READY_STATE state;
        if (FAILED(SafeArrayGetElement(list, &i, item.put_void())))
        {
            continue;
        }
        const auto modem = item.try_as<IMbnInterface>();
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

// Subscribe before the first lookup. If the catalog is unavailable, the normal sign-in,
// modem arrival and ready-state notifications still work.
Windows::ApplicationModel::PackageCatalog
WatchRegistration()
{
    try
    {
        auto catalog = Windows::ApplicationModel::PackageCatalog::OpenForCurrentUser();
        catalog.PackageInstalling([](auto const &, auto const &args) {
            try
            {
                if (!args.IsComplete() || FAILED(args.ErrorCode()))
                {
                    return;
                }
                const auto package = args.Package();
                if (package && package.Id().Name() == L"SimSecUX")
                {
                    SetEvent(g_changed);
                }
            }
            catch (hresult_error const &)
            {
            }
        });
        return catalog;
    }
    catch (hresult_error const &)
    {
        return nullptr;
    }
}

DWORD WINAPI
Watch(void *)
{
    init_apartment(apartment_type::multi_threaded);
    try
    {
        const auto manager =
            create_instance<IMbnInterfaceManager>(__uuidof(MbnInterfaceManager), CLSCTX_ALL);
        const auto events = make_self<Events>();
        const auto points = manager.as<IConnectionPointContainer>();
        for (GUID const &id : {__uuidof(IMbnInterfaceEvents), __uuidof(IMbnInterfaceManagerEvents),
                               __uuidof(IMbnPinManagerEvents)})
        {
            com_ptr<IConnectionPoint> point;
            DWORD cookie;
            check_hresult(points->FindConnectionPoint(id, point.put()));
            check_hresult(point->Advise(events.as<IMbnInterfaceEvents>().get(), &cookie));
        }
        const auto catalog = WatchRegistration();
        SimPrompt::Watcher prompt;
        do
        {
            auto replies = events->TakeReplies();
            com_ptr<IMbnPinManager> pins;
            const auto locked = LockedInterface(manager.get(), pins);
            prompt.Update(locked, replies, FindApp,
                          [&](ULONG &request) { return SUCCEEDED(pins->GetPinState(&request)); },
                          [](const std::wstring &app, const wchar_t *arguments) {
                              return OpenApp(app, arguments);
                          });
        } while (!WaitForSingleObject(g_changed, INFINITE));
    }
    catch (hresult_error const &)
    {
    } // no mobile broadband in this Windows
    return 0;
}
} // namespace

void
WatchSimLock()
{
    g_changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (HANDLE thread = g_changed ? CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr) : nullptr)
    {
        CloseHandle(thread);
    }
}
