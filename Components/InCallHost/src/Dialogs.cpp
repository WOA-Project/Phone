/*++

Module Name:

    Dialogs.cpp

Abstract:

    The dialogs of this program itself, and two errors that the phone service has to be told about.

Environment:

    User mode, ARM64

--*/

#include "Dialogs.h"
#include <windows.h>
#include <shobjidl_core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Popups.h>
#include "LineAdapterChannel.h"
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "user32.lib")

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Popups;

namespace
{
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

//
// Starts the phone service if it has to, which can take a while.
//
DWORD WINAPI
AddErrorListener(void *)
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
    return 0;
}
} // namespace

int
ShowDialog(const std::wstring &title,
           const std::wstring &text,
           const std::vector<std::wstring> &buttons)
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
    DWORD reason;
    while ((reason = MsgWaitForMultipleObjects(1, &event, FALSE, INFINITE, QS_ALLINPUT)) !=
               WAIT_OBJECT_0 &&
           reason != WAIT_FAILED)
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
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
WatchPhoneErrors()
{
    if (HANDLE thread = CreateThread(nullptr, 0, AddErrorListener, nullptr, 0, nullptr))
    {
        CloseHandle(thread);
    }
}
