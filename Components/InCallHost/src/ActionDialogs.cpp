/*++

Module Name:

    ActionDialogs.cpp

Abstract:

    A service cannot show anything in the session of the user. CellularLineAdapter.dll, in the phone
    service, sets an event instead, and this shows the message and sends the answer back.

    The page is the one of Andromeda, unmodified. There the notification platform fills it, and gets
    the button that was pressed. Here this program does both. The page keeps the dialog in the middle
    of the screen and as big as its content, so the window goes to where the dialog is.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "Host.h"
#include "ActionDialogs.h"
#include "Dialogs.h"
#include "LineAdapterChannel.h"
#include "PhoneDialogEvent.h"
#include "SessionSignal.h"
#include <algorithm>
#include <atomic>
#include <deque>
#include <NotificationActivationCallback.h>

#define ACTIONDIALOG L"WindowsInternal.ComposableShell.Experiences.ActionDialog."

namespace
{
const UINT WM_SHOW_NEXT = WM_APP, WM_NOT_NEEDED = WM_APP + 1, WM_ANSWERED = WM_APP + 2,
           WM_VISIBLE = WM_APP + 3, WM_FIT = WM_APP + 4;
const DWORD checkInterval = 1000;  // whether the service still needs the message
const UINT answerTime = 1000;      // the answer can come after the dialog has gone
const UINT_PTR closedTimer = 1;
const size_t buttonsOfPage = 2;

//
// Of ActionDialog.dll
//
const GUID IID_DataModel = {
    0x550d6005, 0xdc1b, 0x32f8, {0xa2, 0x7a, 0x80, 0x47, 0xba, 0xeb, 0xff, 0x91}};
const GUID IID_CheckBoxDataModel = {
    0x54e253ed, 0x81e5, 0x3811, {0xa8, 0x28, 0x7c, 0x6b, 0xfa, 0xe8, 0x21, 0xe7}};
const GUID IID_Host = {0xb162e364, 0x6473, 0x3771, {0x87, 0xaf, 0xbb, 0x23, 0x1c, 0x9f, 0x18, 0x96}};
const GUID IID_HostViewModel = {
    0xb9472aa0, 0xb72e, 0x3b0a, {0xbd, 0xb7, 0x6a, 0x18, 0x1d, 0x7e, 0x57, 0xbd}};
const GUID IID_ActionHandler = {
    0x71a1854c, 0xe09f, 0x39ad, {0x84, 0x15, 0xd0, 0xe2, 0xaa, 0x44, 0x10, 0x10}};
const GUID IID_DialogViewModel = {
    0xbaa58ddb, 0xd68d, 0x314d, {0xbf, 0x5d, 0xdd, 0x39, 0x6a, 0xef, 0x69, 0x5a}};
const GUID IID_VisibilityChangedHandler = {
    0x427c1926, 0xdabb, 0x346a, {0x96, 0xeb, 0x8b, 0xc4, 0xbc, 0xb0, 0x0c, 0xed}};
const GUID IID_VisibilityChangedClass = {
    0xc499e014, 0xb9a3, 0x35e5, {0x89, 0x1f, 0x6b, 0x62, 0xf6, 0x86, 0x8f, 0x21}};

enum Slot
{
    HandlerNew = 6,   // the message, 0
    HandlerEmpty = 8, // the user, 0
    HostSetViewModel = 8,
    HostModelGetDialog = 6,
    DialogAddVisibilityChanged = 23,
    ArgumentsGetVisible = 6,
    MessageSetItemId = 7,
    MessageSetGroupId = 9,
    MessageSetTitle = 13,
    MessageSetBody = 15,
    MessageGetButton1 = 16, // then the setter of its text at + 2
    MessageSetSound = 35,
    ButtonsApart = 3,
    ButtonSetId = 9,
    CheckBoxSetId = 7,
    CheckBoxSetCheckedId = 9,
    CheckBoxSetUncheckedId = 11,
    CheckBoxSetLabel = 13,
    ControllerActivate = 13,
    ControllerSlots = 40
};

const size_t offsetOfCheckBox = 136; // in the message. Only its own reader of notifications sets it
const WCHAR checkedId[] = L"Checked", uncheckedId[] = L"NotChecked", groupId[] = L"Phone",
            soundUri[] = L"ms-winsoundevent:Notification.Default";
const WCHAR argumentSeparator = L'$'; // between the id and the text of the button

//
// Of CellularLineAdapter.dll. Windows calls it for the buttons of a notification.
//
const CLSID CLSID_PhoneDialogActivator = {
    0x442e102b, 0x6f60, 0x4baf, {0xb1, 0x51, 0xe6, 0xe4, 0xdb, 0x84, 0x17, 0x88}};

struct PhoneDialog
{
    std::wstring Id, Title, Text, CheckBox;
    std::vector<std::wstring> Buttons;
};

HWND g_window, g_island;
IXamlMetadataProvider g_types{nullptr};
GetFactoryFunction g_getDialogFactory;
Hosting::DesktopWindowXamlSource g_source{nullptr};
FrameworkElement g_page{nullptr};
com_ptr<::IUnknown> g_handler;
std::deque<PhoneDialog> g_waiting; // the first one shows if g_showing
bool g_showing, g_visible;
std::atomic<bool> g_answered;
std::atomic<bool> g_gone; // withdrawn by the service

template <class... T>
HRESULT
CallSlot(void *object,
         int slot,
         T... arguments)
{
    const auto functions = *static_cast<void ***>(object);
    return reinterpret_cast<HRESULT(__stdcall *)(void *, T...)>(functions[slot])(object,
                                                                                 arguments...);
}

void
SetText(void *object,
        int slot,
        const std::wstring &text)
{
    const hstring value(text);
    check_hresult(CallSlot(object, slot, get_abi(value)));
}

com_ptr<::IUnknown>
CreateOf(const wchar_t *name,
         const GUID &iid)
{
    const hstring full = hstring(ACTIONDIALOG) + name;
    com_ptr<::IUnknown> factory, result;
    check_hresult(g_getDialogFactory(static_cast<HSTRING>(get_abi(full)), factory.put_void()));
    const auto object =
        factory.as<Windows::Foundation::IActivationFactory>().ActivateInstance<Object>();
    check_hresult(static_cast<::IUnknown *>(get_abi(object))->QueryInterface(iid, result.put_void()));
    return result;
}

/*++

Routine Description:

    Tells the service, the same way as Windows does for a notification.

--*/

HRESULT
Answer(const std::wstring &arguments,
       const NOTIFICATION_USER_INPUT_DATA *data,
       ULONG count)
{
    if (g_test)
    {
        std::wstring text = L"answer " + arguments;
        for (ULONG i = 0; i < count; i++)
        {
            text += std::wstring(L" ") + data[i].Key + L"=" + data[i].Value;
        }
        Log(text);
        return S_OK;
    }
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT hr;
    {
        com_ptr<INotificationActivationCallback> activator;
        hr = CoCreateInstance(CLSID_PhoneDialogActivator, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(activator.put()));
        if (SUCCEEDED(hr))
        {
            hr = activator->Activate(L"", arguments.c_str(), data, count);
        }
    }
    if (SUCCEEDED(apartment))
    {
        CoUninitialize();
    }
    return hr;
}

std::wstring
Arguments(const PhoneDialog &dialog,
          const std::wstring &button)
{
    return dialog.Id + argumentSeparator + button;
}

//
// Stands in for the notification controller of the shell.
//
struct Activation
{
    LPCWSTR Arguments;
    const NOTIFICATION_USER_INPUT_DATA *Data;
    ULONG Count;
};

HRESULT __stdcall
ControllerQuery(void *self,
                const GUID &,
                void **object)
{
    *object = self;
    return S_OK;
}

ULONG __stdcall
ControllerReference(void *)
{
    return 1; // there is only one, for ever
}

HRESULT __stdcall
ControllerNothing(void *)
{
    return S_OK;
}

HRESULT __stdcall
ControllerPressed(void *,
                  LPCWSTR,
                  LPCWSTR,
                  const Activation *activation)
{
    if (activation && activation->Arguments)
    {
        g_answered = true;
        Answer(activation->Arguments, activation->Data, activation->Count);
        PostMessageW(g_window, WM_ANSWERED, 0, 0);
    }
    return S_OK;
}

HRESULT WINAPI
CreateController(const CLSID *,
                 ::IUnknown *,
                 DWORD,
                 HANDLE,
                 const GUID *,
                 void **object)
{
    static void *functions[ControllerSlots];
    static void **controller = functions;
    static const bool filled = []
    {
        for (void *&function : functions)
        {
            function = reinterpret_cast<void *>(&ControllerNothing);
        }
        functions[0] = reinterpret_cast<void *>(&ControllerQuery);
        functions[1] = functions[2] = reinterpret_cast<void *>(&ControllerReference);
        functions[ControllerActivate] = reinterpret_cast<void *>(&ControllerPressed);
        return true;
    }();
    (void)filled;
    *object = &controller;
    return S_OK;
}

/*++

Routine Description:

    CoCreateInstanceAsUser has no name in combase.dll, only a number.

--*/

bool
PatchController(HMODULE module)
{
    const WORD ordinal = 154;
    BYTE *base = reinterpret_cast<BYTE *>(module);
    const auto headers = reinterpret_cast<IMAGE_NT_HEADERS *>(
        base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
    auto import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(
        base +
        headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; import->Name; import++)
    {
        if (_stricmp(reinterpret_cast<const char *>(base + import->Name), "combase.dll"))
        {
            continue;
        }
        auto names = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->OriginalFirstThunk);
        auto functions = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->FirstThunk);
        for (; names->u1.AddressOfData; names++, functions++)
        {
            DWORD protection;
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) &&
                IMAGE_ORDINAL(names->u1.Ordinal) == ordinal &&
                VirtualProtect(functions, sizeof(*functions), PAGE_READWRITE, &protection))
            {
                functions->u1.Function = reinterpret_cast<ULONG_PTR>(&CreateController);
                VirtualProtect(functions, sizeof(*functions), protection, &protection);
                return true;
            }
        }
    }
    return false;
}

struct VisibilityChanged : ::IUnknown
{
    HRESULT __stdcall
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (iid != __uuidof(::IUnknown) && iid != __uuidof(::IAgileObject) &&
            iid != IID_VisibilityChangedHandler && iid != IID_VisibilityChangedClass)
        {
            *object = nullptr;
            return E_NOINTERFACE;
        }
        *object = this;
        return S_OK;
    }

    ULONG __stdcall
    AddRef() override
    {
        return 2; // a static object
    }

    ULONG __stdcall
    Release() override
    {
        return 1;
    }

    virtual HRESULT __stdcall
    Invoke(void *,
           void *arguments)
    {
        boolean visible = FALSE;
        CallSlot(arguments, ArgumentsGetVisible, &visible);
        PostMessageW(g_window, WM_VISIBLE, visible, 0);
        return S_OK;
    }
} g_visibilityChanged;

/*++

Routine Description:

    Fills the page. The original does the same from the XML of a notification.

--*/

com_ptr<::IUnknown>
CreateMessage(const PhoneDialog &dialog)
{
    com_ptr<::IUnknown> message = CreateOf(L"ActionDialogDataModel", IID_DataModel);
    SetText(message.get(), MessageSetItemId, dialog.Id);
    SetText(message.get(), MessageSetGroupId, groupId);
    SetText(message.get(), MessageSetTitle, dialog.Title);
    SetText(message.get(), MessageSetBody, dialog.Text);
    SetText(message.get(), MessageSetSound, soundUri);
    for (int i = 0; i < static_cast<int>(dialog.Buttons.size()); i++)
    {
        const int slot = MessageGetButton1 + i * ButtonsApart;
        com_ptr<::IUnknown> button;
        SetText(message.get(), slot + 2, dialog.Buttons[i]);
        check_hresult(CallSlot(message.get(), slot, button.put_void()));
        SetText(button.get(), ButtonSetId, Arguments(dialog, dialog.Buttons[i]));
    }
    if (!dialog.CheckBox.empty())
    {
        com_ptr<::IUnknown> box = CreateOf(L"CheckBoxDataModel", IID_CheckBoxDataModel);
        SetText(box.get(), CheckBoxSetId, dialog.CheckBox);
        SetText(box.get(), CheckBoxSetCheckedId, checkedId);
        SetText(box.get(), CheckBoxSetUncheckedId, uncheckedId);
        SetText(box.get(), CheckBoxSetLabel, dialog.CheckBox);
        void **field = reinterpret_cast<void **>(reinterpret_cast<BYTE *>(message.get()) +
                                                 offsetOfCheckBox);
        if (!*field)
        {
            *field = box.detach();
        }
    }
    return message;
}

RECT
DialogScreen()
{
    const Screens screens = FindScreens();
    RECT area = screens.Right.rcWork;
    if (EqualRect(&screens.Left.rcMonitor, &screens.Right.rcMonitor))
    {
        return area;
    }
    //
    // The screen with the program in use, else the right one.
    //
    const HMONITOR used = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTONULL);
    MONITORINFO monitor = {sizeof(monitor)};
    if (used && GetMonitorInfoW(used, &monitor))
    {
        area = monitor.rcWork;
    }
    return area;
}

FrameworkElement
FindDialog(DependencyObject const &object)
{
    if (const auto element = object.try_as<FrameworkElement>())
    {
        if (element.Name() == L"BackgroundElement")
        {
            return element;
        }
    }
    for (int i = 0; i < Media::VisualTreeHelper::GetChildrenCount(object); i++)
    {
        if (const auto found = FindDialog(Media::VisualTreeHelper::GetChild(object, i)))
        {
            return found;
        }
    }
    return nullptr;
}

/*++

Routine Description:

    The page first has the whole screen, out of sight. Once it has put the dialog in the middle, the
    window becomes as big as that.

--*/

void
Fit()
{
    const auto dialog = FindDialog(g_page);
    if (!g_visible || !dialog || dialog.ActualWidth() < 1 || dialog.ActualHeight() < 1)
    {
        return;
    }
    const double scale = GetDpiForWindow(g_window) / 96.0;
    const RECT screen = DialogScreen();
    const int width = static_cast<int>(ceil(dialog.ActualWidth() * scale)),
              height = static_cast<int>(ceil(dialog.ActualHeight() * scale));
    SetWindowPos(g_window, HWND_TOPMOST, (screen.left + screen.right - width) / 2,
                 (screen.top + screen.bottom - height) / 2, width, height, SWP_NOACTIVATE);
    const BOOL hidden = FALSE;
    DwmSetWindowAttribute(g_window, DWMWA_CLOAK, &hidden, sizeof(hidden));
    if (!g_test)
    {
        SetForegroundWindow(g_window);
        SetFocus(g_island);
    }
}

/*++

Routine Description:

    The page has two buttons at most.

--*/

DWORD WINAPI
ShowPlainDialog(void *parameter)
{
    const PhoneDialog dialog = *static_cast<PhoneDialog *>(parameter);
    delete static_cast<PhoneDialog *>(parameter);
    init_apartment(apartment_type::single_threaded);
    int button = -1;
    try
    {
        button = ShowDialog(dialog.Title, dialog.Text, dialog.Buttons);
    }
    catch (hresult_error const &)
    {
        // answered as if it was closed
    }
    Answer(Arguments(dialog, button < 0 ? dialog.Buttons.back() : dialog.Buttons[button]), nullptr, 0);
    uninit_apartment();
    return 0;
}

void
ShowNext()
{
    while (!g_showing && !g_waiting.empty())
    {
        const PhoneDialog &dialog = g_waiting.front();
        if (dialog.Buttons.size() > buttonsOfPage)
        {
            if (HANDLE thread = CreateThread(nullptr, 0, ShowPlainDialog, new PhoneDialog(dialog), 0,
                                             nullptr))
            {
                CloseHandle(thread);
            }
            g_waiting.pop_front();
            continue;
        }
        const RECT screen = DialogScreen();
        const BOOL hidden = TRUE;
        DwmSetWindowAttribute(g_window, DWMWA_CLOAK, &hidden, sizeof(hidden));
        SetWindowPos(g_window, HWND_TOPMOST, screen.left, screen.top, screen.right - screen.left,
                     screen.bottom - screen.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        g_showing = true;
        g_answered = g_gone = false;
        try
        {
            const com_ptr<::IUnknown> message = CreateMessage(dialog);
            check_hresult(CallSlot(g_handler.get(), HandlerNew, message.get(), 0));
        }
        catch (hresult_error const &e)
        {
            Log(std::wstring(L"dialog failed: ") + e.message().c_str());
            ShowWindow(g_window, SW_HIDE);
            g_showing = false;
            g_waiting.pop_front();
        }
    }
}

/*++

Routine Description:

    Closing a message is the same as its last button, which is the one that changes nothing.

--*/

void
Finish()
{
    if (!g_showing)
    {
        return;
    }
    KillTimer(g_window, closedTimer);
    ShowWindow(g_window, SW_HIDE);
    const PhoneDialog dialog = g_waiting.front();
    g_waiting.pop_front();
    g_showing = false;
    if (!g_answered && !g_gone && !dialog.Buttons.empty())
    {
        Answer(Arguments(dialog, dialog.Buttons.back()), nullptr, 0);
    }
    PostMessageW(g_window, WM_SHOW_NEXT, 0, 0);
}

void
Close()
{
    if (g_visible)
    {
        CallSlot(g_handler.get(), HandlerEmpty, UINT64(0), 0);
    }
    else
    {
        Finish();
    }
}

LRESULT CALLBACK
DialogWindowProcedure(HWND window,
                      UINT message,
                      WPARAM w,
                      LPARAM l)
{
    switch (message)
    {
    case WM_SIZE:
        if (g_island)
        {
            SetWindowPos(g_island, nullptr, 0, 0, LOWORD(l), HIWORD(l),
                         SWP_NOZORDER | SWP_SHOWWINDOW);
        }
        return 0;
    case WM_SHOW_NEXT:
        if (l)
        {
            const PhoneDialog *dialog = reinterpret_cast<PhoneDialog *>(l);
            g_waiting.push_back(*dialog);
            delete dialog;
        }
        ShowNext();
        return 0;
    case WM_NOT_NEEDED:
    {
        const std::wstring *id = reinterpret_cast<std::wstring *>(l);
        for (size_t i = 0; i < g_waiting.size(); i++)
        {
            if (g_waiting[i].Id != *id)
            {
                continue;
            }
            if (i == 0 && g_showing)
            {
                g_gone = true;
                Close();
            }
            else
            {
                g_waiting.erase(g_waiting.begin() + i);
            }
            break;
        }
        delete id;
        return 0;
    }
    case WM_ANSWERED:
        Close();
        return 0;
    case WM_VISIBLE:
        g_visible = w != 0;
        if (g_visible)
        {
            PostMessageW(window, WM_FIT, 0, 0);
        }
        else if (g_answered || g_gone)
        {
            Finish();
        }
        else if (g_showing)
        {
            ShowWindow(window, SW_HIDE);
            SetTimer(window, closedTimer, answerTime, nullptr);
        }
        return 0;
    case WM_FIT:
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        Fit();
        return 0;
    case WM_TIMER:
        if (w == closedTimer)
        {
            Finish();
        }
        return 0;
    case WM_CLOSE:
        Close();
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

void
OpenWindow()
{
    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = DialogWindowProcedure;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"InCallHostDialog";
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&windowClass);
    g_window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, windowClass.lpszClassName, L"",
                               WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, windowClass.hInstance,
                               nullptr);
    check_bool(g_window != nullptr);
    g_source = Hosting::DesktopWindowXamlSource();
    const auto native = g_source.as<IDesktopWindowXamlSourceNative>();
    check_hresult(native->AttachToWindow(g_window));
    check_hresult(native->get_WindowHandle(&g_island));

    const com_ptr<::IUnknown> model = CreateOf(L"ActionDialogHostViewModel", IID_HostViewModel),
                              host = CreateOf(L"ActionDialogHost", IID_Host);
    com_ptr<::IUnknown> dialog, dialogModel;
    INT64 token;
    check_hresult(CallSlot(host.get(), HostSetViewModel, model.get()));
    check_hresult(model->QueryInterface(IID_ActionHandler, g_handler.put_void()));
    check_hresult(CallSlot(model.get(), HostModelGetDialog, dialog.put_void()));
    check_hresult(dialog->QueryInterface(IID_DialogViewModel, dialogModel.put_void()));
    check_hresult(CallSlot(dialogModel.get(), DialogAddVisibilityChanged,
                           static_cast<::IUnknown *>(&g_visibilityChanged), &token));
    check_hresult(host->QueryInterface(guid_of<FrameworkElement>(), put_abi(g_page)));
    g_page.LayoutUpdated(
        [](auto &&, auto &&)
        {
            if (g_visible)
            {
                PostMessageW(g_window, WM_FIT, 0, 0);
            }
        });
    //
    // The dialog lets some of what is behind it through.
    //
    const auto grid =
        XamlReader::Load(
            L"<Grid xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" Background=\"{ThemeResource ApplicationPageBackgroundThemeBrush}\"/>")
            .as<Controls::Grid>();
    if (g_looks.find(L"light") != g_looks.npos)
    {
        grid.RequestedTheme(ElementTheme::Light);
    }
    if (g_looks.find(L"dark") != g_looks.npos)
    {
        grid.RequestedTheme(ElementTheme::Dark);
    }
    grid.Children().Append(g_page);
    g_source.Content(grid);
}

bool
TakePhoneDialog(std::vector<std::wstring> &shown)
{
    ChannelRequest request = {};
    ChannelReply reply;
    request.Command = ChannelNextDialog;
    if (CallChannel(request, reply) != S_OK)
    {
        return false;
    }
    reply.Text[ARRAYSIZE(reply.Text) - 1] = reply.Text2[ARRAYSIZE(reply.Text2) - 1] = 0;
    std::vector<std::wstring> parts(1);
    for (const WCHAR *c = reply.Text2; *c; c++)
    {
        if (*c == channelSeparator)
        {
            parts.emplace_back();
        }
        else
        {
            parts.back() += *c;
        }
    }
    parts.resize((std::max)(parts.size(), static_cast<size_t>(2)));
    auto dialog = std::make_unique<PhoneDialog>();
    dialog->Id = reply.Text;
    dialog->Title = parts[0];
    dialog->Text = parts[1];
    dialog->Buttons.assign(parts.begin() + 2, parts.end());
    if (reply.A && !dialog->Buttons.empty())
    {
        dialog->CheckBox = dialog->Buttons.back();
        dialog->Buttons.pop_back();
    }
    shown.push_back(dialog->Id);
    if (PostMessageW(g_window, WM_SHOW_NEXT, 0, reinterpret_cast<LPARAM>(dialog.get())))
    {
        dialog.release();
    }
    return true;
}

/*++

Routine Description:

    Waits for the service. While a message is out, it asks every second whether it is still needed: the
    network can end the session of a code, for example.

--*/

DWORD WINAPI
Watch(void *signal)
{
    std::vector<std::wstring> shown;
    for (;;)
    {
        while (TakePhoneDialog(shown))
        {
        }
        if (WaitForSingleObject(signal, shown.empty() ? INFINITE : checkInterval) == WAIT_FAILED)
        {
            return 0;
        }
        for (size_t i = shown.size(); i-- > 0;)
        {
            ChannelRequest request = {};
            ChannelReply reply;
            request.Command = ChannelDialogState;
            wcscpy_s(request.Text, shown[i].c_str());
            if (CallChannel(request, reply) == S_OK)
            {
                continue;
            }
            auto id = std::make_unique<std::wstring>(shown[i]);
            if (PostMessageW(g_window, WM_NOT_NEEDED, 0, reinterpret_cast<LPARAM>(id.get())))
            {
                id.release();
            }
            shown.erase(shown.begin() + i);
        }
    }
}
} // namespace

IXamlMetadataProvider
ActionDialogTypes()
{
    return g_types;
}

void
LoadActionDialogs()
{
    const HMODULE module = LoadLibraryExW(
        (g_folder + L"WindowsInternal.ComposableShell.Experiences.ActionDialog.dll").c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    check_bool(module != nullptr);
    PatchImports(module);
    g_getDialogFactory =
        reinterpret_cast<GetFactoryFunction>(GetProcAddress(module, "DllGetActivationFactory"));
    check_bool(PatchController(module) && g_getDialogFactory);
    const hstring provider = L"ActionDialog_XamlTypeInfo.XamlMetaDataProvider";
    com_ptr<::IUnknown> factory;
    const hstring full = hstring(ACTIONDIALOG) + provider;
    check_hresult(g_getDialogFactory(static_cast<HSTRING>(get_abi(full)), factory.put_void()));
    g_types = factory.as<Windows::Foundation::IActivationFactory>()
                  .ActivateInstance<Object>()
                  .as<IXamlMetadataProvider>();
}

void
WatchPhoneDialogs()
{
    if (!g_window)
    {
        OpenWindow();
    }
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

void
ShowTestDialog()
{
    if (!g_window)
    {
        OpenWindow();
    }
    for (int i = 1; i <= 2; i++)
    {
        const std::wstring number = std::to_wstring(i);
        PostMessageW(g_window, WM_SHOW_NEXT, 0,
                     reinterpret_cast<LPARAM>(new PhoneDialog{
                         L"n" + number, L"Title " + number, L"The text of the message.",
                         i == 1 ? L"Do not ask again" : L"", {L"Continue", L"Cancel"}}));
    }
}

bool
TranslateForDialogs(const MSG *message)
{
    BOOL handled = FALSE;
    if (g_source)
    {
        g_source.as<IDesktopWindowXamlSourceNative2>()->PreTranslateMessage(message, &handled);
    }
    return handled != FALSE;
}
