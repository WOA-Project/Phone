/*++

Module Name:

    Inbox.cpp

Abstract:

    Access to the two places that answer the calls: the PhoneOm.dll of Windows, and the channel
    of CellularLineAdapter inside the phone service.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

namespace
{
volatile LONG g_initialized;

} // namespace

HMODULE
InboxModule()
{
    static HMODULE module = []
    {
#ifdef TEST_INBOX
        return GetModuleHandleW(
            L"MockPhoneOm.dll"); // the stand-in of the tests of CellularLineAdapter
#else
        WCHAR path[MAX_PATH];
        UINT length = GetSystemDirectoryW(path, ARRAYSIZE(path));
        if (!length || length + 13 > ARRAYSIZE(path))
            return HMODULE(nullptr);
        wcscat_s(path, L"\\PhoneOm.dll");
        return LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#endif
    }();
    return module;
}

/*++

Routine Description:

    Whether the address is in a file of System32 itself. The driver store is below it, but what is
    there came with a driver package.

--*/

bool
IsPartOfWindows(const void *address)
{
    HMODULE module;
    WCHAR path[MAX_PATH], system[MAX_PATH];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(address), &module))
    {
        return false;
    }
    const DWORD length = GetModuleFileNameW(module, path, ARRAYSIZE(path));
    const UINT folder = GetSystemDirectoryW(system, ARRAYSIZE(system));
    WCHAR *name = length && length < ARRAYSIZE(path) ? wcsrchr(path, L'\\') : nullptr;
    if (!name || !folder || folder >= ARRAYSIZE(system))
    {
        return false;
    }
    *name = 0;
    return !_wcsicmp(path, system);
}

bool
InboxHas(const char *name)
{
    return InboxModule() && GetProcAddress(InboxModule(), name);
}

/*++

Routine Description:

    The PhoneOm.dll of Windows lacks nothing: Windows up to 22621.

--*/

bool
InboxIsComplete()
{
    static const bool complete = InboxHas("PhoneIsVvmSetupComplete");
    return complete;
}

/*++

Routine Description:

    The events have the numbers of the reduced phone service.

--*/

bool
InboxIsRenumbered()
{
    static const bool renumbered = !InboxHas("PhoneRefreshCallForwardingState");
    return renumbered;
}

HRESULT
SendCommand(DWORD command,
            const GUID *line,
            DWORD a,
            DWORD b,
            const WCHAR *text,
            ChannelReply &reply,
            DWORD c)
{
    ChannelRequest request = {};
    request.Command = command;
    if (line)
    {
        request.Line = *line;
    }
    request.A = a;
    request.B = b;
    request.C = c;
    if (text && wcslen(text) >= ARRAYSIZE(request.Text))
    {
        return E_INVALIDARG;
    }
    if (text)
    {
        wcscpy_s(request.Text, text);
    }
    HRESULT hr = CallChannel(request, reply);
    if (command == ChannelSetVoicemailPassword)
    {
        SecureZeroMemory(request.Text, sizeof(request.Text));
    }
    return hr;
}

HRESULT
SendCommand(DWORD command,
            const GUID *line,
            DWORD a)
{
    ChannelReply reply;
    return line ? SendCommand(command, line, a, 0, nullptr, reply) : E_POINTER;
}

/*++

Routine Description:

    The old functions returned at once and reported the result as an event. A refusal mostly
    comes quickly, so this waits a moment for one. S_OK means done or still on the way; the
    event comes in both cases.

--*/

HRESULT
SendChange(DWORD command,
           const GUID *line,
           DWORD a,
           DWORD b,
           const WCHAR *text,
           DWORD c)
{
    ChannelReply reply;
    HRESULT hr = SendCommand(command, line, a, b, text, reply, c);
    const DWORD operation = reply.A;
    for (int i = 0; SUCCEEDED(hr) && i < 20; i++)
    {
        HRESULT result = SendCommand(ChannelGetOperation, nullptr, operation, 0, nullptr, reply);
        if (result != E_PENDING)
        {
            return result;
        }
        Sleep(100);
    }
    return hr;
}

/*++

Routine Description:

    An operation on a call

--*/

HRESULT
SendCallCommand(DWORD command,
                const int *call,
                DWORD b,
                const WCHAR *text,
                DWORD c)
{
    return call ? SendChange(command, nullptr, static_cast<DWORD>(*call), b, text, c) : E_POINTER;
}

HRESULT
GetSetting(DWORD setting,
           int *value)
{
    ChannelReply reply;
    if (!value)
    {
        return E_POINTER;
    }
    *value = 0;
    HRESULT hr = SendCommand(ChannelGetSetting, nullptr, setting, 0, nullptr, reply);
    if (SUCCEEDED(hr))
    {
        *value = static_cast<int>(reply.A);
    }
    return hr;
}

HRESULT
CopyText(WCHAR *target,
         UINT size,
         const WCHAR *text)
{
    if (wcslen(text) >= size)
    {
        return ErrorTooSmall;
    }
    wcscpy_s(target, size, text);
    return S_OK;
}
