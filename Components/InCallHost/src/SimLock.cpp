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
#include <atomic>
#include <string>
#include <winrt/Windows.Foundation.h>
#include "Package.h"
#include "SimLock.h"
#pragma comment(lib, "ole32.lib")

using namespace winrt;

namespace
{
HANDLE g_changed;

/*++

Routine Description:

    The arguments that the page understands, or null if there is nothing to ask for.

--*/

const wchar_t *
PageArguments(MBN_PIN_INFO const &pin)
{
    if (pin.pinType == MBN_PIN_TYPE_PIN1 && pin.pinState == MBN_PIN_STATE_ENTER)
    {
        return L"WwanPinTypePin1;WwanPinOperationEnter";
    }
    if (pin.pinType == MBN_PIN_TYPE_PIN1 && pin.pinState == MBN_PIN_STATE_UNBLOCK)
    {
        return L"WwanPinTypePuk1";
    }
    if (pin.pinType == MBN_PIN_TYPE_NETWORK_PIN && pin.pinState == MBN_PIN_STATE_ENTER)
    {
        return L"WwanPinTypeNetworkPin;WwanPinOperationEnter";
    }
    return nullptr;
}

//
// The calls come on threads of COM. They only wake the thread below, except for the answer to its
// question.
//
struct Events
    : implements<Events, IMbnInterfaceEvents, IMbnInterfaceManagerEvents, IMbnPinManagerEvents>
{
    std::atomic<const wchar_t *> Arguments = nullptr;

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
    OnGetPinStateComplete(IMbnPinManager *,
                          MBN_PIN_INFO pin,
                          ULONG,
                          HRESULT status) override
    {
        if (FAILED(status))
        {
            return S_OK;
        }
        Arguments = PageArguments(pin);
        return Changed();
    }
};

bool
IsLocked(IMbnInterfaceManager *manager,
         com_ptr<IMbnPinManager> &pins)
{
    SAFEARRAY *list = nullptr;
    if (FAILED(manager->GetInterfaces(&list)) || !list)
    {
        return false; // no modem
    }
    bool locked = false;
    LONG last = -1;
    SafeArrayGetUBound(list, 1, &last);
    for (LONG i = 0; i <= last && !locked; i++)
    {
        com_ptr<::IUnknown> item;
        MBN_READY_STATE state;
        if (FAILED(SafeArrayGetElement(list, &i, item.put_void())))
        {
            continue;
        }
        locked = SUCCEEDED(item.as<IMbnInterface>()->GetReadyState(&state)) &&
                 state == MBN_READY_STATE_DEVICE_LOCKED;
        if (locked)
        {
            pins = item.try_as<IMbnPinManager>();
        }
    }
    SafeArrayDestroy(list);
    return locked;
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
        //
        // One question for each time the SIM gets locked: who closes the page does not want it
        // again.
        //
        bool asked = false;
        do
        {
            com_ptr<IMbnPinManager> pins;
            ULONG request;
            const bool locked = IsLocked(manager.get(), pins);
            if (!locked)
            {
                asked = false;
            }
            else if (!asked && pins)
            {
                asked = SUCCEEDED(pins->GetPinState(&request));
            }
            const wchar_t *arguments = events->Arguments.exchange(nullptr);
            if (!locked || !arguments)
            {
                continue;
            }
            const std::wstring app = FindApp(L"SimSecUX");
            if (!app.empty())
            {
                OpenApp(app, arguments);
            }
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
