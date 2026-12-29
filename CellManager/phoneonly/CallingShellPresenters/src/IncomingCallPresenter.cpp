/*++

Module Name:

    IncomingCallPresenter.cpp

Abstract:

    The window of a ringing call, the side of the controller. The window comes half a second after the
    call, so that a call that ends at once does not flash up.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <new>
#include <utility>
#include "IncomingCallPresenterObject.h"
#include "PresenterSupport.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD ShowDelay = 500;

bool IsLockedState(DWORD state)
{
    return state != 2;
}
}

IncomingCallPresenter::~IncomingCallPresenter()
{
    ScopedLock lock(m_lock);
    Expect(m_events.IsEmpty());
    Expect(m_pageEvents.IsEmpty());
    Expect(m_isShutDown);
}

HRESULT IncomingCallPresenter::RuntimeClassInitialize(IPresenterDispatcher *dispatcher, IPickerPage *textReplyPicker,
                                                      IPickerPage *remindMePicker)
{
    m_dispatcher = dispatcher;
    m_textReplyPicker = textReplyPicker;
    m_remindMePicker = remindMePicker;
    HRESULT hr = CreateVideoCallPresenter(dispatcher, &m_videoCall);
    if (FAILED(hr))
    {
        return hr;
    }

    std::unique_ptr<PhoneSettings> settings(new (std::nothrow) PhoneSettings());
    if (settings == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = settings->Start();
    if (FAILED(hr))
    {
        return hr;
    }
    m_settings = std::move(settings);
    m_isShutDown = FALSE;
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::Show(const IncomingCallInfo *info, BOOL isUpdate, IVideoCallAgent *videoCallAgent)
{
    ScopedLock lock(m_lock);

    IncomingCallSnapshot before;
    IncomingCallSnapshot after;
    HRESULT hr = TakeSnapshot(&before);
    if (FAILED(hr))
    {
        return hr;
    }

    m_isVideoCall = info->IsVideoCall;
    if (m_isVideoCall && !info->IsBlocked)
    {
        m_videoCall->Show(videoCallAgent, 0, 1);
    }

    if (!m_isVisible && !IsLocked())
    {
        hr = StartTimer();
        if (FAILED(hr))
        {
            return hr;
        }
        m_isPreparing = TRUE;
    }
    else
    {
        BOOL wasVisible = m_isVisible;
        m_isVisible = TRUE;
        if (!wasVisible && IsLocked())
        {
            SetUnlocked(FALSE);
        }
        if (isUpdate)
        {
            NotifyPage(IncomingCallProperty::CallUpdated);
        }
        if (!wasVisible)
        {
            NotifyVisibility();
        }
    }

    hr = TakeInfo(info);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = TakeSnapshot(&after);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = NotifyChanges(before, after);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT IncomingCallPresenter::TakeInfo(const IncomingCallInfo *info)
{
    if (!m_name.Assign(info->Name) || !m_number.Assign(info->Number) ||
        !m_hiddenCallerText.Assign(info->HiddenCallerText))
    {
        return E_OUTOFMEMORY;
    }
    m_isUnknownCaller = info->IsUnknownCaller;
    m_isBlocked = info->IsBlocked;
    if (!m_numberLabel.Assign(info->NumberLabel))
    {
        return E_OUTOFMEMORY;
    }
    m_contact = info->Contact;
    if (!m_operatorText.Assign(info->OperatorText) || !m_operatorImage.Assign(info->OperatorImage) ||
        !m_forwardedFrom.Assign(info->ForwardedFrom))
    {
        return E_OUTOFMEMORY;
    }
    m_isForwarded = info->IsForwarded;
    if (!m_numberLocation.Assign(info->NumberLocation) || !m_callDetails.Assign(info->CallDetails) ||
        !m_callerLocation.Assign(info->CallerLocation) || !m_categoryDescription.Assign(info->CategoryDescription))
    {
        return E_OUTOFMEMORY;
    }
    m_hasReminder = info->HasReminder;
    if (!m_reminderText.Assign(info->ReminderText))
    {
        return E_OUTOFMEMORY;
    }
    m_isCameraInUse = info->IsCameraInUse;
    m_canDropAndAnswer = info->CanDropAndAnswer;
    m_canAnswerWithVideo = info->CanAnswerWithVideo;
    m_canReplyWithText = info->CanReplyWithText;
    m_canAnswer = info->CanAnswer;
    m_isRealTimeTextCall = info->IsRealTimeTextCall;
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::Hide()
{
    ScopedLock lock(m_lock);
    if (IsVideoCallVisible(m_videoCall.Get()))
    {
        m_videoCall->Hide(0);
    }
    StopTimer();

    bool isChanged = false;
    if (m_isPreparing)
    {
        m_isPreparing = FALSE;
        isChanged = true;
        NotifyPage(IncomingCallProperty::Preparing);
    }
    if (m_isVisible)
    {
        m_isVisible = FALSE;
        m_isUnlocked = TRUE;
        isChanged = true;
        NotifyPage(IncomingCallProperty::Visible);
    }
    if (isChanged)
    {
        NotifyVisibility();
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::SetWindowActive(BOOL active)
{
    ScopedLock lock(m_lock);
    BOOL wasActive = m_isWindowActive;
    m_isWindowActive = active;
    if (wasActive != active && IsVideoCallVisible(m_videoCall.Get()))
    {
        SetVideoCallActive(m_videoCall.Get(), m_isWindowActive && IsButtonBarEnabled() && m_isUnlocked);
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::SetLockState(DWORD state)
{
    ScopedLock lock(m_lock);
    BOOL wasEnabled = IsButtonBarEnabled();
    bool isLockChanged = IsLockedState(m_lockState) != IsLockedState(state) && m_isVisible;
    m_lockState = state;
    bool isBarChanged = wasEnabled != IsButtonBarEnabled();
    if (isLockChanged)
    {
        HRESULT hr = NotifyPage(IncomingCallProperty::Locked);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (isBarChanged)
    {
        HRESULT hr = NotifyPage(IncomingCallProperty::ButtonBarEnabled);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::SetAlertMessage(PCWSTR message)
{
    ScopedLock lock(m_lock);
    bool isTextChanged = wcscmp(m_alertMessage.Get(), message) != 0 && m_isVisible;
    bool isVisibilityChanged = m_alertMessage.IsEmpty() != (message[0] == L'\0') && m_isVisible;
    if (!m_alertMessage.Assign(message))
    {
        return E_OUTOFMEMORY;
    }
    if (isTextChanged)
    {
        HRESULT hr = NotifyPage(IncomingCallProperty::AlertMessage);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (isVisibilityChanged)
    {
        HRESULT hr = NotifyPage(IncomingCallProperty::AlertMessageVisible);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::HideCallerImage(BOOL hide)
{
    ScopedLock lock(m_lock);
    BOOL wasVisible = IsCallerImageVisible();
    m_isImageHidden = hide;
    if (wasVisible != IsCallerImageVisible() && m_isVisible)
    {
        HRESULT hr = NotifyPage(IncomingCallProperty::CallerImageVisible);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallPresenter::SetLanguage(LCID language, BOOL isEastAsian)
{
    const LCID Korean = MAKELANGID(LANG_KOREAN, SUBLANG_KOREAN);

    ScopedLock lock(m_lock);

    //
    // As in the original Korean gets the value 0, which counts as the normal wording
    //
    CallerWording wording = isEastAsian ? static_cast<CallerWording>(language != Korean) : CallerWording::Normal;
    bool isChanged = (m_wording == CallerWording::EastAsian) != (wording == CallerWording::EastAsian) &&
                     m_isUnknownCaller && m_isVisible;
    m_wording = wording;
    if (isChanged)
    {
        HRESULT hr = NotifyPage(IncomingCallProperty::CallerDisplayName);
        if (FAILED(hr))
        {
            return hr;
        }
        hr = NotifyPage(IncomingCallProperty::PhoneNumber);
        if (FAILED(hr))
        {
            return hr;
        }
        hr = NotifyPage(IncomingCallProperty::PhoneNumberVisible);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallPresenter::IsShown()
{
    return IsVisible() || m_isPreparing;
}

IFACEMETHODIMP IncomingCallPresenter::AddEvents(IIncomingCallPresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

IFACEMETHODIMP IncomingCallPresenter::RemoveEvents(IIncomingCallPresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

HRESULT IncomingCallPresenter::CreateTimer(DWORD milliseconds)
{
    ScopedLock lock(m_lock);
    HRESULT hr = OneShotTimer_CreateInstance(milliseconds, this, 0, &m_timer);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT IncomingCallPresenter::StartTimer()
{
    ScopedLock lock(m_lock);
    Expect(!m_isVisible);
    if (m_timer == nullptr)
    {
        HRESULT hr = CreateTimer(ShowDelay);
        if (FAILED(hr))
        {
            return hr;
        }
        m_timer->Start();
    }
    return S_OK;
}

void IncomingCallPresenter::StopTimer()
{
    ScopedLock lock(m_lock);
    if (m_timer != nullptr)
    {
        m_timer->Stop();
        m_timer.Reset();
    }
}

IFACEMETHODIMP IncomingCallPresenter::OnTimer(IOneShotTimer *timer)
{
    ComPtr<IncomingCallPresenter> self = this;
    ComPtr<IOneShotTimer> expired = timer;
    HRESULT hr = PostCall(m_dispatcher.Get(), [self, expired]
    {
        self->OnTimerExpired(expired.Get());
    });
    return FAILED(hr) ? hr : S_OK;
}

//
// On the thread of the window. The call may be over, or another one may ring by now.
//
void IncomingCallPresenter::OnTimerExpired(IOneShotTimer *timer)
{
    ScopedLock lock(m_lock);
    ComPtr<IOneShotTimer> expired = timer;
    if (expired == m_timer)
    {
        ShowPreparedCall();
    }
}

void IncomingCallPresenter::ShowPreparedCall()
{
    ScopedLock lock(m_lock);
    StopTimer();

    //
    // Only the visibility matters: a window that comes tells the page about all properties
    //
    IncomingCallSnapshot before;
    before.Visible = m_isVisible;
    m_isVisible = TRUE;
    IncomingCallSnapshot after;
    after.Visible = m_isVisible;
    NotifyChanges(before, after);
    NotifyVisibility();
}

HRESULT CreateIncomingCallPresenter(IPresenterDispatcher *dispatcher, IPickerPage *textReplyPicker,
                                    IPickerPage *remindMePicker, IIncomingCallPresenter **presenter)
{
    *presenter = nullptr;
    ComPtr<IncomingCallPresenter> made = Make<IncomingCallPresenter>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->RuntimeClassInitialize(dispatcher, textReplyPicker, remindMePicker);
    if (FAILED(hr))
    {
        return hr;
    }
    *presenter = made.Detach();
    return S_OK;
}
