/*++

Module Name:

    NoticePresenter.cpp

Abstract:

    A line of text at the top of the screen. It goes away when its time is over; the timer runs on a thread
    of its own, so what it has to do goes to the dispatcher first.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "EventSinks.h"
#include "NoticePresenter.h"
#include "OneShotTimer.h"
#include "PresenterObject.h"
#include "PresenterSupport.h"
#include "Text.h"

using namespace Microsoft::WRL;

namespace
{
class NoticePresenter : public PresenterObject<INoticePresenter, INoticeView, IOneShotTimerEvents>
{
public:
    NoticePresenter() = default;
    ~NoticePresenter();

    void Initialize(IPresenterDispatcher *dispatcher);

    //
    // INoticePresenter and the same function of INoticeView
    //
    IFACEMETHODIMP Show(PCWSTR text, DWORD milliseconds) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP Advise(INoticePresenterEvents *events) override;
    IFACEMETHODIMP Unadvise(INoticePresenterEvents *events) override;

    //
    // INoticeView
    //
    IFACEMETHODIMP GetText(HSTRING *text) override;
    IFACEMETHODIMP Tap() override;
    IFACEMETHODIMP AddEvents(INoticeViewEvents *events) override;
    IFACEMETHODIMP RemoveEvents(INoticeViewEvents *events) override;
    IFACEMETHODIMP Shutdown() override;

    //
    // IOneShotTimerEvents
    //
    IFACEMETHODIMP OnTimer(IOneShotTimer *timer) override;

private:
    HRESULT NotifyView(NoticeProperty property);
    HRESULT CreateTimer(DWORD milliseconds);
    HRESULT StartTimer(DWORD milliseconds);
    void StopTimer();
    void OnTimeOver(IOneShotTimer *timer);

    ComPtr<IOneShotTimer> m_timer;
    CriticalSection m_lock;
    ComPtr<IPresenterDispatcher> m_dispatcher;
    BOOL m_isShutDown = TRUE;
    BOOL m_isVisible = FALSE;
    Text m_text;
    EventSinks<INoticePresenterEvents> m_events;
    EventSinks<INoticeViewEvents> m_viewEvents;
};

NoticePresenter::~NoticePresenter()
{
    ScopedLock lock(m_lock);
    Expect(m_viewEvents.IsEmpty());
    Expect(m_events.IsEmpty());
    Expect(m_isShutDown);
}

void NoticePresenter::Initialize(IPresenterDispatcher *dispatcher)
{
    m_dispatcher = dispatcher;
    m_isShutDown = FALSE;
}

//
// If memory runs out for the text the notice is shown all the same
//
HRESULT NoticePresenter::Show(PCWSTR text, DWORD milliseconds)
{
    ScopedLock lock(m_lock);
    BOOL wasVisible = m_isVisible;
    m_isVisible = TRUE;
    bool isNewText = wcscmp(m_text.Get(), text) != 0;
    m_text.Assign(text);

    HRESULT hr;
    if (!wasVisible && FAILED(hr = NotifyView(NoticeProperty::Visible)))
    {
        return hr;
    }
    if ((!wasVisible || isNewText) && FAILED(hr = NotifyView(NoticeProperty::Text)))
    {
        return hr;
    }

    StopTimer();
    if (milliseconds != 0 && FAILED(hr = StartTimer(milliseconds)))
    {
        return hr;
    }
    return S_OK;
}

HRESULT NoticePresenter::Hide()
{
    ScopedLock lock(m_lock);
    if (m_isVisible)
    {
        m_isVisible = FALSE;
        m_text.Clear();
        HRESULT hr;
        if (FAILED(hr = NotifyView(NoticeProperty::Visible)) ||
            FAILED(hr = NotifyView(NoticeProperty::Text)) ||
            FAILED(hr = SendToAll(m_lock, m_events,
                                  [](INoticePresenterEvents *events) { events->OnNoticeHidden(); })))
        {
            return hr;
        }
    }
    StopTimer();
    return S_OK;
}

BOOL NoticePresenter::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

HRESULT NoticePresenter::Advise(INoticePresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

HRESULT NoticePresenter::Unadvise(INoticePresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

HRESULT NoticePresenter::GetText(HSTRING *text)
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_text.CopyTo(text);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT NoticePresenter::Tap()
{
    if (!IsVisible())
    {
        return E_FAIL;
    }
    return SendToAll(m_lock, m_events, [](INoticePresenterEvents *events) { events->OnNoticeTapped(); });
}

HRESULT NoticePresenter::AddEvents(INoticeViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_viewEvents.Add(events);
}

HRESULT NoticePresenter::RemoveEvents(INoticeViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_viewEvents.Remove(events);
}

HRESULT NoticePresenter::Shutdown()
{
    ScopedLock lock(m_lock);
    m_dispatcher->Shutdown();
    StopTimer();
    Hide();
    m_isShutDown = TRUE;
    return S_OK;
}

HRESULT NoticePresenter::OnTimer(IOneShotTimer *timer)
{
    PostCall(m_dispatcher.Get(), [self = ComPtr<NoticePresenter>(this), timer = ComPtr<IOneShotTimer>(timer)] {
        self->OnTimeOver(timer.Get());
    });
    return S_OK;
}

HRESULT NoticePresenter::NotifyView(NoticeProperty property)
{
    return SendToAll(m_lock, m_viewEvents,
                     [property](INoticeViewEvents *events) { events->OnPropertyChanged(property); });
}

HRESULT NoticePresenter::CreateTimer(DWORD milliseconds)
{
    ScopedLock lock(m_lock);
    HRESULT hr = OneShotTimer_CreateInstance(milliseconds, this, 0, m_timer.GetAddressOf());
    return FAILED(hr) ? hr : S_OK;
}

HRESULT NoticePresenter::StartTimer(DWORD milliseconds)
{
    ScopedLock lock(m_lock);
    StopTimer();
    HRESULT hr = CreateTimer(milliseconds);
    if (FAILED(hr))
    {
        return hr;
    }
    m_timer->Start();
    return S_OK;
}

void NoticePresenter::StopTimer()
{
    ScopedLock lock(m_lock);
    if (m_timer != nullptr)
    {
        m_timer->Stop();
        m_timer.Reset();
    }
}

//
// As in the original a notice that came between the timer and this call is hidden too
//
void NoticePresenter::OnTimeOver(IOneShotTimer *timer)
{
    Expect(timer == m_timer.Get());
    StopTimer();
    Hide();
}
}

HRESULT CreateNoticePresenter(IPresenterDispatcher *dispatcher, INoticePresenter **presenter)
{
    *presenter = nullptr;
    ComPtr<NoticePresenter> made = MakePresenter<NoticePresenter>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    made->Initialize(dispatcher);
    *presenter = made.Detach();
    return S_OK;
}

HRESULT GetNoticeView(INoticePresenter *presenter, INoticeView **view)
{
    ComPtr<INoticeView> found = static_cast<NoticePresenter*>(presenter);
    *view = found.Detach();
    return S_OK;
}

HRESULT ShutdownNoticePresenter(INoticePresenter *presenter)
{
    return static_cast<NoticePresenter*>(presenter)->Shutdown();
}
