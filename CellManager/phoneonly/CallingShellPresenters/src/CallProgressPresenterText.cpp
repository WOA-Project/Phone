/*++

Module Name:

    CallProgressPresenterText.cpp

Abstract:

    The window of a call in progress: real-time text

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "CallProgressPresenterObject.h"
#include "ResourceText.h"

static const WCHAR RealTimeTextSound[] = L"ms-winsoundevent:RTT";

//
// Without a new reference
//
IFACEMETHODIMP CallProgressPresenter::GetRealTimeTextView(IRealTimeTextView **view)
{
    *view = this;
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::GetRealTimeTextStateDescription(HSTRING *text)
{
    return m_realTimeTextState.CopyTo(text);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRealTimeTextCall()
{
    ScopedLock lock(m_lock);
    return m_call->IsRealTimeTextCall();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRealTimeTextButtonSelected()
{
    ScopedLock lock(m_lock);
    return IsRealTimeTextCall();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRealTimeTextButtonVisible()
{
    ScopedLock lock(m_lock);
    DWORD isSupported = FALSE;
    m_settings->RTTCallFeature.Get(&isSupported);
    bool canUpgrade = !IsRealTimeTextCall() && isSupported && m_call->CanUpgradeToRealTimeText();
    bool canDowngrade = IsRealTimeTextCall() && m_call->CanDowngradeFromRealTimeText();
    return (canUpgrade || canDowngrade) && !m_call->IsConference();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRealTimeTextButtonEnabled()
{
    ScopedLock lock(m_lock);
    return IsRealTimeTextButtonVisible() && m_call->GetLineValue1752() != 0 && m_call->GetValue6584() != 0;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRealTimeTextChatButtonEnabled()
{
    return IsRealTimeTextCall() && IsEndCallButtonEnabled() && (IsActive() || IsHeld());
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRealTimeTextChatButtonVisible()
{
    return GetVideoPlace() == VideoPlace::RealTimeTextChat;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRealTimeTextChatCardVisible()
{
    ScopedLock lock(m_lock);
    return m_isChatCardVisible && (IsActive() || IsHeld()) && IsRealTimeTextCall();
}

IFACEMETHODIMP CallProgressPresenter::SetRealTimeTextChatCardVisible(BOOL visible)
{
    ScopedLock lock(m_lock);
    m_isChatCardVisible = visible != FALSE;
    Notify(CallProgressProperty::RealTimeTextChatCardVisible);
    Notify(CallProgressProperty::MuteButtonSelected);
    Notify(CallProgressProperty::SpeakerButtonSelected);
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ToggleRealTimeText()
{
    ScopedLock lock(m_lock);
    HRESULT hr = IsRealTimeTextCall() ? m_call->DowngradeFromRealTimeText() : m_call->UpgradeToRealTimeText();
    if (FAILED(hr))
    {
        return hr;
    }
    UpdateVideoButtons(VideoButtonAction::Refresh);
    return S_OK;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsTextPanelEnabled()
{
    return IsRealTimeTextCall() && IsEndCallButtonEnabled();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsTextPanelVisible()
{
    return IsRealTimeTextCall();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsTextInputVisible()
{
    return IsRealTimeTextCall();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsTextInputEnabled()
{
    return IsRealTimeTextCall() && IsEndCallButtonEnabled() && !IsHeld();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsTextSendVisible()
{
    return IsRealTimeTextCall();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsTextSendEnabled()
{
    return IsTextInputEnabled();
}

IFACEMETHODIMP CallProgressPresenter::GetReceivedText(HSTRING *text)
{
    return CopyCallText(&ICallInfoItem::GetReceivedText, text);
}

IFACEMETHODIMP CallProgressPresenter::GetAllRemoteText(HSTRING *text)
{
    return CopyCallText(&ICallInfoItem::GetRemoteText, text);
}

IFACEMETHODIMP CallProgressPresenter::GetAllLocalText(HSTRING *text)
{
    return CopyCallText(&ICallInfoItem::GetLocalText, text);
}

IFACEMETHODIMP CallProgressPresenter::GetLocalText(HSTRING *text)
{
    ScopedLock lock(m_lock);
    return m_localText.CopyTo(text);
}

IFACEMETHODIMP CallProgressPresenter::GetPasteLabel(HSTRING *text)
{
    ScopedLock lock(m_lock);
    return LoadResourceText(L"CONTEXT_MENU_ITEM_PASTE", text);
}

IFACEMETHODIMP CallProgressPresenter::GetCopyLabel(HSTRING *text)
{
    ScopedLock lock(m_lock);
    return LoadResourceText(L"CONTEXT_MENU_ITEM_COPY", text);
}

IFACEMETHODIMP CallProgressPresenter::GetSelectAllLabel(HSTRING *text)
{
    ScopedLock lock(m_lock);
    return LoadResourceText(L"CONTEXT_MENU_ITEM_SELECT_ALL", text);
}

IFACEMETHODIMP CallProgressPresenter::SendText(PCWSTR text, IRealTimeTextViewEvents *sender)
{
    ScopedLock lock(m_lock);
    if (!m_localText.Assign(text != nullptr ? text : L""))
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = m_call->SendRealTimeText(text);
    if (FAILED(hr))
    {
        return hr;
    }
    NotifyTextSent(sender);
    return S_OK;
}

//
// Conferences cannot have real-time text. Says so, if there is real-time text at all.
//
HRESULT CallProgressPresenter::ReadRealTimeTextState()
{
    DWORD isSupported = FALSE;
    m_settings->RTTCallFeature.Get(&isSupported);

    Text state;
    if (m_call->IsConference() && isSupported)
    {
        HRESULT hr = LoadResourceText(L"IDS_RTTCONFERENCESTATE_UNAVAILABLE", &state);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return m_realTimeTextState.Assign(state) ? S_OK : E_OUTOFMEMORY;
}

void CallProgressPresenter::ClearRealTimeTextState()
{
    ScopedLock lock(m_lock);
    m_realTimeTextState.Clear();
}

//
// When a call becomes a real-time text call or stops being one
//
HRESULT CallProgressPresenter::PlayRealTimeTextSound()
{
    if (m_call->GetKind() == m_lastKind || (m_call->GetKind() != CallKindRealTimeText && m_lastKind != CallKindRealTimeText))
    {
        return S_OK;
    }
    HRESULT hr = m_soundPlayer->PlayEvent(RealTimeTextSound);
    return FAILED(hr) ? hr : S_OK;
}

void CallProgressPresenter::RememberKind()
{
    m_lastKind = m_call->GetKind();
}
