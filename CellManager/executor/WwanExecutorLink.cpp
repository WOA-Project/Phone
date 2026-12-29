/*++

Module Name:

    WwanExecutorLink.cpp

Abstract:

    The executor thread translates requests to the WWAN miniport into calls
    to the phone modem executor. Each request taken from the filter needs
    an answer, so the thread limits how long it waits for the modem.

    A service restart in the same process creates a new executor thread
    and a new set of events.

--*/

#include "pch.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <ifdef.h>
#include <winioctl.h>
#include "..\filter\inc\CellManagerFilterIo.h"
#include "CellService.h"
#include "ExecutorRetry.h"
#include "WwanExecutorLink.h"
#include "WwanExecutorRil.h"
#include "WwanService.h"

//
// netioapi.h does not go together with the headers of the other files.
//
extern "C" DWORD WINAPI ConvertInterfaceGuidToLuid(const GUID *interfaceGuid, NET_LUID *interfaceLuid);

namespace
{
//
// ntddndis.h and ndiswwan.h, which are only for drivers. Everything after the
// header is aligned to 4 bytes.
//
const ULONG OID_WWAN_RADIO_STATE = 0x0E010103;
const ULONG OID_WWAN_PIN = 0x0E010104;
const ULONG OID_WWAN_HOME_PROVIDER = 0x0E010106;
const ULONG OID_WWAN_VISIBLE_PROVIDERS = 0x0E010108;
const ULONG OID_WWAN_REGISTER_STATE = 0x0E010109;
const ULONG OID_WWAN_PACKET_SERVICE = 0x0E01010A;
const ULONG OID_WWAN_PIN_EX = 0x0E010121;

const ULONG NDIS_STATUS_WWAN_RADIO_STATE = 0x40041002;
const ULONG NDIS_STATUS_WWAN_PIN_INFO = 0x40041003;
const ULONG NDIS_STATUS_WWAN_HOME_PROVIDER = 0x40041005;
const ULONG NDIS_STATUS_WWAN_VISIBLE_PROVIDERS = 0x40041007;
const ULONG NDIS_STATUS_WWAN_REGISTER_STATE = 0x40041008;

struct NDIS_HEADER
{
    UCHAR Type;
    UCHAR Revision;
    USHORT Size;
};

const UCHAR NDIS_OBJECT_TYPE_DEFAULT = 0x80;

struct ANSWER_START
{
    NDIS_HEADER Header;
    ULONG Status;
};
static_assert(sizeof(ANSWER_START) == 8, "ANSWER_START");

//
// The WWAN service gave the CAN of an adapter with its interface object, which the
// settings of Windows go by. ModemSettings.dll puts it back there from this key. It
// is gone with the next start of Windows.
//
const WCHAR PhoneAdaptersKey[] = L"SYSTEM\\CurrentControlSet\\Services\\CellManager\\PhoneAdapters";

void PublishPhoneAdapter(const GUID& interfaceId, const GUID& canId)
{
    WCHAR id[40];
    StringFromGUID2(interfaceId, id, ARRAYSIZE(id));
    HKEY key;
    LSTATUS error = RegCreateKeyExW(
        HKEY_LOCAL_MACHINE, (std::wstring(PhoneAdaptersKey) + L"\\" + id).c_str(), 0, nullptr, REG_OPTION_VOLATILE,
        KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error == ERROR_SUCCESS)
    {
        const int length = StringFromGUID2(canId, id, ARRAYSIZE(id));
        error = RegSetValueExW(
            key, L"CanId", 0, REG_SZ, reinterpret_cast<const BYTE *>(id), static_cast<DWORD>(length * sizeof(WCHAR)));
        RegCloseKey(key);
    }
    if (error != ERROR_SUCCESS)
    {
        WwanLog::Error("PublishPhoneAdapter", nullptr, L"Error = [%d]", error);
    }
}

//
// The state in NDIS_WWAN_REGISTRATION_STATE is 4 bytes shorter than ours, the
// one in NDIS_WWAN_PACKET_SERVICE_STATE does not have the frequency range.
//
const ULONG NdisRegistrationStateSize = FIELD_OFFSET(_WWAN_REGISTRATION_STATE, unknownCC);
const ULONG NdisPacketServiceSize = FIELD_OFFSET(_WWAN_PACKET_SERVICE, FrequencyRange);

struct SET_RADIO_STATE
{
    NDIS_HEADER Header;
    _WWAN_RADIO Radio;
};

enum REGISTER_ACTION : ULONG
{
    RegisterActionAutomatic = 0,
    RegisterActionManual = 1
};

struct SET_REGISTER_STATE
{
    NDIS_HEADER Header;
    WCHAR ProviderId[WWAN_PROVIDERID_LEN];
    ULONG Action;
    ULONG DataClass;
};
static_assert(sizeof(SET_REGISTER_STATE) == 0x1C, "SET_REGISTER_STATE");

//
// The two PINs follow. In OID_WWAN_PIN they have the length of Windows 7. After
// those of OID_WWAN_PIN_EX comes the rest of _WWAN_PIN_ACTION, which wwansvc
// sends along: whether to let the user enter the PIN. wwansvc looked at that
// itself until 22000. Since 22463 it does not, and sends an empty PIN.
//
struct SET_PIN
{
    NDIS_HEADER Header;
    _WWAN_PIN_TYPE PinType;
    _WWAN_PIN_OPERATION PinOperation;
};

//
// The executor keeps a PIN in the string object itself, which has room for 15.
//
const ULONG MaxPinLength = 15;
const ULONG LegacyPinLength = 12;
static_assert(
    sizeof(SET_PIN) + 2 * WWAN_PIN_LEN * sizeof(WCHAR) == sizeof(NDIS_HEADER) + offsetof(_WWAN_PIN_ACTION, LaunchApp),
    "SET_PIN");

struct WWAN_LIST_HEADER
{
    ULONG ElementType;
    ULONG ElementCount;
};

const ULONG WwanStructProvider = 2;

const ULONG WWAN_PROVIDER_STATE_FORBIDDEN = 0x2;
const ULONG WWAN_PROVIDER_STATE_VISIBLE = 0x8;
const ULONG WWAN_PROVIDER_STATE_REGISTERED = 0x10;

const ULONG WWAN_STATUS_INVALID_PARAMETERS = 0xC0040016;

//
// The version most drivers of phones have, if the filter came too late to see
// it. From this version on, the WWAN service makes it an interface of type 3.
//
const _WWAN_DRIVER_CAPS CommonDriverCaps = {2, 155, 0};

//
// The turn of the provisioning after which the settings of the operator are
// complete.
//
const ULONG ProvisioningTurnComplete = 7;

const ULONGLONG CardWait = 5 * 1000;                // for the state of the card
const ULONGLONG PinWait = 60 * 1000;
const ULONGLONG ScanWait = 5 * 60 * 1000;
const DWORD CheckInterval = 1000;

//
// Those of the driver are dropped only for the radio: it is the RIL that
// switches it. Of the registration and the packet service, which the driver
// looks after, the executor gets copies.
//
const CMF_CLAIM Claims[] =
{
    {OID_WWAN_PIN, CMF_CLAIM_QUERY | CMF_CLAIM_SET},
    {OID_WWAN_PIN_EX, CMF_CLAIM_QUERY | CMF_CLAIM_SET},
    {OID_WWAN_RADIO_STATE, CMF_CLAIM_QUERY | CMF_CLAIM_SET | CMF_CLAIM_INDICATIONS},
    {OID_WWAN_VISIBLE_PROVIDERS, CMF_CLAIM_QUERY},
    {OID_WWAN_HOME_PROVIDER, CMF_CLAIM_QUERY},
    {OID_WWAN_REGISTER_STATE, CMF_CLAIM_SET | CMF_CLAIM_COPY},
    {OID_WWAN_PACKET_SERVICE, CMF_CLAIM_COPY}
};

//
// Before the RIL has started, the executor only listens.
//
const CMF_CLAIM EarlyClaims[] =
{
    {OID_WWAN_REGISTER_STATE, CMF_CLAIM_COPY},
    {OID_WWAN_PACKET_SERVICE, CMF_CLAIM_COPY}
};

class ExecutorLink : public IWwanExecutorSink
{
public:
    HRESULT Start();
    void Stop();
    void OnModemList(const WWAN_MODEM_LIST& modems);
    void SetRegistrationWanted(const GUID& interfaceId, BOOL wanted);

    bool IsActive() const
    {
        return m_isActive;
    }

    //
    // IWwanExecutorSink
    //
    void SendNotification(
        ULONG destination, ULONG notificationCode, const GUID& interfaceId, ULONG headerSize, const void *header,
        ULONG dataSize, const void *data) override;
    ULONG QueueWnfMessage(
        const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize) override;
    ULONG SendRequest(
        const GUID& interfaceId, ULONG code, WWAN_SETQUERY_TYPE type, const WWAN_REQUEST_CONTEXT& context,
        ULONG dataSize, const void *data, ULONGLONG *requestHandle, int timeout) override;

    //
    // The executor only needs these for the description of the interface that
    // the clients of the service got. Now the service makes its own.
    //
    bool GetRequestContext(ULONGLONG, WWAN_REQUEST_CONTEXT *, ULONG *) override
    {
        return false;
    }

    ULONG GetConnectionObject(const GUID&, ULONG *, _WWAN_CONNECTION_ISTREAM_DATA **) override
    {
        return ERROR_NOT_FOUND;
    }

    bool IsActivated(const GUID&) override
    {
        return false;
    }

    bool IsDataActive(const GUID&) override
    {
        return false;
    }

    ULONG QueueTimeExpiredEvent(const GUID& interfaceId, ULONG destination, ULONG timerId) override;

    void GetPacketService(const GUID& interfaceId, _WWAN_PACKET_SERVICE& packetService) override;

    //
    // The data part is still in the WWAN service and gets these states itself.
    //
    void OnCanConfigurationChange(const GUID&, const WNF_CELL_CAN_CONFIGURATION_TYPE *) override
    {
    }

    void OnCanImsiChange(const GUID&, const WNF_CELL_IMSI_TYPE *) override
    {
    }

    void OnCanRegistrationChange(const GUID&, const WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE *) override
    {
    }

    bool OnMVProvTurnComplete(const GUID&, bool hasDetails, const ULONG *turn) override
    {
        return !hasDetails || (turn[0] == ProvisioningTurnComplete);
    }

    bool GetImsRoaming(const GUID&, ULONG *) override
    {
        return false;
    }

private:
    struct Interface
    {
        GUID Id;
        ULONGLONG Luid;
        std::shared_ptr<CWwanExecutorRil> Executor;
        _WWAN_REGISTRATION_STATE Registration;      // the last one of the driver
        bool HasRegistration;
        _WWAN_PACKET_SERVICE PacketService;
    };

    //
    // A request that waits for something.
    //
    enum PendingType
    {
        PendingCard,
        PendingPin,
        PendingScan
    };

    struct Pending
    {
        PendingType Type;
        ULONGLONG RequestId;
        GUID InterfaceId;
        _WWAN_PIN_OPERATION PinOperation;
        ULONGLONG Started;
        ULONGLONG Deadline;
    };

    static DWORD WINAPI ThreadProc(PVOID context);
    void CloseEvents();
    void Post(ULONGLONG generation, std::function<void()>&& work);
    void Run();
    void RunWork();

    bool OpenFilter();
    void CloseFilter();
    bool StartWait();
    bool FinishWait();
    ULONG Control(ULONG code, const void *data, ULONG size, void *output = nullptr, ULONG outputSize = 0);
    ULONG Claim(const CMF_CLAIM *claims, ULONG count);
    bool QueryAdapter(ULONGLONG luid, CMF_ADAPTER& adapter);
    bool IsPhoneModem(const WWAN_MODEM_ENTRY& entry);
    bool HasLostClaims();

    void FollowModem();
    void Attach(const WWAN_MODEM_ENTRY& entry);
    void Detach();
    Interface *FindInterface(const GUID& interfaceId);

    void OnWnf(const GUID& target, WNF_STATE_NAME stateName, const std::vector<BYTE>& data);
    void OnNotification(ULONG code, const GUID& interfaceId, const std::vector<BYTE>& data);
    void OnRegistration(Interface& entry);

    void OnFilterRequest(const CMF_REQUEST& request);
    void OnCopy(Interface& entry, const CMF_REQUEST& request);
    void OnPinQuery(Interface& entry, const CMF_REQUEST& request);
    void OnPinSet(Interface& entry, const CMF_REQUEST& request);
    void OnRadio(Interface& entry, const CMF_REQUEST& request);
    void OnScan(Interface& entry, const CMF_REQUEST& request);
    void OnRegister(Interface& entry, const CMF_REQUEST& request);
    void OnHomeProvider(Interface& entry, const CMF_REQUEST& request);

    void CheckPending();
    void AnswerCard(const Pending& pending, bool expired, bool *answered);
    void AnswerOperators(const GUID& interfaceId, const WNF_CELL_OPERATOR_LIST_TYPE& operators);

    void Answer(
        ULONGLONG requestId, ULONGLONG luid, ULONG statusCode, UCHAR revision, USHORT headerSize, ULONG status,
        const void *data, ULONG dataSize);
    void AnswerPin(ULONGLONG requestId, ULONG status, const _WWAN_PIN_INFO& pinInfo);
    void AnswerRadio(ULONGLONG requestId, ULONGLONG luid, ULONG status, const _WWAN_RADIO_STATE& radioState);
    void AnswerProviders(ULONGLONG requestId, ULONG status, const std::vector<_WWAN_PROVIDER>& providers);

    HANDLE m_thread = nullptr;
    HANDLE m_stop = nullptr;
    HANDLE m_workReady = nullptr;
    std::atomic<bool> m_isActive{false};

    //
    // The lock protects the queue and the handle used to wake the thread.
    // A callback reads the generation before copying the modem's answer.
    //
    std::mutex m_lock;
    std::atomic<ULONGLONG> m_generation{1};
    std::deque<std::function<void()>> m_work;

    //
    // Only for the thread.
    //
    HANDLE m_filter = INVALID_HANDLE_VALUE;
    OVERLAPPED m_wait = {};
    HANDLE m_waitDone = nullptr;
    HANDLE m_controlDone = nullptr;
    bool m_isWaiting = false;
    CMF_REQUEST m_request = {};

    WWAN_MODEM_LIST m_modems = {};
    ExecutorRetry m_retry;
    bool m_isModemListNew = false;
    bool m_isAttached = false;
    WNF_CELL_MODEM_CONFIG_TYPE m_modemConfig = {};
    std::unique_ptr<CWwanModem> m_modem;
    std::vector<Interface> m_interfaces;
    std::vector<Pending> m_pending;
    std::map<GUID, BOOL, GuidLessThan> m_registrationWanted;
};

ExecutorLink g_link;

//
// Thread
//
HRESULT ExecutorLink::Start()
{
    std::lock_guard<std::mutex> lock(m_lock);

    if (m_thread != nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
    }

    if (((m_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr)) == nullptr) ||
        ((m_workReady = CreateEventW(nullptr, FALSE, FALSE, nullptr)) == nullptr) ||
        ((m_waitDone = CreateEventW(nullptr, TRUE, FALSE, nullptr)) == nullptr) ||
        ((m_controlDone = CreateEventW(nullptr, TRUE, FALSE, nullptr)) == nullptr))
    {
        const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());

        CloseEvents();
        return hr;
    }

    m_thread = CreateThread(nullptr, 0, ThreadProc, this, 0, nullptr);

    if (m_thread == nullptr)
    {
        const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());

        CloseEvents();
        return hr;
    }

    //
    // The sink stays in the process. Each new thread gets its own generation
    // so that Post can recognize a callback that began on an earlier run.
    //
    if (CWwanManager::GetExecutorSink() != this)
    {
        CWwanManager::SetExecutorSink(this);
    }

    ++m_generation;

    //
    // CellService may already have supplied registration preferences.
    //
    if (!m_work.empty())
    {
        SetEvent(m_workReady);
    }

    return S_OK;
}

//
// Start may have created only some of the events when it failed.
//
void ExecutorLink::CloseEvents()
{
    for (HANDLE *event : {&m_stop, &m_workReady, &m_waitDone, &m_controlDone})
    {
        if (*event != nullptr)
        {
            CloseHandle(*event);
            *event = nullptr;
        }
    }
}

//
// ServiceMain serializes Start and Stop. Wait without holding the queue
// lock so the thread can finish any work in progress and detach the modem.
//
void ExecutorLink::Stop()
{
    if (m_thread != nullptr)
    {
        SetEvent(m_stop);

        if (WaitForSingleObject(m_thread, INFINITE) != WAIT_OBJECT_0)
        {
            WwanLog::Error("ExecutorLink::Stop", nullptr, L"Thread wait failed. Error = [%u]", GetLastError());
            return;
        }
    }

    //
    // A modem answer may have arrived while the thread was stopping.
    // Discard any work left on the queue before the next start.
    //
    std::lock_guard<std::mutex> lock(m_lock);

    if (m_thread != nullptr)
    {
        CloseHandle(m_thread);
        m_thread = nullptr;
    }

    CloseEvents();
    m_work.clear();

    m_registrationWanted.clear();
    m_modems = {};
    m_retry.Reset();
    m_modemConfig = {};
    m_isModemListNew = false;

    m_wait = {};
    SecureZeroMemory(&m_request, sizeof(m_request));
}

DWORD WINAPI ExecutorLink::ThreadProc(PVOID context)
{
    static_cast<ExecutorLink *>(context)->Run();
    return 0;
}

void ExecutorLink::Run()
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    for (;;)
    {
        HANDLE events[] = {m_stop, m_workReady, m_waitDone};
        DWORD timeout = INFINITE;
        if ((m_modems.count != 0) && !m_isAttached)
        {
            timeout = m_retry.Remaining();
            if (timeout == 0)
            {
                timeout = CheckInterval;
            }
        }

        //
        // A pending request has its own deadline. A delayed adapter
        // check must not delay an answer to the filter.
        //
        if (!m_pending.empty() && (timeout > CheckInterval))
        {
            timeout = CheckInterval;
        }

        const DWORD result = WaitForMultipleObjects(m_isWaiting ? 3 : 2, events, FALSE, timeout);

        if ((result == WAIT_OBJECT_0) || (result == WAIT_FAILED))
        {
            break;
        }

        try
        {
            if (result == WAIT_OBJECT_0 + 2)
            {
                if (FinishWait())
                {
                    OnFilterRequest(m_request);
                }
                SecureZeroMemory(&m_request, sizeof(m_request));
                if (m_isAttached)
                {
                    StartWait();
                }
            }

            //
            // The states first, so that a request that waits for one sees it.
            //
            RunWork();
            FollowModem();
            CheckPending();
        }
        catch (const std::exception&)
        {
            WwanLog::Error("ExecutorLink::Run", nullptr, L"Out of memory");
        }
    }

    Detach();
    if (SUCCEEDED(hr))
    {
        CoUninitialize();
    }
}

//
// Generation zero is reserved for registration preferences. All other
// work belongs to the thread that was running when the callback began.
//
void ExecutorLink::Post(ULONGLONG generation, std::function<void()>&& work)
{
    std::lock_guard<std::mutex> lock(m_lock);

    if ((generation != 0) && ((m_thread == nullptr) || (generation != m_generation)))
    {
        return;
    }

    m_work.push_back(std::move(work));

    //
    // Keep the lock until the event is set. Stop closes it under this lock.
    //
    if (m_thread != nullptr)
    {
        SetEvent(m_workReady);
    }
}

void ExecutorLink::RunWork()
{
    for (;;)
    {
        std::function<void()> work;

        {
            std::lock_guard<std::mutex> lock(m_lock);

            if (!m_work.empty())
            {
                work = std::move(m_work.front());
                m_work.pop_front();
            }
        }

        if (!work || (WaitForSingleObject(m_stop, 0) == WAIT_OBJECT_0))
        {
            return;
        }

        work();
    }
}

//
// Filter
//
bool ExecutorLink::OpenFilter()
{
    if (m_filter == INVALID_HANDLE_VALUE)
    {
        m_filter = CreateFileW(
            CMF_DEVICE_PATH, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    }
    return m_filter != INVALID_HANDLE_VALUE;
}

//
// The filter fails what is still open, and the driver answers again.
//
void ExecutorLink::CloseFilter()
{
    if (m_filter == INVALID_HANDLE_VALUE)
    {
        return;
    }
    if (m_isWaiting)
    {
        DWORD size = 0;
        CancelIoEx(m_filter, &m_wait);
        GetOverlappedResult(m_filter, &m_wait, &size, TRUE);
        m_isWaiting = false;
    }
    CloseHandle(m_filter);
    m_filter = INVALID_HANDLE_VALUE;
    m_pending.clear();
}

//
// One wait is enough: the requests stay in the filter until the next one.
//
bool ExecutorLink::StartWait()
{
    if (m_isWaiting)
    {
        return true;
    }

    m_wait = {};
    m_wait.hEvent = m_waitDone;
    ResetEvent(m_waitDone);
    m_isWaiting = DeviceIoControl(
        m_filter, IOCTL_CMF_WAIT, nullptr, 0, &m_request, sizeof(m_request), nullptr, &m_wait) ||
        (GetLastError() == ERROR_IO_PENDING);
    if (!m_isWaiting)
    {
        WwanLog::Error("ExecutorLink::StartWait", nullptr, L"The filter is gone. Error = [%u]", GetLastError());
        Detach();
    }
    return m_isWaiting;
}

bool ExecutorLink::FinishWait()
{
    DWORD size = 0;
    const BOOL succeeded = GetOverlappedResult(m_filter, &m_wait, &size, FALSE);

    m_isWaiting = false;
    return succeeded && (size == sizeof(m_request)) && (m_request.DataLength <= sizeof(m_request.Data));
}

ULONG ExecutorLink::Control(ULONG code, const void *data, ULONG size, void *output, ULONG outputSize)
{
    OVERLAPPED overlapped = {};
    DWORD returned = 0;

    overlapped.hEvent = m_controlDone;
    if (!DeviceIoControl(m_filter, code, const_cast<void *>(data), size, output, outputSize, nullptr, &overlapped) &&
        (GetLastError() != ERROR_IO_PENDING))
    {
        return GetLastError();
    }
    return GetOverlappedResult(m_filter, &overlapped, &returned, TRUE) ? ERROR_SUCCESS : GetLastError();
}

ULONG ExecutorLink::Claim(const CMF_CLAIM *claims, ULONG count)
{
    CMF_CLAIMS request = {CMF_VERSION, count};
    ULONG error = ERROR_NOT_FOUND;

    CopyMemory(request.Claims, claims, count * sizeof(claims[0]));
    for (const Interface& entry : m_interfaces)
    {
        request.InterfaceLuid = entry.Luid;
        error = Control(IOCTL_CMF_CLAIM, &request, sizeof(request));
        if (error != ERROR_SUCCESS)
        {
            break;
        }
    }
    return error;
}

bool ExecutorLink::QueryAdapter(ULONGLONG luid, CMF_ADAPTER& adapter)
{
    adapter = {luid};
    return Control(IOCTL_CMF_QUERY_ADAPTER, &adapter, sizeof(adapter), &adapter, sizeof(adapter)) == ERROR_SUCCESS;
}

//
// There may be other modems, which their driver controls.
//
bool ExecutorLink::IsPhoneModem(const WWAN_MODEM_ENTRY& entry)
{
    for (ULONG i = 0; i < entry.executorCount; i++)
    {
        NET_LUID luid = {};
        CMF_ADAPTER adapter;
        if ((ConvertInterfaceGuidToLuid(&entry.interfaceIds[i], &luid) != NO_ERROR) ||
            !QueryAdapter(luid.Value, adapter) || (adapter.PhoneModem == 0))
        {
            return false;
        }
    }
    return true;
}

//
// An adapter that was restarted has the same id, but the filter on it is new.
//
bool ExecutorLink::HasLostClaims()
{
    for (const Interface& entry : m_interfaces)
    {
        CMF_ADAPTER adapter;
        if (!QueryAdapter(entry.Luid, adapter) || (adapter.ClaimCount == 0))
        {
            return true;
        }
    }
    return false;
}

//
// Modem
//
void ExecutorLink::OnModemList(const WWAN_MODEM_LIST& modems)
{
    const ULONGLONG generation = m_generation;

    Post(generation, [this, modems]() {
        m_modems = modems;
        m_isModemListNew = true;
    });
}

ExecutorLink::Interface *ExecutorLink::FindInterface(const GUID& interfaceId)
{
    for (Interface& entry : m_interfaces)
    {
        if (entry.Id == interfaceId)
        {
            return &entry;
        }
    }
    return nullptr;
}

//
// The RIL has one modem. Its interfaces come one after the other, and with each
// new one the executors start over.
//
void ExecutorLink::FollowModem()
{
    if (m_isModemListNew)
    {
        m_retry.Reset();
        m_isModemListNew = false;
    }
    else if (m_isAttached || (m_modems.count == 0) || (m_retry.Remaining() != 0))
    {
        return;
    }

    if (m_modems.count == 0)
    {
        Detach();
        return;
    }

    //
    // The WWAN list can arrive before the filter receives the supported
    // device services indication. That indication updates PhoneModem
    // without publishing another list. Keep the snapshot until replacement.
    //
    const WWAN_MODEM_ENTRY *modem = nullptr;
    bool hasCandidate = false;

    for (const WWAN_MODEM_ENTRY& entry : m_modems.entries)
    {
        if ((entry.published == 0) || (entry.executorCount == 0) ||
            (entry.executorCount > ARRAYSIZE(entry.interfaceIds)))
        {
            continue;
        }

        if (!hasCandidate && !OpenFilter())
        {
            m_retry.Defer();
            return;
        }

        hasCandidate = true;
        if (IsPhoneModem(entry))
        {
            modem = &entry;
            break;
        }
    }

    if (m_isAttached)
    {
        bool isSame = (modem != nullptr) && (modem->executorCount == m_interfaces.size());
        for (ULONG i = 0; isSame && (i < modem->executorCount); i++)
        {
            isSame = (modem->interfaceIds[i] == m_interfaces[i].Id);
        }
        if (isSame && !HasLostClaims())
        {
            return;
        }
        Detach();
    }
    if (modem == nullptr)
    {
        CloseFilter();
        if (hasCandidate)
        {
            m_retry.Defer();
        }
        else
        {
            //
            // Only a new list can supply a published executor.
            //
            m_modems.count = 0;
        }
        return;
    }

    m_retry.Reset();
    if (ReadModemConfig(m_modemConfig) && OpenFilter())
    {
        Attach(*modem);
    }
}

void ExecutorLink::Attach(const WWAN_MODEM_ENTRY& entry)
{
    for (ULONG i = 0; i < entry.executorCount; i++)
    {
        NET_LUID luid = {};
        if (ConvertInterfaceGuidToLuid(&entry.interfaceIds[i], &luid) != NO_ERROR)
        {
            m_interfaces.clear();
            return;
        }
        m_interfaces.push_back({entry.interfaceIds[i], luid.Value});
    }

    //
    // The service has another id for the modem than the RIL.
    //
    const GUID modemId = m_modemConfig.ModemId;
    _WWAN_DRIVER_CAPS driverCaps = CommonDriverCaps;
    CMF_ADAPTER adapter;
    if (QueryAdapter(m_interfaces[0].Luid, adapter) && (adapter.DriverMajor != 0))
    {
        driverCaps = {adapter.DriverMajor, adapter.DriverMinor, 0};
    }
    const bool isType3 = (driverCaps.Major > CommonDriverCaps.Major) ||
        ((driverCaps.Major == CommonDriverCaps.Major) && (driverCaps.Minor >= CommonDriverCaps.Minor));

    ModemOptionalFeatures features = {};
    features.ExecutorCount = entry.executorCount;

    m_isAttached = true;
    m_modem = std::make_unique<CWwanModem>(modemId, entry.modemIndex, driverCaps);
    CWwanManager::AddModem(modemId, m_modem.get());

    for (ULONG i = 0; i < entry.executorCount; i++)
    {
        Interface& target = m_interfaces[i];
        std::shared_ptr<CWwanExecutor> executor =
            m_modem->AddExecutor(
                target.Id, i, _WWAN_DEVICE_CAPS{}, isType3 ? WwanInterfaceTypeRil3 : WwanInterfaceTypeRil2, features);

        target.Executor = std::static_pointer_cast<CWwanExecutorRil>(executor);
        CWwanManager::AddExecutorToList(target.Id, executor);

        const auto wanted = m_registrationWanted.find(target.Id);
        if (wanted != m_registrationWanted.end())
        {
            executor->SetInformation(
                &target.Id, WWAN_INTF_OPCODE_PS_REGISTRATION_STATUS, sizeof(wanted->second),
                reinterpret_cast<const BYTE *>(&wanted->second), 0, nullptr, nullptr);
        }
    }

    ULONG error = Claim(EarlyClaims, ARRAYSIZE(EarlyClaims));
    if (error != ERROR_SUCCESS)
    {
        WwanLog::Error("ExecutorLink::Attach", nullptr, L"The filter refused the claims. Error = [%u]", error);
        Detach();
        return;
    }
    for (const Interface& target : m_interfaces)
    {
        GUID canId;
        target.Executor->getCellularVoiceCanGuid(canId);
        PublishPhoneAdapter(target.Id, canId);
    }
    StartWait();
}

void ExecutorLink::Detach()
{
    m_isActive = false;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, PhoneAdaptersKey);
    CloseFilter();
    for (Interface& entry : m_interfaces)
    {
        entry.Executor.reset();
        CWwanManager::RemoveInterface(entry.Id);
        if (m_modem != nullptr)
        {
            m_modem->RemoveExecutor(entry.Id);
        }
    }
    m_interfaces.clear();
    if (m_modem != nullptr)
    {
        CWwanManager::RemoveModem(m_modemConfig.ModemId);
        m_modem.reset();
    }
    m_isAttached = false;
}

void ExecutorLink::SetRegistrationWanted(const GUID& interfaceId, BOOL wanted)
{
    //
    // WwanConnection accepts preferences before the executor starts and
    // stops accepting them before it calls Stop.
    //
    Post(0, [this, interfaceId, wanted]() {
        m_registrationWanted[interfaceId] = wanted;
        Interface *entry = FindInterface(interfaceId);
        if (entry != nullptr)
        {
            entry->Executor->SetInformation(
                &interfaceId, WWAN_INTF_OPCODE_PS_REGISTRATION_STATUS, sizeof(wanted),
                reinterpret_cast<const BYTE *>(&wanted), 0, nullptr, nullptr);
        }
    });
}

//
// From the RIL
//
ULONG ExecutorLink::QueueWnfMessage(
    const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize)
{
    const ULONGLONG generation = m_generation;

    try
    {
        const BYTE *bytes = static_cast<const BYTE *>(data);
        std::vector<BYTE> copy(bytes, bytes + ((bytes != nullptr) ? dataSize : 0));

        Post(generation, [this, target, stateName, copy = std::move(copy)]() {
            OnWnf(target, stateName, copy);
        });
    }
    catch (const std::exception&)
    {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    return ERROR_SUCCESS;
}

ULONG ExecutorLink::QueueTimeExpiredEvent(const GUID& interfaceId, ULONG destination, ULONG timerId)
{
    const ULONGLONG generation = m_generation;

    try
    {
        Post(generation, [this, interfaceId, destination, timerId]() {
            Interface *entry = FindInterface(interfaceId);
            if (entry != nullptr)
            {
                entry->Executor->OnTimerExpiration(destination, &interfaceId, timerId);
            }
        });
    }
    catch (const std::exception&)
    {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    return ERROR_SUCCESS;
}

void ExecutorLink::OnWnf(const GUID& target, WNF_STATE_NAME stateName, const std::vector<BYTE>& data)
{
    CWwanManager::OnWnfNotification(
        target, stateName, data.empty() ? nullptr : data.data(), (ULONG)data.size());
    if (!m_isAttached)
    {
        return;
    }

    //
    // With the state of the power the RIL has started, and the executor can
    // answer.
    //
    if (!m_isActive && (target == m_modemConfig.ModemId) && (stateName == m_modemConfig.PowerState))
    {
        ULONG error = Claim(Claims, ARRAYSIZE(Claims));
        m_isActive = (error == ERROR_SUCCESS);
        WwanLog::Info("ExecutorLink::OnWnf", nullptr, L"The executor takes over. Error = [%u]", error);
    }

    Interface *entry = FindInterface(target);
    if ((entry != nullptr) && (stateName == entry->Executor->GetCanWnfTable().AvailableOperators) &&
        (data.size() == sizeof(WNF_CELL_OPERATOR_LIST_TYPE)))
    {
        WNF_CELL_OPERATOR_LIST_TYPE operators;
        CopyMemory(&operators, data.data(), sizeof(operators));
        AnswerOperators(target, operators);
    }
}

//
// From the executor, on any thread.
//
void ExecutorLink::SendNotification(
    ULONG destination, ULONG notificationCode, const GUID& interfaceId, ULONG headerSize, const void *header,
    ULONG dataSize, const void *data)
{
    const ULONGLONG generation = m_generation;

    if (destination != WwanDestinationInterface)
    {
        return;
    }

    switch (notificationCode)
    {
    case WwanNotificationPinResult:
    case WwanNotificationRadioState:
    case WwanNotificationUiccCardInfo:
    case WwanNotificationUiccFile:
    case WwanNotificationUnlockPinResult:
    case WwanNotificationEnablePinResult:
    case WwanNotificationChangePinResult:
    case WwanNotificationPinLockState:
    case WwanNotificationPersoResult:
    case WwanNotificationSimSecurityAppLaunched:
        break;
    default:
        //
        // The WWAN service tells its clients the rest itself.
        //
        return;
    }

    try
    {
        std::vector<BYTE> copy((size_t)headerSize + dataSize);
        if (headerSize != 0)
        {
            CopyMemory(copy.data(), header, headerSize);
        }
        if (dataSize != 0)
        {
            CopyMemory(copy.data() + headerSize, data, dataSize);
        }

        Post(generation, [this, notificationCode, interfaceId, copy = std::move(copy)]() {
            OnNotification(notificationCode, interfaceId, copy);
        });
    }
    catch (const std::exception&)
    {
        WwanLog::Error("ExecutorLink::SendNotification", &interfaceId, L"Notification %u is lost", notificationCode);
    }
}

void ExecutorLink::OnNotification(ULONG code, const GUID& interfaceId, const std::vector<BYTE>& data)
{
    Interface *entry = FindInterface(interfaceId);
    if (entry == nullptr)
    {
        return;
    }

    if (code == WwanNotificationPinResult)
    {
        if (data.size() < sizeof(WWAN_PIN_RESULT_NOTIFICATION))
        {
            return;
        }

        WWAN_PIN_RESULT_NOTIFICATION result;
        CopyMemory(&result, data.data(), sizeof(result));

        //
        // The result does not tell its request. The modem does them in order.
        //
        const auto found = std::find_if(m_pending.begin(), m_pending.end(), [&](const Pending& pending) {
            return (pending.Type == PendingPin) && (pending.InterfaceId == interfaceId) &&
                (pending.PinOperation == result.PinOperation);
        });
        if (found != m_pending.end())
        {
            const ULONGLONG requestId = found->RequestId;
            m_pending.erase(found);
            AnswerPin(requestId, result.Status, result.PinInfo);
        }
    }
    else if (code == WwanNotificationRadioState)
    {
        if (m_isActive && (data.size() >= sizeof(_WWAN_RADIO_STATE)))
        {
            _WWAN_RADIO_STATE radioState;
            CopyMemory(&radioState, data.data(), sizeof(radioState));
            AnswerRadio(0, entry->Luid, ERROR_SUCCESS, radioState);
        }
    }
    else
    {
        //
        // The results that the executor itself waits for.
        //
        _L2_NOTIFICATION_DATA notification = {};
        notification.NotificationSource = WWAN_NOTIFICATION_SOURCE_INTERFACE;
        notification.NotificationCode = code;
        notification.InterfaceGuid = interfaceId;
        notification.DataSize = (ULONG)data.size();
        notification.Data = data.empty() ? nullptr : const_cast<BYTE *>(data.data());
        entry->Executor->OnWwanNotification(&notification);
    }
}

//
// The executor asks for the registration when the settings of the operator
// changed. The driver reported every change, so the last one is the answer.
//
ULONG ExecutorLink::SendRequest(
    const GUID& interfaceId, ULONG code, WWAN_SETQUERY_TYPE type, const WWAN_REQUEST_CONTEXT&, ULONG, const void *,
    ULONGLONG *requestHandle, int)
{
    const ULONGLONG generation = m_generation;

    if (requestHandle != nullptr)
    {
        *requestHandle = 0;
    }
    if ((code != WwanRequestCodeRegisterState) || (type != WwanQuery))
    {
        return ERROR_NOT_SUPPORTED;
    }

    try
    {
        Post(generation, [this, interfaceId]() {
            Interface *entry = FindInterface(interfaceId);
            if ((entry != nullptr) && entry->HasRegistration)
            {
                OnRegistration(*entry);
            }
        });
    }
    catch (const std::exception&)
    {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    return ERROR_SUCCESS;
}

void ExecutorLink::GetPacketService(const GUID& interfaceId, _WWAN_PACKET_SERVICE& packetService)
{
    const Interface *entry = FindInterface(interfaceId);
    if (entry != nullptr)
    {
        packetService = entry->PacketService;
    }
}

void ExecutorLink::OnRegistration(Interface& entry)
{
    //
    // The data of this event starts with the header of the driver.
    //
    const ULONG dataSize = sizeof(ANSWER_START) + sizeof(entry.Registration);
    alignas(WWAN_EVENT) BYTE buffer[FIELD_OFFSET(WWAN_EVENT, Data) + dataSize] = {};
    WWAN_EVENT *event = reinterpret_cast<WWAN_EVENT *>(buffer);

    event->Type = WwanEventTypeIndication;
    event->Code = WwanEventCodeRegisterState;
    event->DataSize = dataSize;
    CopyMemory(event->Data + sizeof(ANSWER_START), &entry.Registration, sizeof(entry.Registration));
    entry.Executor->OnNdisNotification(event, &entry.Id);
}

//
// From Windows
//
void ExecutorLink::OnFilterRequest(const CMF_REQUEST& request)
{
    const auto found = std::find_if(m_interfaces.begin(), m_interfaces.end(), [&](const Interface& entry) {
        return entry.Luid == request.InterfaceLuid;
    });

    if (request.Id == 0)
    {
        if (found != m_interfaces.end())
        {
            OnCopy(*found, request);
        }
        return;
    }

    //
    // The filter may still have had requests for an executor that is gone.
    //
    const bool isKnown = (found != m_interfaces.end());
    switch (request.Oid)
    {
    case OID_WWAN_PIN:
    case OID_WWAN_PIN_EX:
        if (!isKnown)
        {
            AnswerPin(request.Id, WWAN_STATUS_FAILURE, {});
        }
        else if (request.Set)
        {
            OnPinSet(*found, request);
        }
        else
        {
            OnPinQuery(*found, request);
        }
        break;
    case OID_WWAN_RADIO_STATE:
        if (isKnown)
        {
            OnRadio(*found, request);
        }
        else
        {
            AnswerRadio(request.Id, 0, WWAN_STATUS_FAILURE, {});
        }
        break;
    case OID_WWAN_VISIBLE_PROVIDERS:
        if (isKnown)
        {
            OnScan(*found, request);
        }
        else
        {
            AnswerProviders(request.Id, WWAN_STATUS_FAILURE, {});
        }
        break;
    case OID_WWAN_REGISTER_STATE:
        if (isKnown)
        {
            OnRegister(*found, request);
        }
        else
        {
            const _WWAN_REGISTRATION_STATE none = {};
            Answer(
                request.Id, 0, NDIS_STATUS_WWAN_REGISTER_STATE, 2, sizeof(ANSWER_START) + NdisRegistrationStateSize,
                WWAN_STATUS_FAILURE, &none, NdisRegistrationStateSize);
        }
        break;
    case OID_WWAN_HOME_PROVIDER:
        if (isKnown)
        {
            OnHomeProvider(*found, request);
        }
        else
        {
            const _WWAN_PROVIDER none = {};
            Answer(
                request.Id, 0, NDIS_STATUS_WWAN_HOME_PROVIDER, 1, sizeof(ANSWER_START) + sizeof(none),
                WWAN_STATUS_FAILURE, &none, sizeof(none));
        }
        break;
    default:
        break;
    }
}

void ExecutorLink::OnCopy(Interface& entry, const CMF_REQUEST& request)
{
    const ANSWER_START *start = reinterpret_cast<const ANSWER_START *>(request.Data);

    if ((request.DataLength < sizeof(*start)) || (start->Status != ERROR_SUCCESS))
    {
        return;
    }

    const ULONG size = request.DataLength - sizeof(*start);
    if ((request.Oid == OID_WWAN_REGISTER_STATE) && (size >= NdisRegistrationStateSize))
    {
        entry.Registration = {};
        CopyMemory(&entry.Registration, start + 1, NdisRegistrationStateSize);
        entry.HasRegistration = true;
        OnRegistration(entry);
    }
    else if ((request.Oid == OID_WWAN_PACKET_SERVICE) && (size >= NdisPacketServiceSize))
    {
        entry.PacketService = {};
        CopyMemory(&entry.PacketService, start + 1, NdisPacketServiceSize);
    }
}

void ExecutorLink::OnPinQuery(Interface& entry, const CMF_REQUEST& request)
{
    const ULONGLONG now = GetTickCount64();

    //
    // CheckPending answers right away if the state of the card is known.
    //
    m_pending.push_back({PendingCard, request.Id, entry.Id, WwanPinOperationMax, now, now + CardWait});
}

void ExecutorLink::OnPinSet(Interface& entry, const CMF_REQUEST& request)
{
    const SET_PIN *set = reinterpret_cast<const SET_PIN *>(request.Data);
    const bool isExtended = (request.Oid == OID_WWAN_PIN_EX);
    const ULONG pinLength = isExtended ? (ULONG)WWAN_PIN_LEN : LegacyPinLength;
    const ULONG size = (ULONG)sizeof(*set) + 2 * pinLength * (ULONG)sizeof(WCHAR);
    const WCHAR *pin = reinterpret_cast<const WCHAR *>(set + 1);
    const WCHAR *newPin = pin + pinLength;

    if ((request.DataLength < size) || (wcsnlen(pin, pinLength) > MaxPinLength) ||
        (wcsnlen(newPin, pinLength) > MaxPinLength))
    {
        AnswerPin(request.Id, WWAN_STATUS_INVALID_PARAMETERS, {});
        return;
    }

    _WWAN_PIN_ACTION action = {};
    action.PinType = set->PinType;
    action.PinOperation = set->PinOperation;
    wcsncpy_s(action.Pin, pin, wcsnlen(pin, pinLength));
    wcsncpy_s(action.NewPin, newPin, wcsnlen(newPin, pinLength));
    action.LaunchApp = (isExtended && (request.DataLength > size)) ? *reinterpret_cast<const BYTE *>(newPin + pinLength) : 0;

    const bool launchesApp = (action.LaunchApp != 0);
    ULONG requestId = 0;
    ULONG reasonCode = 0;
    ULONG error = entry.Executor->SetInformation(
        &entry.Id, WWAN_INTF_OPCODE_SIM_PIN, sizeof(action), reinterpret_cast<const BYTE *>(&action), 0, &requestId,
        &reasonCode);
    SecureZeroMemory(&action, sizeof(action));

    if (launchesApp)
    {
        //
        // The app sends the PIN in a request of its own. This one is over, and the
        // card is still locked.
        //
        _WWAN_PIN_INFO *pinInfo = nullptr;
        const _WWAN_PIN_INFO none = {};
        entry.Executor->GetPinState(&pinInfo);
        AnswerPin(request.Id, WWAN_STATUS_FAILURE, (pinInfo != nullptr) ? *pinInfo : none);
        WwanMemFree(pinInfo);
    }
    else if (error != ERROR_SUCCESS)
    {
        AnswerPin(request.Id, (reasonCode != 0) ? reasonCode : WWAN_STATUS_FAILURE, {});
    }
    else if (requestId == 0)
    {
        //
        // A PIN2 only goes to the phone app.
        //
        AnswerPin(request.Id, ERROR_SUCCESS, {});
    }
    else
    {
        const ULONGLONG now = GetTickCount64();
        m_pending.push_back({PendingPin, request.Id, entry.Id, set->PinOperation, now, now + PinWait});
    }
}

void ExecutorLink::OnRadio(Interface& entry, const CMF_REQUEST& request)
{
    _WWAN_RADIO_STATE radioState = {};
    ULONG status = ERROR_SUCCESS;

    entry.Executor->GetRadioState(&radioState);
    if (request.Set)
    {
        const SET_RADIO_STATE *set = reinterpret_cast<const SET_RADIO_STATE *>(request.Data);
        ULONG reasonCode = 0;

        if ((request.DataLength < sizeof(*set)) || (CellService::GetServiceInstance() == nullptr))
        {
            status = WWAN_STATUS_FAILURE;
        }
        else if (entry.Executor->DoRadioState(set->Radio, nullptr, &reasonCode) != ERROR_SUCCESS)
        {
            status = (reasonCode != 0) ? reasonCode : WWAN_STATUS_FAILURE;
        }
        else
        {
            //
            // The change itself is reported when the modem has done it.
            //
            radioState.SwRadioState = set->Radio;
        }
    }
    AnswerRadio(request.Id, 0, status, radioState);
}

void ExecutorLink::OnScan(Interface& entry, const CMF_REQUEST& request)
{
    const ULONGLONG started = GetTickCount64();
    ULONG requestId = 0;
    ULONG reasonCode = 0;

    if ((CellService::GetServiceInstance() == nullptr) ||
        (entry.Executor->Scan(&requestId, &reasonCode, 0) != ERROR_SUCCESS))
    {
        AnswerProviders(request.Id, (reasonCode != 0) ? reasonCode : WWAN_STATUS_FAILURE, {});
        return;
    }
    m_pending.push_back({PendingScan, request.Id, entry.Id, WwanPinOperationMax, started, started + ScanWait});
}

void ExecutorLink::OnRegister(Interface& entry, const CMF_REQUEST& request)
{
    const SET_REGISTER_STATE *set = reinterpret_cast<const SET_REGISTER_STATE *>(request.Data);
    ULONG status = ERROR_SUCCESS;

    if ((request.DataLength < sizeof(*set)) || (CellService::GetServiceInstance() == nullptr))
    {
        status = WWAN_STATUS_FAILURE;
    }
    else
    {
        WCHAR providerId[WWAN_PROVIDERID_LEN + 1] = {};
        ULONG requestId = 0;
        ULONG reasonCode = 0;

        CopyMemory(providerId, set->ProviderId, sizeof(set->ProviderId));
        if (entry.Executor->Register(
                (set->Action == RegisterActionManual) ? WwanRegisterModeManual : WwanRegisterModeAutomatic,
                providerId, set->DataClass, &requestId, &reasonCode) != ERROR_SUCCESS)
        {
            status = (reasonCode != 0) ? reasonCode : WWAN_STATUS_FAILURE;
        }
    }
    Answer(
        request.Id, 0, NDIS_STATUS_WWAN_REGISTER_STATE, 2, sizeof(ANSWER_START) + NdisRegistrationStateSize, status,
        &entry.Registration, NdisRegistrationStateSize);
}

void ExecutorLink::OnHomeProvider(Interface& entry, const CMF_REQUEST& request)
{
    _WWAN_PROVIDER provider = {};

    entry.Executor->GetHomeProvider(provider);
    Answer(
        request.Id, 0, NDIS_STATUS_WWAN_HOME_PROVIDER, 1, sizeof(ANSWER_START) + sizeof(provider),
        (provider.ProviderId[0] != L'\0') ? ERROR_SUCCESS : WWAN_STATUS_NOT_AVAILABLE, &provider, sizeof(provider));
}

//
// Requests that wait
//
void ExecutorLink::CheckPending()
{
    const ULONGLONG now = GetTickCount64();

    for (size_t i = 0; i < m_pending.size();)
    {
        const Pending pending = m_pending[i];
        const bool isExpired = (now >= pending.Deadline);
        bool isAnswered = isExpired;

        if (pending.Type == PendingCard)
        {
            AnswerCard(pending, isExpired, &isAnswered);
        }
        else if (isExpired && (pending.Type == PendingPin))
        {
            AnswerPin(pending.RequestId, WWAN_STATUS_FAILURE, {});
        }
        else if (isExpired)
        {
            AnswerProviders(pending.RequestId, WWAN_STATUS_FAILURE, {});
        }

        if (isAnswered)
        {
            m_pending.erase(m_pending.begin() + i);
        }
        else
        {
            i++;
        }
    }
}

//
// Without a PIN type the state of the card is not known yet, or there is none.
//
void ExecutorLink::AnswerCard(const Pending& pending, bool expired, bool *answered)
{
    Interface *entry = FindInterface(pending.InterfaceId);
    _WWAN_PIN_INFO *pinInfo = nullptr;
    const ULONG error = (entry != nullptr) ? entry->Executor->GetPinState(&pinInfo) : ERROR_NOT_FOUND;

    *answered = expired || ((error == ERROR_SUCCESS) && (pinInfo->PinType != WwanPinTypeNone));
    if (*answered)
    {
        const _WWAN_PIN_INFO none = {};
        AnswerPin(
            pending.RequestId, (error == ERROR_SUCCESS) ? ERROR_SUCCESS : WWAN_STATUS_FAILURE,
            (error == ERROR_SUCCESS) ? *pinInfo : none);
    }
    if (pinInfo != nullptr)
    {
        WwanMemFree(pinInfo);
    }
}

//
// The list may be from before the request: a subscription starts with the last
// one.
//
void ExecutorLink::AnswerOperators(const GUID& interfaceId, const WNF_CELL_OPERATOR_LIST_TYPE& operators)
{
    std::vector<_WWAN_PROVIDER> providers;

    for (ULONG i = 0; i < min(operators.cOperators, (ULONG)ARRAYSIZE(operators.Operators)); i++)
    {
        const RILOPERATORINFO& source = operators.Operators[i];
        _WWAN_PROVIDER provider = {};

        provider.ProviderState = WWAN_PROVIDER_STATE_VISIBLE;
        if ((source.dwParams & RIL_PARAM_OI_STATUS) != 0)
        {
            if (source.dwStatus == RIL_OPSTATUS_CURRENT)
            {
                provider.ProviderState |= WWAN_PROVIDER_STATE_REGISTERED;
            }
            else if (source.dwStatus == RIL_OPSTATUS_FORBIDDEN)
            {
                provider.ProviderState |= WWAN_PROVIDER_STATE_FORBIDDEN;
            }
        }
        if ((source.ronNames.dwParams & RIL_PARAM_ON_NUMNAME) != 0)
        {
            StringCchCopyW(provider.ProviderId, ARRAYSIZE(provider.ProviderId), source.ronNames.wszNumName);
        }
        if ((source.ronNames.dwParams & RIL_PARAM_ON_LONGNAME) != 0)
        {
            StringCchCopyW(provider.ProviderName, ARRAYSIZE(provider.ProviderName), source.ronNames.wszLongName);
        }
        else if ((source.ronNames.dwParams & RIL_PARAM_ON_SHORTNAME) != 0)
        {
            StringCchCopyW(provider.ProviderName, ARRAYSIZE(provider.ProviderName), source.ronNames.wszShortName);
        }
        providers.push_back(provider);
    }

    for (size_t i = 0; i < m_pending.size();)
    {
        const Pending pending = m_pending[i];
        if ((pending.Type == PendingScan) && (pending.InterfaceId == interfaceId) &&
            (operators.TickCount >= pending.Started))
        {
            m_pending.erase(m_pending.begin() + i);
            AnswerProviders(pending.RequestId, WwanStatusFromHResult(operators.hrScan), providers);
        }
        else
        {
            i++;
        }
    }
}

//
// Answers. The filter does not know the request any more if Windows gave it up.
//
void ExecutorLink::Answer(
    ULONGLONG requestId, ULONGLONG luid, ULONG statusCode, UCHAR revision, USHORT headerSize, ULONG status,
    const void *data, ULONG dataSize)
{
    std::vector<BYTE> buffer(FIELD_OFFSET(CMF_STATUS, Data) + sizeof(ANSWER_START) + dataSize);
    CMF_STATUS *message = reinterpret_cast<CMF_STATUS *>(buffer.data());

    message->Id = requestId;
    message->InterfaceLuid = luid;
    message->StatusCode = statusCode;
    message->DataLength = sizeof(ANSWER_START) + dataSize;

    ANSWER_START *start = reinterpret_cast<ANSWER_START *>(message->Data);
    start->Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
    start->Header.Revision = revision;
    start->Header.Size = headerSize;
    start->Status = status;
    CopyMemory(start + 1, data, dataSize);

    ULONG error = Control(IOCTL_CMF_INDICATE, buffer.data(), (ULONG)buffer.size());
    WwanLog::Info(
        "ExecutorLink::Answer", nullptr, L"Indication 0x%x, status 0x%x. Error = [%u]", statusCode, status, error);
}

void ExecutorLink::AnswerPin(ULONGLONG requestId, ULONG status, const _WWAN_PIN_INFO& pinInfo)
{
    Answer(
        requestId, 0, NDIS_STATUS_WWAN_PIN_INFO, 1, sizeof(ANSWER_START) + sizeof(pinInfo), status, &pinInfo,
        sizeof(pinInfo));
}

void ExecutorLink::AnswerRadio(
    ULONGLONG requestId, ULONGLONG luid, ULONG status, const _WWAN_RADIO_STATE& radioState)
{
    Answer(
        requestId, luid, NDIS_STATUS_WWAN_RADIO_STATE, 1, sizeof(ANSWER_START) + sizeof(radioState), status,
        &radioState, sizeof(radioState));
}

void ExecutorLink::AnswerProviders(
    ULONGLONG requestId, ULONG status, const std::vector<_WWAN_PROVIDER>& providers)
{
    const WWAN_LIST_HEADER header = {WwanStructProvider, (ULONG)providers.size()};
    std::vector<BYTE> list(sizeof(header) + providers.size() * sizeof(_WWAN_PROVIDER));

    CopyMemory(list.data(), &header, sizeof(header));
    if (!providers.empty())
    {
        CopyMemory(list.data() + sizeof(header), providers.data(), providers.size() * sizeof(_WWAN_PROVIDER));
    }
    Answer(
        requestId, 0, NDIS_STATUS_WWAN_VISIBLE_PROVIDERS, 1, sizeof(ANSWER_START) + sizeof(header), status,
        list.data(), (ULONG)list.size());
}
}

HRESULT WwanExecutorLinkStart()
{
    return g_link.Start();
}

void WwanExecutorLinkStop()
{
    g_link.Stop();
}

void WwanExecutorLinkOnModemList(const WWAN_MODEM_LIST& modems)
{
    try
    {
        g_link.OnModemList(modems);
    }
    catch (const std::exception&)
    {
        WwanLog::Error("WwanExecutorLinkOnModemList", nullptr, L"Out of memory");
    }
}

bool WwanExecutorLinkIsActive()
{
    return g_link.IsActive();
}

void WwanExecutorLinkSetRegistrationWanted(const GUID& interfaceId, BOOL wanted)
{
    try
    {
        g_link.SetRegistrationWanted(interfaceId, wanted);
    }
    catch (const std::exception&)
    {
        WwanLog::Error("WwanExecutorLinkSetRegistrationWanted", &interfaceId, L"Out of memory");
    }
}
