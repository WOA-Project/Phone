/*++

Module Name:

    CompatStore.cpp

Abstract:

    The owner of the behaviour of the call pages, and what the phone service answers it.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "CompatInternal.h"

namespace
{
//
// The owner of the behaviour
// On the phone the shell made it and handed it to the pages. Here the pages make it, so this is
// where the host gets it.
//

//
// "Add call" and replying by text wait until the shell says that it is ready. Andromeda's shell
// does so with this state (ProductShell.cpp, value 1); no one does on the desktop. The host is the
// shell of these pages, so it is ready here, and the answer stays in this process.
//
const ULONGLONG ProductReady = 0x0d8e1d2ea3bc2835;

struct Store
{
    void **Functions;
};

Store *g_store;

typedef HRESULT(STDAPICALLTYPE *GetStateFunction)(void **,
                                                  UINT *,
                                                  void *);

} // namespace

QueryStateFunction g_queryState;

LONG NTAPI
QueryState(ULONG *stamp,
           ULONGLONG name,
           StateCallback callback,
           void *context,
           void *type)
{
    if (name != ProductReady)
    {
        return g_queryState(stamp, name, callback, context, type);
    }
    const DWORD ready = 1;
    if (stamp)
    {
        *stamp = 1;
    }
    return callback(name, 1, nullptr, context, &ready, sizeof(ready));
}

CreateStoreFunction g_createStore;

HRESULT WINAPI
CreateStore(void **store)
{
    const HRESULT hr = g_createStore(store);
    if (SUCCEEDED(hr))
    {
        g_store = static_cast<Store *>(*store);
    }
    return hr;
}

GetActionsFunction g_getActions;

HRESULT STDAPICALLTYPE
GetActions(const int *call,
           int *actions,
           UINT *count)
{
    const HRESULT hr = g_getActions(call, actions, count);
    if (FAILED(hr) || !call || !*call || !*count || actions[0])
    {
        return hr;
    }
    const int all = 0;
    int together[64] = {};
    UINT known = 39;
    if (SUCCEEDED(g_getActions(&all, together, &known)) && known)
    {
        actions[0] = together[0];
    }
    return hr;
}

GetConferenceFunction g_getConference;

HRESULT STDAPICALLTYPE
GetConference(const int *conference,
              void **calls,
              UINT *count)
{
    const HRESULT hr = g_getConference(conference, calls, count);
    if (SUCCEEDED(hr) || !conference || *conference || !calls || !count)
    {
        return hr;
    }
    const auto getState = reinterpret_cast<GetStateFunction>(
        GetProcAddress(GetModuleHandleW(L"PhoneOm.dll"), "PhoneGetState"));
    void *all = nullptr;
    UINT number = 0;
    BYTE counts[48];
    if (!getState || FAILED(getState(&all, &number, counts)))
    {
        return hr;
    }
    const size_t size = 6596;
    BYTE *data = static_cast<BYTE *>(all);
    UINT found = 0;
    for (UINT i = 0; i < number; i++)
    {
        if (!*reinterpret_cast<const int *>(data + i * size + 3048))
        {
            memmove(data + found++ * size, data + i * size, size);
        }
    }
    if (!found)
    {
        LocalFree(all);
        return hr;
    }
    *calls = all;
    *count = found;
    return S_OK;
}

bool
StartStore()
{
    struct Object
    {
        void **Functions;
    };

    typedef HRESULT(__stdcall * Get)(Store *, Object **);
    typedef HRESULT(__stdcall * Start)(Object *);
    typedef void(__stdcall * Set)(Object *, BOOL);
    typedef ULONG(__stdcall * Release)(Object *);
    Object *object = nullptr; // what is behind all pages
    if (!g_store || FAILED(reinterpret_cast<Get>(g_store->Functions[4])(g_store, &object)) ||
        !object)
    {
        return false;
    }
    const bool done = SUCCEEDED(
        reinterpret_cast<Start>(object->Functions[52])(object)); // waits for the shell to be ready
    reinterpret_cast<Set>(object->Functions[46])(object, TRUE);  // the pictures of contacts
    reinterpret_cast<Release>(object->Functions[2])(object);
    return done;
}
