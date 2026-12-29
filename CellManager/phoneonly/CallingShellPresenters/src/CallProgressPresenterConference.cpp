/*++

Module Name:

    CallProgressPresenterConference.cpp

Abstract:

    The window of a call in progress: the lists for the members of a conference, and the page of a contact

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <shlwapi.h>
#include "CallProgressPresenterObject.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD MaxEscapedNumberLength = 2084;

//
// The id of a contact as the people app wants it
//
void FormatAggregateId(const PhoneContactId &contact, WCHAR (&text)[2 * sizeof(PhoneContactId) + 1])
{
    static const WCHAR digits[] = L"0123456789ABCDEF";
    const BYTE *bytes = reinterpret_cast<const BYTE *>(&contact);
    for (size_t i = 0; i < sizeof(contact); i++)
    {
        text[2 * i] = digits[bytes[i] >> 4];
        text[2 * i + 1] = digits[bytes[i] & 0xf];
    }
    text[2 * sizeof(contact)] = L'\0';
}
}

IFACEMETHODIMP CallProgressPresenter::GetListPickerPage(IPickerPage **page)
{
    HRESULT hr = m_picker->QueryInterface(IID_PPV_ARGS(page));
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::GetListModelPage(IListModelPage **page)
{
    *page = ::GetListModelPage(m_listModel.Get());
    (*page)->AddRef();
    return S_OK;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRosterButtonVisible()
{
    ScopedLock lock(m_lock);
    return m_call->IsConference();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRosterButtonEnabled()
{
    return IsRosterButtonVisible();
}

IFACEMETHODIMP CallProgressPresenter::ChoosePrivate()
{
    return ShowPicker(PickerUse::Private);
}

IFACEMETHODIMP CallProgressPresenter::ChooseDropFromConference()
{
    return ShowPicker(PickerUse::DropFromConference);
}

IFACEMETHODIMP CallProgressPresenter::ShowRoster()
{
    ScopedLock lock(m_lock);
    Expect(m_call->IsConference());
    return ShowListModel();
}

HRESULT CallProgressPresenter::ShowPicker(PickerUse use)
{
    ScopedLock lock(m_lock);
    Expect(m_call->IsConference());
    Expect(m_pickerUse == PickerUse::Nothing);
    Expect(!m_picker->IsShown());

    TextList names;
    HRESULT hr = m_call->GetParticipants(&names, &m_pickerCalls, nullptr);
    if (FAILED(hr))
    {
        return hr;
    }
    m_pickerUse = use;
    hr = m_picker->Show(&names);
    if (FAILED(hr))
    {
        HidePicker();
        return hr;
    }
    return S_OK;
}

//
// The members changed while the list is on the screen
//
HRESULT CallProgressPresenter::RefreshPicker(PickerUse use)
{
    ScopedLock lock(m_lock);
    if (!m_call->IsConference())
    {
        HidePicker();
        return S_OK;
    }

    m_pickerUse = use;
    TextList names;
    HRESULT hr = m_call->GetParticipants(&names, &m_pickerCalls, nullptr);
    if (SUCCEEDED(hr))
    {
        hr = m_picker->Show(&names);
    }
    if (FAILED(hr))
    {
        HidePicker();
        return hr;
    }
    return S_OK;
}

HRESULT CallProgressPresenter::HidePicker()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_picker->Hide();
    m_pickerUse = PickerUse::Nothing;
    m_pickerCalls.Clear();
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::ShowListModel()
{
    Expect(!m_listModel->IsShown());

    TextList names;
    NumberList remotelyHeld;
    HRESULT hr = m_call->GetParticipants(&names, &m_rosterCalls, &remotelyHeld);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_listModel->Show(&names, remotelyHeld.begin(), remotelyHeld.Count());
    if (FAILED(hr))
    {
        HideListModel();
        return hr;
    }
    return S_OK;
}

HRESULT CallProgressPresenter::RefreshListModel()
{
    ScopedLock lock(m_lock);
    if (!m_call->IsConference())
    {
        HideListModel();
        return S_OK;
    }

    TextList names;
    NumberList remotelyHeld;
    HRESULT hr = m_call->GetParticipants(&names, &m_rosterCalls, &remotelyHeld);
    if (SUCCEEDED(hr))
    {
        hr = m_listModel->Show(&names, remotelyHeld.begin(), remotelyHeld.Count());
    }
    if (FAILED(hr))
    {
        HideListModel();
        return hr;
    }
    return S_OK;
}

HRESULT CallProgressPresenter::HideListModel()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_listModel->Hide();
    m_rosterCalls.Clear();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::OnSelected(UINT index)
{
    ScopedLock lock(m_lock);
    HRESULT hr = S_OK;
    switch (m_pickerUse)
    {
    case PickerUse::ContactInformation:
        hr = ShowMember(index);
        break;
    case PickerUse::Private:
        hr = TalkPrivately(index);
        break;
    case PickerUse::DropFromConference:
        hr = DropMember(index);
        break;
    default:
        Expect(false);
        hr = E_INVALIDARG;
        break;
    }
    HidePicker();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::OnVisibilityChanged()
{
    ScopedLock lock(m_lock);
    HRESULT hr = WriteProgressState();
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::TalkPrivately(UINT index)
{
    ScopedLock lock(m_lock);
    PhoneCallId call = m_pickerCalls[index];
    HRESULT hr = PhonePrivate(&call);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::DropMember(UINT index)
{
    ScopedLock lock(m_lock);
    Expect(m_call->IsConference());
    PhoneCallId call = m_pickerCalls[index];
    Expect(call != m_call->GetConferenceId());
    HRESULT hr = PhoneEnd(&call);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::ShowMember(UINT index)
{
    ScopedLock lock(m_lock);
    PhoneCallId call = m_pickerCalls[index];
    PhoneCallInfo info;
    HRESULT hr = PhoneGetCallInfo(&call, &info);
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<ICallInfoItem> item;
    hr = CreateCallInfoItem(&item);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = item->Update(&info);
    if (FAILED(hr))
    {
        return hr;
    }
    Text number;
    hr = item->GetNumber(&number);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!number.IsEmpty() && !item->IsEmergencyCall())
    {
        hr = ShowContact(info.Contact, info.Number, info.Line);
    }
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::OnRosterSelected(UINT index)
{
    ScopedLock lock(m_lock);
    Expect(m_call->IsConference());
    PhoneCallId call = m_rosterCalls[index];
    Expect(call != m_call->GetConferenceId());
    HRESULT hr = PhoneEnd(&call);
    HideListModel();
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::OnRosterVisibilityChanged()
{
    ScopedLock lock(m_lock);
    HRESULT hr = WriteProgressState();
    return FAILED(hr) ? hr : S_OK;
}

//
// Opens the people app for the contact, or for the number if it is not of a contact
//
HRESULT CallProgressPresenter::ShowContact(const PhoneContactId &contact, PCWSTR number, const GUID &line)
{
    ScopedLock lock(m_lock);
    PWSTR lineText = nullptr;
    HRESULT hr = PhoneLineIdToUrlEscapedString(&line, &lineText);
    if (FAILED(hr))
    {
        LocalFree(lineText);
        return hr;
    }

    Text uri;
    bool hasTarget = true;
    if (contact.Values[0] == 0 && contact.Values[1] == 0 && contact.Values[2] == 0)
    {
        Text escaped;
        hr = escaped.Reserve(MaxEscapedNumberLength) ? S_OK : E_OUTOFMEMORY;
        if (SUCCEEDED(hr))
        {
            DWORD length = static_cast<DWORD>(escaped.Capacity());
            hr = UrlEscapeW(number, escaped.Buffer(), &length, URL_ESCAPE_SEGMENT_ONLY);
            escaped.ReleaseBuffer();
            hasTarget = length != 0;
        }
        if (SUCCEEDED(hr) && hasTarget)
        {
            hr = uri.Format(L"%s?%s=%s&%s=%s", L"ms-people:viewcontact", L"PhoneLineId", lineText, L"PhoneNumber",
                            escaped.Get());
        }
    }
    else
    {
        WCHAR id[2 * sizeof(PhoneContactId) + 1];
        FormatAggregateId(contact, id);
        hr = uri.Format(L"%s?%s=%s&%s=%s", L"ms-people:viewcontact", L"PhoneLineId", lineText, L"AggregateId", id);
    }
    LocalFree(lineText);
    if (FAILED(hr) || !hasTarget)
    {
        return FAILED(hr) ? hr : S_OK;
    }

    LaunchUri(uri.Get());
    hr = Hide();
    return FAILED(hr) ? hr : S_OK;
}
