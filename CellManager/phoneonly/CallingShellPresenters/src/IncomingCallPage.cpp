/*++

Module Name:

    IncomingCallPage.cpp

Abstract:

    The window of a ringing call, the side of the page: the properties it shows and the buttons

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <winstring.h>
#include "IncomingCallPresenterObject.h"
#include "PhoneApi.h"
#include "ResourceText.h"

using namespace Microsoft::WRL;

namespace
{
const size_t DisplayNumberLength = 64;

HRESULT GetDisplayNumber(const Text &number, Text *displayNumber)
{
    if (!displayNumber->Reserve(DisplayNumberLength))
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = GetDisplayNumberWithLeftToRightMarker(number.Get(), displayNumber->Buffer(),
                                                       displayNumber->Capacity());
    displayNumber->ReleaseBuffer();
    return hr;
}
}

HRESULT IncomingCallPresenter::GetTextOf(const Text &text, HSTRING *result)
{
    ScopedLock lock(m_lock);
    HRESULT hr = text.CopyTo(result);
    return FAILED(hr) ? hr : S_OK;
}

BOOL IncomingCallPresenter::HasText(const Text &text)
{
    ScopedLock lock(m_lock);
    return !text.IsEmpty();
}

IFACEMETHODIMP IncomingCallPresenter::GetTextReplyPicker(IPickerPage **picker)
{
    m_textReplyPicker.CopyTo(picker);
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::GetRemindMePicker(IPickerPage **picker)
{
    m_remindMePicker.CopyTo(picker);
    return S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsPreparing()
{
    ScopedLock lock(m_lock);
    return m_isPreparing;
}

IFACEMETHODIMP IncomingCallPresenter::GetCallerDisplayName(HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text name;
    if (m_wording == CallerWording::EastAsian && m_isUnknownCaller)
    {
        HRESULT hr = LoadResourceText(L"IDS_UNKNOWN_CALLER_EA", &name);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else if (!name.Assign(m_name))
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = name.CopyTo(text);
    return FAILED(hr) ? hr : S_OK;
}

//
// What stands in the line below the name. With the East Asian wording for unknown callers the name says
// "unknown", so the reason goes here.
//
HRESULT IncomingCallPresenter::GetNumberText(Text *text, BOOL *isVisible)
{
    ScopedLock lock(m_lock);
    Text number;
    if (m_wording == CallerWording::EastAsian && m_isUnknownCaller)
    {
        if (!number.Assign(m_name))
        {
            return E_OUTOFMEMORY;
        }
    }
    else if (!m_number.IsEmpty() && (m_isForwarded || !m_isUnknownCaller))
    {
        HRESULT hr = GetDisplayNumber(m_number, &number);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else if (!number.Assign(m_isForwarded && !m_hiddenCallerText.IsEmpty() ? m_hiddenCallerText : m_numberLocation))
    {
        return E_OUTOFMEMORY;
    }

    if (text != nullptr && !text->Assign(number))
    {
        return E_OUTOFMEMORY;
    }
    if (isVisible != nullptr)
    {
        *isVisible = !number.IsEmpty();
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::GetPhoneNumber(HSTRING *text)
{
    Text number;
    HRESULT hr = GetNumberText(&number, nullptr);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = number.CopyTo(text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsPhoneNumberVisible()
{
    BOOL isVisible = FALSE;
    GetNumberText(nullptr, &isVisible);
    return isVisible;
}

IFACEMETHODIMP IncomingCallPresenter::GetMethodDescription(HSTRING *text)
{
    return GetTextOf(m_numberLabel, text);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsMethodDescriptionVisible()
{
    ScopedLock lock(m_lock);
    return !m_numberLabel.IsEmpty() && m_forwardedFrom.IsEmpty();
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsNumberMethodSeparatorVisible()
{
    return IsPhoneNumberVisible() && IsMethodDescriptionVisible();
}

//
// The id of the contact as text, empty if there is none
//
IFACEMETHODIMP IncomingCallPresenter::GetPersonContact(HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text contact;
    if (m_contact.Values[0] != 0 || m_contact.Values[1] != 0 || m_contact.Values[2] != 0)
    {
        GetContactUdmId(&m_contact, &contact);
    }
    HRESULT hr = contact.CopyTo(text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsCallerImageVisible()
{
    ScopedLock lock(m_lock);
    return !m_isImageHidden && m_isVisible;
}

IFACEMETHODIMP IncomingCallPresenter::GetOperatorBrandingText(HSTRING *text)
{
    return GetTextOf(m_operatorText, text);
}

//
// The picture goes before the text
//
IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsOperatorBrandingTextVisible()
{
    ScopedLock lock(m_lock);
    return !IsOperatorBrandingImageVisible() && !m_operatorText.IsEmpty();
}

IFACEMETHODIMP IncomingCallPresenter::GetOperatorBrandingImage(HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text uri;
    HRESULT hr = GetImageUri(&m_operatorImage, &uri);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = uri.CopyTo(text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsOperatorBrandingImageVisible()
{
    return HasText(m_operatorImage);
}

//
// Without a number *text stays as it is, or is set to empty if the caller left something in it
//
IFACEMETHODIMP IncomingCallPresenter::GetForwardNumber(HSTRING *text)
{
    ScopedLock lock(m_lock);
    if (m_forwardedFrom.IsEmpty())
    {
        if (!WindowsIsStringEmpty(*text))
        {
            *text = nullptr;
        }
        return S_OK;
    }

    Text number;
    HRESULT hr = GetDisplayNumber(m_forwardedFrom, &number);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = number.CopyTo(text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsForwardIndicatorVisible()
{
    ScopedLock lock(m_lock);
    return m_isForwarded;
}

IFACEMETHODIMP IncomingCallPresenter::GetAlertMessage(HSTRING *text)
{
    return GetTextOf(m_alertMessage, text);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsAlertMessageVisible()
{
    return HasText(m_alertMessage);
}

IFACEMETHODIMP IncomingCallPresenter::GetCallDetails(HSTRING *text)
{
    return GetTextOf(m_callDetails, text);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsCallDetailsVisible()
{
    return HasText(m_callDetails);
}

IFACEMETHODIMP IncomingCallPresenter::GetCallerLocation(HSTRING *text)
{
    return GetTextOf(m_callerLocation, text);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsCallerLocationVisible()
{
    return HasText(m_callerLocation);
}

IFACEMETHODIMP IncomingCallPresenter::GetCallerCategoryDescription(HSTRING *text)
{
    return GetTextOf(m_categoryDescription, text);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsCallerCategoryDescriptionVisible()
{
    return HasText(m_categoryDescription);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsVideoCallCameraInUseVisible()
{
    ScopedLock lock(m_lock);
    return m_isCameraInUse;
}

IFACEMETHODIMP IncomingCallPresenter::GetReminderText(HSTRING *text)
{
    return GetTextOf(m_reminderText, text);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsReminderPanelVisible()
{
    ScopedLock lock(m_lock);
    return m_isUnlocked && !m_reminderText.IsEmpty();
}

IFACEMETHODIMP IncomingCallPresenter::GetAnswerButtonText(HSTRING *text)
{
    PCWSTR name;
    if (IsAnswerWithRealTimeTextVisible())
    {
        name = L"IDS_ANSWER_REAL_TIME_TEXT_CALL_AUDIO";
    }
    else if (IsAnswerWithVideoButtonVisible())
    {
        name = L"IDS_ANSWER_VIDEO_CALL_AUDIO_ONLY";
    }
    else
    {
        name = L"IDS_ACCEPT";
    }
    HRESULT hr = LoadResourceText(name, text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::GetSmallAnswerButtonText(HSTRING *text)
{
    HRESULT hr = LoadResourceText(L"IDS_VOICE_ANSWER", text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsAnswerButtonEnabled()
{
    return m_canAnswer;
}

//
// 0: off. 1 and 2 both show the real-time text button, 1 the small voice button as well.
//
DWORD IncomingCallPresenter::GetRealTimeTextSetting()
{
    ScopedLock lock(m_lock);
    DWORD setting = 0;
    m_settings->RTTCallFeature.Get(&setting);
    return setting;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsAnswerWithRealTimeTextVisible()
{
    ScopedLock lock(m_lock);
    return m_isRealTimeTextCall || GetRealTimeTextSetting() != 0;
}

//
// The button for an answer by voice beside the big one
//
IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsSmallAnswerButtonVisible()
{
    ScopedLock lock(m_lock);
    return IsAnswerWithVideoButtonVisible() ||
           (!IsRealTimeTextCall() && GetRealTimeTextSetting() == 1);
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsDropAndAnswerButtonVisible()
{
    ScopedLock lock(m_lock);

    //
    // No room for it beside three other buttons
    //
    if (IsAnswerWithVideoButtonVisible() && IsAnswerButtonEnabled() && IsAnswerWithRealTimeTextVisible())
    {
        return FALSE;
    }
    return m_canDropAndAnswer != FALSE;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsRemindMeButtonVisible()
{
    ScopedLock lock(m_lock);
    return !IsDropAndAnswerButtonVisible() && !m_number.IsEmpty() && !m_isBlocked;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsAnswerWithVideoButtonVisible()
{
    ScopedLock lock(m_lock);
    return m_canAnswerWithVideo;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsTextReplyButtonVisible()
{
    ScopedLock lock(m_lock);
    return !m_isBlocked && m_canReplyWithText;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsVideoCall()
{
    ScopedLock lock(m_lock);
    return m_isVideoCall;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsRealTimeTextCall()
{
    ScopedLock lock(m_lock);
    return m_isRealTimeTextCall;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsLocked()
{
    ScopedLock lock(m_lock);
    return m_lockState != NotLocked;
}

IFACEMETHODIMP IncomingCallPresenter::SetUnlocked(BOOL unlocked)
{
    ScopedLock lock(m_lock);
    BOOL wasBarEnabled = IsButtonBarEnabled();
    BOOL wasReminderVisible = IsReminderPanelVisible();
    m_isUnlocked = unlocked;
    bool isBarChanged = wasBarEnabled != IsButtonBarEnabled();
    bool isReminderChanged = wasReminderVisible != IsReminderPanelVisible();

    //
    // Incoming call: unlock complete
    //
    if (isBarChanged)
    {
        NotifyPage(IncomingCallProperty::ButtonBarEnabled);
    }
    if (m_isUnlocked && IsButtonBarEnabled())
    {
        SetVideoCallActive(m_videoCall.Get(), TRUE);
    }
    if (isReminderChanged)
    {
        NotifyPage(IncomingCallProperty::ReminderPanelVisible);
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsButtonBarEnabled()
{
    ScopedLock lock(m_lock);
    return !IsLocked() || m_isUnlocked;
}

IFACEMETHODIMP IncomingCallPresenter::RaisePageRequest()
{
    ScopedLock lock(m_lock);
    NotifyPage(IncomingCallProperty::PageRequest);
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::PerformAction(IncomingCallAction action, DWORD kind)
{
    if (!IsShown())
    {
        return E_FAIL;
    }

    //
    // The picture of the other side is only needed if the call is answered with video. 3 is that action.
    //
    if (IsVideoCall() && action != IncomingCallAction::AnswerWithRealTimeText)
    {
        SetVideoCallActive(m_videoCall.Get(), FALSE);
    }
    HRESULT hr = NotifyAction(action, kind);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::AddEvents(IIncomingCallPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Add(events);
}

IFACEMETHODIMP IncomingCallPresenter::RemoveEvents(IIncomingCallPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Remove(events);
}

IFACEMETHODIMP IncomingCallPresenter::Shutdown()
{
    ScopedLock lock(m_lock);
    m_dispatcher->Shutdown();
    if (m_videoCall != nullptr)
    {
        ShutdownVideoCallPresenter(m_videoCall.Get());
        m_videoCall.Reset();
    }
    StopTimer();
    m_settings.reset();
    m_isShutDown = TRUE;
    return S_OK;
}
