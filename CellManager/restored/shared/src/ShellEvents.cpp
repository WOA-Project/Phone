/*++

Module Name:

    ShellEvents.cpp

Abstract:

    What SystemEventTriggers needs of Windows: news of the shell and the screen, and the
    system event broker.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "SystemEventTriggers.h"
#include <powrprof.h>
#include <powersetting.h>

namespace
{
const UINT64 WNF_CSHL_COMPOSER_LAUNCH_READY = 0x0D8E1D2EA3BC2835;
const UINT64 WNF_DesktopShellReady = 0x0D83063EA3BC0875; // name not known

using WnfCallback = LONG(NTAPI *)(UINT64 state, ULONG change, const GUID *type, void *context, const void *data,
                                  ULONG size);
using SubscribeWnf = LONG(NTAPI *)(void **subscription, UINT64 state, ULONG change, WnfCallback callback,
                                   void *context, const GUID *type, ULONG group, ULONG flags);
using UnsubscribeWnf = LONG(NTAPI *)(void *subscription);
using PublishWnf = LONG(NTAPI *)(UINT64 state, const GUID *type, const void *data, ULONG size, const void *scope);
using QueryWnf = LONG(NTAPI *)(const UINT64 *state, const GUID *type, const void *scope, ULONG *change, void *data,
                               ULONG *size);

template <class Function>
Function NtFunction(PCSTR name)
{
    return reinterpret_cast<Function>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name)));
}

struct Watch
{
    ShellCallback Callback;
    void *Context;
    void *Subscription;
    HPOWERNOTIFY Power;
};

LONG NTAPI OnShellReady(UINT64, ULONG, const GUID *, void *context, const void *, ULONG)
{
    const Watch *watch = static_cast<const Watch *>(context);
    watch->Callback(watch->Context, ShellReady);
    return 0;
}

ULONG CALLBACK OnPowerSetting(void *context, ULONG type, void *setting)
{
    const Watch *watch = static_cast<const Watch *>(context);
    const auto data = static_cast<const POWERBROADCAST_SETTING *>(setting);
    if ((type == PBT_POWERSETTINGCHANGE) && (data != nullptr) && (data->DataLength == sizeof(DWORD)) &&
        (data->PowerSetting == GUID_CONSOLE_DISPLAY_STATE))
    {
        const bool on = *reinterpret_cast<const DWORD *>(data->Data) != 0;
        watch->Callback(watch->Context, on ? ShellScreenOn : ShellScreenOff);
    }
    return ERROR_SUCCESS;
}

bool IsPublished(UINT64 state)
{
    const auto query = NtFunction<QueryWnf>("NtQueryWnfStateData");
    ULONG change = 0;
    ULONG size = 0;
    if (query != nullptr)
    {
        query(&state, nullptr, nullptr, &change, nullptr, &size);
    }
    return change != 0;
}
}

//
// PubSebEdgeEventValueInternal of the service
//
void PublishSystemEvent(UINT64 state, const void *data, ULONG size)
{
    struct
    {
        DWORD Format;
        LONG Value;
        BYTE Data[sizeof(NewVoicemailMessageData)];
    } event = {(size & 0xFFF) * 4, -1};

    const auto publish = NtFunction<PublishWnf>("RtlPublishWnfStateData");
    if ((publish == nullptr) || (size > sizeof(event.Data)))
    {
        return;
    }
    if (size != 0)
    {
        CopyMemory(event.Data, data, size);
    }
    publish(state, nullptr, &event, FIELD_OFFSET(decltype(event), Data) + size, nullptr);
}

HRESULT WatchShell(ShellCallback callback, void *context, void **result)
{
    *result = nullptr;
    const auto subscribe = NtFunction<SubscribeWnf>("RtlSubscribeWnfStateChangeNotification");
    if (subscribe == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    Watch *watch = new (std::nothrow) Watch{callback, context};
    if (watch == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    const UINT64 state = IsPublished(WNF_CSHL_COMPOSER_LAUNCH_READY) ? WNF_CSHL_COMPOSER_LAUNCH_READY
                                                                     : WNF_DesktopShellReady;
    const LONG status = subscribe(&watch->Subscription, state, 0, OnShellReady, watch, nullptr, 0, 0);
    if (status < 0)
    {
        delete watch;
        return HRESULT_FROM_NT(status);
    }

    DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS parameters = {OnPowerSetting, watch};
    if (PowerSettingRegisterNotification(&GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_CALLBACK, &parameters,
                                         &watch->Power) != ERROR_SUCCESS)
    {
        watch->Power = nullptr; // the screen then counts as on
    }
    *result = watch;
    return S_OK;
}

void UnwatchShell(void *context)
{
    Watch *watch = static_cast<Watch *>(context);
    if (watch->Power != nullptr)
    {
        PowerSettingUnregisterNotification(watch->Power);
    }
    const auto unsubscribe = NtFunction<UnsubscribeWnf>("RtlUnsubscribeWnfNotificationWaitForCompletion");
    if ((unsubscribe != nullptr) && (unsubscribe(watch->Subscription) >= 0))
    {
        delete watch;
    }
}
