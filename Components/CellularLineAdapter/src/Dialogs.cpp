/*++

Module Name:

    Dialogs.cpp

Abstract:

    Texts, messages and the answers to them, as the system dialog adapter of the 19564 service
    had them.

    A message of the original is a toast of the kind "systemDialog". The shell of a phone draws a
    dialog from it, desktop Windows a notification in the corner. This follows the phone:
    InCallHost.exe, in the session of the user, shows the dialog of that shell. The toast is there
    if InCallHost does not run, or if DesktopNotifications asks for it.

    The buttons of both come back through a COM class to the service, where programs can ask for the
    answer. Windows still has the registration of the toast, but not the class, so this DLL has that.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <notificationactivationcallback.h>
#include <roapi.h>
#include <shellapi.h>
#include <windows.data.xml.dom.h>
#include <windows.ui.notifications.h>
#include <wtsapi32.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include "PhoneDialogEvent.h"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;
namespace Notifications = ABI::Windows::UI::Notifications;
namespace Dom = ABI::Windows::Data::Xml::Dom;

//
// The class that Windows still names for the toasts of
// Windows.SystemToast.Calling.SystemAlertNotification
//
extern const GUID CLSID_NotificationActivator = {
    0x442e102b, 0x6f60, 0x4baf, {0xb1, 0x51, 0xe6, 0xe4, 0xdb, 0x84, 0x17, 0x88}};

namespace
{
const WCHAR notifierId[] = L"Windows.SystemToast.Calling.SystemAlertNotification";
const WCHAR idPrefix[] =
    L"Global\\SystemDialogActivate_"; // also the name of the event that is set with the answer
const WCHAR argumentSeparator = L'$';  // between the id and the text of the button
const WCHAR checkedValue[] = L"Checked", notCheckedValue[] = L"NotChecked";
const WCHAR settingsScheme[] = L"ms-settings:"; // the links a message has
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

struct Payload
{
    std::wstring Id, Arguments, Inputs;
    DWORD Count;
};

//
// Gone when it is answered or not needed any more.
//
struct Shown
{
    std::wstring Id;
    PhoneDialog Dialog;
    bool Taken; // by a program that asked for it
    ComPtr<Notifications::IToastNotifier> Notifier;
    ComPtr<Notifications::IToastNotification> Toast;
};

struct Pending
{
    std::wstring Id, Button;
    void (*Chosen)(const GUID &);
    GUID Line;
    std::wstring Checkbox;
    void (*Checked)(const GUID &);
};

SRWLOCK g_lock = SRWLOCK_INIT;
std::vector<Payload> g_payloads;
std::vector<Pending> g_pending;
std::vector<Shown> g_shown;

std::wstring
Escape(const std::wstring &text)
{
    std::wstring result;
    for (WCHAR c : text)
    {
        switch (c)
        {
        case L'&':
            result += L"&amp;";
            break;
        case L'<':
            result += L"&lt;";
            break;
        case L'>':
            result += L"&gt;";
            break;
        case L'"':
            result += L"&quot;";
            break;
        default:
            if (c >= L' ' || c == L'\n' || c == L'\t')
            {
                result += c; // others are not allowed in XML
            }
        }
    }
    return result;
}

HRESULT
ShowToast(const std::wstring &xml,
          ComPtr<Notifications::IToastNotifier> &notifier,
          ComPtr<Notifications::IToastNotification> &toast)
{
    ComPtr<IInspectable> instance;
    ComPtr<Dom::IXmlDocumentIO> io;
    ComPtr<Dom::IXmlDocument> document;
    ComPtr<Notifications::IToastNotificationManagerStatics4> manager;
    ComPtr<Notifications::IToastNotificationManagerForUser> forUser;
    ComPtr<Notifications::IToastNotificationFactory> factory;
    ComPtr<ABI::Windows::System::IUser> user;
    auto getUser = reinterpret_cast<HRESULT(STDAPICALLTYPE *)(ABI::Windows::System::IUser **)>(
        PhoneUtilFunction("GetSignedInUserForAppActivation"));
    HRESULT hr = getUser ? getUser(&user) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    if (SUCCEEDED(hr) && !user)
    {
        hr = HRESULT_FROM_WIN32(ERROR_NO_SUCH_USER);
    }
    if (SUCCEEDED(hr))
    {
        hr = RoActivateInstance(
            HStringReference(RuntimeClass_Windows_Data_Xml_Dom_XmlDocument).Get(), &instance);
    }
    if (SUCCEEDED(hr))
    {
        hr = instance.As(&io);
    }
    if (SUCCEEDED(hr))
    {
        hr = io->LoadXml(HStringReference(xml.c_str(), static_cast<UINT>(xml.size())).Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = io.As(&document);
    }
    if (SUCCEEDED(hr))
    {
        hr = RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotificationManager).Get(),
            IID_PPV_ARGS(&manager));
    }
    if (SUCCEEDED(hr))
    {
        hr = manager->GetForUser(user.Get(), &forUser);
    }
    if (SUCCEEDED(hr))
    {
        hr = forUser->CreateToastNotifierWithId(HStringReference(notifierId).Get(), &notifier);
    }
    if (SUCCEEDED(hr))
    {
        hr = RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotification).Get(),
            IID_PPV_ARGS(&factory));
    }
    if (SUCCEEDED(hr))
    {
        hr = factory->CreateToastNotification(document.Get(), &toast);
    }
    return FAILED(hr) ? hr : notifier->Show(toast.Get());
}

//
// The event of the InCallHost at the display, or in a remote session. Null without one.
//
HANDLE
OpenDialogEvent()
{
    WTS_SESSION_INFOW *sessions = nullptr;
    DWORD count = 0;
    HANDLE event = nullptr;
    if (!WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &sessions, &count))
    {
        return nullptr;
    }
    for (DWORD i = 0; !event && i < count; i++)
    {
        if (sessions[i].State == WTSActive)
        {
            const std::wstring name = PHONE_DIALOG_EVENT + std::to_wstring(sessions[i].SessionId);
            event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str());
        }
    }
    WTSFreeMemory(sessions);
    return event;
}

//
// Whether InCallHost takes the dialog.
//
bool
ShowInSession(LPCWSTR id)
{
    HANDLE event = DesktopNotifications() ? nullptr : OpenDialogEvent();
    if (!event)
    {
        return false;
    }
    SetEvent(event);
    CloseHandle(event);
    for (int i = 0; i < 50; i++)
    {
        Sleep(100);
        bool waiting = false;
        AcquireSRWLockShared(&g_lock);
        for (const Shown &s : g_shown)
        {
            waiting = waiting || (s.Id == id && !s.Taken);
        }
        ReleaseSRWLockShared(&g_lock);
        if (!waiting)
        {
            return true;
        }
    }
    return false;
}

struct ToastRequest
{
    std::wstring Id;
    PhoneDialog Dialog;
};

void CALLBACK
Show(PTP_CALLBACK_INSTANCE instance,
     void *parameter)
{
    CallbackMayRunLong(instance);
    ToastRequest *request = static_cast<ToastRequest *>(parameter);
    if (ShowInSession(request->Id.c_str()))
    {
        delete request;
        return;
    }
    HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    {
        ComPtr<Notifications::IToastNotifier> notifier;
        ComPtr<Notifications::IToastNotification> toast;
        HRESULT hr = ShowToast(DialogXml(request->Dialog, request->Id.c_str()), notifier, toast);
        bool needed = false;
        AcquireSRWLockExclusive(&g_lock);
        for (size_t i = 0; i < g_shown.size(); i++)
        {
            if (g_shown[i].Id != request->Id)
            {
                continue;
            }
            if (SUCCEEDED(hr))
            {
                g_shown[i].Notifier = notifier;
                g_shown[i].Toast = toast;
                needed = true;
            }
            else
            {
                g_shown.erase(g_shown.begin() + i); // nobody can answer it
            }
            break;
        }
        ReleaseSRWLockExclusive(&g_lock);
        if (FAILED(hr))
        {
            Log("notification: %08lx", hr);
        }
        else if (!needed)
        {
            notifier->Hide(toast.Get()); // withdrawn in the meantime
        }
    }
    if (SUCCEEDED(apartment))
    {
        RoUninitialize();
    }
    delete request;
}

struct HideRequest
{
    ComPtr<Notifications::IToastNotifier> Notifier;
    ComPtr<Notifications::IToastNotification> Toast;
};

void CALLBACK
Hide(PTP_CALLBACK_INSTANCE instance,
     void *parameter)
{
    CallbackMayRunLong(instance);
    HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    HideRequest *request = static_cast<HideRequest *>(parameter);
    request->Notifier->Hide(request->Toast.Get());
    delete request;
    if (SUCCEEDED(apartment))
    {
        RoUninitialize();
    }
}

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
    DialParameters dial = {};
    dial.Number = digits.c_str();
    dial.Media = link[media + 1] == L'1';
    dial.App = notifierId; // the service wants to know who dials
    DWORD call = 0;
    const HMODULE module = LoadLibraryExW(L"PhoneOm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto function =
        module ? reinterpret_cast<HRESULT(WINAPI *)(const DialParameters *, DWORD *)>(
                     GetProcAddress(module, "PhoneDial"))
               : nullptr;
    HRESULT hr = function ? IIDFromString(link.substr(line + 1, media - line - 1).c_str(), &dial.Line)
                          : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    if (SUCCEEDED(hr))
    {
        hr = function(&dial, &call);
    }
    if (FAILED(hr))
    {
        Log("not dialled: %08lx", hr);
    }
}

//
// Windows creates this in the session of the user (WpnUserService) when a button of the toast is
// pressed.
//
class Activator : public Object<INotificationActivationCallback>
{
  public:
    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (object && iid == __uuidof(INotificationActivationCallback))
        {
            *object = this;
            AddRef();
            return S_OK;
        }
        return Object<INotificationActivationCallback>::QueryInterface(iid, object);
    }

    STDMETHODIMP
    Activate(LPCWSTR,
             LPCWSTR arguments,
             const NOTIFICATION_USER_INPUT_DATA *data,
             ULONG count) override
    {
        //
        // The id, then the text of the button; see DialogXml.
        //
        const WCHAR *end = arguments ? wcschr(arguments, argumentSeparator) : nullptr;
        if (!end || (count && !data))
        {
            return E_INVALIDARG;
        }
        ChannelRequest request = {};
        ChannelReply reply;
        std::wstring text(arguments, end);
        text += channelSeparator;
        text += end + 1;
        for (ULONG i = 0; i < count; i++)
        {
            (text += channelSeparator) += data[i].Key ? data[i].Key : L"";
            (text += channelSeparator) += data[i].Value ? data[i].Value : L"";
        }
        if (text.size() >= ARRAYSIZE(request.Text))
        {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }
        request.Command = ChannelStoreNotification;
        wcscpy_s(request.Text, text.c_str());
        const HRESULT hr = CallChannel(request, reply);
        if (hr == S_OK)
        {
            reply.Text[ARRAYSIZE(reply.Text) - 1] = 0;
            if (!wcsncmp(reply.Text, settingsScheme, ARRAYSIZE(settingsScheme) - 1))
            {
                ShellExecuteW(nullptr, nullptr, reply.Text, nullptr, nullptr, SW_SHOWNORMAL);
            }
            else if (!wcsncmp(reply.Text, telScheme, ARRAYSIZE(telScheme) - 1))
            {
                DialLink(reply.Text);
            }
        }
        return hr;
    }
};
} // namespace

//
// Whether messages and calls are shown the way of the desktop. The original goes by the kind of
// device.
//
bool
DesktopNotifications()
{
    return ReadPhoneSetting(L"DesktopNotifications", 0) != 0;
}

bool
CallWindowRuns()
{
    HANDLE event = OpenDialogEvent();
    if (event)
    {
        CloseHandle(event);
    }
    return event != nullptr;
}

/*++

Routine Description:

    A text of the phone service with its inserts, in the language of the system. Windows no
    longer has all of them; the others are in this DLL, from build 19041 and with the same
    numbers.

--*/

std::wstring
PhoneText(UINT id,
          std::initializer_list<const WCHAR *> inserts)
{
    static const HMODULE resources = LoadLibraryExW(
        L"PhoneServiceRes.dll", nullptr,
        LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_SEARCH_SYSTEM32);
    std::wstring text;
    for (HMODULE module : {resources, g_module})
    {
        const WCHAR *found = nullptr;
        const int length = module || module == g_module
                               ? LoadStringW(module, id, reinterpret_cast<WCHAR *>(&found), 0)
                               : 0;
        if (length > 0 && text.empty())
        {
            text.assign(found, length);
        }
    }
    while (!text.empty() && !text.back())
    {
        text.pop_back();
    }
    if (text.empty())
    {
        Log("no text %u", id);
        return text;
    }
    const WCHAR *values[8] = {};
    size_t count = 0;
    for (const WCHAR *insert : inserts)
    {
        if (count < ARRAYSIZE(values))
        {
            values[count++] = insert;
        }
    }
    for (size_t i = count; i < ARRAYSIZE(values); i++)
    {
        values[i] = L"";
    }
    WCHAR buffer[1024];
    DWORD size = FormatMessageW(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ARGUMENT_ARRAY,
                                text.c_str(), 0, 0, buffer, ARRAYSIZE(buffer),
                                reinterpret_cast<va_list *>(const_cast<WCHAR **>(values)));
    return size ? std::wstring(buffer, size) : text;
}

/*++

Routine Description:

    The toast of the original, with the same parts in the same order. Desktop Windows shows the
    checkbox as a list: the empty entry, or the text of the checkbox.

--*/

std::wstring
DialogXml(const PhoneDialog &dialog,
          LPCWSTR id)
{
    std::wstring xml = L"<toast scenario=\"systemDialog\"";
    if (dialog.Emergency)
    {
        xml += L" systemDialogImportance=\"emergency\"";
    }
    xml += L"><visual><binding template=\"ToastText02\"><text id=\"1\">" + Escape(dialog.Title) +
           L"</text><text id=\"2\">" + Escape(dialog.Text) + L"</text></binding></visual><actions>";
    if (!dialog.Checkbox.empty())
    {
        const std::wstring text = Escape(dialog.Checkbox);
        xml += L"<input type=\"selection\" id=\"" + text +
               L"\" hint-selectionType=\"checkbox\" defaultInput=\"" + notCheckedValue +
               L"\" hint-visible=\"true\"><selection id=\"" + checkedValue + L"\" content=\"" + text +
               L"\"/><selection id=\"" + notCheckedValue + L"\" content=\"\"/></input>";
    }
    for (const std::wstring &button : dialog.Buttons)
    {
        const std::wstring text = Escape(button);
        xml += L"<action activationType=\"Background\" arguments=\"" + Escape(id) +
               argumentSeparator + text + L"\" content=\"" + text + L"\"/>";
    }
    return xml + L"</actions><audio src=\"ms-winsoundevent:Notification.Default\" loop=\"false\" "
                 L"silent=\"false\"/></toast>";
}

std::wstring
ShowPhoneDialog(const PhoneDialog &dialog)
{
    GUID guid;
    WCHAR text[40];
    DWORD session;
    if (FAILED(CoCreateGuid(&guid)))
    {
        return std::wstring();
    }
    StringFromGUID2(guid, text, ARRAYSIZE(text));
    const std::wstring id = std::wstring(idPrefix) + text;
    AcquireSRWLockExclusive(&g_lock);
    if (g_shown.size() >= 16)
    {
        g_shown.erase(g_shown.begin());
    }
    g_shown.push_back({id, dialog, false, nullptr, nullptr});
    if (dialog.Chosen && !dialog.Buttons.empty())
    {
        if (g_pending.size() >= 16)
        {
            g_pending.erase(g_pending.begin());
        }
        g_pending.push_back({id, dialog.Buttons[0], dialog.Chosen, dialog.Line, dialog.Checkbox,
                             dialog.Checked});
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session) || session)
    {
        return id; // only the real service shows it
    }
    ToastRequest *request = new ToastRequest{id, dialog};
    if (!TrySubmitThreadpoolCallback(Show, request, nullptr))
    {
        Log("message: %lu", GetLastError());
        delete request;
    }
    return id;
}

void
WithdrawDialog(LPCWSTR id)
{
    HideRequest hide;
    AcquireSRWLockExclusive(&g_lock);
    for (size_t i = g_shown.size(); i-- > 0;)
    {
        if (g_shown[i].Id == id)
        {
            hide = {g_shown[i].Notifier, g_shown[i].Toast};
            g_shown.erase(g_shown.begin() + i);
        }
    }
    for (size_t i = g_pending.size(); i-- > 0;)
    {
        if (g_pending[i].Id == id)
        {
            g_pending.erase(g_pending.begin() + i);
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (hide.Toast)
    {
        HideRequest *request = new HideRequest(hide);
        if (!TrySubmitThreadpoolCallback(Hide, request, nullptr))
        {
            Log("message stays: %lu", GetLastError());
            delete request;
        }
    }
}

void
WithdrawDialogs(void (*chosen)(const GUID &))
{
    std::vector<std::wstring> ids;
    AcquireSRWLockShared(&g_lock);
    for (const Shown &s : g_shown)
    {
        if (s.Dialog.Chosen == chosen)
        {
            ids.push_back(s.Id);
        }
    }
    ReleaseSRWLockShared(&g_lock);
    for (const std::wstring &id : ids)
    {
        WithdrawDialog(id.c_str());
    }
}

HRESULT
NextDialog(std::wstring &id,
           std::wstring &content,
           bool *checkbox)
{
    HRESULT hr = S_FALSE;
    AcquireSRWLockExclusive(&g_lock);
    for (Shown &s : g_shown)
    {
        if (s.Taken)
        {
            continue;
        }
        s.Taken = true;
        id = s.Id;
        content = s.Dialog.Title + channelSeparator + s.Dialog.Text;
        for (const std::wstring &button : s.Dialog.Buttons)
        {
            (content += channelSeparator) += button;
        }
        if (checkbox)
        {
            *checkbox = !s.Dialog.Checkbox.empty();
            if (*checkbox)
            {
                (content += channelSeparator) += s.Dialog.Checkbox;
            }
        }
        hr = S_OK;
        break;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return hr;
}

HRESULT
DialogState(LPCWSTR id)
{
    HRESULT hr = S_FALSE;
    AcquireSRWLockShared(&g_lock);
    for (const Shown &s : g_shown)
    {
        if (s.Id == id)
        {
            hr = S_OK;
        }
    }
    ReleaseSRWLockShared(&g_lock);
    return hr;
}

std::wstring
AskUpgrade()
{
    PhoneDialog dialog;
    dialog.Title = PhoneText(TextUpgradeTitle);
    dialog.Text = PhoneText(TextUpgrade);
    dialog.Buttons = {PhoneText(TextUpgradeContinue), PhoneText(TextUpgradeCancel)};
    return ShowPhoneDialog(dialog);
}

void
ShowPhoneMessage(LPCWSTR text,
                 LPCWSTR title)
{
    PhoneDialog dialog;
    dialog.Title = title ? title : PhoneText(TextPhoneService);
    dialog.Text = text;
    dialog.Buttons = {PhoneText(50007)}; // OK
    ShowPhoneDialog(dialog);
}

/*++

Routine Description:

    The answer to a notification. One id has one answer. Returns the address that the caller has
    to open for it, if any.

--*/

HRESULT
StoreNotification(LPCWSTR text,
                  std::wstring *link)
{
    std::vector<std::wstring> parts(1);
    for (; *text; text++)
    {
        if (*text == channelSeparator)
        {
            parts.emplace_back();
        }
        else
        {
            parts.back() += *text;
        }
    }
    if (parts.size() < 2 || parts.size() % 2 || parts[0].empty())
    {
        return E_INVALIDARG;
    }
    Payload payload = {parts[0], parts[1], L"", static_cast<DWORD>(parts.size() / 2 - 1)};
    for (size_t i = 2; i < parts.size(); i++)
    {
        (payload.Inputs += parts[i]) += channelSeparator;
    }
    Pending pending = {};
    bool known = false;
    AcquireSRWLockExclusive(&g_lock);
    for (size_t i = 0; i < g_shown.size(); i++)
    {
        if (g_shown[i].Id == payload.Id)
        {
            const PhoneDialog &dialog = g_shown[i].Dialog;
            if (link && !dialog.Buttons.empty() && dialog.Buttons[0] == payload.Arguments)
            {
                *link = dialog.Link;
                if (!dialog.Link.compare(0, 4, L"tel:"))
                {
                    WCHAR line[40];
                    StringFromGUID2(dialog.Line, line, ARRAYSIZE(line));
                    (((*link += channelSeparator) += line) += channelSeparator) +=
                        dialog.Video ? L"1" : L"0";
                }
            }
            g_shown.erase(g_shown.begin() + i);
            break;
        }
    }
    for (const Payload &p : g_payloads)
    {
        known = known || p.Id == payload.Id;
    }
    if (!known)
    {
        for (size_t i = 0; i < g_pending.size(); i++)
        {
            if (g_pending[i].Id == payload.Id)
            {
                pending = g_pending[i];
                g_pending.erase(g_pending.begin() + i);
                break;
            }
        }
        if (!pending.Chosen)
        {
            if (g_payloads.size() >= 32)
            {
                g_payloads.erase(g_payloads.begin()); // nobody asked for the oldest
            }
            g_payloads.push_back(payload);
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (known)
    {
        return E_FAIL;
    }
    if (pending.Chosen)
    {
        if (pending.Button == payload.Arguments)
        {
            for (size_t i = 2; pending.Checked && i + 1 < parts.size(); i += 2)
            {
                if (parts[i] == pending.Checkbox && parts[i + 1] == checkedValue)
                {
                    pending.Checked(pending.Line);
                }
            }
            pending.Chosen(pending.Line);
        }
        return S_OK;
    }
    if (!wcsncmp(payload.Id.c_str(), idPrefix, ARRAYSIZE(idPrefix) - 1))
    {
        HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, payload.Id.c_str());
        if (event)
        {
            SetEvent(event);
            CloseHandle(event);
        }
    }
    return S_OK;
}

HRESULT
TakeNotification(LPCWSTR id,
                 std::wstring &arguments,
                 std::wstring &inputs,
                 DWORD &count)
{
    HRESULT hr = E_FAIL;
    AcquireSRWLockExclusive(&g_lock);
    for (size_t i = 0; i < g_payloads.size(); i++)
    {
        if (g_payloads[i].Id != id)
        {
            continue;
        }
        arguments = g_payloads[i].Arguments;
        inputs = g_payloads[i].Inputs;
        count = g_payloads[i].Count;
        g_payloads.erase(g_payloads.begin() + i);
        hr = S_OK;
        break;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return hr;
}

/*++

Routine Description:

    MobileNetworkingService knows when the phone has to ask something about the network, but has
    no window. It asks here, and comes back for the answer.

--*/

HRESULT
Ask(const ChannelRequest &request,
    ChannelReply &reply)
{
    std::wstring result, inputs;
    HRESULT hr = S_OK;
    switch (request.A)
    {
    case ChannelQuestionShow:
    {
        std::vector<std::wstring> parts(1);
        for (const WCHAR *c = request.Text; *c; c++)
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
        if (parts.size() < 3 || parts.size() > 5) // up to three buttons
        {
            return E_INVALIDARG;
        }
        PhoneDialog dialog;
        dialog.Title = parts[0];
        dialog.Text = parts[1];
        dialog.Buttons.assign(parts.begin() + 2, parts.end());
        if (request.B)
        {
            dialog.Link = L"ms-settings:network-cellular";
        }
        result = ShowPhoneDialog(dialog);
        hr = result.empty() ? E_FAIL : S_OK;
        break;
    }
    case ChannelQuestionAnswer:
        hr = TakeNotification(request.Text, result, inputs, reply.B);
        if (FAILED(hr))
        {
            hr = DialogState(request.Text) == S_OK ? E_PENDING : E_FAIL;
        }
        break;
    case ChannelQuestionWithdraw:
        WithdrawDialog(request.Text);
        break;
    default:
        return E_INVALIDARG;
    }
    wcsncpy_s(reply.Text, result.c_str(), _TRUNCATE);
    return hr;
}

IUnknown *
CreateNotificationActivator()
{
    return new Activator;
}
