/*++

Module Name:

    WwanExecutor.cpp

Abstract:

    What the executor for phone modems needs from the rest of the WWAN service:
    the list of modems and executors, the subscriptions to state notifications,
    the modem and the parts that all executors share.

--*/

#include "pch.h"
#include "CellService.h"
#include "Telemetry.h"
#include "WwanExecutorRil.h"

#ifndef MICROSOFT_KEYWORD_TELEMETRY
#define MICROSOFT_KEYWORD_TELEMETRY 0x0000200000000000
#endif

namespace
{
// {b1776703-738e-437d-b891-44555ceb6669}, {4a385bfc-afe5-4ef7-828d-b73597004ff3}
const GUID CellularVoiceCanIds[] =
{
    {0xb1776703, 0x738e, 0x437d, {0xb8, 0x91, 0x44, 0x55, 0x5c, 0xeb, 0x66, 0x69}},
    {0x4a385bfc, 0xafe5, 0x4ef7, {0x82, 0x8d, 0xb7, 0x35, 0x97, 0x00, 0x4f, 0xf3}}
};

// {84a3bfbf-f1d8-496e-9f05-d3de70973152}
const GUID WinPhoneExtensionDeviceServiceGuid =
    {0x84a3bfbf, 0xf1d8, 0x496e, {0x9f, 0x05, 0xd3, 0xde, 0x70, 0x97, 0x31, 0x52}};

//
// The response to a command of this device service has the number of the command
// or this added to it.
//
const ULONG WinPhoneResponseFlag = 0x10000000;

struct EXECUTOR_LIST
{
    SRWLOCK Lock = SRWLOCK_INIT;
    IWwanExecutorSink *Sink = nullptr;
    std::map<GUID, std::shared_ptr<CWwanExecutor>, GuidLessThan> Executors;
    std::map<GUID, CWnfNotifiable *, GuidLessThan> Modems;
};

EXECUTOR_LIST g_executorList;
volatile LONG g_nextRequestId;

class ExclusiveLock
{
public:
    explicit ExclusiveLock(SRWLOCK& lock) : m_lock(lock)
    {
        AcquireSRWLockExclusive(&m_lock);
    }

    ~ExclusiveLock()
    {
        ReleaseSRWLockExclusive(&m_lock);
    }

    ExclusiveLock(const ExclusiveLock&) = delete;
    ExclusiveLock& operator=(const ExclusiveLock&) = delete;

private:
    SRWLOCK& m_lock;
};
}

//
// CWwanManager
//
void CWwanManager::SetExecutorSink(IWwanExecutorSink *sink)
{
    g_executorList.Sink = sink;
}

IWwanExecutorSink *CWwanManager::GetExecutorSink()
{
    return g_executorList.Sink;
}

ULONG CWwanManager::GetNextRequestId()
{
    //
    // 0 means that there is no request.
    //
    ULONG requestId = (ULONG)InterlockedIncrement(&g_nextRequestId);
    if (requestId == 0)
    {
        requestId = (ULONG)InterlockedIncrement(&g_nextRequestId);
    }
    return requestId;
}

std::shared_ptr<CWwanExecutor> CWwanManager::GetExecutorFromInterfaceGuid(const GUID& interfaceId)
{
    ExclusiveLock lock(g_executorList.Lock);
    auto found = g_executorList.Executors.find(interfaceId);
    return (found != g_executorList.Executors.end()) ? found->second : nullptr;
}

void CWwanManager::AddExecutorToList(const GUID& interfaceId, const std::shared_ptr<CWwanExecutor>& executor)
{
    ExclusiveLock lock(g_executorList.Lock);
    g_executorList.Executors[interfaceId] = executor;
}

void CWwanManager::RemoveInterface(const GUID& interfaceId)
{
    std::shared_ptr<CWwanExecutor> executor;
    {
        ExclusiveLock lock(g_executorList.Lock);
        auto found = g_executorList.Executors.find(interfaceId);
        if (found != g_executorList.Executors.end())
        {
            //
            // Its end stops subscriptions and sends a notification, which must
            // not happen under the lock.
            //
            executor = std::move(found->second);
            g_executorList.Executors.erase(found);
        }
    }
}

void CWwanManager::AddModem(const GUID& modemId, CWnfNotifiable *modem)
{
    ExclusiveLock lock(g_executorList.Lock);
    g_executorList.Modems[modemId] = modem;
}

void CWwanManager::RemoveModem(const GUID& modemId)
{
    ExclusiveLock lock(g_executorList.Lock);
    g_executorList.Modems.erase(modemId);
}

void CWwanManager::OnWnfNotification(const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize)
{
    CWnfNotifiable *notifiable = nullptr;
    std::shared_ptr<CWwanExecutor> executor;
    {
        ExclusiveLock lock(g_executorList.Lock);
        auto modem = g_executorList.Modems.find(target);
        if (modem != g_executorList.Modems.end())
        {
            notifiable = modem->second;
        }
        else
        {
            auto found = g_executorList.Executors.find(target);
            if (found != g_executorList.Executors.end())
            {
                executor = found->second;
                notifiable = executor.get();
            }
        }
    }
    if (notifiable != nullptr)
    {
        notifiable->OnWnfNotification(target, stateName, data, dataSize);
    }
}

void WwanNhNotificationDispatcherWithHeader(
    ULONG destination,
    ULONG notificationCode,
    const GUID& interfaceId,
    ULONG headerSize,
    const void *header,
    ULONG dataSize,
    const void *data)
{
    IWwanExecutorSink *sink = CWwanManager::GetExecutorSink();
    if (sink != nullptr)
    {
        sink->SendNotification(destination, notificationCode, interfaceId, headerSize, header, dataSize, data);
    }
}

void WwanLogVerbose(PCSTR function, const GUID *interfaceId, PCWSTR format, ...)
{
    const EVENT_DESCRIPTOR descriptor = {
        (USHORT)((interfaceId != nullptr) ? 1009 : 1005), 0, 0x10, WINEVENT_LEVEL_VERBOSE, 0, 0, 0x8000000000000000};
    if (!WwanEventEnabled(descriptor))
    {
        return;
    }

    WCHAR message[1024] = {};
    va_list arguments;
    va_start(arguments, format);
    _vsnwprintf_s(message, _TRUNCATE, format, arguments);
    va_end(arguments);

    EVENT_DATA_DESCRIPTOR data[3];
    ULONG count = 0;
    EventDataDescCreate(&data[count++], function, (ULONG)strlen(function) + 1);
    if (interfaceId != nullptr)
    {
        EventDataDescCreate(&data[count++], interfaceId, sizeof(*interfaceId));
    }
    EventDataDescCreate(&data[count++], message, (ULONG)(wcslen(message) + 1) * sizeof(WCHAR));
    WwanEventWrite(descriptor, data, count);
}

namespace wwan
{

WnfSubscribeHelper::WnfSubscribeHelper(const GUID& target, WNF_STATE_NAME stateName) :
    m_stateName(stateName),
    m_subscription(nullptr),
    m_target(target)
{
    InitializeCriticalSection(&m_lock);
    m_unsubscribed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
}

WnfSubscribeHelper::~WnfSubscribeHelper()
{
    Stop();
    if (m_unsubscribed != nullptr)
    {
        CloseHandle(m_unsubscribed);
    }
    DeleteCriticalSection(&m_lock);
}

bool WnfSubscribeHelper::HasStateName(WNF_STATE_NAME stateName) const
{
    return m_stateName == stateName;
}

ULONG WnfSubscribeHelper::Start()
{
    if (m_subscription != nullptr)
    {
        return (ULONG)STATUS_UNSUCCESSFUL;
    }
    return RtlNtStatusToDosError(RtlSubscribeWnfStateChangeNotification(
        &m_subscription, m_stateName, 0, _WnfNotificationCallback, &m_target, nullptr, 0, 1));
}

ULONG WnfSubscribeHelper::Stop()
{
    EnterCriticalSection(&m_lock);
    if (m_subscription == nullptr)
    {
        LeaveCriticalSection(&m_lock);
        return (ULONG)STATUS_UNSUCCESSFUL;
    }
    LeaveCriticalSection(&m_lock);

    //
    // Afterwards no callback uses this object any more.
    //
    NTSTATUS status = RtlUnsubscribeWnfNotificationWithCompletionCallback(
        m_subscription, _UnsubscribeCompleted, m_unsubscribed);
    if (status == STATUS_SUCCESS)
    {
        WaitForSingleObject(m_unsubscribed, INFINITE);
        m_subscription = nullptr;
    }
    return RtlNtStatusToDosError(status);
}

VOID NTAPI WnfSubscribeHelper::_UnsubscribeCompleted(PVOID context)
{
    if (context != nullptr)
    {
        SetEvent(context);
    }
}

NTSTATUS NTAPI WnfSubscribeHelper::_WnfNotificationCallback(
    WNF_STATE_NAME stateName, WNF_CHANGE_STAMP, PWNF_TYPE_ID, PVOID context, const void *buffer, ULONG length)
{
    CELL_ASSERT(context != nullptr);

    IWwanExecutorSink *sink = CWwanManager::GetExecutorSink();
    if (sink != nullptr)
    {
        ULONG error = sink->QueueWnfMessage(*static_cast<const GUID *>(context), stateName, buffer, length);
        if (error != ERROR_SUCCESS)
        {
            WwanLog::Error(
                "wwan::WnfSubscribeHelper::_WnfNotificationCallback", nullptr,
                L"Failed to queue WNF Message. Error = [%u]", error);
        }
    }
    return STATUS_SUCCESS;
}

}

//
// CWwanInterface
//
CWwanInterface::CWwanInterface(
    const GUID& interfaceId,
    _WWAN_INTERFACE_TYPE interfaceType,
    const _WWAN_DRIVER_CAPS& driverCaps,
    const _WWAN_DEVICE_CAPS& deviceCaps) :
    m_interfaceId(interfaceId),
    m_driverCaps(driverCaps),
    m_miniportReadyInfo{},
    m_interfaceType(interfaceType),
    m_destination(new WWAN_DESTINATION{WwanDestinationInterface, interfaceId}),
    m_deviceCaps(new _WWAN_DEVICE_CAPS(deviceCaps))
{
    //
    // Not in the list above: m_settings comes after it.
    //
    m_roamingFilter.reset(new CRoamingFilter(m_settings));
}

CWwanInterface::~CWwanInterface() = default;

ULONG CWwanInterface::SendRequest(
    const GUID& interfaceId,
    ULONG code,
    WWAN_SETQUERY_TYPE type,
    const void *data,
    ULONG dataSize,
    ULONG api,
    ULONG *requestId,
    ULONGLONG sourceHandle,
    ULONGLONG *requestHandle,
    BOOL log,
    int timeout)
{
    WWAN_REQUEST_CONTEXT context = {};
    context.Api = api;
    context.RequestId = CWwanManager::GetNextRequestId();
    context.unknown10 = 1;
    context.SourceHandle = sourceHandle;
    if (requestId != nullptr)
    {
        *requestId = context.RequestId;
    }

    ULONGLONG handle = 0;
    ULONG error = CWwanManager::GetExecutorSink()->SendRequest(
        interfaceId, code, type, context, dataSize, data, &handle, timeout);
    if (requestHandle != nullptr)
    {
        *requestHandle = handle;
    }
    if (log)
    {
        WwanLog::Info(
            "CWwanInterface::SendRequest", &interfaceId,
            L" ret 0x%x code %u type %u api %u cData %d ReqID 0x%x reqHandle 0x%x",
            error, code, type, api, dataSize, context.RequestId, (ULONG)handle);
    }
    return error;
}

//
// CWwanPinCommon. The app for the PIN is in WwanSimSecurity.cpp.
//
//
// While the modem works on an operation, it is found by its own id. After a
// failure it waits for the state of the PIN and is found by the id of that
// query.
//
bool CWwanPinCommon::IsRequest(const _PIN_REQUEST_METADATA& request, ULONG requestId, bool isFollowUp)
{
    if (isFollowUp)
    {
        return (request.FollowUpRequestId != 0) && (request.FollowUpRequestId == requestId);
    }
    return (request.FollowUpRequestId == 0) && (request.RequestId != 0) && (request.RequestId == requestId);
}

bool CWwanPinCommon::GetRequestMetadata(
    const ULONG& requestId, const bool& isFollowUp, _PIN_REQUEST_METADATA& metadata) const
{
    for (const _PIN_REQUEST_METADATA& request : m_pinRequests)
    {
        //
        // An operation whose result came already does not get another one.
        //
        if (IsRequest(request, requestId, isFollowUp) && (isFollowUp || request.FromModem))
        {
            metadata = request;
            return true;
        }
    }
    return false;
}

void CWwanPinCommon::RemoveRequest(const ULONG& requestId, const bool& isFollowUp)
{
    for (auto request = m_pinRequests.begin(); request != m_pinRequests.end(); ++request)
    {
        if (IsRequest(*request, requestId, isFollowUp))
        {
            m_pinRequests.erase(request);
            return;
        }
    }
}

bool CWwanPinCommon::IsPinStateReadyForSimSecurityAppLaunch(const _WWAN_PIN_INFO *pinInfo)
{
    std::shared_ptr<CWwanExecutor> executor = CWwanManager::GetExecutorFromInterfaceGuid(m_interfaceId);
    if (executor == nullptr)
    {
        MicrosoftTelemetryAssertTriggeredNoArgs();
        return false;
    }

    const WwanPinOperationState& state = executor->GetPinOperationState();
    bool isReady = false;
    if ((state.SimSecurityState != WwanPinOperationStateAppLaunching) &&
        (state.SimSecurityState != WwanPinOperationStateAppLaunched))
    {
        //
        // Not between the input of the user and the result: 16, 18 and 20.
        //
        isReady = (((state.UserActionState - WwanPinOperationStateUserEntered) & ~6u) != 0) ||
            (state.UserActionState == WwanPinOperationStateUserEnabled);
    }

    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "WwanSimPin_SimSecurityAppStateBeforeLaunch",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_TELEMETRY),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingGuid(m_interfaceId, "interfaceId"),
        TraceLoggingUInt32(state.AppRequestState, "appRequestOpState"),
        TraceLoggingUInt32(state.SimSecurityState, "simSecurityOpState"),
        TraceLoggingUInt32(state.UserActionState, "userActionOpState"));

    return isReady && (pinInfo->PinState == WwanPinStateEnter);
}

void CWwanPinCommon::UpdateOnSIMSecurityAppStateChange(ULONG state)
{
    std::shared_ptr<CWwanExecutor> executor = CWwanManager::GetExecutorFromInterfaceGuid(m_interfaceId);
    CELL_ASSERT(executor != nullptr);
    if (executor != nullptr)
    {
        executor->GetPinOperationState().SimSecurityState = state;
    }
}

void CWwanPinCommon::UpdateOnSIMSecurityAppStateChange(const WWAN_INTF_OP_INFO *result)
{
    std::shared_ptr<CWwanExecutor> executor = CWwanManager::GetExecutorFromInterfaceGuid(m_interfaceId);
    CELL_ASSERT(executor != nullptr);
    if (executor != nullptr)
    {
        WwanPinOperationState& state = executor->GetPinOperationState();
        state.SimSecurityState = (result->Status != ERROR_SUCCESS)
            ? WwanPinOperationStateAppFailed : WwanPinOperationStateAppLaunched;

        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "WwanSimPin_SimSecurityAppStateLaunched",
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_TELEMETRY),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingUInt32(result->Status, "status"),
            TraceLoggingUInt32(result->RequestId, "requestId"),
            TraceLoggingGuid(m_interfaceId, "interfaceId"),
            TraceLoggingUInt32(state.AppRequestState, "appRequestOpState"),
            TraceLoggingUInt32(state.SimSecurityState, "simSecurityOpState"),
            TraceLoggingUInt32(state.UserActionState, "userActionOpState"));
    }

    _PIN_REQUEST_METADATA request = {};
    if (GetRequestMetadata(result->RequestId, false, request))
    {
        WWAN_PIN_RESULT_NOTIFICATION notification = {};
        notification.Status = result->Status;
        notification.ExecutorIndex = (executor != nullptr) ? executor->GetExecutorIndex() : 0;
        notification.PinOperation = request.PinOperation;
        notification.PinInfo.PinType = request.PinType;
        notification.PinInfo.PinState = WwanPinStateEnter;
        WwanNhNotificationDispatcherWithHeader(
            m_destination->Destination, WwanNotificationPinResult, m_destination->InterfaceGuid, 0, nullptr,
            sizeof(notification), &notification);
        RemoveRequest(result->RequestId, false);
    }
}

//
// CWwanExecutor
//
CWwanExecutor::CWwanExecutor(
    const GUID& interfaceId,
    ULONG modemIndex,
    ULONG executorIndex,
    const _WWAN_DRIVER_CAPS& driverCaps,
    const _WWAN_DEVICE_CAPS& deviceCaps,
    _WWAN_INTERFACE_TYPE interfaceType,
    const ModemOptionalFeatures& optionalFeatures) :
    CWwanPinCommon(interfaceId, interfaceType, driverCaps, deviceCaps),
    m_dataModemIndex(modemIndex),
    m_dataExecutorIndex(executorIndex),
    m_optionalFeatures(optionalFeatures),
    m_pinOperationState{},
    m_isInitialized(false)
{
    m_provisioningComplete = std::make_unique<wwan::WnfSubscribeHelper>(m_interfaceId, WNF_PROV_TURN_COMPLETE);
    m_provisioningComplete->Start();
}

CWwanExecutor::~CWwanExecutor() = default;

ULONG CWwanExecutor::SetInformation(
    const GUID *interfaceId,
    WWAN_INTF_OPCODE opcode,
    ULONG dataSize,
    const BYTE *data,
    ULONG64 sourceHandle,
    ULONG *requestId,
    ULONG *reasonCode)
{
    ULONG newRequestId = 0;
    ULONG newReasonCode = 0;
    ULONG error;

    if ((dataSize == 0) || (data == nullptr) || (interfaceId == nullptr))
    {
        WwanLog::Error(
            "CWwanExecutor::SetInformation", nullptr,
            L"CWwanExecutor::SetInformation called with dataSize == 0 or ppData/pInterfaceGuid in NULL");
        return ERROR_INVALID_PARAMETER;
    }

    WwanLog::Info("CWwanExecutor::SetInformation", interfaceId, L"called with opCode = [%u]", opcode);

    BYTE *input = const_cast<BYTE *>(data);
    switch ((ULONG)opcode)
    {
    case WWAN_INTF_OPCODE_SIM_PIN:
    {
        _WWAN_PIN_ACTION *pinAction = reinterpret_cast<_WWAN_PIN_ACTION *>(input);
        int launchApp = pinAction->LaunchApp;

        error = UpdatePinOperationStateOnRquest(pinAction->PinOperation, launchApp);
        if (error == ERROR_SUCCESS)
        {
            error = DoSimPinOperation(pinAction, sourceHandle, &newRequestId, &newReasonCode);
        }
        if (error != ERROR_SUCCESS)
        {
            m_pinOperationState = {};
        }
        break;
    }

    case WWAN_INTF_OPCODE_RADIO_STATE:
        error = DoRadioState(*reinterpret_cast<const _WWAN_RADIO *>(data), &newRequestId, &newReasonCode);
        break;

    case WWAN_INTF_OPCODE_PREFERRED_PROVIDERS:
        error = DoSetPreferredProviders(
            reinterpret_cast<WWAN_PREFERRED_PROVIDER_LIST *>(input), dataSize, &newRequestId, &newReasonCode);
        break;

    case WWAN_INTF_OPCODE_VENDOR_SPECIFIC:
        error = DoVendorSpecific(
            reinterpret_cast<_WWAN_VENDOR_SPECIFIC *>(input), dataSize, &newRequestId, &newReasonCode);
        break;

    case WWAN_INTF_OPCODE_SOFTSWAP:
        error = DoSoftswap(dataSize, data, &newRequestId, &newReasonCode);
        break;

    case WWAN_INTF_OPCODE_RESET_MODEM:
        error = DoResetModem(dataSize, data, &newRequestId, &newReasonCode);
        break;

    default:
        //
        // The operations for connections, profiles, SAR and slots are still in
        // the WWAN service.
        //
        error = ERROR_INVALID_PARAMETER;
        break;
    }

    if (requestId != nullptr)
    {
        *requestId = newRequestId;
    }
    if (reasonCode != nullptr)
    {
        *reasonCode = newReasonCode;
    }
    return error;
}

void CWwanExecutor::OnNdisNotification(const WWAN_EVENT *event, const GUID *)
{
    if ((event->Code == WwanEventCodeReadyInfo) &&
        ((event->Type == WwanEventTypeIndication) || (event->Status == ERROR_SUCCESS)))
    {
        memcpy(&m_miniportReadyInfo, event->Data, sizeof(m_miniportReadyInfo));
    }
}

void CWwanExecutor::SendIStreamNotification(const GUID *interfaceId, const WWAN_EVENT *event)
{
    if (interfaceId == nullptr)
    {
        interfaceId = &m_interfaceId;
    }

    WWAN_INTERFACE_OBJECT *object = nullptr;
    ULONG size = 0;
    if (GetWwanInterfaceObject(interfaceId, &object, &size, event) != ERROR_SUCCESS)
    {
        MicrosoftTelemetryAssertTriggeredNoArgs();
    }
    else if (object != nullptr)
    {
        WwanNhNotificationDispatcherWithHeader(
            (object->IsAdditionalInterface != 0) ? WwanDestinationAdditionalInterface : WwanDestinationInterface,
            WwanNotificationInterfaceObject, *interfaceId, 0, nullptr, size, object);
        WwanMemFree(object);
    }
}

void CWwanExecutor::_InitApiObject(WWAN_INTERFACE_OBJECT *object, const WWAN_EVENT *event)
{
    if (event->Type == WwanEventTypeResponse)
    {
        WWAN_REQUEST_CONTEXT context = {};
        ULONG extra = 0;
        if (Sink().GetRequestContext(event->TransactionHandle, &context, &extra))
        {
            object->Request = context;
            if (extra != 0)
            {
                object->unknown720[0] = extra;
            }
            object->Request.Status = event->Status;
        }
        else
        {
            MicrosoftTelemetryAssertTriggeredNoArgs();
        }
    }
    else if (event->Type == WwanEventTypeSource)
    {
        //
        // Such an event has the context where others have the handle.
        //
        memcpy(&object->Request, &event->TransactionHandle, sizeof(object->Request));
    }
}

void CWwanExecutor::ETW_UICCOperationResult(const ULONG *requestId, PCSTR operation, ULONG status)
{
    const EVENT_DESCRIPTOR& descriptor = (status != ERROR_SUCCESS) ? WwanUICCOperationError : WwanUICCOperation;
    if (!WwanEventEnabled(descriptor))
    {
        return;
    }

    ULONG id = (requestId != nullptr) ? *requestId : 0;
    ULONG interfaceType = m_interfaceType;
    if (operation == nullptr)
    {
        operation = "NULL";
    }

    EVENT_DATA_DESCRIPTOR data[7];
    EventDataDescCreate(&data[0], &m_interfaceId, sizeof(m_interfaceId));
    EventDataDescCreate(&data[1], &m_dataModemIndex, sizeof(m_dataModemIndex));
    EventDataDescCreate(&data[2], &m_dataExecutorIndex, sizeof(m_dataExecutorIndex));
    EventDataDescCreate(&data[3], &id, sizeof(id));
    EventDataDescCreate(&data[4], &interfaceType, sizeof(interfaceType));
    EventDataDescCreate(&data[5], operation, (ULONG)strlen(operation) + 1);
    EventDataDescCreate(&data[6], &status, sizeof(status));
    WwanEventWrite(descriptor, data, (status != ERROR_SUCCESS) ? 7 : 6);
}

void CWwanExecutor::getCellularVoiceCanGuid(GUID& canId) const
{
    canId = GUID_NULL;
    if (m_dataExecutorIndex < ARRAYSIZE(CellularVoiceCanIds))
    {
        canId = CellularVoiceCanIds[m_dataExecutorIndex];
    }
    else
    {
        WwanLog::Error(
            "CWwanDataExecutor::_GetCellularVoiceCanGuidFromExecutorId", nullptr, L"executor (%d) out of range",
            m_dataExecutorIndex);
    }
}

//
// Whether this is a complete message of the device service of Windows phones:
// GUID, id, size, data.
//
bool CWwanExecutor::shallWeProcessDSNotification(const WWAN_EVENT *event)
{
    static const struct
    {
        ULONG Command;
        ULONG Size;
    } responseSizes[] =
    {
        {0xBEEF1001, 8}, {0xBEEF1002, 432}, {0xBEEF1003, 8}, {0xBEEF1004, 8}, {0xBEEF1005, 8}, {0xBEEF1006, 236},
        {0xBEEF1007, 212}, {0xBEEF1008, 16}, {0xBEEF1009, 4}, {0xBEEF100A, 1272}, {0xBEEF100C, 4}
    },
    eventSizes[] =
    {
        {0xBEEF1001, 4}, {0xDEEF1001, 4}, {0xDEEF1002, 12}, {0xDEEF1003, 208}, {0xDEEF1005, 16}, {0xBEEF1008, 16},
        {0xDEEF1006, 4}, {0xBEEF100C, 4}
    };

    const bool isEvent = (event->Code == WwanEventCodeDeviceServiceEvent);
    const ULONG headerSize = isEvent ? 8 : 24;
    if (event->DataSize < headerSize)
    {
        WwanLog::Error(
            "CWwanDataExecutor::shallWeProcessDSNotification", nullptr,
            L"Invalid length (%d) for DS event/response header (%d)", event->DataSize, headerSize);
        return false;
    }

    ULONG command;
    ULONG size;
    memcpy(&command, event->Data + 16, sizeof(command));
    memcpy(&size, event->Data + 20, sizeof(size));

    if (memcmp(event->Data, &WinPhoneExtensionDeviceServiceGuid, sizeof(GUID)) != 0)
    {
        WwanLogVerbose(
            "CWwanDataExecutor::shallWeProcessDSNotification", nullptr, L" not a WP DS event/response. skip ...");
        return false;
    }
    if ((size + headerSize < size) || (event->DataSize < size + headerSize))
    {
        WwanLog::Error(
            "CWwanDataExecutor::shallWeProcessDSNotification", nullptr,
            L"Invalid length (%d) for device service event data (hdr %d data %d)", event->DataSize, headerSize, size);
        return false;
    }

    ULONG expected = 0;
    if (isEvent)
    {
        for (const auto& entry : eventSizes)
        {
            if (entry.Command == command)
            {
                expected = entry.Size;
            }
        }
    }
    else
    {
        for (const auto& entry : responseSizes)
        {
            if ((command == entry.Command) || (command == entry.Command + WinPhoneResponseFlag))
            {
                expected = entry.Size;
            }
        }
    }

    if (size < expected)
    {
        WwanLog::Error(
            "CWwanDataExecutor::shallWeProcessDSNotification", nullptr,
            L"data size (%d) too small for WP DS %s ID 0x%x (expected %d)", size, isEvent ? L"Event" : L"Response",
            command, expected);
        return false;
    }
    return true;
}

ULONG CWwanExecutor::UpdatePinOperationStateOnRquest(const _WWAN_PIN_OPERATION& operation, const int& launchApp)
{
    ULONG error = ERROR_SUCCESS;

    switch (operation)
    {
    case WwanPinOperationEnter:
        m_pinOperationState.UserActionState = WwanPinOperationStateUserEnter;
        break;
    case WwanPinOperationEnable:
    case WwanPinOperationDisable:
        m_pinOperationState.UserActionState = WwanPinOperationStateUserEnablement;
        break;
    case WwanPinOperationChange:
        m_pinOperationState.UserActionState = WwanPinOperationStateUserChange;
        break;
    default:
        error = ERROR_INVALID_DATA;
        break;
    }

    if (launchApp != 0)
    {
        m_pinOperationState.AppRequestState = WwanPinOperationStateAppRequested;
    }

    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "WwanSimPin_SimSecurityOpsStateUpdate",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_TELEMETRY),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingGuid(m_interfaceId, "interfaceId"),
        TraceLoggingUInt32(m_pinOperationState.AppRequestState, "appRequestOpState"),
        TraceLoggingUInt32(m_pinOperationState.SimSecurityState, "simSecurityOpState"),
        TraceLoggingUInt32(m_pinOperationState.UserActionState, "userActionOpState"),
        TraceLoggingUInt32(m_pinOperationState.ModemState, "modemOpState"));
    return error;
}

//
// CWwanModem
//
CWwanModem::CWwanModem(const GUID& modemId, ULONG modemIndex, const _WWAN_DRIVER_CAPS& driverCaps) :
    m_modemId(modemId),
    m_modemIndex(modemIndex),
    m_modemConfig{},
    m_isInitialized(false),
    m_driverCaps(driverCaps),
    m_powerState((MODEMPOWERSTATE)0),
    m_radioType(0),
    m_resetState(0)
{
    m_systemConfig = std::make_unique<wwan::WnfSubscribeHelper>(m_modemId, WNF_CELL_SYSTEM_CONFIG);
    m_systemConfig->Start();
}

CWwanModem::~CWwanModem() = default;

std::shared_ptr<CWwanExecutor> CWwanModem::AddExecutor(
    const GUID& interfaceId,
    ULONG executorIndex,
    const _WWAN_DEVICE_CAPS& deviceCaps,
    _WWAN_INTERFACE_TYPE interfaceType,
    const ModemOptionalFeatures& optionalFeatures)
{
    if ((interfaceType != WwanInterfaceTypeRil2) && (interfaceType != WwanInterfaceTypeRil3) &&
        (interfaceType != WwanInterfaceTypeRil5))
    {
        return nullptr;
    }

    std::shared_ptr<CWwanExecutor> executor = std::make_shared<CWwanExecutorRil>(
        this, interfaceId, m_modemId, m_modemIndex, executorIndex, m_driverCaps, deviceCaps, interfaceType,
        optionalFeatures);

    //
    // Otherwise onModemConfigPublished does it.
    //
    if (m_modemConfig.ModemId == m_modemId)
    {
        executor->Initialize(&m_modemConfig, sizeof(m_modemConfig));
    }
    m_executors[interfaceId] = executor;
    return executor;
}

void CWwanModem::RemoveExecutor(const GUID& interfaceId)
{
    m_executors.erase(interfaceId);
}

/*++

Routine Description:

    Match a modem configuration against the current subscriptions. A
    notification can be queued before a new system configuration replaces
    the modem state names and delivered after the replacement.

--*/

bool CWwanModem::IsModemConfig(WNF_STATE_NAME stateName, ULONG dataSize) const
{
    for (const auto& subscription : m_modemConfigs)
    {
        if (subscription->HasStateName(stateName) && (dataSize == sizeof(WNF_CELL_MODEM_CONFIG_TYPE)))
        {
            return true;
        }
    }

    return false;
}

void CWwanModem::OnWnfNotification(const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize)
{
    if (target != m_modemId)
    {
        return;
    }

    if (stateName == WNF_CELL_SYSTEM_CONFIG)
    {
        CELL_ASSERT(dataSize == sizeof(WNF_CELL_SYSTEM_CONFIG_TYPE));
        onSystemConfigPublished(static_cast<const WNF_CELL_SYSTEM_CONFIG_TYPE *>(data));
    }
    else if (stateName == m_modemConfig.PowerState)
    {
        CELL_ASSERT(dataSize == sizeof(ULONG));
        onModemPower(*static_cast<const MODEMPOWERSTATE *>(data));
    }
    else if (stateName == m_modemConfig.RadioType)
    {
        CELL_ASSERT(dataSize == sizeof(ULONG));
        m_radioType = *static_cast<const ULONG *>(data);
    }
    else if (stateName == m_modemConfig.ModemResetState)
    {
        CELL_ASSERT(dataSize == sizeof(ULONG));
        m_resetState = *static_cast<const ULONG *>(data);

        BOOL isReset;
        if (m_resetState == 2)
        {
            isReset = FALSE;
        }
        else if (m_resetState == 3)
        {
            isReset = TRUE;
        }
        else
        {
            return;
        }
        WwanNhNotificationDispatcherWithHeader(
            WwanDestinationInterface, WwanNotificationModemReset, m_modemId, 0, nullptr, sizeof(isReset), &isReset);
    }
    else if (IsModemConfig(stateName, dataSize))
    {
        onModemConfigPublished(static_cast<const WNF_CELL_MODEM_CONFIG_TYPE *>(data));
    }
}

void CWwanModem::onSystemConfigPublished(const WNF_CELL_SYSTEM_CONFIG_TYPE *systemConfig)
{
    m_modemConfigs.clear();
    for (ULONG i = 0; i < systemConfig->ModemCount; i++)
    {
        auto subscription = std::make_unique<wwan::WnfSubscribeHelper>(m_modemId, systemConfig->ModemConfig[i]);
        ULONG error = subscription->Start();
        if ((error & 0x80000000) != 0)
        {
            WwanLog::Error(
                "CWwanModem::onSystemConfigPublished", nullptr,
                L"Error trying to subscribe to modemconfig state, hr=[%x]", error);
        }
        m_modemConfigs.push_back(std::move(subscription));
    }
}

void CWwanModem::onModemConfigPublished(const WNF_CELL_MODEM_CONFIG_TYPE *modemConfig)
{
    WwanLog::Info(
        "CWwanModem::onModemConfigPublished", nullptr, L" modem info is available (cSlot %d cCan %d)",
        modemConfig->SlotCount, modemConfig->CanCount);

    m_modemConfig = *modemConfig;
    for (const auto& entry : m_executors)
    {
        std::shared_ptr<CWwanExecutor> executor = entry.second;
        executor->Initialize(&m_modemConfig, sizeof(m_modemConfig));
    }
    if ((m_modemConfig.CanCount != 0) && !m_isInitialized)
    {
        initialize();
    }
}

void CWwanModem::initialize()
{
    m_isInitialized = true;
    CELL_ASSERT(m_modemConfig.CanCount != 0);

    m_powerStateChange = std::make_unique<wwan::WnfSubscribeHelper>(m_modemId, m_modemConfig.PowerState);
    m_powerStateChange->Start();
    m_radioTypeChange = std::make_unique<wwan::WnfSubscribeHelper>(m_modemId, m_modemConfig.RadioType);
    m_radioTypeChange->Start();
    m_resetStateChange = std::make_unique<wwan::WnfSubscribeHelper>(m_modemId, m_modemConfig.ModemResetState);
    m_resetStateChange->Start();
}

void CWwanModem::onModemPower(MODEMPOWERSTATE powerState)
{
    m_powerState = powerState;
    if ((powerState == MODEM_POWER_OFF) || (powerState == MODEM_POWER_ON))
    {
        for (const auto& entry : m_executors)
        {
            std::shared_ptr<CWwanExecutor> executor = entry.second;
            executor->OnModemPowerStateChangedNotification(
                (powerState == MODEM_POWER_ON) ? WwanRadioOn : WwanRadioOff);
        }
    }
}

void CWwanModem::OnExecutorPowerStateChange(const GUID& interfaceId, const _WWAN_RADIO& radio)
{
    CELL_ASSERT(m_executors.find(interfaceId) != m_executors.end());

    if (m_executors.size() > 1)
    {
        bool isOn = (radio == WwanRadioOn);
        for (const auto& entry : m_executors)
        {
            std::shared_ptr<CWwanExecutor> executor = entry.second;
            _WWAN_RADIO_STATE radioState;
            executor->GetRadioState(&radioState);
            if (radioState.SwRadioState == WwanRadioOn)
            {
                isOn = true;
                break;
            }
        }
        CellService::GetServiceInstance()->SetPowerState(
            m_modemId, isOn ? MODEM_POWER_ON : MODEM_POWER_OFF, PowerStateChangeReason_UserChoice);
    }
}
