/*++

Module Name:

    BootDelayNotifier.cpp

Abstract:

    Waits for the shell or a call after the phone was switched on

Environment:

    User mode, ARM64

--*/

#include <vector>
#include <wrl/client.h>
#include <roapi.h>
#include "BootDelayNotifier.h"
#include "EventSinks.h"
#include "PhoneApi.h"
#include "Platform.h"
#include "PresenterObject.h"
#include "ShellStates.h"

using Microsoft::WRL::ComPtr;

namespace
{
const DWORD PhoneReadyTimeout = 30000;
const DWORD WorkerStartupTimeout = 5000;
const int EventStateChanged = 1;

//
// The object answers only to the id of the sink
//
struct __declspec(uuid("004c5096-f0e3-2c62-164a-73ff6f58ef67")) __declspec(novtable) IBootPhoneSink
    : IPhoneNotificationSink
{
};

class BootDelayNotifier : public PresenterObject<IBootPhoneSink, IBootDelayNotifier>
{
public:
    BootDelayNotifier() = default;
    HRESULT Initialize();

    IFACEMETHODIMP Advise(IBootDelayNotifierEvents *events) override;
    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP OnPhoneChange(const PhoneNotifyData *data) override;

private:
    ~BootDelayNotifier();
    static DWORD WINAPI ThreadStart(void *context);
    static void OnShellReady(void *context);
    HRESULT Wait();
    HRESULT NotifyListeners();

    BOOL m_isOver = FALSE;                          // 0x18
    ComPtr<IShellStates> m_shellStates;             // 0x20
    HANDLE m_wakeUp = nullptr;                      // 0x28
    BOOL m_isShutDown = TRUE;                       // 0x30
    CriticalSection m_lock;                         // 0x38
    std::vector<ComPtr<IBootDelayNotifierEvents>> m_sinks; // 0x60, one notification per listener
    HRESULT m_workerStatus = E_PENDING;             // desktop worker apartment
};

BootDelayNotifier::~BootDelayNotifier()
{
    {
        ScopedLock lock(m_lock);
        Expect(m_sinks.empty());
        Expect(m_isShutDown);
    }
    if (m_wakeUp != nullptr)
    {
        CloseHandle(m_wakeUp);
    }
}

//
// The shell may be ready even before the listener registers. Only the worker can return
// its reference once it starts, including when a later subscription fails.
//
HRESULT BootDelayNotifier::Initialize()
{
    m_wakeUp = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (m_wakeUp == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    m_isShutDown = FALSE;
    AddRef();
    HANDLE thread = CreateThread(nullptr, 0, ThreadStart, this, 0, nullptr);
    if (thread == nullptr)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        m_isShutDown = TRUE;
        Release();
        return hr;
    }
    CloseHandle(thread);
    HRESULT hr;
    if (IsDesktopHost())
    {
        // The desktop shell is already ready. Use the event for a bounded
        // apartment startup handshake so that failure reaches the host.
        // Phone readiness and all phone calls stay on the worker.
        DWORD wait = WaitForSingleObject(m_wakeUp, WorkerStartupTimeout);
        hr = wait == WAIT_OBJECT_0 ? m_workerStatus :
             HRESULT_FROM_WIN32(wait == WAIT_FAILED ? GetLastError() : ERROR_TIMEOUT);
    }
    else
    {
        hr = CreateShellStates(this, OnShellReady, nullptr, nullptr, &m_shellStates);
    }
    if (FAILED(hr))
    {
        Shutdown();
        return hr;
    }
    return S_OK;
}

IFACEMETHODIMP BootDelayNotifier::Shutdown()
{
    std::vector<ComPtr<IBootDelayNotifierEvents>> listeners;
    {
        ScopedLock lock(m_lock);
        if (m_isShutDown)
        {
            return S_OK;
        }
        m_isShutDown = TRUE;
        listeners.swap(m_sinks);
    }
    if (m_shellStates != nullptr)
    {
        StopShellStates(m_shellStates.Get());
        m_shellStates.Reset();
    }
    SetEvent(m_wakeUp);
    return S_OK;
}

IFACEMETHODIMP BootDelayNotifier::Advise(IBootDelayNotifierEvents *events)
{
    // Test completion and subscribe under the same lock. Otherwise the worker and
    // Advise can both schedule a start while the desktop host is opening the page.
    {
        ScopedLock lock(m_lock);
        if (m_isShutDown)
        {
            return HRESULT_FROM_WIN32(ERROR_CANCELLED);
        }
        if (!m_isOver)
        {
            try
            {
                m_sinks.emplace_back(events);
            }
            catch (const std::bad_alloc&)
            {
                return E_OUTOFMEMORY;
            }
            return S_OK;
        }
    }
    events->OnBootDelayOver();
    return S_OK;
}

HRESULT BootDelayNotifier::NotifyListeners()
{
    std::vector<ComPtr<IBootDelayNotifierEvents>> listeners;
    {
        ScopedLock lock(m_lock);
        if (m_isOver || m_isShutDown)
        {
            return S_OK;
        }
        m_isOver = TRUE;
        listeners.swap(m_sinks);
    }

    //
    // Listeners must not be called with the lock held
    //
    Expect(HandleToULong(m_lock.Get()->OwningThread) != GetCurrentThreadId());
    for (const ComPtr<IBootDelayNotifierEvents> &listener : listeners)
    {
        listener->OnBootDelayOver();
    }
    return S_OK;
}

DWORD WINAPI BootDelayNotifier::ThreadStart(void *context)
{
    BootDelayNotifier *notifier = static_cast<BootDelayNotifier*>(context);
    const bool desktop = IsDesktopHost();
    if (desktop)
    {
        // A boot listener can post directly to the XAML CoreDispatcher.
        HRESULT initialized = RoInitialize(RO_INIT_MULTITHREADED);
        notifier->m_workerStatus = initialized;
        SetEvent(notifier->m_wakeUp);
        if (FAILED(initialized))
        {
            notifier->Release();
            return static_cast<DWORD>(initialized);
        }
    }
    HRESULT hr = notifier->Wait();
    notifier->Release();
    if (desktop)
    {
        RoUninitialize();
    }
    return static_cast<DWORD>(hr);
}

HRESULT BootDelayNotifier::Wait()
{
    PhoneWaitForAPIReady(PhoneReadyTimeout);
    if (IsDesktopHost())
    {
        // Platform reports the desktop shell ready unconditionally. The
        // temporary subscription only helps on a phone still awaiting its
        // shell. The controller starts its own notifications on the UI thread.
        return NotifyListeners();
    }
    {
        ScopedLock lock(m_lock);
        if (m_isShutDown)
        {
            return S_OK;
        }
    }

    ComPtr<IPhoneNotificationHelper> notifications;
    HRESULT hr = PhoneNotificationHelper_CreateInstance(this, &notifications);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = notifications->Advise(EventStateChanged);
    if (SUCCEEDED(hr))
    {
        //
        // There may be a call already
        //
        PhoneNotifyData data = {};
        data.Event = EventStateChanged;
        OnPhoneChange(&data);

        WaitForSingleObject(m_wakeUp, INFINITE);
        NotifyListeners();
        notifications->Unadvise(EventStateChanged);
        hr = S_OK;
    }
    notifications->Shutdown();
    return hr;
}

IFACEMETHODIMP BootDelayNotifier::OnPhoneChange(const PhoneNotifyData *)
{
    //
    // What the two values count is not known. As it is used, they differ if there is a call.
    //
    PhoneCallCounts counts = {};
    PhoneGetCallCounts(&counts);
    if (counts.Values[10] != counts.Values[9])
    {
        SetEvent(m_wakeUp);
    }
    return S_OK;
}

void BootDelayNotifier::OnShellReady(void *context)
{
    SetEvent(static_cast<BootDelayNotifier*>(context)->m_wakeUp);
}
}

HRESULT CreateBootDelayNotifier(IBootDelayNotifier **notifier)
{
    *notifier = nullptr;
    ComPtr<BootDelayNotifier> made;
    made.Attach(new (std::nothrow) BootDelayNotifier);
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize();
    if (FAILED(hr))
    {
        return hr;
    }
    *notifier = made.Detach();
    return S_OK;
}
