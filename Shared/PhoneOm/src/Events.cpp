/*++

Module Name:

    Events.cpp

Abstract:

    Listeners. Events of the inbox DLL and changes that the adapter reports arrive at the same
    callback, with the event numbers of build 19564.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

namespace
{
//
// Number in 19564 and in the renumbered builds. 20, 21 and 26 were not found in use. 10, 13, 15, 22
// and 23 are gone there; all but 22 come from the channel, and 22 always came together with 7 or 8.
//
const struct
{
    DWORD Old, New;
} eventNumbers[] = {

    {1, 1},   {2, 2},   {3, 3},   {4, 4},   {5, 5},   {7, 7},   {8, 8},
    {9, 9},   {11, 10}, {12, 11}, {14, 12}, {16, 14}, {17, 15}, {18, 16},
    {19, 17}, {24, 21}, {25, 22}, {27, 24}, {28, 25}, {22, 8},  {22, 7},
};

class Listener
{
  public:
    Listener(ListenerCallback callback,
             const int *events,
             UINT count,
             ULONG_PTR context)
        : m_callback(callback),
          m_context(context)
    {
        InitializeCriticalSection(&m_section);
        if (events)
        {
            m_events.assign(events, events + count);
        }
    }

    void
    AddRef()
    {
        InterlockedIncrement(&m_references);
    }

    void
    Release()
    {
        if (!InterlockedDecrement(&m_references))
        {
            delete this;
        }
    }

    bool
    Wants(DWORD event) const
    {
        for (int e : m_events)
        {
            if (static_cast<DWORD>(e) == event)
            {
                return true;
            }
        }
        return m_events.empty();
    }

    HRESULT
    ListenToInbox()
    {
        std::vector<int> events;
        for (int e : m_events)
        {
            if (!InboxIsRenumbered())
            {
                if (e > 0 && e < 0x100)
                {
                    events.push_back(e);
                }
                continue;
            }
            for (auto &n : eventNumbers)
            {
                if (static_cast<int>(n.Old) != e)
                {
                    continue;
                }
                bool known = false;
                for (int have : events)
                {
                    known = known || have == static_cast<int>(n.New);
                }
                if (!known)
                {
                    events.push_back(n.New);
                }
            }
        }
        if (events.empty() && !m_events.empty())
        {
            return S_OK; // only events of the channel
        }
        return ForwardToInbox("PhoneAddListener", &OnInbox,
                              events.empty() ? static_cast<const int *>(nullptr) : events.data(),
                              static_cast<UINT>(events.size()), reinterpret_cast<ULONG_PTR>(this),
                              &m_inbox);
    }

    void
    Deliver(const PhoneNotifyData &data)
    {
        AddRef();
        //
        // Never waits for good: Close can run inside a callback and wait in turn for the thread
        // that is here.
        //
        while (!TryEnterCriticalSection(&m_section))
        {
            if (m_closed)
            {
                Release();
                return;
            }
            Sleep(1);
        }
        if (!m_closed && Wants(data.Event))
        {
            m_callback(this, m_context, &data);
        }
        LeaveCriticalSection(&m_section);
        Release();
    }

    //
    // No callback runs after this, except the one that calls it.
    //
    void
    Close()
    {
        EnterCriticalSection(&m_section);
        m_closed = true;
        LeaveCriticalSection(&m_section);
        if (m_inbox)
        {
            ForwardToInbox("PhoneRemoveListener", m_inbox);
        }
        m_inbox = nullptr;
    }

  private:
    ~Listener()
    {
        DeleteCriticalSection(&m_section);
    }

    static int CALLBACK
    OnInbox(void *,
            ULONG_PTR context,
            const PhoneNotifyData *data)
    {
        Listener *listener = reinterpret_cast<Listener *>(context);
        if (!data)
        {
            return 0;
        }
        if (!InboxIsRenumbered())
        {
            listener->Deliver(*data);
            return 0;
        }
        for (auto &n : eventNumbers)
        {
            if (n.New != data->Event)
            {
                continue;
            }
            PhoneNotifyData old = *data;
            old.Event = n.Old;
            listener->Deliver(old);
        }
        return 0;
    }

    LONG m_references = 1;
    CRITICAL_SECTION m_section;
    ListenerCallback m_callback;
    ULONG_PTR m_context;
    std::vector<int> m_events; // empty: all
    void *m_inbox = nullptr;
    volatile bool m_closed = false;
};

//
// Asks the channel for changes while there is a listener.
//
SRWLOCK g_lock = SRWLOCK_INIT;

std::vector<Listener *> g_listeners;

HANDLE g_wake; // set when the last listener is gone

bool g_running;

DWORD g_seen;

struct Guard
{
    Guard()
    {
        AcquireSRWLockExclusive(&g_lock);
    }

    ~Guard()
    {
        ReleaseSRWLockExclusive(&g_lock);
    }
};

/*++

Routine Description:

    The changes before the first listener are not its business. If there is no channel yet, all
    of its changes are new.

--*/

DWORD
NewestChange()
{
    ChannelReply reply;
    return SUCCEEDED(SendCommand(ChannelGetChange, nullptr, ~0u, 0, nullptr, reply)) ? reply.B : 0;
}

void
ReadChanges()
{
    for (;;)
    {
        ChannelReply reply;
        HRESULT hr = SendCommand(ChannelGetChange, nullptr, g_seen, 0, nullptr, reply);
        if (FAILED(hr))
        {
            return;
        }
        if (hr == S_FALSE)
        {
            if (reply.B >= g_seen)
            {
                return;
            }
            g_seen = 0; // the service started again
            if (!reply.B)
            {
                return;
            }
            continue;
        }
        g_seen = reply.A;
        PhoneNotifyData data = {reply.C, {}, reply.D};
        CLSIDFromString(reply.Text, &data.Line);
        std::vector<Listener *> listeners;
        {
            Guard guard;
            listeners = g_listeners;
            for (Listener *l : listeners)
            {
                l->AddRef();
            }
        }
        for (Listener *l : listeners)
        {
            l->Deliver(data);
            l->Release();
        }
        if (listeners.empty())
        {
            return;
        }
    }
}

DWORD WINAPI
Watch(void *module)
{
    for (;;)
    {
        WCHAR name[64];
        swprintf_s(name, CHANNEL_EVENT, (g_seen + 1) & 1);
        HANDLE events[] = {g_wake, OpenEventW(SYNCHRONIZE, FALSE, name)};
        WaitForMultipleObjects(events[1] ? 2 : 1, events, FALSE, channelPoll);
        if (events[1])
        {
            CloseHandle(events[1]);
        }
        {
            Guard guard;
            if (g_listeners.empty())
            {
                g_running = false;
                break;
            }
            ResetEvent(g_wake);
        }
        ReadChanges();
    }
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}

HRESULT
StartWatching(Listener *listener)
{
    const DWORD newest = NewestChange();
    Guard guard;
    if (!g_wake)
    {
        g_wake = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    if (!g_wake)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    if (!g_running)
    {
        HMODULE module;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                reinterpret_cast<LPCWSTR>(&Watch), &module))
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        g_seen = newest;
        HANDLE thread = CreateThread(nullptr, 0, Watch, module, 0, nullptr);
        if (!thread)
        {
            const DWORD error = GetLastError();
            FreeLibrary(module);
            return HRESULT_FROM_WIN32(error);
        }
        CloseHandle(thread);
        g_running = true;
    }
    listener->AddRef();
    g_listeners.push_back(listener);
    return S_OK;
}

/*++

Routine Description:

    True if it is one of this file.

--*/

bool
StopWatching(void *handle)
{
    Guard guard;
    for (size_t i = 0; i < g_listeners.size(); i++)
    {
        if (g_listeners[i] != handle)
        {
            continue;
        }
        g_listeners.erase(g_listeners.begin() + i);
        if (g_listeners.empty())
        {
            SetEvent(g_wake);
        }
        return true;
    }
    return false;
}

class NotificationHelper : public Object<PhoneNotificationHelper>
{
  public:
    explicit NotificationHelper(PhoneNotificationSink *sink) : m_sink(sink)
    {
        InitializeCriticalSection(&m_section);
        if (sink)
        {
            sink->AddRef();
        }
    }

    ~NotificationHelper()
    {
        Shutdown();
        DeleteCriticalSection(&m_section);
    }

    STDMETHODIMP
    Advise(int event) override
    {
        EnterCriticalSection(&m_section);
        HRESULT hr = S_OK;
        bool known = false;
        for (Entry &e : m_entries)
        {
            known = known || e.Event == event;
        }
        if (!known)
        {
            void *listener = nullptr;
            hr = PhoneAddListener(OnChange, &event, 1, reinterpret_cast<ULONG_PTR>(m_sink),
                                  &listener);
            if (SUCCEEDED(hr))
            {
                m_entries.push_back({event, listener});
            }
        }
        LeaveCriticalSection(&m_section);
        return hr;
    }

    //
    // The listener goes outside of the lock: a callback that is running can want it.
    //
    STDMETHODIMP
    Unadvise(int event) override
    {
        void *listener = nullptr;
        EnterCriticalSection(&m_section);
        for (size_t i = 0; i < m_entries.size(); i++)
        {
            if (m_entries[i].Event == event)
            {
                listener = m_entries[i].Listener;
                m_entries.erase(m_entries.begin() + i);
                break;
            }
        }
        LeaveCriticalSection(&m_section);
        return listener ? PhoneRemoveListener(listener) : ErrorNotFound;
    }

    STDMETHODIMP_(void) Shutdown() override
    {
        EnterCriticalSection(&m_section);
        std::vector<Entry> entries;
        entries.swap(m_entries);
        PhoneNotificationSink *sink = m_sink;
        m_sink = nullptr;
        LeaveCriticalSection(&m_section);
        for (Entry &e : entries)
        {
            PhoneRemoveListener(e.Listener);
        }
        if (sink)
        {
            sink->Release();
        }
    }

  private:
    struct Entry
    {
        int Event;
        void *Listener;
    };

    static int CALLBACK
    OnChange(void *,
             ULONG_PTR context,
             const PhoneNotifyData *data)
    {
        PhoneNotificationSink *sink = reinterpret_cast<PhoneNotificationSink *>(context);
        return sink ? sink->OnPhoneChange(data) : 0;
    }

    CRITICAL_SECTION m_section;
    PhoneNotificationSink *m_sink;
    std::vector<Entry> m_entries;
};

class ToneModeListener : public Object<DTMFModeListener>
{
  public:
    STDMETHODIMP_(int) IsContinuousDTMFEnabled() override
    {
        int on;
        return FAILED(GetSetting(ChannelContinuousDtmf, &on)) || on;
    } // on without a setting

    STDMETHODIMP_(int) GetContinuousModeUsed() override
    {
        return m_used;
    }

    STDMETHODIMP_(void) SetContinuousModeUsed(int used) override
    {
        m_used = used;
    }

  private:
    int m_used = 0;
};

} // namespace

extern "C"
{
/*++

Routine Description:

    Listeners get the event numbers of 19564 on every build, and also the changes that only the
    channel knows.

--*/

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneAddListener(ListenerCallback callback,
                 const int *events,
                 UINT count,
                 ULONG_PTR context,
                 void **listener)
{
    PASS_TO_WINDOWS(PhoneAddListener, callback, events, count, context, listener);
    if (InboxIsComplete())
    {
        return ForwardToInbox("PhoneAddListener", callback, events, count, context, listener);
    }
    if (!callback || !listener || (count && !events))
    {
        return E_POINTER;
    }
    *listener = nullptr;
    Listener *own = new (std::nothrow) Listener(callback, events, count, context);
    if (!own)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = StartWatching(own);
    if (SUCCEEDED(hr))
    {
        hr = own->ListenToInbox();
        if (SUCCEEDED(hr))
        {
            *listener = own;
            return S_OK;
        } // keeps the first reference
        StopWatching(own);
        own->Close();
        own->Release();
    }
    own->Release();
    return hr;
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE
PhoneRemoveListener(void *listener)
{
    PASS_TO_WINDOWS(PhoneRemoveListener, listener);
    if (!StopWatching(listener))
    {
        return ForwardToInbox("PhoneRemoveListener", listener);
    }
    Listener *own = static_cast<Listener *>(listener);
    own->Close();
    own->Release(); // of the list
    own->Release();
    return S_OK;
}

HRESULT STDAPICALLTYPE
PhoneNotificationHelper_CreateInstance(void *sink,
                                       void **helper)
{
    if (InboxIsComplete())
    {
        return ForwardToInbox("PhoneNotificationHelper_CreateInstance", sink, helper);
    }
    if (!helper)
    {
        return E_POINTER;
    }
    *helper = nullptr;
    HRESULT hr = PhoneAPIInitialize();
    if (FAILED(hr))
    {
        return hr;
    }
    PhoneNotificationHelper *own =
        new (std::nothrow) NotificationHelper(static_cast<PhoneNotificationSink *>(sink));
    *helper = own;
    return own ? S_OK : E_OUTOFMEMORY;
}

HRESULT STDAPICALLTYPE
DTMFModeListener_CreateInstance(DTMFModeListener **listener)
{
    if (InboxHas("DTMFModeListener_CreateInstance"))
    {
        return ForwardToInbox("DTMFModeListener_CreateInstance", listener);
    }
    if (!listener)
    {
        return E_POINTER;
    }
    *listener = new (std::nothrow) ToneModeListener;
    return *listener ? S_OK : E_OUTOFMEMORY;
}
} // extern "C"
