/*++

Module Name:

    IncomingCallChanges.cpp

Abstract:

    Finds out which properties of the page are different and tells the listeners

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <winstring.h>
#include "IncomingCallPresenterObject.h"
#include "PresenterSupport.h"

namespace
{
HRESULT CopyText(HSTRING text, Text *copy)
{
    return copy->Assign(WindowsGetStringRawBuffer(text, nullptr)) ? S_OK : E_OUTOFMEMORY;
}
}

//
// As in the original the strings are never freed
//
HRESULT IncomingCallPresenter::TakeSnapshot(IncomingCallSnapshot *snapshot)
{
    HRESULT hr;
    HSTRING text = nullptr;

    snapshot->Visible = IsVisible();
    snapshot->Preparing = IsPreparing();
    if (FAILED(hr = GetCallerDisplayName(&text)) || FAILED(hr = CopyText(text, &snapshot->CallerDisplayName)))
    {
        return hr;
    }
    if (FAILED(hr = GetPhoneNumber(&text)) || FAILED(hr = CopyText(text, &snapshot->PhoneNumber)))
    {
        return hr;
    }
    snapshot->PhoneNumberVisible = IsPhoneNumberVisible();
    if (FAILED(hr = GetMethodDescription(&text)) || FAILED(hr = CopyText(text, &snapshot->MethodDescription)))
    {
        return hr;
    }
    snapshot->MethodDescriptionVisible = IsMethodDescriptionVisible();
    snapshot->NumberMethodSeparatorVisible = IsNumberMethodSeparatorVisible();
    snapshot->PersonContact = m_contact;
    snapshot->CallerImageVisible = IsCallerImageVisible();
    if (FAILED(hr = GetOperatorBrandingText(&text)) || FAILED(hr = CopyText(text, &snapshot->OperatorBrandingText)))
    {
        return hr;
    }
    snapshot->OperatorBrandingTextVisible = IsOperatorBrandingTextVisible();
    if (FAILED(hr = GetOperatorBrandingImage(&text)) || FAILED(hr = CopyText(text, &snapshot->OperatorBrandingImage)))
    {
        return hr;
    }
    snapshot->OperatorBrandingImageVisible = IsOperatorBrandingImageVisible();
    if (FAILED(hr = GetForwardNumber(&text)) || FAILED(hr = CopyText(text, &snapshot->ForwardNumber)))
    {
        return hr;
    }
    snapshot->ForwardIndicatorVisible = IsForwardIndicatorVisible();
    if (FAILED(hr = GetAlertMessage(&text)) || FAILED(hr = CopyText(text, &snapshot->AlertMessage)))
    {
        return hr;
    }
    snapshot->AlertMessageVisible = IsAlertMessageVisible();
    if (FAILED(hr = GetCallDetails(&text)) || FAILED(hr = CopyText(text, &snapshot->CallDetails)))
    {
        return hr;
    }
    snapshot->CallDetailsVisible = IsCallDetailsVisible();
    if (FAILED(hr = GetCallerLocation(&text)) || FAILED(hr = CopyText(text, &snapshot->CallerLocation)))
    {
        return hr;
    }
    snapshot->CallerLocationVisible = IsCallerLocationVisible();
    if (FAILED(hr = GetCallerCategoryDescription(&text)) ||
        FAILED(hr = CopyText(text, &snapshot->CallerCategoryDescription)))
    {
        return hr;
    }
    snapshot->CallerCategoryDescriptionVisible = IsCallerCategoryDescriptionVisible();
    if (FAILED(hr = GetReminderText(&text)) || FAILED(hr = CopyText(text, &snapshot->ReminderText)))
    {
        return hr;
    }
    snapshot->ReminderPanelVisible = IsReminderPanelVisible();
    if (FAILED(hr = GetAnswerButtonText(&text)) || FAILED(hr = CopyText(text, &snapshot->AnswerButtonText)))
    {
        return hr;
    }
    if (FAILED(hr = GetSmallAnswerButtonText(&text)) || FAILED(hr = CopyText(text, &snapshot->SmallAnswerButtonText)))
    {
        return hr;
    }
    snapshot->DropAndAnswerButtonVisible = IsDropAndAnswerButtonVisible();
    snapshot->AnswerWithVideoButtonVisible = IsAnswerWithVideoButtonVisible();
    snapshot->TextReplyButtonVisible = IsTextReplyButtonVisible();
    snapshot->RemindMeButtonVisible = IsRemindMeButtonVisible();
    snapshot->Locked = IsLocked();
    snapshot->ButtonBarEnabled = IsButtonBarEnabled();
    snapshot->AnswerButtonEnabled = IsAnswerButtonEnabled();
    snapshot->AnswerWithRealTimeTextVisible = IsAnswerWithRealTimeTextVisible();
    snapshot->VideoCall = IsVideoCall();
    return S_OK;
}

//
// If the window has just come, the page hears about every property
//
HRESULT IncomingCallPresenter::NotifyChanges(const IncomingCallSnapshot &before, const IncomingCallSnapshot &after)
{
    bool isNew = !before.Visible && after.Visible;
    const struct
    {
        IncomingCallProperty Property;
        bool IsDifferent;
    } changes[] =
    {
        {IncomingCallProperty::Visible, before.Visible != after.Visible},
        {IncomingCallProperty::Preparing, before.Preparing != after.Preparing},
        {IncomingCallProperty::CallerDisplayName, !IsEqual(before.CallerDisplayName, after.CallerDisplayName)},
        {IncomingCallProperty::PhoneNumber, !IsEqual(before.PhoneNumber, after.PhoneNumber)},
        {IncomingCallProperty::PhoneNumberVisible, before.PhoneNumberVisible != after.PhoneNumberVisible},
        {IncomingCallProperty::MethodDescription, !IsEqual(before.MethodDescription, after.MethodDescription)},
        {IncomingCallProperty::MethodDescriptionVisible,
         before.MethodDescriptionVisible != after.MethodDescriptionVisible},
        {IncomingCallProperty::NumberMethodSeparatorVisible,
         before.NumberMethodSeparatorVisible != after.NumberMethodSeparatorVisible},
        {IncomingCallProperty::PersonContact,
         memcmp(&before.PersonContact, &after.PersonContact, sizeof(PhoneContactId)) != 0},
        {IncomingCallProperty::CallerImageVisible, before.CallerImageVisible != after.CallerImageVisible},
        {IncomingCallProperty::OperatorBrandingText, !IsEqual(before.OperatorBrandingText, after.OperatorBrandingText)},
        {IncomingCallProperty::OperatorBrandingTextVisible,
         before.OperatorBrandingTextVisible != after.OperatorBrandingTextVisible},
        {IncomingCallProperty::OperatorBrandingImage,
         !IsEqual(before.OperatorBrandingImage, after.OperatorBrandingImage)},
        {IncomingCallProperty::OperatorBrandingImageVisible,
         before.OperatorBrandingImageVisible != after.OperatorBrandingImageVisible},
        {IncomingCallProperty::ForwardNumber, !IsEqual(before.ForwardNumber, after.ForwardNumber)},
        {IncomingCallProperty::ForwardIndicatorVisible,
         before.ForwardIndicatorVisible != after.ForwardIndicatorVisible},
        {IncomingCallProperty::AlertMessage, !IsEqual(before.AlertMessage, after.AlertMessage)},
        {IncomingCallProperty::AlertMessageVisible, before.AlertMessageVisible != after.AlertMessageVisible},
        {IncomingCallProperty::CallDetails, !IsEqual(before.CallDetails, after.CallDetails)},
        {IncomingCallProperty::CallDetailsVisible, before.CallDetailsVisible != after.CallDetailsVisible},
        {IncomingCallProperty::CallerLocation, !IsEqual(before.CallerLocation, after.CallerLocation)},
        {IncomingCallProperty::CallerLocationVisible, before.CallerLocationVisible != after.CallerLocationVisible},
        {IncomingCallProperty::CallerCategoryDescription,
         !IsEqual(before.CallerCategoryDescription, after.CallerCategoryDescription)},
        {IncomingCallProperty::CallerCategoryDescriptionVisible,
         before.CallerCategoryDescriptionVisible != after.CallerCategoryDescriptionVisible},
        {IncomingCallProperty::ReminderText, !IsEqual(before.ReminderText, after.ReminderText)},
        {IncomingCallProperty::ReminderPanelVisible, before.ReminderPanelVisible != after.ReminderPanelVisible},
        {IncomingCallProperty::AnswerButtonText, !IsEqual(before.AnswerButtonText, after.AnswerButtonText)},
        {IncomingCallProperty::SmallAnswerButtonText,
         !IsEqual(before.SmallAnswerButtonText, after.SmallAnswerButtonText)},
        {IncomingCallProperty::AnswerButtonEnabled, before.AnswerButtonEnabled != after.AnswerButtonEnabled},
        {IncomingCallProperty::DropAndAnswerButtonVisible,
         before.DropAndAnswerButtonVisible != after.DropAndAnswerButtonVisible},
        {IncomingCallProperty::AnswerWithVideoButtonVisible,
         before.AnswerWithVideoButtonVisible != after.AnswerWithVideoButtonVisible},
        {IncomingCallProperty::TextReplyButtonVisible, before.TextReplyButtonVisible != after.TextReplyButtonVisible},
        {IncomingCallProperty::RemindMeButtonVisible, before.RemindMeButtonVisible != after.RemindMeButtonVisible},
        {IncomingCallProperty::Locked, before.Locked != after.Locked},
        {IncomingCallProperty::ButtonBarEnabled, before.ButtonBarEnabled != after.ButtonBarEnabled},
        {IncomingCallProperty::AnswerWithRealTimeTextVisible,
         before.AnswerWithRealTimeTextVisible != after.AnswerWithRealTimeTextVisible},
        {IncomingCallProperty::VideoCall, before.VideoCall != after.VideoCall},
    };

    for (const auto &change : changes)
    {
        if (isNew || change.IsDifferent)
        {
            HRESULT hr = NotifyPage(change.Property);
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }
    return S_OK;
}

HRESULT IncomingCallPresenter::NotifyPage(IncomingCallProperty property)
{
    return SendToAll(m_lock, m_pageEvents, [property](IIncomingCallPageEvents *events)
    {
        events->OnPropertyChanged(property);
    });
}

HRESULT IncomingCallPresenter::NotifyVisibility()
{
    return SendToAll(m_lock, m_events, [this](IIncomingCallPresenterEvents *events)
    {
        events->OnVisibilityChanged(m_isVisible);
    });
}

HRESULT IncomingCallPresenter::NotifyAction(IncomingCallAction action, DWORD kind)
{
    return SendToAll(m_lock, m_events, [action, kind](IIncomingCallPresenterEvents *events)
    {
        events->OnAction(action, kind != 0);
    });
}
