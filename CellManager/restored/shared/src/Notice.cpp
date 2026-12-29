/*++

Module Name:

    Notice.cpp

Abstract:

    The notices of the phone service: SystemDialogAdapter of 23595.

    A notice is a toast of the kind "systemDialog". When a button is pressed, Windows creates the
    class that it still names for these toasts (CustomActivator of
    Windows.SystemToast.Calling.SystemAlertNotification) in the session of the user. It was in
    PhoneOm.dll and gave the answer to the phone service over a call that both have lost. Here it
    is in this module, and the answer goes through a pipe that exists while the notice is shown.

Environment:

    User mode, ARM64. Runs inside the phone service; NoticeActivator in the session of the user

--*/

#include "DialCodes.h"
#include <notificationactivationcallback.h>
#include <objbase.h>
#include <sddl.h>
#include <shellapi.h>

const CLSID CLSID_NoticeActivator = {0x442e102b, 0x6f60, 0x4baf, {0xb1, 0x51, 0xe6, 0xe4, 0xdb, 0x84, 0x17, 0x88}};

namespace
{
const WCHAR IdPrefix[] = L"Global\\SystemDialogActivate_";
const WCHAR PipePrefix[] = L"\\\\.\\pipe\\SystemDialogActivate_";
const WCHAR InputId[] = L"text";
const WCHAR CheckBoxId[] = L"checkbox";
const WCHAR CheckedId[] = L"Checked";
const WCHAR ButtonSeparator = L'$'; // between the id and the text of the button
const WCHAR LinkSeparator = L'\n';  // between that and a page of the settings
const WCHAR LinkPrefix[] = L"ms-settings:";
const size_t GuidLength = 38;
const DWORD MaximumAnswer = 4096;

//
// Everything for the service and the system. A user in a session of this PC may only write, and
// not add another end of the same name.
//
const WCHAR PipeAccess[] = L"D:P(A;;GA;;;SY)(A;;GA;;;OW)(A;;0x00100102;;;IU)";

HRESULT LastError()
{
    const DWORD error = GetLastError();
    return HRESULT_FROM_WIN32((error != ERROR_SUCCESS) ? error : ERROR_GEN_FAILURE);
}

std::wstring Escape(const std::wstring& text)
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
            if ((c >= L' ') || (c == L'\n') || (c == L'\t'))
            {
                result += c; // the others are not allowed in XML
            }
            break;
        }
    }
    return result;
}

//
// The name of the pipe for the id of a notice, empty if it is not one
//
std::wstring PipeName(const std::wstring& id)
{
    const size_t prefix = ARRAYSIZE(IdPrefix) - 1;
    GUID guid;
    if ((id.size() != prefix + GuidLength) || (id.compare(0, prefix, IdPrefix) != 0) ||
        FAILED(CLSIDFromString(id.c_str() + prefix, &guid)))
    {
        return {};
    }
    return PipePrefix + id.substr(prefix);
}

HRESULT CreatePipe(const std::wstring& id, HANDLE *pipe)
{
    SECURITY_ATTRIBUTES security = {sizeof(security)};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(PipeAccess, SDDL_REVISION_1,
                                                              &security.lpSecurityDescriptor, nullptr))
    {
        return LastError();
    }
    *pipe = CreateNamedPipeW(PipeName(id).c_str(),
                             PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                             PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 0,
                             MaximumAnswer * sizeof(WCHAR), 0, &security);
    const HRESULT hr = (*pipe != INVALID_HANDLE_VALUE) ? S_OK : LastError();
    LocalFree(security.lpSecurityDescriptor);
    return hr;
}

void OpenSettings(const std::wstring& page)
{
    if (page.compare(0, ARRAYSIZE(LinkPrefix) - 1, LinkPrefix) == 0)
    {
        SHELLEXECUTEINFOW info = {sizeof(info)};
        info.fMask = SEE_MASK_ASYNCOK | SEE_MASK_FLAG_NO_UI;
        info.lpFile = page.c_str();
        info.nShow = SW_SHOWNORMAL;
        ShellExecuteExW(&info);
    }
}

class NoticeActivator : public Object<INotificationActivationCallback>
{
public:
    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if ((object != nullptr) && (iid == __uuidof(INotificationActivationCallback)))
        {
            *object = this;
            AddRef();
            return S_OK;
        }
        return Object::QueryInterface(iid, object);
    }

    STDMETHODIMP Activate(LPCWSTR, LPCWSTR arguments, const NOTIFICATION_USER_INPUT_DATA *data, ULONG count) override
    try
    {
        PCWSTR input = L"";
        bool checked = false;
        for (ULONG i = 0; (data != nullptr) && (i < count); i++)
        {
            if ((data[i].Key != nullptr) && (data[i].Value != nullptr) && (wcscmp(data[i].Key, InputId) == 0))
            {
                input = data[i].Value;
            }
            if ((data[i].Key != nullptr) && (data[i].Value != nullptr) && (wcscmp(data[i].Key, CheckBoxId) == 0))
            {
                checked = (wcscmp(data[i].Value, CheckedId) == 0);
            }
        }
        if (arguments == nullptr)
        {
            return E_INVALIDARG;
        }

        //
        // The service cannot open the settings. This is in the session of the user.
        //
        const std::wstring answer(arguments);
        const size_t link = answer.find(LinkSeparator);
        const HRESULT hr = SendNoticeAnswer(answer.substr(0, link).c_str(), input, checked);
        if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
        {
            const size_t end = answer.find(ButtonSeparator);
            return ForwardNoticeAnswer(answer.substr(0, end), answer.substr(end + 1), data, count);
        }
        if (SUCCEEDED(hr) && (link != std::wstring::npos))
        {
            OpenSettings(answer.substr(link + 1));
        }
        return hr;
    }
    catch (const std::exception&)
    {
        return E_OUTOFMEMORY;
    }
};
}

HRESULT CreateNoticeActivator(REFIID iid, void **object)
{
    NoticeActivator *activator = new (std::nothrow) NoticeActivator;
    if (activator == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    const HRESULT hr = activator->QueryInterface(iid, object);
    activator->Release();
    return hr;
}

std::wstring NoticeXml(const NoticeText& text, const std::wstring& id)
{
    std::wstring xml = L"<toast scenario=\"systemDialog\"><visual><binding template=\"ToastText02\"><text id=\"1\">" +
                       Escape(text.Title) + L"</text><text id=\"2\">" + Escape(text.Text) +
                       L"</text></binding></visual><actions>";
    if (text.Input)
    {
        xml += std::wstring(L"<input id=\"") + InputId + L"\" type=\"text\"/>";
    }
    if (!text.CheckBox.empty())
    {
        const std::wstring content = L"\" content=\"" + Escape(text.CheckBox) + L"\"/>";
        xml += std::wstring(L"<input id=\"") + CheckBoxId +
               L"\" type=\"selection\" hint-selectionType=\"checkbox\" defaultInput=\"Unchecked\""
               L" hint-visible=\"true\"><selection id=\"Unchecked" + content + L"<selection id=\"" + CheckedId +
               content + L"</input>";
    }
    PCWSTR link = text.Link; // of the first button
    for (const std::wstring& button : text.Buttons)
    {
        if (!button.empty())
        {
            const std::wstring page = (link != nullptr) ? L"&#10;" + Escape(link) : std::wstring();
            link = nullptr;
            xml += L"<action activationType=\"Background\" arguments=\"" + Escape(id) + ButtonSeparator +
                   Escape(button) + page + L"\" content=\"" + Escape(button) + L"\"/>";
        }
    }
    return xml + L"</actions><audio src=\"" +
           ((text.Sound != nullptr) ? text.Sound : L"ms-winsoundevent:Notification.Default") +
           L"\" loop=\"false\" silent=\"false\"/></toast>";
}

//
// The message is the arguments of the button, a zero, and what was typed. If the box is checked,
// another zero and its id follow.
//
bool ReadNoticeAnswer(const NoticeText& text, const std::wstring& id, const std::wstring& message,
                      NoticeAnswer& answer)
{
    const size_t end = message.find(L'\0');
    if ((end == std::wstring::npos) || (message.compare(0, id.size() + 1, id + ButtonSeparator) != 0))
    {
        return false;
    }

    const std::wstring button = message.substr(id.size() + 1, end - id.size() - 1);
    for (int i = 0; i < static_cast<int>(ARRAYSIZE(text.Buttons)); i++)
    {
        if (!text.Buttons[i].empty() && (text.Buttons[i] == button))
        {
            answer.Button = i;
            const size_t box = message.find(L'\0', end + 1);
            answer.Input = text.Input ? message.substr(end + 1, box - end - 1) : std::wstring();
            answer.Checked = !text.CheckBox.empty() && (box != std::wstring::npos) &&
                             (message.compare(box + 1, std::wstring::npos, CheckedId) == 0);
            return true;
        }
    }
    return false;
}

bool IsNoticeId(const std::wstring& id)
{
    return !PipeName(id).empty();
}

HRESULT SendNoticeAnswer(PCWSTR arguments, PCWSTR input, bool checked)
{
    PCWSTR end = wcschr(arguments, ButtonSeparator);
    const std::wstring name = (end != nullptr) ? PipeName(std::wstring(arguments, end)) : std::wstring();
    if (name.empty())
    {
        return E_INVALIDARG;
    }

    std::wstring message(arguments);
    message += L'\0';
    message += input;
    if (checked)
    {
        message += L'\0';
        message += CheckedId;
    }
    if (message.size() > MaximumAnswer)
    {
        return E_INVALIDARG;
    }

    const HANDLE pipe = CreateFileW(name.c_str(), FILE_WRITE_DATA | SYNCHRONIZE, 0, nullptr, OPEN_EXISTING,
                                    SECURITY_SQOS_PRESENT | SECURITY_ANONYMOUS, nullptr);
    if (pipe == INVALID_HANDLE_VALUE)
    {
        return LastError();
    }
    DWORD written;
    const HRESULT hr =
        WriteFile(pipe, message.data(), static_cast<DWORD>(message.size() * sizeof(WCHAR)), &written, nullptr)
            ? S_OK
            : LastError();
    CloseHandle(pipe);
    return hr;
}

Notice::Notice(const NoticeText& text) : m_text(text), m_dismissed(CreateEventW(nullptr, TRUE, FALSE, nullptr))
{
}

Notice::~Notice()
{
    if (m_dismissed != nullptr)
    {
        CloseHandle(m_dismissed);
    }
}

void Notice::Dismiss()
{
    SetEvent(m_dismissed);
}

HRESULT Notice::WaitForAnswer(HANDLE pipe, const std::wstring& id, NoticeAnswer& answer)
{
    const HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (done == nullptr)
    {
        return LastError();
    }

    std::vector<WCHAR> buffer(MaximumAnswer);
    HRESULT hr = S_FALSE;
    while (hr == S_FALSE)
    {
        DWORD size = 0;
        for (int step = 0; (hr == S_FALSE) && (step < 2); step++)
        {
            OVERLAPPED overlapped = {};
            overlapped.hEvent = done;
            const BOOL finished =
                (step == 0) ? ConnectNamedPipe(pipe, &overlapped)
                            : ReadFile(pipe, buffer.data(), MaximumAnswer * sizeof(WCHAR), nullptr, &overlapped);
            const DWORD error = finished ? ERROR_SUCCESS : GetLastError();
            if (error == ERROR_IO_PENDING)
            {
                const HANDLE events[] = {m_dismissed, done};
                if (WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, INFINITE) != WAIT_OBJECT_0 + 1)
                {
                    CancelIoEx(pipe, &overlapped);
                    hr = E_ABORT;
                }
            }
            else if ((error != ERROR_SUCCESS) && (error != ERROR_PIPE_CONNECTED))
            {
                if (step == 0)
                {
                    hr = HRESULT_FROM_WIN32(error);
                }
                break; // that end has gone again
            }
            if ((error != ERROR_PIPE_CONNECTED) && !GetOverlappedResult(pipe, &overlapped, &size, TRUE))
            {
                size = 0;
                break;
            }
        }
        if ((hr == S_FALSE) &&
            ReadNoticeAnswer(m_text, id, std::wstring(buffer.data(), size / sizeof(WCHAR)), answer))
        {
            hr = S_OK;
        }
        DisconnectNamedPipe(pipe);
    }
    CloseHandle(done);
    return hr;
}

HRESULT Notice::ShowAndWait(NoticeAnswer& answer)
{
    if (m_dismissed == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    if (WaitForSingleObject(m_dismissed, 0) == WAIT_OBJECT_0)
    {
        return E_ABORT;
    }

    GUID guid;
    WCHAR name[GuidLength + 1];
    HRESULT hr = CoCreateGuid(&guid);
    if (FAILED(hr))
    {
        return hr;
    }
    StringFromGUID2(guid, name, ARRAYSIZE(name));
    const std::wstring id = std::wstring(IdPrefix) + name;

    HANDLE pipe;
    hr = CreatePipe(id, &pipe);
    if (FAILED(hr))
    {
        return hr;
    }

    std::unique_ptr<NoticeToast> toast;
    hr = ShowNoticeToast(NoticeXml(m_text, id), toast);
    if (SUCCEEDED(hr))
    {
        hr = WaitForAnswer(pipe, id, answer);
    }
    CloseHandle(pipe);
    return hr;
}
