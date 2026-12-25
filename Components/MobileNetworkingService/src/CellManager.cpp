/*++

Module Name:

    CellManager.cpp

Abstract:

    Tells the rest of the system about the SIM and the network: start and end, the
    connection to the modem, and the publishing of the states. See CellManager.h.

Environment:

    User mode service

--*/

#include "CellManagerData.h"

using namespace CellStates;

extern "C" NTSTATUS NTAPI
RtlPublishWnfStateData(ULONG64 StateName,
                       const GUID *TypeId,
                       const VOID *Buffer,
                       ULONG Length,
                       const VOID *ExplicitScope);

namespace
{
const DWORD Notifications[] = {RIL_NOTIFY_SLOTINFOCHANGED,    RIL_NOTIFY_CARDAPPREMOVED,
                               RIL_NOTIFY_CARDAPPADDED,       RIL_NOTIFY_REGSTATUSCHANGED,
                               RIL_NOTIFY_SYSTEMPREFSCHANGED, RIL_NOTIFY_SIGNALQUALITY,
                               RIL_NOTIFY_EXECUTORRFSTATE,    RIL_NOTIFY_RADIOCONFIGURATION,
                               RIL_NOTIFY_IMSSTATUS,          RIL_NOTIFY_PROVISION_STATUS};

const auto ReconnectDelay = std::chrono::seconds(5);
const auto CheckInterval = std::chrono::seconds(60);
const DWORD ConnectDelay = 2500;
} // namespace

CellManager::~CellManager()
{
    DeInitialize();
}

BOOL
CellManager::Initialize(HANDLE StopEvent,
                        BOOL WithLines)
{
    m_stop = StopEvent;
    m_publishLines = WithLines;

    while (!Connect() || !Refresh(TRUE))
    {
        Disconnect();

        if (m_stop == NULL || WaitForSingleObject(m_stop, ConnectDelay) == WAIT_OBJECT_0)
        {
            return FALSE;
        }
    }

    if (m_stop != NULL)
    {
        m_exit = FALSE;
        m_thread = std::thread(&CellManager::Work, this);
    }

    return TRUE;
}

void
CellManager::DeInitialize()
{
    {
        std::lock_guard<std::mutex> lock(m_lock);
        m_exit = TRUE;
    }

    m_changed.notify_all();

    if (m_thread.joinable())
    {
        m_thread.join();
    }

    m_messages.Stop();
    Disconnect();

    //
    // Whoever waits for one of these gets an error
    //
    std::lock_guard<std::mutex> lock(m_lock);
    m_jobs.clear();
}

//
// Modem
//

void CALLBACK
CellManager::OnResult(HRIL,
                      DWORD code,
                      LPVOID context,
                      const void *data,
                      DWORD size,
                      LPVOID parameter)
{
    CellManager *manager = static_cast<CellManager *>(parameter);
    std::lock_guard<std::mutex> lock(manager->m_lock);

    //
    // Nobody waits for an answer that comes too late
    //
    auto reply = manager->m_replies.find(reinterpret_cast<ULONG_PTR>(context));

    if (reply == manager->m_replies.end())
    {
        return;
    }

    reply->second.done = TRUE;
    reply->second.code = code;

    if (data != nullptr)
    {
        //
        // The data is only valid during this call
        //
        const BYTE *bytes = static_cast<const BYTE *>(data);
        reply->second.data.assign(bytes, bytes + size);
    }

    if (reply->second.then)
    {
        manager->m_jobs.push_back(
            std::bind(std::move(reply->second.then), code, std::move(reply->second.data)));
        manager->m_replies.erase(reply);
    }

    manager->m_changed.notify_all();
}

void CALLBACK
CellManager::OnNotify(HRIL,
                      DWORD code,
                      const void *data,
                      DWORD size,
                      LPVOID parameter)
{
    CellManager *manager = static_cast<CellManager *>(parameter);
    Notification notification = {code, {}};

    if (data != nullptr)
    {
        const BYTE *bytes = static_cast<const BYTE *>(data);
        notification.data.assign(bytes, bytes + size);
    }

    std::lock_guard<std::mutex> lock(manager->m_lock);
    manager->m_notifications.push_back(std::move(notification));
    manager->m_changed.notify_all();
}

BOOL
CellManager::Connect()
{
    //
    // This succeeds without a modem as well. Only an answer shows that it is there.
    //
    WCHAR clientName[] = L"MobileNetworkingService";
    DWORD classes[] = {RIL_NCLASS_FUNCRESULT};

    if (FAILED(RIL_Initialize(0, OnResult, OnNotify, classes, ARRAYSIZE(classes), this, clientName,
                              &m_ril)))
    {
        m_ril = NULL;
        return FALSE;
    }

    DWORD notifications[ARRAYSIZE(Notifications)];
    memcpy(notifications, Notifications, sizeof(notifications));

    return Request("EnableNotifications", nullptr,
                   [&](LPVOID context)
                   {
                       return RIL_EnableNotifications(m_ril, context, notifications,
                                                      ARRAYSIZE(notifications));
                   });
}

void
CellManager::Disconnect()
{
    if (m_ril != NULL)
    {
        RIL_Deinitialize(m_ril);
        m_ril = NULL;
    }

    std::fill(std::begin(m_changing), std::end(m_changing), FALSE);

    for (std::vector<BYTE> &media : m_appliedMedia)
    {
        media.clear();
    }

    std::lock_guard<std::mutex> lock(m_lock);
    m_notifications.clear();

    //
    // Their answers will not come anymore
    //
    for (auto it = m_replies.begin(); it != m_replies.end();)
    {
        it = it->second.then ? m_replies.erase(it) : std::next(it);
    }
}

void
CellManager::Work()
{
    std::unique_lock<std::mutex> lock(m_lock);

    while (!m_exit)
    {
        BOOL connected = m_ril != NULL;

        DropLateReplies();

        lock.unlock();
        CheckWaiting();
        lock.lock();

        std::chrono::milliseconds wait = connected ? CheckInterval : ReconnectDelay;

        for (const auto &until : m_waitingUntil)
        {
            if (until.time_since_epoch().count() != 0)
            {
                wait = min(wait, std::chrono::duration_cast<std::chrono::milliseconds>(
                                     until - std::chrono::steady_clock::now()) +
                                     std::chrono::milliseconds(1));
            }
        }

        if (!m_changed.wait_for(lock, wait,
                                [&]
                                {
                                    return m_exit || !m_jobs.empty() ||
                                           (connected && !m_notifications.empty());
                                }))
        {
            //
            // Nothing for a while. Does the modem still answer? RILAdaptation may have been started
            // again.
            //
            lock.unlock();

            if (!connected)
            {
                connected = Connect() && Refresh(TRUE);
            }
            else
            {
                connected = Request("EnumerateSlots", nullptr, [&](LPVOID context)
                                    { return RIL_EnumerateSlots(m_ril, context); });
            }

            if (!connected)
            {
                Disconnect();
            }

            lock.lock();
            continue;
        }

        if (m_exit)
        {
            break;
        }

        if (!m_jobs.empty())
        {
            const std::function<void()> job = std::move(m_jobs.front());
            m_jobs.pop_front();

            lock.unlock();
            job();
            lock.lock();
            continue;
        }

        Notification notification = std::move(m_notifications.front());
        m_notifications.pop_front();

        lock.unlock();
        Handle(notification);
        lock.lock();
    }
}

void
CellManager::Handle(const Notification &notification)
{
    switch (notification.code)
    {
    case RIL_NOTIFY_REGSTATUSCHANGED:
        PublishRegistration(notification.data);
        break;

    case RIL_NOTIFY_SIGNALQUALITY:
        PublishSignal(notification.data);
        break;

    case RIL_NOTIFY_IMSSTATUS:
        PublishImsStatus(notification.data);
        break;

    case RIL_NOTIFY_PROVISION_STATUS:
        ShowActivation(notification.data);
        break;

    case RIL_NOTIFY_SYSTEMPREFSCHANGED:
    case RIL_NOTIFY_EXECUTORRFSTATE:
        for (DWORD executor = 0; executor < MaxExecutors; executor++)
        {
            if (m_present[executor])
            {
                ReadRadio(executor, FALSE);
                ReadPreferences(executor);
            }
        }
        break;

    case RIL_NOTIFY_SLOTINFOCHANGED:
    case RIL_NOTIFY_CARDAPPREMOVED:
    case RIL_NOTIFY_CARDAPPADDED:
    case RIL_NOTIFY_RADIOCONFIGURATION:
    {
        //
        // A SIM card reports several of these at once
        //
        Sleep(500);

        {
            std::lock_guard<std::mutex> lock(m_lock);

            for (auto it = m_notifications.begin(); it != m_notifications.end();)
            {
                const BOOL same = it->code == RIL_NOTIFY_SLOTINFOCHANGED ||
                                  it->code == RIL_NOTIFY_CARDAPPREMOVED ||
                                  it->code == RIL_NOTIFY_CARDAPPADDED ||
                                  it->code == RIL_NOTIFY_RADIOCONFIGURATION;
                it = same ? m_notifications.erase(it) : it + 1;
            }
        }

        Refresh(FALSE);
        break;
    }

    default:
        break;
    }
}

//
// States
//

void
CellManager::Publish(DWORD executor,
                     const ULONG64 (&names)[MaxExecutors],
                     const void *data,
                     ULONG size)
{
    const BYTE *bytes = static_cast<const BYTE *>(data);
    std::vector<BYTE> content(bytes, bytes + size);
    auto last = m_published.find(names[executor]);

    if (last != m_published.end() && last->second == content)
    {
        return;
    }

    const NTSTATUS status = RtlPublishWnfStateData(names[executor], nullptr, data, size, nullptr);

    if (status < 0)
    {
        std::cout << "CellManager: state " << std::hex << names[executor] << " failed with "
                  << status << std::dec << std::endl;
        return;
    }

    m_published[names[executor]] = std::move(content);
}
