/*++

Module Name:

    HistoryStore.cpp

Abstract:

    Reaches the call history of the signed-in user, see CallHistory.h. The helper that opens it
    was in the PhoneUtil.dll of Windows, the rest is in CallHistoryClient.dll and stayed.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallHistory.h"

namespace
{
//
// Published when the user data service is ready for a user, and again when it no longer is.
//
const UINT64 WNF_HistoryStoreReady = 0x418B0A38A3BC0835;

struct StoreState
{
    UINT64 User;
    DWORD Ready;
    DWORD Reserved;
};
static_assert(sizeof(StoreState) == 16, "StoreState");

using WnfCallback = LONG(NTAPI *)(UINT64 state, ULONG change, const GUID *type, void *context, const void *data,
                                  ULONG size);
using SubscribeWnf = LONG(NTAPI *)(void **subscription, UINT64 state, ULONG change, WnfCallback callback,
                                   void *context, const GUID *type, ULONG group, ULONG flags);
using UnsubscribeWnf = LONG(NTAPI *)(void *subscription);
using OpenStore = HRESULT(STDAPICALLTYPE *)(const UINT64& user, HistoryDataSession **store);
using CancelTask = HRESULT(STDAPICALLTYPE *)(const GUID& task);

template <class Function>
Function NtFunction(PCSTR name)
{
    return reinterpret_cast<Function>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name)));
}

struct Watch
{
    HistoryReadyCallback Callback;
    void *Context;
    void *Subscription;
};

LONG NTAPI OnStoreState(UINT64, ULONG, const GUID *, void *context, const void *data, ULONG size)
{
    if ((data != nullptr) && (size == sizeof(StoreState)))
    {
        const auto state = static_cast<const StoreState *>(data);
        if (state->Ready != 0)
        {
            const auto watch = static_cast<const Watch *>(context);
            watch->Callback(watch->Context, state->User);
        }
    }
    return 0;
}
}

HRESULT WatchHistoryStore(HistoryReadyCallback callback, void *context, void **watch)
{
    *watch = nullptr;
    const auto subscribe = NtFunction<SubscribeWnf>("RtlSubscribeWnfStateChangeNotification");
    if (subscribe == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    std::unique_ptr<Watch> created(new (std::nothrow) Watch{callback, context, nullptr});
    if (created == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    const LONG status = subscribe(&created->Subscription, WNF_HistoryStoreReady, 0, OnStoreState, created.get(),
                                  nullptr, 0, 0);
    if (status < 0)
    {
        return HRESULT_FROM_NT(status);
    }
    *watch = created.release();
    return S_OK;
}

void UnwatchHistoryStore(void *watch)
{
    const std::unique_ptr<Watch> ended(static_cast<Watch *>(watch));
    const auto unsubscribe = NtFunction<UnsubscribeWnf>("RtlUnsubscribeWnfNotificationWaitForCompletion");
    if ((ended != nullptr) && (unsubscribe != nullptr))
    {
        unsubscribe(ended->Subscription);
    }
}

HRESULT OpenHistoryStore(UINT64 user, HistoryDataSession **store)
{
    *store = nullptr;
    const auto open = PhoneUtilFunction<OpenStore>("CreateUdmDataSessionForSignedInUserContext");
    return (open != nullptr) ? open(user, store) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

void CancelHistoryTask(const GUID& task)
{
    static const HMODULE module =
        LoadLibraryExW(L"CallHistoryClient.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto cancel = (module != nullptr) ? reinterpret_cast<CancelTask>(reinterpret_cast<void *>(
                                                  GetProcAddress(module, "UdmCancelAsyncTask")))
                                            : nullptr;
    if (cancel != nullptr)
    {
        cancel(task);
    }
}
