/*++

Module Name:

    Listener.cpp

Abstract:

    PhoneAddListener. What Windows reports and what the servers in the phone service report arrive
    at the same callback, with the event numbers of 23595.

Environment:

    User mode, ARM64

--*/

#include "Client.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace
{
//
// Newer builds count the events in another way. 6, 10, 13, 15, 20, 21, 23 and 26 are gone there, some
// of them come from our servers. 22 always came together with a change of the line.
//
const DWORD RenumberedSince = 28000;
const struct
{
    int Old;
    int New;
} EventNumbers[] = {{1, 1},   {2, 2},   {3, 3},   {4, 4},   {5, 5},   {7, 7},   {8, 8},
                    {9, 9},   {11, 10}, {12, 11}, {14, 12}, {16, 14}, {17, 15}, {18, 16},
                    {19, 17}, {24, 21}, {25, 22}, {27, 24}, {28, 25}, {22, 8},  {22, 7}};
const int AllEvents = 0;

//
// These are sent when notices got lost or the service has started again: of what
// _GetEventsForReset had, those that the servers report.
//
const int ResetEvents[] = {FrontEventCalls, FrontEventLineInfo, FrontEventVoicemailConnection};

bool IsRenumbered()
{
    static const bool renumbered = [] {
        using GetVersion = LONG(NTAPI *)(OSVERSIONINFOW * version);
        OSVERSIONINFOW version = {sizeof(version)};
        const auto getVersion = reinterpret_cast<GetVersion>(
            reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
        return (getVersion != nullptr) && (getVersion(&version) == 0) && (version.dwBuildNumber >= RenumberedSince);
    }();
    return renumbered;
}

class Listener
{
    struct Server
    {
        FRONT_LISTENER Context = nullptr;
        HANDLE Available = nullptr;
        PTP_WAIT Wait = nullptr;
    };

    const PhoneListenerCallback m_callback;
    const ULONG_PTR m_context;
    std::vector<int> m_events;
    void *m_windows = nullptr;

    //
    // The servers belong to the thread that has set m_busy.
    //
    SRWLOCK m_lock = SRWLOCK_INIT;
    bool m_busy = true;
    bool m_again = false;
    bool m_closing = false;
    Server m_servers[ServerCount];

    bool Wants(int event) const
    {
        return std::any_of(m_events.begin(), m_events.end(),
                           [event](int wanted) { return (wanted == AllEvents) || (wanted == event); });
    }

    void Deliver(const PhoneNotifyData& data)
    {
        if (Wants(data.Event))
        {
            m_callback(this, m_context, &data);
        }
    }

    void DeliverReset()
    {
        for (int event : ResetEvents)
        {
            Deliver({event, GUID_NULL, 0});
        }
    }

    static UINT CALLBACK OnWindows(void *, ULONG_PTR context, const PhoneNotifyData *data)
    {
        Listener *listener = reinterpret_cast<Listener *>(context);
        if (data == nullptr)
        {
            return 0;
        }

        //
        // Windows notices when the service has started again. Then it is time to look for our servers.
        //
        listener->ReadServers();
        if (!IsRenumbered())
        {
            listener->Deliver(*data);
            return 0;
        }
        for (const auto& number : EventNumbers)
        {
            if (number.New == data->Event)
            {
                PhoneNotifyData translated = *data;
                translated.Event = number.Old;
                listener->Deliver(translated);
            }
        }
        return 0;
    }

    static void CALLBACK OnAvailable(PTP_CALLBACK_INSTANCE, void *context, PTP_WAIT, TP_WAIT_RESULT)
    {
        static_cast<Listener *>(context)->ReadServers();
    }

    void Disconnect(Server& server, bool gone)
    {
        SetThreadpoolWait(server.Wait, nullptr, nullptr);
        if (server.Context != nullptr)
        {
            if (gone || FAILED(CallRemote(FrontUnadvise, &server.Context)))
            {
                RpcSsDestroyClientContext(&server.Context);
            }
            server.Context = nullptr;
        }
        if (server.Available != nullptr)
        {
            CloseHandle(server.Available);
            server.Available = nullptr;
        }
    }

    HRESULT Connect(UINT index)
    {
        Server& server = m_servers[index];
        GUID name;
        HRESULT hr = AskServer(index, PhoneFrontInternal_v1_0_c_ifspec, FrontAdvise,
                               static_cast<DWORD>(m_events.size()), m_events.data(), &name, &server.Context);
        if (FAILED(hr))
        {
            return hr;
        }
        WCHAR eventName[80] = L"Global\\PhoneFront_";
        const size_t length = wcslen(eventName);
        StringFromGUID2(name, eventName + length, static_cast<int>(ARRAYSIZE(eventName) - length));
        server.Available = OpenEventW(SYNCHRONIZE, FALSE, eventName);
        if (server.Available == nullptr)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            Disconnect(server, false);
        }
        return hr;
    }

    void ReadServer(UINT index)
    {
        Server& server = m_servers[index];
        if (server.Context == nullptr)
        {
            if (SUCCEEDED(Connect(index)))
            {
                SetThreadpoolWait(server.Wait, server.Available, nullptr);
                DeliverReset();
            }
            return;
        }
        for (;;)
        {
            FRONT_NOTICE notice = {};
            int lost = FALSE;
            const HRESULT hr = CallRemote(FrontGetNotice, server.Context, &notice, &lost);
            if (hr == HRESULT_FROM_WIN32(ERROR_INVALID_STATE))
            {
                SetThreadpoolWait(server.Wait, server.Available, nullptr);
                return; // nothing more
            }
            if (FAILED(hr))
            {
                Disconnect(server, true); // the next event of Windows connects again
                return;
            }
            if (lost)
            {
                DeliverReset();
            }
            else
            {
                Deliver({notice.Event, notice.Line, notice.Value});
            }
        }
    }

    //
    // One thread does it for all, so that the notices keep their order.
    //
    void ReadServers()
    {
        AcquireSRWLockExclusive(&m_lock);
        if (m_busy || m_closing)
        {
            m_again = true;
            ReleaseSRWLockExclusive(&m_lock);
            return;
        }
        m_busy = true;
        do
        {
            m_again = false;
            ReleaseSRWLockExclusive(&m_lock);
            for (UINT index = 0; index < ServerCount; index++)
            {
                ReadServer(index);
            }
            AcquireSRWLockExclusive(&m_lock);
        } while (m_again);
        m_busy = false;
        ReleaseSRWLockExclusive(&m_lock);
    }

public:
    Listener(PhoneListenerCallback callback, const int *events, UINT count, ULONG_PTR context)
        : m_callback(callback), m_context(context), m_events(events, events + count)
    {
    }

    //
    // No callback runs any more after this. As in the original, a callback must not remove its own
    // listener.
    //
    ~Listener()
    {
        AcquireSRWLockExclusive(&m_lock);
        m_closing = true;
        ReleaseSRWLockExclusive(&m_lock);
        if (m_windows != nullptr)
        {
            static const auto remove = WindowsFunction<decltype(&PhoneRemoveListener)>("PhoneRemoveListener");
            remove(m_windows);
        }
        for (Server& server : m_servers)
        {
            if (server.Wait != nullptr)
            {
                SetThreadpoolWait(server.Wait, nullptr, nullptr);
                WaitForThreadpoolWaitCallbacks(server.Wait, TRUE);
            }
        }
        for (Server& server : m_servers)
        {
            //
            // The last reader could have started the wait again. That callback does nothing.
            //
            if (server.Wait != nullptr)
            {
                Disconnect(server, false);
                WaitForThreadpoolWaitCallbacks(server.Wait, TRUE);
                CloseThreadpoolWait(server.Wait);
            }
        }
    }

    HRESULT Start()
    {
        for (Server& server : m_servers)
        {
            server.Wait = CreateThreadpoolWait(OnAvailable, this, nullptr);
            if (server.Wait == nullptr)
            {
                return HRESULT_FROM_WIN32(GetLastError());
            }
        }
        for (UINT index = 0; index < ServerCount; index++)
        {
            Connect(index); // it may have no lines yet
        }

        //
        // All events, also for those who want only ours. They tell that the service has started again.
        //
        static const auto add = WindowsFunction<decltype(&PhoneAddListener)>("PhoneAddListener");
        const HRESULT hr = (add != nullptr)
                               ? add(OnWindows, &AllEvents, 1, reinterpret_cast<ULONG_PTR>(this), &m_windows)
                               : S_OK;
        if (FAILED(hr))
        {
            return hr;
        }

        //
        // Those who want to read wait for the lock until all is ready.
        //
        AcquireSRWLockExclusive(&m_lock);
        for (Server& server : m_servers)
        {
            if (server.Available != nullptr)
            {
                SetThreadpoolWait(server.Wait, server.Available, nullptr);
            }
        }
        m_busy = false;
        ReleaseSRWLockExclusive(&m_lock);
        return S_OK;
    }
};
}

HRESULT STDAPICALLTYPE PhoneAddListener(PhoneListenerCallback callback, const int *events, UINT count,
                                        ULONG_PTR context, void **listener)
try
{
    if ((callback == nullptr) || (listener == nullptr) || ((events == nullptr) && (count != 0)))
    {
        return E_INVALIDARG;
    }
    if (!IsInitialized())
    {
        return NotInitialized;
    }
    auto added = std::make_unique<Listener>(callback, events, count, context);
    const HRESULT hr = added->Start();
    if (SUCCEEDED(hr))
    {
        *listener = added.release();
    }
    return hr;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

HRESULT STDAPICALLTYPE PhoneRemoveListener(void *listener)
{
    delete static_cast<Listener *>(listener);
    return S_OK;
}
