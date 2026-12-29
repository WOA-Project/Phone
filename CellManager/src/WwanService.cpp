/*++

Module Name:

    WwanService.cpp

Abstract:

    Implements the calls that CellManager made directly to WwanSvc in
    build 18908. The WWAN API now supplies the interfaces and profiles.

    The modem list tells CellManager when to register for notifications.
    The connection owns the client handle, subscriptions and work items
    for the lifetime of the service.

--*/

#include "pch.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <utility>

#include "CellService.h"
#include "WnfNames.h"
#include "WnfTypes.h"
#include "WwanService.h"
#include "..\executor\WwanExecutorLink.h"

using ATL::CComAutoCriticalSection;
using ATL::CComCritSecLock;

//
// wwapi.dll. The SDK does not declare these.
//
struct WWAN_NOTIFICATION_DATA
{
    ULONG source;                       // 0x00
    ULONG code;                         // 0x04
    GUID interfaceId;                   // 0x08
    ULONG dataSize;                     // 0x18
    void *data;                         // 0x20
};
static_assert(FIELD_OFFSET(WWAN_NOTIFICATION_DATA, data) == 0x20, "WWAN_NOTIFICATION_DATA");

typedef VOID(WINAPI *WWAN_NOTIFICATION_CALLBACK)(WWAN_NOTIFICATION_DATA *notification, void *context);

extern "C"
{
DWORD WINAPI WwanOpenHandle(DWORD clientVersion, void *reserved, DWORD *negotiatedVersion, HANDLE *client);
DWORD WINAPI WwanCloseHandle(HANDLE client, void *reserved);
VOID WINAPI WwanFreeMemory(void *memory);

DWORD WINAPI WwanQueryInterface(
    HANDLE client, const GUID *interfaceId, WWAN_INTF_OPCODE opcode, void *reserved, DWORD *dataSize, void **data,
    DWORD *requestId, DWORD *reasonCode);

DWORD WINAPI WwanSetInterface(
    HANDLE client, const GUID *interfaceId, WWAN_INTF_OPCODE opcode, DWORD dataSize, const void *data,
    DWORD *requestId, DWORD *reasonCode, void *reserved);

DWORD WINAPI WwanRegisterNotification(
    HANDLE client, DWORD source, WWAN_NOTIFICATION_CALLBACK callback, void *context, void *reserved,
    DWORD *previousSource);

DWORD WINAPI WwanSearchProfile(HANDLE client, GUID *interfaceId, PCWSTR xml, WWAN_PROFILE_INFO *profileInfo);

DWORD WINAPI WwanSetProfile(
    HANDLE client, const GUID *interfaceId, DWORD flags, PCWSTR xml, PCWSTR reserved1, BOOL overwrite,
    DWORD *requestId, void *reserved2, void *reserved3, WWAN_PROFILE_INVALID_REASON *invalidReason);
}

namespace
{
const DWORD WwanApiVersion = 1;
const DWORD WwanNotificationSourceMsm = 2;

//
// Sent when a program switched the radio, not when the radio changed by itself.
// The data starts with the state before and the state that was asked for.
//
const ULONG WwanNotificationRadioStateRequested = 0x1D;

//
// Sent when the modem suspends data. The data is the state from the driver.
//
const ULONG WwanNotificationDataSuspensionChanged = 0x39;

//
// Sent when the data connection, or where it may roam, was switched. The data
// is what WWAN_INTF_OPCODE_PROFILE_SET_ENABLEMENT and _ROAM_CONTROL return.
//
const ULONG WwanNotificationDataEnablementChanged = 0x48;
const ULONG WwanNotificationRoamControlChanged = 0x49;

const ULONG WwanRadioOn = 1;

struct WNF_READ_CONTEXT
{
    void *buffer;
    ULONG bufferSize;
    bool read;
};

NTSTATUS NTAPI ReadStateCallback(
    WNF_STATE_NAME, WNF_CHANGE_STAMP, PWNF_TYPE_ID, PVOID context, const VOID *buffer, ULONG bufferSize)
{
    WNF_READ_CONTEXT *readContext = static_cast<WNF_READ_CONTEXT *>(context);

    if (bufferSize == readContext->bufferSize)
    {
        CopyMemory(readContext->buffer, buffer, bufferSize);
        readContext->read = true;
    }
    return STATUS_SUCCESS;
}

template <typename Type>
bool ReadState(WNF_STATE_NAME stateName, Type& value)
{
    WNF_CHANGE_STAMP changeStamp = 0;
    WNF_READ_CONTEXT context = {&value, sizeof(value), false};

    return NT_SUCCESS(RtlQueryWnfStateData(&changeStamp, stateName, ReadStateCallback, &context, nullptr)) &&
           context.read;
}

class WwanConnection
{
    //
    // Stop waits for each call and notification that entered before it
    // closed the connection to new requests. A call stays active until
    // it has finished closing any stale handle.
    //

    class Activity
    {
    public:
        explicit Activity(WwanConnection& owner) : m_owner(owner)
        {
            std::lock_guard<std::mutex> lock(owner.m_gate);

            if (!owner.m_closing)
            {
                ++owner.m_active;
                m_entered = true;
            }
        }

        ~Activity()
        {
            if (m_entered)
            {
                std::lock_guard<std::mutex> lock(m_owner.m_gate);

                if (--m_owner.m_active == 0)
                {
                    m_owner.m_idle.notify_all();
                }
            }
        }

        Activity(const Activity&) = delete;
        Activity& operator=(const Activity&) = delete;

        explicit operator bool() const { return m_entered; }

    private:
        WwanConnection& m_owner;
        bool m_entered = false;
    };

public:
    HRESULT Prepare();
    HRESULT Start();
    void Stop();

    ULONG SetInterface(const GUID& interfaceId, WWAN_INTF_OPCODE opcode, ULONG dataSize, const BYTE *data, bool wait);

    //
    // Serialize calls on the client handle. Report ERROR_NOT_READY to
    // the callers while WwanSvc is restarting.
    //

    template <typename Function>
    ULONG Call(Function&& function)
    {
        Activity activity(*this);

        if (!activity)
        {
            return ERROR_NOT_READY;
        }

        CComCritSecLock<CComAutoCriticalSection> lock(m_lock);

        //
        // Stop may have begun while this call waited for the handle.
        // In that case leave the handle closed.
        //

        if (m_closing)
        {
            return ERROR_NOT_READY;
        }

        ULONG error = Open();

        if (error == ERROR_SUCCESS)
        {
            error = function(m_client);
        }

        if ((error == ERROR_SERVICE_NOT_ACTIVE) || (error == ERROR_INVALID_HANDLE))
        {
            //
            // WwanCloseHandle can wait for a notification that calls us
            // back. Detach the handle before releasing the lock.
            //

            HANDLE stale = std::exchange(m_client, nullptr);
            lock.Unlock();

            if (stale != nullptr)
            {
                WwanCloseHandle(stale, nullptr);
            }

            error = ERROR_NOT_READY;
        }

        return error;
    }

    bool FindInterface(const GUID& interfaceId, ULONG *modemIndex, ULONG *executorIndex);

private:
    struct Request
    {
        GUID interfaceId;
        WWAN_INTF_OPCODE opcode;
        std::vector<BYTE> data;
    };

    void Unsubscribe(PVOID& subscription);
    static void CloseWork(PTP_WORK work);

    ULONG Open();
    void OnNotification(const WWAN_NOTIFICATION_DATA& notification);
    void OnRadioStateRequested(const WWAN_NOTIFICATION_DATA& notification);
    void OnDataSuspension(const WWAN_NOTIFICATION_DATA& notification);
    void FollowExecutors();
    void OnExecutorState(ULONG canState);
    void RequestPower(MODEMPOWERSTATE powerState);
    void RunRequest();

    static NTSTATUS NTAPI ObjectListCallback(
        WNF_STATE_NAME, WNF_CHANGE_STAMP, PWNF_TYPE_ID, PVOID context, const VOID *buffer, ULONG bufferSize);

    static NTSTATUS NTAPI ExecutorStateCallback(
        WNF_STATE_NAME, WNF_CHANGE_STAMP, PWNF_TYPE_ID, PVOID context, const VOID *buffer, ULONG bufferSize);

    static VOID CALLBACK ConnectCallback(PTP_CALLBACK_INSTANCE, PVOID context, PTP_WORK);
    static VOID CALLBACK PowerCallback(PTP_CALLBACK_INSTANCE, PVOID context, PTP_WORK);
    static VOID CALLBACK RequestCallback(PTP_CALLBACK_INSTANCE, PVOID context, PTP_WORK);
    static VOID WINAPI NotificationCallback(WWAN_NOTIFICATION_DATA *notification, void *context);
    static VOID NTAPI UnsubscribedCallback(PVOID context) { SetEvent(static_cast<HANDLE>(context)); }

    CComAutoCriticalSection m_lock;         // the handle and the calls with it
    HANDLE m_client = nullptr;

    CComAutoCriticalSection m_modemLock;
    WWAN_MODEM_LIST m_modems = {};

    //
    // The same lock protects entry to the connection and submission of
    // work. Stop releases it before waiting for calls or callbacks.
    //

    std::mutex m_gate;
    std::condition_variable m_idle;
    unsigned m_active = 0;
    std::atomic<bool> m_closing{true};
    std::deque<Request> m_requests;

    volatile LONG m_requestedPower = 0;     // MODEMPOWERSTATE, the last one counts

    HANDLE m_unsubscribed = nullptr;
    CComAutoCriticalSection m_subscriptionLock;
    PVOID m_subscription = nullptr;
    PVOID m_executorSubscriptions[CELL_MAX_CANS] = {};

    PTP_WORK m_connectWork = nullptr;
    PTP_WORK m_requestWork = nullptr;
    PTP_WORK m_powerWork = nullptr;
};

WwanConnection g_wwanConnection;

//
// CellService can use the WWAN API before it is ready to receive modem
// notifications. Start installs the subscriptions later.
//

HRESULT WwanConnection::Prepare()
{
    std::lock_guard<std::mutex> lock(m_gate);

    if (m_unsubscribed != nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_BUSY);
    }

    //
    // Reserve the event here so shutdown can wait for WNF callbacks
    // even if it cannot allocate another handle.
    //

    m_unsubscribed = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    if (m_unsubscribed == nullptr)
    {
        return HResultFromLastError();
    }

    m_closing = false;

    return S_OK;
}

HRESULT WwanConnection::Start()
{
    if (m_closing)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }

    if (m_connectWork != nullptr)
    {
        return S_FALSE;
    }

    //
    // WNF can deliver the first modem list as soon as we subscribe.
    // Start the executor and create the work items first.
    //

    HRESULT hr = WwanExecutorLinkStart();

    if (FAILED(hr))
    {
        return hr;
    }

    {
        std::lock_guard<std::mutex> lock(m_gate);

        m_connectWork = CreateThreadpoolWork(ConnectCallback, this, nullptr);

        if (m_connectWork == nullptr)
        {
            return HResultFromLastError();
        }

        m_requestWork = CreateThreadpoolWork(RequestCallback, this, nullptr);

        if (m_requestWork == nullptr)
        {
            return HResultFromLastError();
        }

        m_powerWork = CreateThreadpoolWork(PowerCallback, this, nullptr);

        if (m_powerWork == nullptr)
        {
            return HResultFromLastError();
        }
    }

    PVOID subscription = nullptr;
    NTSTATUS status = RtlSubscribeWnfStateChangeNotification(
        &subscription, WNF_WWAN_OBJECT_LIST, 0, ObjectListCallback, this, nullptr, 0, 0);

    if (!NT_SUCCESS(status))
    {
        return HRESULT_FROM_NT(status);
    }

    m_subscription = subscription;

    return S_OK;
}

//
// Stop removes one subscription at a time. Each completion signals the
// same auto-reset event after the last callback for that subscription.
//

void WwanConnection::Unsubscribe(PVOID& subscription)
{
    if (subscription == nullptr)
    {
        return;
    }

    NTSTATUS status = RtlUnsubscribeWnfNotificationWithCompletionCallback(
        subscription, UnsubscribedCallback, m_unsubscribed);

    if (!NT_SUCCESS(status))
    {
        WwanLog::Error("WwanConnection::Unsubscribe", nullptr, L"WNF unsubscribe failed (0x%08X)", status);
        return;
    }

    if (WaitForSingleObject(m_unsubscribed, INFINITE) != WAIT_OBJECT_0)
    {
        WwanLog::Error("WwanConnection::Unsubscribe", nullptr, L"Completion wait failed (%lu)", GetLastError());
        return;
    }

    subscription = nullptr;
}

void WwanConnection::CloseWork(PTP_WORK work)
{
    if (work != nullptr)
    {
        WaitForThreadpoolWorkCallbacks(work, TRUE);
        CloseThreadpoolWork(work);
    }
}

//
// ServiceMain serializes Prepare, Start and Stop. Stop also handles a
// partially initialized connection if startup fails.
//

void WwanConnection::Stop()
{
    PTP_WORK connectWork, requestWork, powerWork;

    //
    // Reject new requests and detach all three work items under the
    // same lock that callbacks take before submitting work.
    //

    {
        std::lock_guard<std::mutex> lock(m_gate);

        if (m_closing.exchange(true))
        {
            return;
        }

        connectWork = std::exchange(m_connectWork, nullptr);
        requestWork = std::exchange(m_requestWork, nullptr);
        powerWork = std::exchange(m_powerWork, nullptr);

        m_requests.clear();
        InterlockedExchange(&m_requestedPower, 0);
    }

    //
    // Only the connect callback adds executor subscriptions. Wait for
    // it to finish before walking the subscription array.
    //

    Unsubscribe(m_subscription);
    CloseWork(connectWork);

    bool unsubscribed = (m_subscription == nullptr);

    for (PVOID& subscription : m_executorSubscriptions)
    {
        Unsubscribe(subscription);
        unsubscribed = unsubscribed && (subscription == nullptr);
    }

    CloseWork(requestWork);
    CloseWork(powerWork);

    //
    // Synchronous callers and WWAN notifications can still be active
    // after the thread pool has finished. Close the handle outside both
    // locks once the last caller has left.
    //

    {
        std::unique_lock<std::mutex> lock(m_gate);
        m_idle.wait(lock, [this] { return m_active == 0; });
    }

    HANDLE client = std::exchange(m_client, nullptr);

    if (client != nullptr)
    {
        WwanCloseHandle(client, nullptr);
    }

    WwanExecutorLinkStop();

    {
        CComCritSecLock<CComAutoCriticalSection> lock(m_modemLock);
        m_modems = {};
    }

    //
    // If WNF could still deliver an earlier notification, retain the
    // event so Prepare refuses to reopen the connection.
    //

    if (unsubscribed)
    {
        CloseHandle(m_unsubscribed);
        m_unsubscribed = nullptr;
    }
}

ULONG WwanConnection::Open()
{
    if (m_client != nullptr)
    {
        return ERROR_SUCCESS;
    }

    DWORD version = 0;
    ULONG error = WwanOpenHandle(WwanApiVersion, nullptr, &version, &m_client);
    if (error != ERROR_SUCCESS)
    {
        m_client = nullptr;
    }
    return error;
}

//
// WwanSvc publishes the list as it discovers modems. A new list also
// gives us a chance to register again after WwanSvc has restarted.
//

NTSTATUS NTAPI WwanConnection::ObjectListCallback(
    WNF_STATE_NAME, WNF_CHANGE_STAMP, PWNF_TYPE_ID, PVOID context, const VOID *buffer, ULONG bufferSize)
{
    WwanConnection *connection = static_cast<WwanConnection *>(context);
    Activity activity(*connection);

    if (activity && (buffer != nullptr) && (bufferSize >= sizeof(WWAN_MODEM_LIST)))
    {
        CComCritSecLock<CComAutoCriticalSection> lock(connection->m_modemLock);

        CopyMemory(&connection->m_modems, buffer, sizeof(connection->m_modems));
        const WWAN_MODEM_LIST modems = connection->m_modems;

        lock.Unlock();

        std::lock_guard<std::mutex> gate(connection->m_gate);

        if (!connection->m_closing && (connection->m_connectWork != nullptr))
        {
            WwanExecutorLinkOnModemList(modems);
            SubmitThreadpoolWork(connection->m_connectWork);
        }
    }

    return STATUS_SUCCESS;
}

VOID CALLBACK WwanConnection::ConnectCallback(PTP_CALLBACK_INSTANCE, PVOID context, PTP_WORK)
{
    WwanConnection *connection = static_cast<WwanConnection *>(context);

    connection->FollowExecutors();

    //
    // The handle of a service that was restarted fails the first time.
    //
    for (int attempt = 0; attempt < 2; attempt++)
    {
        ULONG error = connection->Call([connection](HANDLE client) {
            DWORD previousSource = 0;
            return WwanRegisterNotification(
                client, WwanNotificationSourceMsm, NotificationCallback, connection, nullptr, &previousSource);
        });
        if (error == ERROR_SUCCESS)
        {
            break;
        }
    }
}

VOID WINAPI WwanConnection::NotificationCallback(WWAN_NOTIFICATION_DATA *notification, void *context)
{
    WwanConnection *connection = static_cast<WwanConnection *>(context);
    Activity activity(*connection);

    if (activity && (notification != nullptr))
    {
        connection->OnNotification(*notification);
    }
}

//
// With two executors each has its own radio, and the modem follows them.
//
void WwanConnection::FollowExecutors()
{
    CComCritSecLock<CComAutoCriticalSection> lock(m_modemLock);
    bool twoExecutors = false;
    for (const WWAN_MODEM_ENTRY& modem : m_modems.entries)
    {
        twoExecutors = twoExecutors || (modem.executorCount > 1);
    }
    lock.Unlock();

    if (!twoExecutors)
    {
        return;
    }

    const WNF_STATE_NAME stateNames[CELL_MAX_CANS] = {WNF_CELL_CAN_STATE_CAN0, WNF_CELL_CAN_STATE_CAN1};

    //
    // Two changes to the modem list can run connect callbacks at the
    // same time. Subscribe once for each executor, retrying any failed
    // subscriptions on the next change.
    //

    CComCritSecLock<CComAutoCriticalSection> subscriptions(m_subscriptionLock);

    for (ULONG i = 0; (i < CELL_MAX_CANS) && !m_closing; i++)
    {
        if (m_executorSubscriptions[i] == nullptr)
        {
            PVOID subscription = nullptr;

            if (NT_SUCCESS(RtlSubscribeWnfStateChangeNotification(
                    &subscription, stateNames[i], 0, ExecutorStateCallback, this, nullptr, 0, 0)))
            {
                m_executorSubscriptions[i] = subscription;
            }
        }
    }
}

NTSTATUS NTAPI WwanConnection::ExecutorStateCallback(
    WNF_STATE_NAME, WNF_CHANGE_STAMP, PWNF_TYPE_ID, PVOID context, const VOID *buffer, ULONG bufferSize)
{
    WwanConnection *connection = static_cast<WwanConnection *>(context);
    Activity activity(*connection);

    if (activity && (buffer != nullptr) && (bufferSize == sizeof(ULONG)))
    {
        connection->OnExecutorState(*static_cast<const ULONG *>(buffer));
    }

    return STATUS_SUCCESS;
}

//
// The original asks the other executors whether their radio is on, but they all
// answer with the state of the modem. So the modem only stays off here, an
// executor that is switched off never switches it off.
//
// The executor does this itself, and the requests for the radio reach it.
//
void WwanConnection::OnExecutorState(ULONG canState)
{
    if (WwanExecutorLinkIsActive())
    {
        return;
    }
    if (canState == CAN_STATE_IDLE)
    {
        RequestPower(MODEM_POWER_ON);
    }
    else if (canState == CAN_STATE_OFF)
    {
        ULONG modemState = MODEM_POWER_OFF;
        ReadState(WNF_CELL_POWER_STATE_MODEM0, modemState);
        RequestPower((modemState != MODEM_POWER_OFF) ? MODEM_POWER_ON : MODEM_POWER_OFF);
    }
}

//
// SetPowerState waits for the service, which may be waiting for a call here.
// That is why it has its own work.
//

void WwanConnection::RequestPower(MODEMPOWERSTATE powerState)
{
    std::lock_guard<std::mutex> lock(m_gate);

    if (!m_closing && (m_powerWork != nullptr))
    {
        InterlockedExchange(&m_requestedPower, powerState);
        SubmitThreadpoolWork(m_powerWork);
    }
}

VOID CALLBACK WwanConnection::PowerCallback(PTP_CALLBACK_INSTANCE, PVOID context, PTP_WORK)
{
    WwanConnection *connection = static_cast<WwanConnection *>(context);
    LONG powerState = InterlockedExchange(&connection->m_requestedPower, 0);

    if ((powerState == 0) || connection->m_closing)
    {
        return;
    }

    CellService *cellService = CellService::GetServiceInstance();
    WNF_CELL_MODEM_CONFIG_TYPE config;

    if ((cellService != nullptr) && ReadModemConfig(config))
    {
        cellService->SetPowerState(config.ModemId, (MODEMPOWERSTATE)powerState, PowerStateChangeReason_UserChoice);
    }
}

void WwanConnection::OnRadioStateRequested(const WWAN_NOTIFICATION_DATA& notification)
{
    ULONG modemIndex = 0;
    ULONG executorIndex = 0;

    if (!WwanExecutorLinkIsActive() && (notification.data != nullptr) &&
        (notification.dataSize >= 2 * sizeof(ULONG)) &&
        FindInterface(notification.interfaceId, &modemIndex, &executorIndex))
    {
        ULONG requested = static_cast<const ULONG *>(notification.data)[1];
        RequestPower((requested == WwanRadioOn) ? MODEM_POWER_ON : MODEM_POWER_OFF);
    }
}

//
// The driver of a phone modem reports with the extension for Windows Phone that
// data has to wait, for example during a call. State 0 is suspended.
//
void WwanConnection::OnDataSuspension(const WWAN_NOTIFICATION_DATA& notification)
{
    ULONG modemIndex = 0;
    ULONG executorIndex = 0;

    if ((notification.data == nullptr) || (notification.dataSize < sizeof(ULONG)) ||
        !FindInterface(notification.interfaceId, &modemIndex, &executorIndex))
    {
        return;
    }

    CellService *cellService = CellService::GetServiceInstance();
    if (cellService != nullptr)
    {
        cellService->OnDataSuspensionChanged(executorIndex, *static_cast<const ULONG *>(notification.data) == 0);
    }
}

//
// CWwanDataExecutor::SetEnablementPolicy and SetRoamControlPolicy told CellManager
// themselves. Only the profiles for the Internet count.
//
void WwanConnection::OnNotification(const WWAN_NOTIFICATION_DATA& notification)
{
    if (notification.code == WwanNotificationRadioStateRequested)
    {
        OnRadioStateRequested(notification);
        return;
    }
    if (notification.code == WwanNotificationDataSuspensionChanged)
    {
        OnDataSuspension(notification);
        return;
    }

    bool enablement = (notification.code == WwanNotificationDataEnablementChanged);

    if ((!enablement && (notification.code != WwanNotificationRoamControlChanged)) || (notification.data == nullptr) ||
        (notification.dataSize < sizeof(WWAN_PROFILE_SET_STATE_LIST)))
    {
        return;
    }

    ULONG modemIndex = 0;
    ULONG executorIndex = 0;
    if (!FindInterface(notification.interfaceId, &modemIndex, &executorIndex))
    {
        return;
    }

    const WWAN_PROFILE_SET_STATE_LIST *list = static_cast<const WWAN_PROFILE_SET_STATE_LIST *>(notification.data);
    ULONG count = min(
        list->count,
        (ULONG)((notification.dataSize - FIELD_OFFSET(WWAN_PROFILE_SET_STATE_LIST, states)) / sizeof(list->states[0])));

    for (ULONG i = 0; i < count; i++)
    {
        const WWAN_PROFILE_SET_STATE& entry = list->states[i];

        if ((entry.profileSet != WWAN_PROFILE_SET_GUID_INTERNET_AO) &&
            (entry.profileSet != WWAN_PROFILE_SET_GUID_ALL_HOST_PROFILES))
        {
            continue;
        }

        CellService *cellService = CellService::GetServiceInstance();
        if (cellService == nullptr)
        {
            return;
        }
        if (enablement)
        {
            cellService->OnDataEnabledChanged(executorIndex, entry.state != 0);
        }
        else if (entry.state <= RoamingAllowed)
        {
            cellService->OnDataRoamingChanged(executorIndex, (CellularDataRoamingSetting)entry.state);
        }
        return;
    }
}

bool WwanConnection::FindInterface(const GUID& interfaceId, ULONG *modemIndex, ULONG *executorIndex)
{
    CComCritSecLock<CComAutoCriticalSection> lock(m_modemLock);

    for (const WWAN_MODEM_ENTRY& modem : m_modems.entries)
    {
        for (ULONG i = 0; i < min(modem.executorCount, (ULONG)ARRAYSIZE(modem.interfaceIds)); i++)
        {
            if (modem.interfaceIds[i] == interfaceId)
            {
                *modemIndex = modem.modemIndex;
                *executorIndex = i;
                return true;
            }
        }
    }
    return false;
}

ULONG WwanConnection::SetInterface(
    const GUID& interfaceId, WWAN_INTF_OPCODE opcode, ULONG dataSize, const BYTE *data, bool wait)
{
    //
    // The phone modem executor handles packet service registration.
    //

    if (opcode == WWAN_INTF_OPCODE_PS_REGISTRATION_STATUS)
    {
        if ((dataSize != sizeof(BOOL)) || (data == nullptr))
        {
            return ERROR_INVALID_PARAMETER;
        }

        std::lock_guard<std::mutex> lock(m_gate);

        if (m_closing || (m_requestWork == nullptr))
        {
            return ERROR_NOT_READY;
        }

        WwanExecutorLinkSetRegistrationWanted(interfaceId, *reinterpret_cast<const BOOL *>(data));

        return ERROR_SUCCESS;
    }

    if (wait)
    {
        return Call([&](HANDLE client) {
            DWORD requestId = 0;
            DWORD reasonCode = 0;
            return WwanSetInterface(client, &interfaceId, opcode, dataSize, data, &requestId, &reasonCode, nullptr);
        });
    }

    //
    // The caller can release its buffer when we return. Copy the data
    // and submit the work before Stop can clear the queue.
    //

    std::lock_guard<std::mutex> lock(m_gate);

    if (m_closing || (m_requestWork == nullptr))
    {
        return ERROR_NOT_READY;
    }

    try
    {
        Request request{interfaceId, opcode, {}};

        if ((data != nullptr) && (dataSize != 0))
        {
            request.data.assign(data, data + dataSize);
        }

        m_requests.push_back(std::move(request));
    }
    catch (const std::exception&)
    {
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    SubmitThreadpoolWork(m_requestWork);

    return ERROR_SUCCESS;
}

VOID CALLBACK WwanConnection::RequestCallback(PTP_CALLBACK_INSTANCE, PVOID context, PTP_WORK)
{
    static_cast<WwanConnection *>(context)->RunRequest();
}

//
// Each callback services one request. Acquire the client lock before
// removing the first request so calls reach WwanSvc in queue order.
//

void WwanConnection::RunRequest()
{
    Call([this](HANDLE client) {
        std::unique_lock<std::mutex> lock(m_gate);

        if (m_requests.empty())
        {
            return (ULONG)ERROR_SUCCESS;
        }

        Request request = std::move(m_requests.front());
        m_requests.pop_front();

        lock.unlock();

        DWORD requestId = 0;
        DWORD reasonCode = 0;

        return (ULONG)WwanSetInterface(
            client, &request.interfaceId, request.opcode, (ULONG)request.data.size(),
            request.data.empty() ? nullptr : request.data.data(), &requestId, &reasonCode, nullptr);
    });
}
}

bool ReadModemConfig(WNF_CELL_MODEM_CONFIG_TYPE& config)
{
    WNF_CELL_SYSTEM_CONFIG_TYPE systemConfig;

    return ReadState(WNF_CELL_SYSTEM_CONFIG, systemConfig) && (systemConfig.ModemCount != 0) &&
           ReadState(systemConfig.ModemConfig[0], config);
}

HRESULT WwanServicePrepare()
{
    return g_wwanConnection.Prepare();
}

HRESULT WwanServiceConnect()
{
    HRESULT hr = g_wwanConnection.Start();

    if (FAILED(hr))
    {
        WwanServiceDisconnect();
    }

    return hr;
}

void WwanServiceDisconnect()
{
    g_wwanConnection.Stop();
}

ULONG WwanSapSetInterface(
    const WWAN_SAP *, const GUID *interfaceId, WWAN_INTF_OPCODE opcode, ULONG dataSize, const BYTE *data, ULONG *,
    ULONG *, BOOL wait)
{
    return g_wwanConnection.SetInterface(*interfaceId, opcode, dataSize, data, wait != FALSE);
}

ULONG WwanSapQueryInterface(
    const WWAN_SAP *, const GUID *interfaceId, WWAN_INTF_OPCODE opcode, ULONG *dataSize, BYTE **data, ULONG *, ULONG *)
{
    *dataSize = 0;
    *data = nullptr;

    return g_wwanConnection.Call([&](HANDLE client) {
        DWORD size = 0;
        DWORD requestId = 0;
        DWORD reasonCode = 0;
        void *memory = nullptr;

        ULONG error = WwanQueryInterface(
            client, interfaceId, opcode, nullptr, &size, &memory, &requestId, &reasonCode);
        if ((error == ERROR_SUCCESS) && (memory != nullptr))
        {
            //
            // The callers free it like memory of the service.
            //
            *data = static_cast<BYTE *>(WwanMemAlloc(size));
            if (*data != nullptr)
            {
                CopyMemory(*data, memory, size);
                *dataSize = size;
            }
            else
            {
                error = ERROR_NOT_ENOUGH_MEMORY;
            }
        }
        if (memory != nullptr)
        {
            WwanFreeMemory(memory);
        }
        return error;
    });
}

CWwanManager *CWwanManager::GetInstance()
{
    static CWwanManager instance;
    return &instance;
}

ULONG CWwanManager::GetModemExecIndexFromInterface(const GUID& interfaceId, ULONG *modemIndex, ULONG *executorIndex)
{
    return g_wwanConnection.FindInterface(interfaceId, modemIndex, executorIndex) ? ERROR_SUCCESS : ERROR_NOT_FOUND;
}

ULONG CWwanManager::SearchProfileHandler(GUID *interfaceId, PCWSTR xml, WWAN_PROFILE_INFO *profileInfo)
{
    return g_wwanConnection.Call(
        [&](HANDLE client) { return WwanSearchProfile(client, interfaceId, xml, profileInfo); });
}

ULONG CWwanManager::SetProfileHandler(
    const GUID *interfaceId, ULONG flags, PCWSTR xml, BOOL overwrite, void *, ULONG *,
    WWAN_PROFILE_INVALID_REASON *invalidReason)
{
    return g_wwanConnection.Call([&](HANDLE client) {
        DWORD requestId = 0;
        return WwanSetProfile(
            client, interfaceId, flags, xml, nullptr, overwrite, &requestId, nullptr, nullptr, invalidReason);
    });
}
