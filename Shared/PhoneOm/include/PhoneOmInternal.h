/*++

Module Name:

    PhoneOmInternal.h

Abstract:

    What the sources of this DLL share: access to the inbox DLL and to the adapter, and a few
    helpers.

    A PhoneOm.dll with the functions of the full one of build 19564 that current Windows lost,
    and those that CallsSettings.dll needs besides them. The unmodified CallsSettings.dll gets
    it in the private module folder.

    What the inbox PhoneOm.dll still has goes there, and structures and event numbers that
    changed are converted. The rest goes through the channel of CellularLineAdapter, which runs
    in the phone service; without the adapter it fails with "file not found". The full
    PhoneOm.dll of build 19564 must not be used in this place on current Windows: the phone
    service renumbered its calls without changing the interface id, so the old call 17 (read
    line info) is now "set the spam filter app", and 18 (read service info) is "handle app
    uninstall".

    Builds differ in what the inbox DLL lacks, so every function looks for the inbox one first.
    Up to 22621 nothing is missing. 26100.1 to 26100.8972 and a few others lack the voicemail
    functions. Later ones lack 64 functions, and their events have other numbers.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <objbase.h>
#include <intrin.h>
#include <string.h>
#include <stdio.h>
#include <new>
#include <string>
#include <vector>
#include "LineAdapterChannel.h"
#include "PhoneOmApi.h"
#include "Layouts.h"

const HRESULT ErrorNotFound = HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
              ErrorTooSmall = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);

//
// The number of successful calls of PhoneAPIInitialize
//
extern volatile LONG g_initialized;

//
// Leaves the function with the answer of the PhoneOm.dll of Windows, if that still has the
// function.
//
#define TRY_INBOX(name, ...)                                                                       \
    if (InboxHas(#name))                                                                           \
    {                                                                                              \
        return ForwardToInbox(#name, __VA_ARGS__);                                                 \
    }

//
// Leaves the function with the unchanged answer of Windows, if the caller is a part of Windows. A
// DLL of System32 that asks for PhoneOm.dll gets the one that the process has already, this one,
// but has room for the structures of its own build only. MessagingDataModel2.dll is such a caller.
//
#define PASS_TO_WINDOWS(name, ...)                                                                 \
    if (IsPartOfWindows(_ReturnAddress()))                                                         \
    {                                                                                              \
        return ForwardToInbox(#name, __VA_ARGS__);                                                 \
    }

bool
IsPartOfWindows(const void *address);

HMODULE
InboxModule();

bool
InboxHas(const char *name);

bool
InboxIsComplete();

bool
InboxIsRenumbered();

HRESULT
SendCommand(DWORD command,
            const GUID *line,
            DWORD a,
            DWORD b,
            const WCHAR *text,
            ChannelReply &reply,
            DWORD c = 0);

HRESULT
SendCommand(DWORD command,
            const GUID *line,
            DWORD a = 0);

HRESULT
SendChange(DWORD command,
           const GUID *line,
           DWORD a,
           DWORD b,
           const WCHAR *text,
           DWORD c = 0);

HRESULT
SendCallCommand(DWORD command,
                const int *call,
                DWORD b,
                const WCHAR *text = nullptr,
                DWORD c = 0);

HRESULT
GetSetting(DWORD setting,
           int *value);

HRESULT
CopyText(WCHAR *target,
         UINT size,
         const WCHAR *text);

void
Append(std::wstring &text,
       const WCHAR *part,
       bool last = false);

HRESULT
ResolveLine(const GUID *line,
            GUID &id);

HRESULT
GetServiceInfo(const GUID *line,
               ServiceInfo &info);

std::wstring
DefaultCountry();

bool
CanTakeCalls(const ServiceInfo &info);

HRESULT
ReadText(DWORD command,
         const GUID *line,
         WCHAR *text,
         UINT size);

HRESULT
ReadCall(int id,
         BYTE (&call)[CallInfoSize],
         bool *longer = nullptr);

HRESULT
ReadCalls(std::vector<BYTE> &calls);

template <typename... Args>
HRESULT
ForwardToInbox(const char *name,
               Args... args)
{
    HMODULE module = InboxModule();
    if (!module)
    {
        return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
    }
    auto function =
        reinterpret_cast<HRESULT(STDAPICALLTYPE *)(Args...)>(GetProcAddress(module, name));
    return function ? function(args...) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

template <class Interface> class Object : public Interface
{
  public:
    virtual ~Object()
    {
    }

    STDMETHODIMP
    QueryInterface(REFIID id,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        *object = id == __uuidof(IUnknown) ? this : nullptr;
        if (!*object)
        {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        const LONG left = InterlockedDecrement(&m_references);
        if (!left)
        {
            delete this;
        }
        return left;
    }

  private:
    LONG m_references = 1;
};
