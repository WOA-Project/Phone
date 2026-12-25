/*++

Module Name:

    Dialogs.cpp

Abstract:

    A service cannot show anything in the session of the user. CellularLineAdapter.dll, in the
    phone service, sets an event instead, and this shows the dialog and sends the answer back.

    The dialogs are Windows.UI.Popups.MessageDialog, which Windows uses for its own, such as the
    warning about a low battery.

Environment:

    User mode, ARM64

--*/

#include "Dialogs.h"
#include <windows.h>
#include <appmodel.h>
#include <shobjidl_core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Popups.h>
#include "LineAdapterChannel.h"
#include "Links.h"
#include "PhoneDialogEvent.h"
#include "SessionSignal.h"
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "user32.lib")

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Popups;

namespace
{
const DWORD checkInterval = 1000;
const WCHAR settingsScheme[] = L"ms-settings:"; // the links a dialog has
const WCHAR telScheme[] = L"tel:";              // then the line, and 1 for a video call

//
// PH_DIAL_PARAMETERS
//
struct DialParameters
{
    DWORD Flags[2];
    const WCHAR *Number;
    const WCHAR *Name;
    UINT64 Zero[3];
    GUID Line;
    DWORD CallerId, Media; // 1 video
    UINT64 Rest;
    const WCHAR *App;
};

static_assert(sizeof(DialParameters) == 88 && offsetof(DialParameters,
                                                       Line) == 48,
              "dial parameters");

/*++

Routine Description:

    Dials without asking again. The phone app shows the call.

--*/

void
DialLink(const std::wstring &link)
{
    const size_t number = ARRAYSIZE(telScheme) - 1, line = link.find(channelSeparator),
                 media =
                     line == std::wstring::npos ? line : link.find(channelSeparator, line + 1);
    if (media == std::wstring::npos)
    {
        return;
    }
    const std::wstring digits = link.substr(number, line - number);
    WCHAR app[130] = {};
    UINT32 size = ARRAYSIZE(app);
    DialParameters dial = {};
    dial.Number = digits.c_str();
    dial.Media = link[media + 1] == L'1';
    if (GetCurrentApplicationUserModelId(&size, app))
    {
        wcscpy_s(app, L"InCallHost"); // the service wants to know who dials
    }
    dial.App = app;
    DWORD call = 0;
    const HMODULE module = LoadLibraryExW(L"PhoneOm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto function = module ? reinterpret_cast<HRESULT(WINAPI *)(const DialParameters *, DWORD *)>(
                                       GetProcAddress(module, "PhoneDial"))
                                 : nullptr;
    if (function &&
        SUCCEEDED(IIDFromString(link.substr(line + 1, media - line - 1).c_str(), &dial.Line)))
    {
        function(&dial, &call);
    }
}

/*++

Routine Description:

    The dialog is centered on its owner, or on the display if that has no size. A program in the
    background can not come to the front, so the owner is above the other windows, and the dialog
    with it.

--*/

HWND
CreateOwner()
{
    return CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"Static", nullptr, WS_POPUP, 0, 0, 0,
                           0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}

struct PhoneDialog
{
    std::wstring Id;
    std::vector<std::wstring> Parts; // title, text, buttons
};

DWORD WINAPI
ShowPhoneDialog(void *parameter)
{
    const PhoneDialog dialog = *static_cast<PhoneDialog *>(parameter);
    delete static_cast<PhoneDialog *>(parameter);
    init_apartment(apartment_type::single_threaded);
    const std::vector<std::wstring> buttons(dialog.Parts.begin() + 2, dialog.Parts.end());
    ChannelRequest request = {};
    ChannelReply reply;
    int button = -1;
    try
    {
        button = ShowDialog(dialog.Parts[0], dialog.Parts[1], buttons,
                            [&]
                            {
                                request.Command = ChannelDialogState;
                                wcscpy_s(request.Text, dialog.Id.c_str());
                                return CallChannel(request, reply) == S_OK;
                            });
    }
    catch (hresult_error const &)
    {
        // answered as if it was closed
    }
    if (button < 0 && !buttons.empty())
    {
        button = static_cast<int>(buttons.size()) - 1;
    }
    if (button >= 0)
    {
        const std::wstring answer = dialog.Id + channelSeparator + buttons[button];
        request.Command = ChannelStoreNotification;
        if (!wcscpy_s(request.Text, answer.c_str()) && CallChannel(request, reply) == S_OK)
        {
            reply.Text[ARRAYSIZE(reply.Text) - 1] = 0;
            if (!wcsncmp(reply.Text, settingsScheme, ARRAYSIZE(settingsScheme) - 1))
            {
                OpenLink(reply.Text);
            }
            else if (!wcsncmp(reply.Text, telScheme, ARRAYSIZE(telScheme) - 1))
            {
                DialLink(reply.Text);
            }
        }
    }
    uninit_apartment();
    return 0;
}

bool
TakePhoneDialog()
{
    ChannelRequest request = {};
    ChannelReply reply;
    request.Command = ChannelNextDialog;
    if (CallChannel(request, reply) != S_OK)
    {
        return false;
    }
    reply.Text[ARRAYSIZE(reply.Text) - 1] = reply.Text2[ARRAYSIZE(reply.Text2) - 1] = 0;
    PhoneDialog *dialog = new PhoneDialog{reply.Text, {std::wstring()}};
    for (const WCHAR *c = reply.Text2; *c; c++)
    {
        if (*c == channelSeparator)
        {
            dialog->Parts.emplace_back();
        }
        else
        {
            dialog->Parts.back() += *c;
        }
    }
    dialog->Parts.resize(max(dialog->Parts.size(), static_cast<size_t>(2)));
    HANDLE thread = CreateThread(nullptr, 0, ShowPhoneDialog, dialog, 0, nullptr);
    if (thread)
    {
        CloseHandle(thread);
    }
    else
    {
        delete dialog;
    }
    return true;
}

//
// Of PhoneOm.dll
//
struct PhoneNotifyData
{
    DWORD Event;
    GUID Line;
    DWORD Value;
};

const int phoneErrorEvent = 11;
const DWORD errorTooManyCalls = 20, errorTransfer = 21;

/*++

Routine Description:

    Current phone services tell only their listeners about these errors. The others come from the
    line, and CellularLineAdapter.dll says those.

--*/

int CALLBACK
OnPhoneError(void *,
             ULONG_PTR,
             const PhoneNotifyData *data)
{
    if (data && (data->Value == errorTooManyCalls || data->Value == errorTransfer))
    {
        ChannelRequest request = {};
        ChannelReply reply;
        request.Command = ChannelShowCallError;
        request.Line = data->Line;
        request.A = data->Value;
        CallChannel(request, reply);
    }
    return 0;
}

void
WatchPhoneErrors()
{
    typedef HRESULT(WINAPI * AddListener)(decltype(&OnPhoneError), const int *, UINT, ULONG_PTR,
                                          void **);
    void *listener;
    const HMODULE module =
        LoadLibraryExW(L"PhoneOm.dll", nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    const auto initialize =
        module ? reinterpret_cast<HRESULT(WINAPI *)()>(GetProcAddress(module, "PhoneAPIInitialize"))
               : nullptr;
    const auto add =
        module ? reinterpret_cast<AddListener>(GetProcAddress(module, "PhoneAddListener")) : nullptr;
    if (initialize && add && SUCCEEDED(initialize()))
    {
        add(OnPhoneError, &phoneErrorEvent, 1, 0, &listener); // for as long as this program runs
    }
}

DWORD WINAPI
Watch(void *signal)
{
    WatchPhoneErrors();
    while (WaitForSingleObject(signal, INFINITE) == WAIT_OBJECT_0)
    {
        while (TakePhoneDialog())
        {
        }
    }
    return 0;
}
} // namespace

int
ShowDialog(const std::wstring &title,
           const std::wstring &text,
           const std::vector<std::wstring> &buttons,
           const std::function<bool()> &needed)
{
    MessageDialog dialog(text, title);
    for (const std::wstring &button : buttons)
    {
        dialog.Commands().Append(UICommand(button));
    }
    if (!buttons.empty())
    {
        dialog.DefaultCommandIndex(static_cast<uint32_t>(buttons.size() - 1));
        dialog.CancelCommandIndex(static_cast<uint32_t>(buttons.size() - 1));
    }
    HWND owner = CreateOwner();
    check_hresult(dialog.as<IInitializeWithWindow>()->Initialize(owner));
    handle done(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    HANDLE event = done.get();
    auto operation = dialog.ShowAsync();
    operation.Completed([&](auto &&, auto &&) { SetEvent(event); });
    ULONGLONG checked = GetTickCount64();
    DWORD reason;
    while ((reason = MsgWaitForMultipleObjects(1, &event, FALSE, needed ? checkInterval : INFINITE,
                                               QS_ALLINPUT)) != WAIT_OBJECT_0 &&
           reason != WAIT_FAILED)
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (needed && GetTickCount64() - checked >= checkInterval)
        {
            checked = GetTickCount64();
            if (!needed())
            {
                operation.Cancel();
            }
        }
    }
    int result = -1;
    if (operation.Status() == AsyncStatus::Completed)
    {
        const IUICommand chosen = operation.GetResults();
        uint32_t index = 0;
        if (chosen && dialog.Commands().IndexOf(chosen, index))
        {
            result = static_cast<int>(index);
        }
    }
    DestroyWindow(owner);
    return result;
}

void
WatchPhoneDialogs()
{
    HANDLE signal = CreateSessionSignal(PHONE_DIALOG_EVENT);
    if (!signal)
    {
        return;
    }
    if (HANDLE thread = CreateThread(nullptr, 0, Watch, signal, 0, nullptr))
    {
        CloseHandle(thread);
    }
    else
    {
        CloseHandle(signal);
    }
}
