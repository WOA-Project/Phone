/*++

Module Name:

    CallUpgrade.cpp

Abstract:

    Moves a call to another line, for example to the video line of an app.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"
#include <shlobj.h>
#include <shobjidl.h>

namespace
{
#ifdef TEST_INBOX
HRESULT
FindApp(const GUID *line,
        std::wstring &app)
{
    WCHAR id[40];
    StringFromGUID2(*line, id, ARRAYSIZE(id));
    app = id;
    return S_OK;
}

HRESULT
LaunchApp(const WCHAR *app,
          const WCHAR *arguments)
{
    return ForwardToInbox("MockLaunch", app, arguments);
}
#else

/*++

Routine Description:

    The line tells the name of its app but not the id, so the app is the one installed program
    with that name.

--*/

HRESULT
FindApp(const GUID *line,
        std::wstring &app)
{
    OutputBuffer info;
    IShellItem *folder = nullptr;
    IEnumShellItems *items = nullptr;
    const PROPERTYKEY appId = {
        {0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}},
        5}; // PKEY_AppUserModel_ID
    HRESULT hr = ForwardToInbox("PhoneGetLinePublicInfo", line, static_cast<void *>(info.bytes));
    if (FAILED(hr))
    {
        return hr;
    }
    WCHAR name[129] = {};
    memcpy(name, info.bytes + 20, 128 * sizeof(WCHAR));
    if (!*name)
    {
        return ErrorNotFound;
    }
    hr = SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder));
    if (SUCCEEDED(hr))
    {
        hr = folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items));
    }
    IShellItem *item = nullptr;
    int found = 0;
    while (SUCCEEDED(hr) && items->Next(1, &item, nullptr) == S_OK)
    {
        LPWSTR text = nullptr, id = nullptr;
        IShellItem2 *details = nullptr;
        //
        // Classic programs have an id as well; only packaged ones have "!" in it.
        //
        if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &text)) && !_wcsicmp(text, name) &&
            SUCCEEDED(item->QueryInterface(IID_PPV_ARGS(&details))) &&
            SUCCEEDED(details->GetString(appId, &id)) && wcschr(id, L'!') && app != id)
        {
            app = id;
            found++;
        }
        CoTaskMemFree(id);
        CoTaskMemFree(text);
        if (details)
        {
            details->Release();
        }
        item->Release();
    }
    if (items)
    {
        items->Release();
    }
    if (folder)
    {
        folder->Release();
    }
    return FAILED(hr)   ? hr
           : found == 1 ? S_OK
           : found      ? HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES)
                        : ErrorNotFound;
}

HRESULT
LaunchApp(const WCHAR *app,
          const WCHAR *arguments)
{
    IApplicationActivationManager *manager = nullptr;
    DWORD process;
    HRESULT hr = CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
                                  IID_PPV_ARGS(&manager));
    if (FAILED(hr))
    {
        return hr;
    }
    CoAllowSetForegroundWindow(manager, nullptr);
    hr = manager->ActivateApplication(app, arguments, AO_NONE, &process);
    manager->Release();
    return hr;
}
#endif

/*++

Routine Description:

    The phone service shows the question, as the old one did. Without an answer it stays until the
    call is gone.

--*/

bool
AskToEndHeld(DWORD call)
{
    ChannelReply question, reply;
    if (FAILED(SendCommand(ChannelAskUpgrade, nullptr, 0, 0, nullptr, question)))
    {
        return false;
    }
    while (SUCCEEDED(SendCommand(ChannelGetCall, nullptr, call, 0, nullptr, reply)))
    {
        if (SUCCEEDED(SendCommand(ChannelTakeNotification, nullptr, 0, 0, question.Text, reply)))
        {
            return !wcscmp(reply.Text, question.Text2);
        }
        Sleep(250);
    }
    SendCommand(ChannelTakeNotification, nullptr, 1, 0, question.Text, reply);
    return false;
}

/*++

Routine Description:

    As the old service started it. RemoteId is the number of the other side.

--*/

HRESULT
LaunchUpgrade(const GUID *line,
              const std::wstring &number,
              const WCHAR *upgrade)
{
    std::wstring app, arguments = L"?RemoteId=";
    for (WCHAR c : number)
    {
        WCHAR code[8];
        if (iswascii(c) && (iswalnum(c) || c == L'-' || c == L'_' || c == L'.'))
        {
            arguments += c;
            continue;
        }
        char bytes[4];
        const int count =
            WideCharToMultiByte(CP_UTF8, 0, &c, 1, bytes, sizeof(bytes), nullptr, nullptr);
        for (int i = 0; i < count; i++)
        {
            swprintf_s(code, L"%%%02X", static_cast<BYTE>(bytes[i]));
            arguments += code;
        }
    }
    arguments += L"&InitiateCall=true&Video=true";
    if (*upgrade)
    {
        arguments = arguments + L"&CallUpgradeGuid=" + upgrade;
    }
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HRESULT hr = FindApp(line, app);
    if (SUCCEEDED(hr))
    {
        hr = LaunchApp(app.c_str(), arguments.c_str());
    }
    if (SUCCEEDED(apartment))
    {
        CoUninitialize();
    }
    return hr;
}

//
// The cellular call ends once the app has a call of its own: ours is then on hold and another one
// is active.
//
struct UpgradeWatch
{
    HMODULE Module;
    DWORD Call;
};

DWORD WINAPI
WatchUpgrade(void *parameter)
{
    const UpgradeWatch watch = *static_cast<UpgradeWatch *>(parameter);
    delete static_cast<UpgradeWatch *>(parameter);
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < 60000)
    {
        const DWORD held = 4;
        ChannelReply reply;
        DWORD counts[12] = {};
        Sleep(250);
        if (FAILED(SendCommand(ChannelGetCall, nullptr, watch.Call, 0, nullptr, reply)))
        {
            break;
        }
        if (reply.B != held || FAILED(PhoneGetCallCounts(counts)) || !counts[0])
        {
            continue;
        }
        SendCommand(ChannelUpgradeCall, nullptr, watch.Call, ChannelUpgradeDone, nullptr, reply);
        break;
    }
    FreeLibraryAndExitThread(watch.Module, 0);
}

void
StartUpgradeWatch(DWORD call)
{
    HMODULE module;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&WatchUpgrade), &module))
    {
        return;
    }
    UpgradeWatch *watch = new UpgradeWatch{module, call};
    HANDLE thread = CreateThread(nullptr, 0, WatchUpgrade, watch, 0, nullptr);
    if (thread)
    {
        CloseHandle(thread);
        return;
    }
    delete watch;
    FreeLibrary(module);
}

//
// Starts the app once the adapter has let the call go over to it.
//
HRESULT
RunUpgrade(const GUID &line,
           DWORD call,
           const std::wstring &number,
           const WCHAR *upgrade)
{
    ChannelReply reply;
    const HRESULT hr = LaunchUpgrade(&line, number, upgrade);
    if (SUCCEEDED(hr))
    {
        StartUpgradeWatch(call);
    }
    else
    {
        SendCommand(ChannelUpgradeCall, nullptr, call, ChannelUpgradeFailed, nullptr, reply);
    }
    return hr;
}

struct UpgradeQuestion
{
    HMODULE Module;
    GUID Line;
    DWORD Call, Capabilities;
    std::wstring Number;
};

DWORD WINAPI
AskUpgrade(void *parameter)
{
    UpgradeQuestion *question = static_cast<UpgradeQuestion *>(parameter);
    HMODULE module = question->Module;
    ChannelReply reply;
    if (AskToEndHeld(question->Call) &&
        SUCCEEDED(SendCommand(ChannelUpgradeCall, nullptr, question->Call,
                              ChannelUpgradeStartAnyway, nullptr, reply, question->Capabilities)) &&
        reply.A == UpgradeRunning)
    {
        RunUpgrade(question->Line, question->Call, question->Number, reply.Text);
    }
    delete question;
    FreeLibraryAndExitThread(module, 0);
}

/*++

Routine Description:

    On a thread of its own, as the caller can be the thread of a window.

--*/

HRESULT
StartUpgradeQuestion(const GUID &line,
                     DWORD call,
                     DWORD capabilities,
                     const std::wstring &number)
{
    HMODULE module;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&AskUpgrade), &module))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    UpgradeQuestion *question = new UpgradeQuestion{module, line, call, capabilities, number};
    HANDLE thread = CreateThread(nullptr, 0, AskUpgrade, question, 0, nullptr);
    if (thread)
    {
        CloseHandle(thread);
        return S_OK;
    }
    const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    delete question;
    FreeLibrary(module);
    return hr;
}

} // namespace

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneGetPreferredCallUpgradeLine(GUID *line)
{
    TRY_INBOX(PhoneGetPreferredCallUpgradeLine, line);
    ServiceInfo info = {};
    ChannelReply reply;
    if (!line)
    {
        return E_POINTER;
    }
    *line = GUID_NULL;
    HRESULT hr = SendCommand(ChannelGetUpgradeLine, nullptr, 0, 0, nullptr, reply);
    if (FAILED(hr) || !*reply.Text)
    {
        return hr;
    }
    if (*reply.Text != L'{' || FAILED(CLSIDFromString(reply.Text, line)))
    {
        *line = GUID_NULL;
        return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    }
    if (FAILED(PhoneGetProviderLineServiceInfo(line, info.Bytes)))
    {
        *line = GUID_NULL; // the line is gone
    }
    return S_OK;
}

HRESULT STDAPICALLTYPE
PhoneSetPreferredCallUpgradeLine(const GUID *line)
{
    TRY_INBOX(PhoneSetPreferredCallUpgradeLine, line);
    ServiceInfo info = {};
    if (!line)
    {
        return E_POINTER;
    }
    if (*line == GUID_NULL)
    {
        return E_INVALIDARG;
    }
    HRESULT hr = PhoneGetProviderLineServiceInfo(line, info.Bytes);
    if (FAILED(hr))
    {
        return hr;
    }
    return CanTakeCalls(info) ? SendCommand(ChannelSetUpgradeLine, line) : E_INVALIDARG;
}

/*++

Routine Description:

    The adapter keeps the state of the upgrade; the app is started here, in the session of the
    user. An app that can not take over the running call waits for
    PhoneConfirmNonSeamlessUpgrade, and the call information says so.

--*/

HRESULT STDAPICALLTYPE
PhoneInitiateCallUpgrade(const int *call)
{
    TRY_INBOX(PhoneInitiateCallUpgrade, call);
    ChannelReply reply;
    ServiceInfo info = {};
    GUID line = GUID_NULL;
    if (!call)
    {
        return E_POINTER;
    }
    const DWORD id = static_cast<DWORD>(*call);
    HRESULT hr = SendCommand(ChannelGetCall, nullptr, id, 0, nullptr, reply);
    const std::wstring number = SUCCEEDED(hr) ? reply.Text : L"";
    if (SUCCEEDED(hr))
    {
        hr = PhoneGetPreferredCallUpgradeLine(&line);
    }
    if (SUCCEEDED(hr) && line == GUID_NULL)
    {
        hr = HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    if (SUCCEEDED(hr))
    {
        hr = PhoneGetProviderLineServiceInfo(&line, info.Bytes);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    hr = SendCommand(ChannelUpgradeCall, nullptr, id, ChannelUpgradeStart, nullptr, reply,
                     info.At(304));
    if (hr == S_FALSE)
    {
        return StartUpgradeQuestion(line, id, info.At(304), number);
    }
    if (FAILED(hr) || reply.A != UpgradeRunning)
    {
        return hr;
    }
    return RunUpgrade(line, id, number, reply.Text);
}

HRESULT STDAPICALLTYPE
PhoneConfirmNonSeamlessUpgrade(const int *call)
{
    TRY_INBOX(PhoneConfirmNonSeamlessUpgrade, call);
    ChannelReply reply;
    GUID line = GUID_NULL;
    if (!call)
    {
        return E_POINTER;
    }
    HRESULT hr = SendCommand(ChannelGetCall, nullptr, static_cast<DWORD>(*call), 0, nullptr, reply);
    const std::wstring number = SUCCEEDED(hr) ? reply.Text : L""; // the call is gone afterwards
    if (SUCCEEDED(hr))
    {
        hr = SendCommand(ChannelUpgradeCall, nullptr, static_cast<DWORD>(*call),
                         ChannelUpgradeConfirm, nullptr, reply);
    }
    if (SUCCEEDED(hr))
    {
        hr = PhoneGetPreferredCallUpgradeLine(&line);
    }
    if (SUCCEEDED(hr) && line == GUID_NULL)
    {
        hr = HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    return FAILED(hr) ? hr : LaunchUpgrade(&line, number, L"");
}

HRESULT STDAPICALLTYPE
PhoneCancelNonSeamlessUpgrade(const int *call)
{
    TRY_INBOX(PhoneCancelNonSeamlessUpgrade, call);
    ChannelReply reply;
    return call ? SendCommand(ChannelUpgradeCall, nullptr, static_cast<DWORD>(*call),
                              ChannelUpgradeCancel, nullptr, reply)
                : E_POINTER;
}
} // extern "C"
