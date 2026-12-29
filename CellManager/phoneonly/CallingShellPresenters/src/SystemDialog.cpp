/*++

Module Name:

    SystemDialog.cpp

Abstract:

    Dialogs of the call window as notifications of the system: showing, waiting for the answer, closing. The
    notification itself is made in SystemDialogXml.cpp.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <objbase.h>
#include <roapi.h>
#include <new>
#include "SystemDialogObject.h"

using namespace ABI::Windows::UI::Notifications;
using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;

//
// PhoneOm.dll. The caller owns what it gets.
//
extern "C" HRESULT STDAPICALLTYPE RetrieveSystemNotificationCallbackPayload(PCWSTR eventName, PWSTR *arguments,
                                                                            NotificationInput **inputs, UINT *count);

namespace
{
const WCHAR ApplicationId[] = L"Windows.SystemToast.Calling.SystemAlertNotification";

const DWORD MaxKind = 1;
const size_t MaxButtons = 2;

//
// DialogResult::Reason
//
const DWORD ReasonButton = 0;
const DWORD ReasonHyperlink = 6;

HRESULT GetLastErrorResult()
{
    return HRESULT_FROM_WIN32(GetLastError());
}

//
// Numbers are copied even if there is no memory for a text
//
bool CopyInfo(const DialogInfo &from, DialogInfo *to)
{
    bool isComplete =
        to->Title.Assign(from.Title) && to->Body.Assign(from.Body) && to->Text40.Assign(from.Text40) &&
        to->Text60.Assign(from.Text60) && to->List88.Assign(from.List88) && to->TextB8.Assign(from.TextB8) &&
        to->TextD8.Assign(from.TextD8) && to->Text100.Assign(from.Text100) && to->Text120.Assign(from.Text120) &&
        to->Buttons.Assign(from.Buttons) && to->Text160.Assign(from.Text160) && to->Text180.Assign(from.Text180) &&
        to->Sound.Assign(from.Sound) && to->Text200.Assign(from.Text200) && to->Text220.Assign(from.Text220) &&
        to->Text1A0.Assign(from.Text1A0) && to->Text1C0.Assign(from.Text1C0);

    to->Value80 = from.Value80;
    to->ValueA0 = from.ValueA0;
    memcpy(to->ValuesA4, from.ValuesA4, sizeof(to->ValuesA4));
    to->ValueF8 = from.ValueF8;
    to->ValueFC = from.ValueFC;
    to->Value140 = from.Value140;
    to->Value144 = from.Value144;
    to->Timeout = from.Timeout;
    to->Value244 = from.Value244;
    to->Value248 = from.Value248;
    to->Value250 = from.Value250;
    return isComplete;
}

bool CopyResult(const DialogResult &from, DialogResult *to)
{
    to->Reason = from.Reason;
    to->Button = from.Button;
    to->Value8 = from.Value8;
    to->ValueC = from.ValueC;
    bool isComplete = to->Text10.Assign(from.Text10) && to->Text30.Assign(from.Text30);
    to->Value50 = from.Value50;
    memcpy(to->Values54, from.Values54, sizeof(to->Values54));
    return isComplete;
}

bool IsEqual(const Text &first, PCWSTR second)
{
    return wcscmp(first.Get(), second) == 0;
}
}

SystemDialog::~SystemDialog()
{
    Close();
}

HRESULT SystemDialog::RuntimeClassInitialize()
{
    m_closed.Attach(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!m_closed.IsValid())
    {
        return GetLastErrorResult();
    }
    m_cancel.Attach(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!m_cancel.IsValid())
    {
        return GetLastErrorResult();
    }
    return MakeEventName();
}

//
// As in the original the texts of the caller are escaped in place
//
HRESULT SystemDialog::Initialize(DWORD kind, const DialogInfo *info)
{
    if (kind > MaxKind || info->Buttons.Count() == 0 || info->Buttons.Count() > MaxButtons || info->Title.IsEmpty())
    {
        return E_INVALIDARG;
    }
    HRESULT hr = EscapeDialogTexts(const_cast<DialogInfo*>(info));
    if (FAILED(hr))
    {
        return hr;
    }
    if (!CopyInfo(*info, &m_info))
    {
        return E_OUTOFMEMORY;
    }
    m_kind = kind;

    if (FAILED(hr = RoGetActivationFactory(
                   HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotificationManager).Get(),
                   IID_PPV_ARGS(&m_manager))) ||
        FAILED(hr = m_manager->GetTemplateContent(ToastTemplateType_ToastText02, &m_xml)))
    {
        return hr;
    }
    return BuildXml();
}

HRESULT SystemDialog::Show()
{
    return m_isClosed ? S_OK : StartThread();
}

HRESULT SystemDialog::ShowAndWait(DialogResult *result)
{
    HRESULT hr = Show();
    return FAILED(hr) ? hr : WaitForResult(result);
}

//
// The event still belongs to the dialog
//
HRESULT SystemDialog::GetClosedEvent(HANDLE *event)
{
    *event = m_closed.Get();
    return S_OK;
}

HRESULT SystemDialog::GetResult(DialogResult *result)
{
    SRWLock::SyncLockExclusive lock = m_resultLock.LockExclusive();
    return CopyResult(m_result, result) ? S_OK : E_OUTOFMEMORY;
}

//
// Waits for the thread, unless the thread itself lets the dialog go. The result is set back without
// the lock, as in the original.
//
HRESULT SystemDialog::Close()
{
    if (m_isClosed)
    {
        return E_UNEXPECTED;
    }
    m_isClosed = true;
    if (!SetEvent(m_cancel.Get()))
    {
        return GetLastErrorResult();
    }

    if (m_notifier != nullptr)
    {
        HRESULT hr = m_notifier->Hide(m_toast.Get());
        if (FAILED(hr))
        {
            return hr;
        }
        Event callback(OpenEventW(EVENT_MODIFY_STATE, FALSE, m_eventName.Get()));
        if (callback.IsValid())
        {
            SetEvent(callback.Get());
        }
    }

    DialogResult empty;
    CopyResult(empty, &m_result);

    if (m_threadId != GetCurrentThreadId() && m_thread.IsValid() &&
        WaitForSingleObject(m_thread.Get(), INFINITE) != WAIT_OBJECT_0)
    {
        return GetLastErrorResult();
    }
    return S_OK;
}

//
// The thread has a reference to the dialog
//
HRESULT SystemDialog::StartThread()
{
    AddRef();
    m_thread.Attach(CreateThread(nullptr, 0, ThreadStart, this, 0, nullptr));
    if (!m_thread.IsValid())
    {
        Release();
        return GetLastErrorResult();
    }
    return S_OK;
}

DWORD WINAPI SystemDialog::ThreadStart(void *parameter)
{
    ComPtr<SystemDialog> dialog;
    dialog.Attach(static_cast<SystemDialog*>(parameter));
    dialog->m_threadId = GetCurrentThreadId();
    HRESULT hr = dialog->RunThread();
    SetEvent(dialog->m_closed.Get());
    return static_cast<DWORD>(hr);
}

//
// The cancel event resets itself, so a cancel seen here is not seen again
//
HRESULT SystemDialog::RunThread()
{
    if (WaitForSingleObject(m_cancel.Get(), 0) == WAIT_OBJECT_0)
    {
        return E_ABORT;
    }
    HRESULT hr;
    if (FAILED(hr = ShowToast()) || FAILED(hr = WaitForCallback()))
    {
        return hr;
    }
    if (WaitForSingleObject(m_cancel.Get(), 0) == WAIT_OBJECT_0)
    {
        return E_ABORT;
    }
    if (FAILED(hr = ReadResult()))
    {
        return hr;
    }
    m_notifier.Reset();
    return S_OK;
}

HRESULT SystemDialog::ShowToast()
{
    ComPtr<IToastNotificationFactory> factory;
    HRESULT hr;
    if (FAILED(hr = RoGetActivationFactory(
                   HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotification).Get(),
                   IID_PPV_ARGS(&factory))) ||
        FAILED(hr = factory->CreateToastNotification(m_xml.Get(), m_toast.GetAddressOf())) ||
        FAILED(hr = m_manager->CreateToastNotifierWithId(HStringReference(ApplicationId).Get(),
                                                         m_notifier.GetAddressOf())))
    {
        return hr;
    }
    if (m_isClosed)
    {
        return E_ABORT;
    }
    hr = m_notifier->Show(m_toast.Get());
    return FAILED(hr) ? hr : S_OK;
}

//
// The name of the event is in the arguments of the buttons. Whoever handles them sets it.
//
HRESULT SystemDialog::WaitForCallback()
{
    Event callback(CreateEventW(nullptr, FALSE, FALSE, m_eventName.Get()));
    if (!callback.IsValid())
    {
        return GetLastErrorResult();
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
    }
    return WaitForSingleObject(callback.Get(), INFINITE) == WAIT_OBJECT_0 ? S_OK : GetLastErrorResult();
}

HRESULT SystemDialog::WaitForResult(DialogResult *result)
{
    if (WaitForSingleObject(m_closed.Get(), INFINITE) != WAIT_OBJECT_0)
    {
        return GetLastErrorResult();
    }
    return CopyResult(m_result, result) ? S_OK : E_OUTOFMEMORY;
}

HRESULT SystemDialog::ReadResult()
{
    HRESULT hr;
    if (FAILED(hr = ReadPayload()) || FAILED(hr = EvaluatePayload()))
    {
        return hr;
    }
    return S_OK;
}

HRESULT SystemDialog::MakeEventName()
{
    GUID id;
    HRESULT hr = CoCreateGuid(&id);
    if (FAILED(hr))
    {
        return hr;
    }
    PWSTR text = nullptr;
    hr = StringFromCLSID(id, &text);
    if (SUCCEEDED(hr))
    {
        hr = m_eventName.Append(L"Global\\SystemDialogActivate_") && m_eventName.Append(text) ? S_OK : E_OUTOFMEMORY;
    }
    CoTaskMemFree(text);
    return hr;
}

//
// As in the original the memory from PhoneOm is not freed. If an input comes twice the first one counts.
//
HRESULT SystemDialog::ReadPayload()
{
    PWSTR arguments = nullptr;
    NotificationInput *inputs = nullptr;
    UINT count = 0;
    HRESULT hr = RetrieveSystemNotificationCallbackPayload(m_eventName.Get(), &arguments, &inputs, &count);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!m_payload.Arguments.Assign(arguments))
    {
        return E_OUTOFMEMORY;
    }
    m_payload.Inputs.clear();
    try
    {
        for (UINT index = 0; index < count; index++)
        {
            const NotificationInput &input = inputs[index];
            m_payload.Inputs.emplace(input.Name != nullptr ? input.Name : L"",
                                     input.Value != nullptr ? input.Value : L"");
        }
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

HRESULT SystemDialog::EvaluatePayload()
{
    DWORD index = 0;
    for (const TextList::Node *button = m_info.Buttons.First(); button != nullptr; button = button->Next, index++)
    {
        if (IsEqual(m_payload.Arguments, button->Value.Get()))
        {
            m_result.Reason = ReasonButton;
            m_result.Button = index;
            break;
        }
    }
    if (m_result.Button == MAXDWORD && IsEqual(m_payload.Arguments, L"HyperlinkButton"))
    {
        m_result.Reason = ReasonHyperlink;
    }

    //
    // The second text box is not looked at if there is a first one
    //
    for (const auto &input : m_payload.Inputs)
    {
        PCWSTR name = input.first.c_str();
        PCWSTR answer = input.second.c_str();
        if (!m_info.Text60.IsEmpty() && IsEqual(m_info.Text60, name))
        {
            m_result.Value8 = wcscmp(answer, L"Checked") == 0;
        }
        else if (HasTextBox1())
        {
            if (IsEqual(m_info.TextB8, name) && !m_result.Text10.Assign(answer))
            {
                return E_OUTOFMEMORY;
            }
        }
        else if (HasTextBox2())
        {
            if (IsEqual(m_info.Text100, name) && !m_result.Text30.Assign(answer))
            {
                return E_OUTOFMEMORY;
            }
        }
    }
    return S_OK;
}

HRESULT CreateSystemDialog(ISystemDialog **dialog)
{
    *dialog = nullptr;
    ComPtr<SystemDialog> made;
    HRESULT hr = MakeAndInitialize<SystemDialog>(&made);
    if (FAILED(hr))
    {
        return hr;
    }
    *dialog = made.Detach();
    return S_OK;
}
