/*++

Module Name:

    CompatInternal.h

Abstract:

    What the sources behind Compat.h share.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#pragma once

#include "Compat.h"
#include "Links.h"
#include <roapi.h>
#include <winstring.h>
#include <string>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.Resources.Core.h>

struct Static : ::IInspectable
{
    HRESULT __stdcall
    QueryInterface(REFIID,
                   void **object) override
    {
        *object = this;
        return S_OK;
    }

    ULONG __stdcall
    AddRef() override
    {
        return 2;
    }

    ULONG __stdcall
    Release() override
    {
        return 1;
    }

    HRESULT __stdcall
    GetIids(ULONG *count,
            IID **ids) override
    {
        *count = 0;
        *ids = nullptr;
        return S_OK;
    }

    HRESULT __stdcall
    GetRuntimeClassName(HSTRING *name) override
    {
        *name = nullptr;
        return S_OK;
    }

    HRESULT __stdcall
    GetTrustLevel(TrustLevel *level) override
    {
        *level = BaseTrust;
        return S_OK;
    }
};

struct View : Static // ICoreApplicationView
{
    ::IUnknown *Window = nullptr;

    virtual HRESULT __stdcall
    get_CoreWindow(void **window)
    {
        if (!Window)
        {
            return E_FAIL;
        }
        Window->AddRef();
        *window = Window;
        return S_OK;
    }

    virtual HRESULT __stdcall
    add_Activated(void *,
                  __int64 *token)
    {
        *token = 0;
        return S_OK;
    }

    virtual HRESULT __stdcall
    remove_Activated(__int64)
    {
        return S_OK;
    }

    virtual HRESULT __stdcall
    get_IsMain(boolean *value)
    {
        *value = TRUE;
        return S_OK;
    }

    virtual HRESULT __stdcall
    get_IsHosted(boolean *value)
    {
        *value = FALSE;
        return S_OK;
    }
};

typedef LONG(NTAPI *StateCallback)(ULONGLONG name,
                                   ULONG stamp,
                                   void *type,
                                   void *context,
                                   const void *data,
                                   ULONG size);

typedef LONG(NTAPI *QueryStateFunction)(ULONG *stamp,
                                        ULONGLONG name,
                                        StateCallback callback,
                                        void *context,
                                        void *type);

typedef HRESULT(WINAPI *CreateStoreFunction)(void **);

//
// "Add call"
// Whether one more call can be made is something the service knows for all calls together. The page
// asks about its call, and gets it only if the provider says so for that one.
//
typedef HRESULT(STDAPICALLTYPE *GetActionsFunction)(const int *,
                                                    int *,
                                                    UINT *);

//
// Video, real-time text and the like of a single call
// The pages look a call up through its conference, and 0 stands for all calls outside of one.
// PhoneOm.dll of CallsSettingsHost finds none there if it has to ask the adapter.
//
typedef HRESULT(STDAPICALLTYPE *GetConferenceFunction)(const int *,
                                                       void **,
                                                       UINT *);

typedef HRESULT(WINAPI *GetClassObjectFunction)(REFCLSID,
                                                REFIID,
                                                void **);

extern View g_view;

HRESULT WINAPI
GetFactory(HSTRING name,
           REFIID id,
           void **factory);

extern QueryStateFunction g_queryState;

LONG NTAPI
QueryState(ULONG *stamp,
           ULONGLONG name,
           StateCallback callback,
           void *context,
           void *type);

extern CreateStoreFunction g_createStore;

HRESULT WINAPI
CreateStore(void **store);

extern GetActionsFunction g_getActions;

HRESULT STDAPICALLTYPE
GetActions(const int *call,
           int *actions,
           UINT *count);

extern GetConferenceFunction g_getConference;

HRESULT STDAPICALLTYPE
GetConference(const int *conference,
              void **calls,
              UINT *count);

extern GetClassObjectFunction g_getAudioClass;

HRESULT WINAPI
GetAudioClass(REFCLSID classId,
              REFIID id,
              void **object);

LSTATUS WINAPI
OpenKey(HKEY key,
        LPCWSTR name,
        DWORD options,
        REGSAM access,
        PHKEY result);

LSTATUS WINAPI
CreateKey(HKEY key,
          LPCWSTR name,
          DWORD reserved,
          LPWSTR type,
          DWORD options,
          REGSAM access,
          const LPSECURITY_ATTRIBUTES security,
          PHKEY result,
          LPDWORD disposition);

LSTATUS WINAPI
GetValue(HKEY key,
         LPCWSTR name,
         LPCWSTR value,
         DWORD flags,
         LPDWORD type,
         PVOID data,
         LPDWORD size);
