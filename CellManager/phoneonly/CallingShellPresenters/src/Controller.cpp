/*++

Module Name:

    Controller.cpp

Abstract:

    How the controller starts, connects itself to the windows, the call monitor and the phone, and how
    it lets go of them. See ControllerObject.h for the other parts.

Environment:

    User mode, ARM64

--*/

#include <functional>
#include "ControllerObject.h"

using namespace Microsoft::WRL;

namespace
{
//
// Numbers of the notifications of PhoneOm that OnPhoneChange understands
//
const int StartNotifications[] = {12, 26, 8, 7};

//
// Undoes one step if the start fails later
//
class UndoOnFailure
{
public:
    UndoOnFailure(const bool &failed, std::function<void()> function) : m_failed(failed), m_function(std::move(function))
    {
    }

    ~UndoOnFailure()
    {
        if (m_failed)
        {
            m_function();
        }
    }

    UndoOnFailure(const UndoOnFailure&) = delete;
    UndoOnFailure& operator=(const UndoOnFailure&) = delete;

private:
    const bool &m_failed;
    const std::function<void()> m_function;
};
}

Controller::~Controller()
{
    Expect(m_isShutDown);
    if (m_uninitializePhoneApi)
    {
        PhoneAPIUninitialize();
    }
}

HRESULT Controller::Initialize(IMinimizedCallPresenter *minimized, IMinimizedCallPresenter *secondaryMinimized,
                               IIncomingCallPresenter *incoming, ITextReplyPresenter *textReply,
                               IRemindMePresenter *remindMe, INoticePresenter *notice,
                               ICallProgressPresenter *progress, IPresenterDispatcher *dispatcher,
                               IProximitySensor *sensor)
{
    m_dispatcher = dispatcher;
    m_sensor = sensor;
    m_minimized = minimized;
    m_secondaryMinimized = secondaryMinimized;
    m_incoming = incoming;
    m_textReply = textReply;
    m_remindMe = remindMe;
    m_notice = notice;
    m_progress = progress;

    if (m_startAtOnce)
    {
        m_isShutDown = FALSE;
        return Start();
    }

    //
    // The start waits until the phone has settled after it was switched on
    //
    HRESULT hr = CreateBootDelayNotifier(&m_bootDelay);
    if (FAILED(hr))
    {
        return hr;
    }
    // Advise can deliver the notification before it returns.
    m_isShutDown = FALSE;
    hr = m_bootDelay->Advise(this);
    if (FAILED(hr))
    {
        Shutdown();
        return hr;
    }
    return S_OK;
}

HRESULT Controller::OnBootDelayOver()
{
    ComPtr<Controller> self = this;
    PostCall(m_dispatcher.Get(), [self]
    {
        // The window can close while the worker is waiting or this call is queued.
        // Start and the host's Shutdown both run on the window thread.
        if (FAILED(self->Start()))
        {
            self->Shutdown();
        }
    });
    return S_OK;
}

HRESULT Controller::Start()
{
    if (m_isShutDown || m_isInitialized)
    {
        return S_FALSE;
    }

    std::unique_ptr<PhoneSettings> phoneSettings(new (std::nothrow) PhoneSettings);
    if (phoneSettings == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = phoneSettings->Start();
    if (FAILED(hr))
    {
        return hr;
    }
    m_phoneSettings = std::move(phoneSettings);

    std::unique_ptr<ShellSettings> shellSettings(new (std::nothrow) ShellSettings);
    if (shellSettings == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = shellSettings->Start();
    if (FAILED(hr))
    {
        return hr;
    }
    m_shellSettings = std::move(shellSettings);

    //
    // The key of the test settings may be missing
    //
    std::unique_ptr<TestSettings> testSettings(new (std::nothrow) TestSettings);
    if (testSettings == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    if (SUCCEEDED(testSettings->Start()))
    {
        testSettings->Started = TRUE;
    }
    m_testSettings = std::move(testSettings);

    //
    // The original held this reference for the lifetime of the phone shell.
    // A desktop host can close independently. Shutdown balances a successful start.
    //
    bool failed = true;
    AddRef();
    UndoOnFailure referenceUndo(failed, [this] { Release(); });

    ComPtr<IPresenterDispatcher> dispatcher;
    hr = m_dispatcher->CreateDispatcher(&dispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = CreateMonitor(dispatcher.Get());
    if (FAILED(hr))
    {
        dispatcher->Shutdown();
        return hr;
    }
    UndoOnFailure monitorUndo(failed, [this]
    {
        m_monitor->Shutdown();
        m_monitor.Reset();
    });
    hr = m_monitor->Advise(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure eventsUndo(failed, [this] { m_monitor->Unadvise(this); });

    hr = m_minimized->Advise(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure minimizedUndo(failed, [this] { m_minimized->Unadvise(this); });
    hr = m_secondaryMinimized->Advise(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure secondaryUndo(failed, [this] { m_secondaryMinimized->Unadvise(this); });
    hr = m_incoming->AddEvents(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure incomingUndo(failed, [this] { m_incoming->RemoveEvents(this); });
    hr = m_textReply->AddEvents(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure textReplyUndo(failed, [this] { m_textReply->RemoveEvents(this); });
    hr = m_remindMe->AddEvents(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure remindMeUndo(failed, [this] { m_remindMe->RemoveEvents(this); });
    hr = m_notice->Advise(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure noticeUndo(failed, [this] { m_notice->Unadvise(this); });
    hr = m_progress->Advise(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure progressUndo(failed, [this] { m_progress->Unadvise(this); });

    hr = PhoneNotificationHelper_CreateInstance(this, &m_notifications);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure notificationsUndo(failed, [this]
    {
        m_notifications->Shutdown();
        m_notifications.Reset();
    });

    //
    // Each one is handled once at the start as if it had just come
    //
    for (int event : StartNotifications)
    {
        hr = m_notifications->Advise(event);
        if (FAILED(hr))
        {
            return hr;
        }
        PhoneNotifyData data = {};
        data.Event = event;
        OnPhoneChange(&data);
    }

    hr = OnCallsChanged();
    if (FAILED(hr))
    {
        return hr;
    }
    hr = CreateStates();
    if (FAILED(hr))
    {
        return hr;
    }

    if (m_isShutDown)
    {
        if (m_shellStates != nullptr)
        {
            StopShellStates(m_shellStates.Get());
            m_shellStates.Reset();
        }
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    }
    m_isInitialized = TRUE;
    failed = false;
    Notify(ControllerEvent::Initialized);
    return S_OK;
}

HRESULT Controller::CreateMonitor(IPresenterDispatcher *dispatcher)
{
    ScopedLock lock(m_lock);
    HRESULT hr = CreateCallMonitor(dispatcher, &m_monitor);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::CreateStates()
{
    ScopedLock lock(m_lock);
    HRESULT hr = CreateShellStates(this, OnShellReady, OnDeviceLock, OnScreen, &m_shellStates);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::Shutdown()
{
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return S_OK;
    }
    m_isShutDown = TRUE;
    ++m_pickerVersion;
    m_replyTarget.Reset();
    m_callForReminder.Reset();
    m_callForTextReply.Reset();
    const BOOL started = m_isInitialized;
    m_isInitialized = FALSE;

    // Drop queued work before waking a pending boot worker. It may have already
    // copied its listeners. A failed Start has undone its own registrations.
    m_dispatcher->Shutdown();
    if (m_bootDelay != nullptr)
    {
        m_bootDelay->Shutdown();
        m_bootDelay.Reset();
    }
    if (started)
    {
        m_notifications->Shutdown();
    }
    StopRinging();

    if (m_firstIncoming != nullptr)
    {
        m_firstIncoming->RemoveListener(this);
    }
    if (m_secondIncoming != nullptr)
    {
        m_secondIncoming->RemoveListener(this);
    }
    if (m_current != nullptr)
    {
        m_current->RemoveListener(this);
    }
    if (m_minimizedCall != nullptr)
    {
        m_minimizedCall->RemoveListener(this);
    }

    if (started)
    {
        m_progress->Unadvise(this);
        m_notice->Unadvise(this);
        m_textReply->RemoveEvents(this);
        m_remindMe->RemoveEvents(this);
        m_incoming->RemoveEvents(this);
        m_secondaryMinimized->Unadvise(this);
        m_minimized->Unadvise(this);
        m_monitor->Unadvise(this);
        m_monitor->Shutdown();
    }

    m_phoneSettings.reset();
    m_shellSettings.reset();
    m_testSettings.reset();
    // Stop can wait for a sensor or shell callback. Let it observe shutdown.
    lock.Leave();
    UnadviseSensor();
    if (m_shellStates != nullptr)
    {
        StopShellStates(m_shellStates.Get());
        m_shellStates.Reset();
    }
    if (started)
    {
        Release();
    }
    return S_OK;
}

HRESULT Controller::Advise(IControllerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_sinks.Add(events);
}

HRESULT Controller::Unadvise(IControllerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_sinks.Remove(events);
}

void Controller::Notify(ControllerEvent event)
{
    ScopedLock lock(m_lock);
    EventSinks<IControllerEvents>::List sinks;
    FailFastUnless(SUCCEEDED(m_sinks.Copy(&sinks)));
    for (const ComPtr<IControllerEvents> &sink : sinks)
    {
        sink->OnControllerEvent(event);
    }
}

HRESULT CreateController(IMinimizedCallPresenter *minimized, IMinimizedCallPresenter *secondaryMinimized,
                         IIncomingCallPresenter *incoming, ITextReplyPresenter *textReply, IRemindMePresenter *remindMe,
                         INoticePresenter *notice, ICallProgressPresenter *progress, IPresenterDispatcher *dispatcher,
                         IProximitySensor *sensor, IController **controller)
{
    *controller = nullptr;
    ComPtr<Controller> made = MakePresenter<Controller>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(minimized, secondaryMinimized, incoming, textReply, remindMe, notice, progress,
                                  dispatcher, sensor);
    if (FAILED(hr))
    {
        made->Shutdown();
        return hr;
    }
    *controller = made.Detach();
    return S_OK;
}
