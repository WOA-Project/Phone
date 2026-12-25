/*++

Module Name:

    CallNotification.cpp

Abstract:

    Who shows an incoming call. In the original that depends on the device: on a phone the call
    window does, and the phone service leaves it alone; elsewhere the service posts a notification.
    Current services no longer make that difference and always post it.

    Here the call window is InCallHost.exe, so the notification of cellular calls is left out while
    that runs. DesktopNotifications brings back the way of the desktop.

    The service posts it through a COM object of Windows, PalNotification. It makes that before it
    loads this DLL, so its method is replaced in memory. The files of Windows stay as they are.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "ChannelInternal.h"
#include <objbase.h>

namespace
{
const GUID CLSID_PalNotification = {
    0xff89cdc6, 0x6535, 0x49df, {0x8c, 0x70, 0x19, 0xea, 0x5a, 0xcd, 0x49, 0x48}};

//
// The same from build 19041 to 29712. Post is its first method, then Hide, Update and Launch.
//
const GUID IID_IPalNotification = {
    0xf5fc116b, 0xfff5, 0x4612, {0xb0, 0x94, 0x3f, 0x65, 0x82, 0x1b, 0xf5, 0x03}};
const size_t postSlot = 3;

typedef HRESULT(STDMETHODCALLTYPE *PostFunction)(IUnknown *,
                                                 const UINT32 &);

PostFunction g_post;
INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;

HRESULT STDMETHODCALLTYPE
Post(IUnknown *notification,
     const UINT32 &call)
{
    return CallWindowShows(call) ? S_OK : g_post(notification, call);
}

BOOL CALLBACK
Replace(PINIT_ONCE,
        PVOID,
        PVOID *)
{
    IUnknown *notification;
    HRESULT hr = CoCreateInstance(CLSID_PalNotification, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IPalNotification, reinterpret_cast<void **>(&notification));
    if (FAILED(hr))
    {
        Log("call notification: %08lx", hr);
        return TRUE;
    }
    PostFunction *slot = *reinterpret_cast<PostFunction **>(notification) + postSlot;
    DWORD old;
    if (VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old))
    {
        g_post = *slot;
        InterlockedExchangePointer(reinterpret_cast<void **>(slot), reinterpret_cast<void *>(&Post));
        VirtualProtect(slot, sizeof(*slot), old, &old);
    }
    else
    {
        Log("call notification: %lu", GetLastError());
    }
    notification->Release();
    return TRUE;
}
} // namespace

/*++

Routine Description:

    Only for cellular calls: a notification that nothing replaces must not get lost.

--*/

bool
CallWindowShows(DWORD id)
{
    IUnknown *line;
    LineState *state;
    CallRecord call;
    if (DesktopNotifications() || !CallWindowRuns() || FAILED(FindCall(id, &line, &state, call)))
    {
        return false;
    }
    line->Release();
    state->Release();
    return true;
}

void
LeaveCallsToCallWindow()
{
    InitOnceExecuteOnce(&g_once, Replace, nullptr, nullptr);
}
