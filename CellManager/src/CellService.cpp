/*++

Module Name:

    CellService.cpp

Abstract:

    Start and stop of CellManager, the list of modems, and what the system
    tells the service. The requests are in CellServiceRequests.cpp.

--*/

#include "pch.h"
#include "ApnSettingsStore.h"
#include "CellService.h"
#include "CellularModemContainer.h"
#include "Settings.h"
#include "Telemetry.h"
#include "UpdateHelper.h"

#define CELLSERVICE_FILE "onecoreuap\\net\\wwan\\service\\cellmanager\\lib\\cellservice.cpp"

namespace
{
const IID IID_ICellularModemExistenceChangeExtension =
    {0x7e0b9bdc, 0x8538, 0x4de8, {0xa7, 0x2c, 0x96, 0xb3, 0xa5, 0x25, 0x24, 0x2f}};

//
// Notifications the RIL may send, as bits of SetNotificationFilterState.
//
const ULONG NotificationFilterAll = 0xF;
const ULONG NotificationFilterLocationUpdate = 0x4;

ULONG g_cActiveWnfNotifications;

//
// Moves the settings of an older version. Stops at the first failure.
//
HRESULT CheckUpdate(const UpdateHelper& updateHelper)
{
    for (const auto& plugin : updateHelper.GetPlugins())
    {
        HRESULT hr = plugin->CheckUpdate();
        if (FAILED(hr))
        {
            EventWriteCellCoreUpdate_InvalidHR(48, hr);
            return hr;
        }
    }
    return S_OK;
}

//
// Ends the notifications of a modem that is gone.
//
HRESULT UnregisterModem(CCellularModemContainer *container, ICellularModemInternal *modem)
{
    HRESULT hr = modem->UnregisterForRadioConfigInUseChanges(container);
    if (FAILED(hr))
    {
        return hr;
    }
    EventWriteCellularModemContainer_UnregisterForRadioConfigInUseChanges(container->Dispatch_GetIndex());

    hr = modem->UnregisterForEquipmentStateChanges(container);
    if (FAILED(hr))
    {
        return hr;
    }
    EventWriteCellularModemContainer_UnregisterForEquipmentStateChanges(container->Dispatch_GetIndex());

    hr = modem->UnregisterForModemResetStateChanges(container);
    if (FAILED(hr))
    {
        return hr;
    }
    EventWriteCellularModemContainer_UnregisterForModemResetChanges(container->Dispatch_GetIndex());
    return S_OK;
}
}

CellService *CellService::s_Instance;

CellService::CellService() :
    SynchronizedObject(nullptr),
    m_refCount(1),
    m_modemsToPowerOff(0),
    m_readyToStopEvent(nullptr),
    m_stopping(FALSE),
    m_locationUpdateFilterOverride(FALSE),
    m_backlightOn(FALSE),
    m_ikeextRunning(false)
{
    m_settings = std::shared_ptr<CellManager::CSettings>(new (std::nothrow) CellManager::CSettings());
}

CellService::~CellService()
{
    EventWriteCellService_InstanceDestroyed();
}

CellService *CellService::GetServiceInstance()
{
    if (s_Instance == nullptr)
    {
        CellService *created = new (std::nothrow) CellService();

        //
        // Another thread may have been faster.
        //
        if (InterlockedCompareExchangePointer(
                reinterpret_cast<void *volatile *>(&s_Instance), created, nullptr) != nullptr)
        {
            created->Release();
        }
    }
    return s_Instance;
}

void CellService::Initialize(HANDLE readyToStopEvent)
{
    m_readyToStopEvent = readyToStopEvent;
    EnqueueEvent(EventInitialize);
}

void CellService::Dispatch_Initialize()
{
    m_stopping = FALSE;

    HRESULT hr = CoCreateInstance(CLSID_Cellular, nullptr, CLSCTX_ALL, __uuidof(ICellular), (void **)&m_cellular);
    if (FAILED(hr))
    {
        EventWriteCellService_ICellularCoCreateInstance_Failed(hr);
        __FatalError(CELLSERVICE_FILE, 136, "CoCreateInstance", hr);
    }

    m_apnSettingsStore = std::shared_ptr<CApnSettingsStore>(new (std::nothrow) CApnSettingsStore(m_cellular));

    std::unique_ptr<UpdateHelper> updateHelper(new (std::nothrow) UpdateHelper(m_apnSettingsStore));
    if (updateHelper == nullptr)
    {
        EventWriteCellularModemContainer_InvalidHR(151, (ULONG)E_OUTOFMEMORY);
    }
    else
    {
        hr = updateHelper->Initialize();
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_InvalidHR(157, hr);
            __FatalError(CELLSERVICE_FILE, 158, "UpdateHelper::Initialize", GetLastError());
        }
        else
        {
            hr = CheckUpdate(*updateHelper);
            if (FAILED(hr))
            {
                EventWriteCellularModemContainer_InvalidHR(164, hr);
                __FatalError(CELLSERVICE_FILE, 165, "UpdateHelper::CheckUpdate", GetLastError());
            }
        }
    }

    WNF_STATE_NAME systemConfigState = WNF_CELL_SYSTEM_CONFIG;
    hr = CWnfPublisher<WNF_CELL_SYSTEM_CONFIG_TYPE>::LoadOrCreate(
        m_systemConfig, &systemConfigState, L"WNF_CELL_SYSTEM_CONFIG_TYPE");
    if (FAILED(hr))
    {
        __FatalError(CELLSERVICE_FILE, 174, "LoadOrCreate", hr);
    }

    WNF_STATE_NAME emergencyState = WNF_CELL_EMERGENCY_CALLBACK_MODE_STATUS;
    hr = CWnfPublisher<ULONG>::LoadOrCreate(m_emergencyCallbackMode, &emergencyState, L"DWORD");
    if (FAILED(hr))
    {
        __FatalError(CELLSERVICE_FILE, 181, "LoadOrCreate", hr);
    }

    hr = m_cellular->RegisterForModemExistenceChanges(this);
    if (FAILED(hr))
    {
        EventWriteCellService_RegisterForModemExistenceChanges_Failed(hr);
        __FatalError(CELLSERVICE_FILE, 188, "RegisterForModemExistenceChanges", hr);
    }
    EventWriteCellService_ListeningForModems();

    hr = m_cellular->RegisterForEmergencyModeChanges(this);
    if (FAILED(hr))
    {
        EventWriteCellService_RegisterForEmergencyModeChanges_Failed(hr);
        __FatalError(CELLSERVICE_FILE, 196, "RegisterForEmergencyModeChanges", hr);
    }
    EventWriteCellService_ListeningForEmergencyMode();

    m_monitorSubscription.Attach(new (std::nothrow) WnfSubscribeHelper(WNF_OS_MONITOR_ON));
    hr = m_monitorSubscription.p->Start(this);
    if (FAILED(hr))
    {
        EventWriteCellService_RtlSubscribeWnfStateChangeNotification_Failed(hr);
    }
}

HRESULT CellService::Uninitialize()
{
    EnqueueEvent(EventUninitialize);

    HRESULT hr = m_cellular->WaitForDestroyCompletion();
    if (FAILED(hr))
    {
        __FatalError(CELLSERVICE_FILE, 218, "WaitForDestroyCompletion", hr);
    }

    //
    // Work that is still queued has to end before the caller lets the service go.
    //
    Synchronizer *synchronizer = m_synchronizer;
    synchronizer->AddRef();
    while (synchronizer->IsRunning())
    {
        Sleep(100);
    }
    synchronizer->Release();
    return S_OK;
}

HRESULT CellService::OnModemAdded(ICellularModem *modem)
{
    modem->AddRef();
    EnqueueEvent(EventModemAdded, modem);
    return S_OK;
}

void CellService::Dispatch_OnModemAdded(ICellularModem *modem)
{
    if (m_stopping)
    {
        //
        // The reference OnModemAdded took stays.
        //
        EventWriteCellService_ModemAddedWhileCellManagerStopping();
        return;
    }

    CComPtr<ICellularModem> modemReference(modem);
    ATL::CComQIPtr<ICellularModemInternal> modemInternal(modem);
    if (modemInternal != nullptr)
    {
        ULONG modemIndex;
        HRESULT hr = modemInternal->GetModemIndex(&modemIndex);
        if (FAILED(hr))
        {
            __FatalError(CELLSERVICE_FILE, 286, "GetModemIndex", hr);
        }

        //
        // The RIL counts the modems from 1.
        //
        CELL_ASSERT(modemIndex != 0);
        --modemIndex;

        WNF_CELL_SYSTEM_CONFIG_TYPE& systemConfig = m_systemConfig->m_Data;
        if (systemConfig.ModemCount <= modemIndex)
        {
            systemConfig.ModemCount = modemIndex + 1;
        }

        //
        // A state another version of the service made is not used again.
        //
        WNF_STATE_NAME& modemState = systemConfig.ModemConfig[modemIndex];
        if ((modemState.Data[0] != 0) && (modemState.Data[1] != 0))
        {
            ULONG valueSize = 0;
            std::unique_ptr<BYTE[]> value(new BYTE[sizeof(WNF_CELL_MODEM_CONFIG_TYPE)]);
            WnfRepository::_ReadValue(modemState, value.get(), sizeof(WNF_CELL_MODEM_CONFIG_TYPE), valueSize, nullptr);
            if (valueSize != sizeof(WNF_CELL_MODEM_CONFIG_TYPE))
            {
                modemState = {};
            }
        }

        std::unique_ptr<CWnfPublisher<WNF_CELL_MODEM_CONFIG_TYPE>> modemConfig;
        hr = CWnfPublisher<WNF_CELL_MODEM_CONFIG_TYPE>::LoadOrCreate(
            modemConfig, &modemState, L"WNF_CELL_MODEM_CONFIG_TYPE");
        if (FAILED(hr))
        {
            __FatalError(CELLSERVICE_FILE, 332, "LoadOrCreate", hr);
        }

        Synchronizer *synchronizer = m_synchronizer;
        synchronizer->AddRef();
        CCellularModemContainer *container = new (std::nothrow) CCellularModemContainer(
            modemInternal, m_cellular, modemConfig.release(), m_settings, m_apnSettingsStore, synchronizer);
        synchronizer->Release();

        m_modems.push_back(container);

        hr = container->Dispatch_Initialize();
        if (FAILED(hr))
        {
            __FatalError(CELLSERVICE_FILE, 346, "Initialize", hr);
        }

        GUID modemId = container->Dispatch_GetID();
        EventWriteCellService_ModemAdded((ULONG)m_modems.size(), &modemId);
    }
    modem->Release();
}

HRESULT CellService::OnModemRemoved(ICellularModem *modem)
{
    modem->AddRef();
    EnqueueEvent(EventModemRemoved, modem);
    return S_OK;
}

void CellService::Dispatch_OnModemRemoved(ICellularModem *modem)
{
    CComPtr<ICellularModem> modemReference(modem);
    GUID modemId;

    modem->GetId(&modemId);
    for (auto it = m_modems.begin(); it != m_modems.end(); ++it)
    {
        if ((*it)->Dispatch_GetID() == modemId)
        {
            UnregisterModem(*it, (*it)->m_spModem);
            (*it)->Release();
            m_modems.erase(it);
            EventWriteCellService_ModemRemoved((ULONG)m_modems.size(), &modemId);
            break;
        }
    }
    modem->Release();
}

HRESULT CellService::OnModemExistenceDone()
{
    EnqueueEvent(EventModemExistenceDone);
    return S_OK;
}

void CellService::Dispatch_OnModemExistenceDone()
{
    if (m_stopping)
    {
        EventWriteCellService_ModemExistenceDoneWhileCellManagerStopping();
        return;
    }

    //
    // Now that all modems are known, others may read their states.
    //
    EventWriteCellService_ModemExistenceDone((ULONG)m_modems.size());
    m_systemConfig->Publish();
}

HRESULT CellService::OnModemShuttingDown(ICellularModem *modem)
{
    modem->AddRef();
    EnqueueEvent(EventModemShuttingDown, modem);
    return S_OK;
}

void CellService::Dispatch_OnModemShuttingDown(ICellularModem *modem)
{
    GUID modemId;

    modem->GetId(&modemId);
    CCellularModemContainer *container = FindModem(modemId);
    if (container != nullptr)
    {
        container->SetShuttingDown();
        EventWriteCellService_ModemIsShuttingDown(container->Dispatch_GetIndex());
    }
    modem->Release();
}

CCellularModemContainer *CellService::FindModem(const GUID& modemId)
{
    for (CCellularModemContainer *container : m_modems)
    {
        if (container->Dispatch_GetID() == modemId)
        {
            return container;
        }
    }
    return nullptr;
}

HRESULT CellService::OnWnfNotification(WNF_STATE_NAME stateName, const void *buffer, ULONG bufferSize)
{
    CELL_ASSERT(IsSynchronized());

    if (stateName == WNF_OS_MONITOR_ON)
    {
        if ((buffer != nullptr) && (bufferSize == sizeof(ULONG)))
        {
            Dispatch_OnBacklightTurnedOn(*(const ULONG *)buffer == 1);
        }
    }
    else
    {
        EventWriteCellService_UnexpectedWnfName(stateName.Data[0], stateName.Data[1]);
    }
    return S_OK;
}

HRESULT CellService::OnEmergencyModeChanged(ICan * /* can */, BOOL emergencyMode)
{
    EnqueueEvent(EventEmergencyModeChanged, (void *)(LONG_PTR)emergencyMode);
    return S_OK;
}

HRESULT CellService::OnEmergencyNumberListChanged(RILEMERGENCYNUMBERSLIST * /* numbers */, ULONG /* count */)
{
    return S_OK;
}

void CellService::OnIkeextServiceStatusChanged(DWORD notify)
{
    EnqueueEvent(EventIkeextServiceStatusChanged, (void *)(ULONG_PTR)notify);
}

void CellService::Dispatch(int eventId, void *arg1, void *arg2, void *arg3)
{
    HRESULT hr;

    switch ((unsigned int)eventId)
    {
    case EventInitialize:
        Dispatch_Initialize();
        break;

    case EventUninitialize:
        m_stopping = TRUE;
        if (m_monitorSubscription != nullptr)
        {
            m_monitorSubscription.p->Stop();
        }
        m_apnSettingsStore.reset();
        hr = m_cellular->Destroy();
        if (FAILED(hr))
        {
            __FatalError(CELLSERVICE_FILE, 251, "Destroy", hr);
        }
        break;

    case EventModemAdded:
        Dispatch_OnModemAdded(static_cast<ICellularModem *>(arg1));
        break;

    case EventModemRemoved:
        Dispatch_OnModemRemoved(static_cast<ICellularModem *>(arg1));
        break;

    case EventModemExistenceDone:
        Dispatch_OnModemExistenceDone();
        break;

    case EventSetPowerStateForAllModems:
        Dispatch_SetPowerStateForAllModems(static_cast<ArgStruct *>(arg1));
        break;

    case EventSetPowerState:
        Dispatch_SetPowerState(static_cast<ArgStruct *>(arg1));
        break;

    case EventScanForAvailableOperators:
        Dispatch_ScanForAvailableOperators(static_cast<ArgStruct *>(arg1));
        break;

    case EventSaveRegistrationPreferences:
        Dispatch_SaveRegistrationPreferences(static_cast<ArgStruct *>(arg1));
        break;

    case EventSetCanPowerState:
        Dispatch_SetCanPowerState(static_cast<ArgStruct *>(arg1));
        break;

    case EventSetFriendlyName:
        Dispatch_SetFriendlyName(static_cast<ArgStruct *>(arg1));
        break;

    case EventSetDataAffinityForSlot:
        Dispatch_SetDataAffinityforSlot(static_cast<ArgStruct *>(arg1));
        break;

    case EventModemShuttingDown:
        Dispatch_OnModemShuttingDown(static_cast<ICellularModem *>(arg1));
        break;

    case EventSaveUiccPin:
        Dispatch_OnSaveUiccPin(static_cast<ArgStruct *>(arg1));
        break;

    case EventSetLocationUpdateFilterOverride:
        Dispatch_SetLocationUpdateFilterOverride(static_cast<ArgStruct *>(arg1));
        break;

    case EventGetMccFromSidNid:
        Dispatch_GetMccFromSidNid(static_cast<ArgStruct *>(arg1));
        break;

    case EventWnfCallback:
        Dispatch_WnfCallback(
            static_cast<WnfSubscribeHelper *>(arg1), static_cast<const BYTE *>(arg2), (ULONG)(ULONG_PTR)arg3);
        break;

    case EventSwitchToNextCDMANetwork:
        Dispatch_SwitchToNextCDMANetwork(static_cast<ArgStruct *>(arg1));
        break;

    case EventAsyncCellularCommand:
    {
        ArgStruct *args = static_cast<ArgStruct *>(arg1);
        GUID *modemId = static_cast<GUID *>((*args)[0]);
        GUID *canId = static_cast<GUID *>((*args)[1]);
        AsyncCellularCommand *command = static_cast<AsyncCellularCommand *>((*args)[2]);

        CCellularModemContainer *container = FindModem(*modemId);
        if (container != nullptr)
        {
            container->Dispatch_AsyncCellularCommand(canId, command);
        }
        delete modemId;
        delete canId;
        delete args;
        break;
    }

    case EventDataSuspensionChanged:
        if (!m_modems.empty())
        {
            m_modems[0]->EmbeddedDispatch_OnDataSuspensionChanged(
                (ULONG)(ULONG_PTR)arg1, (BOOL)(LONG_PTR)arg2);
        }
        //
        // There is no break here in the original either: the number of the
        // executor is published as emergency mode.
        //
        [[fallthrough]];

    case EventEmergencyModeChanged:
        m_emergencyCallbackMode->m_Data = (ULONG)(ULONG_PTR)arg1;
        EventWriteCellService_EmergencyModeChanged((BOOL)(LONG_PTR)arg1);
        m_emergencyCallbackMode->Publish();
        break;

    case EventUpdateIWLANPreferences:
        Dispatch_UpdateIWLANPreferences(static_cast<ArgStruct *>(arg1));
        break;

    case EventDataEnabledChanged:
        if (!m_modems.empty())
        {
            //
            // Only the executor for internet data counts.
            //
            auto& dataState = m_modems[0]->m_modemWnfStates.m_dataEnabledByUser;
            if ((ULONG)(ULONG_PTR)arg1 == dataState->m_Data.CanIndex)
            {
                dataState->m_Data.DataEnabled = ((BOOL)(LONG_PTR)arg2 != FALSE);
                dataState->Publish();
            }
        }
        break;

    case EventDataRoamingChanged:
        Dispatch_OnDataRoamingChanged((ULONG)(ULONG_PTR)arg1, (CellularDataRoamingSetting)(ULONG_PTR)arg2);
        break;

    case EventSavePSMediaPreferences:
        Dispatch_SavePSMediaPreferences(static_cast<ArgStruct *>(arg1));
        break;

    case EventGet2GSupportSettings:
        Dispatch_Get2GSupportSettings(static_cast<ArgStruct *>(arg1));
        break;

    case EventInform2GSettingsChanges:
        Dispatch_Inform2GSettingsChanges(static_cast<ArgStruct *>(arg1));
        break;

    case EventIkeextServiceStatusChanged:
        Dispatch_OnIkeextServiceStatusChanged((ULONG)(ULONG_PTR)arg1);
        break;

    case EventArdActivated:
        Dispatch_OnArdActivated(static_cast<ArgStruct *>(arg1));
        break;

    default:
        __FatalError(CELLSERVICE_FILE, 556, "CellService::Dispatch", GetLastError());
        break;
    }
}

ULONG CellService::AddRef()
{
    return InterlockedIncrement(&m_refCount);
}

ULONG CellService::Release()
{
    ULONG refCount = InterlockedDecrement(&m_refCount);
    if (refCount == 0)
    {
        delete this;
    }
    return refCount;
}

HRESULT CellService::QueryInterface(REFIID iid, void **object)
{
    if (object != nullptr)
    {
        *object = nullptr;
        if (iid == IID_IUnknown)
        {
            *object = static_cast<ICellularModemExistenceChange *>(this);
            AddRef();
            return S_OK;
        }
        if (iid == IID_ICellularModemExistenceChangeExtension)
        {
            *object = static_cast<ICellularModemExistenceChangeExtension *>(this);
            AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}

HRESULT CellService::SetNotificationFilterState(ULONG mask, ULONG state)
{
    for (CCellularModemContainer *container : m_modems)
    {
        container->m_spModem->SetNotificationFilterState(mask, state);
    }
    EventWriteCellService_SetNotificationFilterState(mask, state);
    return S_OK;
}

void CellService::Dispatch_SetLocationUpdateFilterOverride(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);

    //
    // While the screen is on, all notifications are on anyway.
    //
    m_locationUpdateFilterOverride = (BOOL)(LONG_PTR)(*args)[3];
    if (!m_backlightOn)
    {
        ULONG state = m_locationUpdateFilterOverride ? NotificationFilterLocationUpdate : 0;
        *result = SetNotificationFilterState(NotificationFilterLocationUpdate, state);

        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "LocationUpdateFilterOverride",
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingHexUInt32(NotificationFilterLocationUpdate, "NFSFilterMask"),
            TraceLoggingHexUInt32(state, "NFSFilterState"));
    }
    FinishRequest(args, doneEvent, "Dispatch_SetLocationUpdateFilterOverride::waiter", 1428);
}

void CellService::Dispatch_OnBacklightTurnedOn(BOOL turnedOn)
{
    ULONG state = NotificationFilterAll;

    m_backlightOn = turnedOn;
    if (turnedOn)
    {
        EventWriteCellService_Notification_Enable();
    }
    else
    {
        state = m_locationUpdateFilterOverride ? NotificationFilterLocationUpdate : 0;
        EventWriteCellService_Notification_Disable();
    }
    SetNotificationFilterState(NotificationFilterAll, state);

    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "ScreenActivity",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingWideString(m_backlightOn ? L"ON" : L"OFF", "State"),
        TraceLoggingHexUInt32(NotificationFilterAll, "NFSFilterMask"),
        TraceLoggingHexUInt32(state, "NFSFilterState"));
}

void CellService::Dispatch_OnIkeextServiceStatusChanged(ULONG notify)
{
    //
    // Wi-Fi calling needs the IPsec service. Only the first modem is told.
    //
    m_ikeextRunning = (notify != SERVICE_NOTIFY_STOPPED);
    if (!m_modems.empty())
    {
        CComPtr<ICanContainer> canContainer;
        CCellularModemContainer *container = m_modems[0];

        for (auto it = container->m_vCanContainers.begin(); it != container->m_vCanContainers.end(); ++it)
        {
            canContainer = *it;
            canContainer->ApplyPSMediaPreferences();
        }
    }
}

void CellService::Dispatch_OnDataRoamingChanged(ULONG executorIndex, CellularDataRoamingSetting setting)
{
    if (!m_modems.empty())
    {
        CCellularModemContainer *container = m_modems[0];

        CELL_ASSERT(container->IsSynchronized());
        EventWriteCellularModemContainer_UpdateCurrRoamingState(executorIndex, setting);
        container->m_vCanContainers[executorIndex]->SetCurrentDataRoamingState(setting);
    }
}

HRESULT NTAPI CellService::_WnfCallback(
    WNF_STATE_NAME /* stateName */,
    ULONG /* changeStamp */,
    WNF_TYPE_ID * /* typeId */,
    void *context,
    const void *buffer,
    ULONG bufferSize)
{
    WnfSubscribeHelper *subscription = static_cast<WnfSubscribeHelper *>(context);
    BYTE *copy = nullptr;

    if (bufferSize != 0)
    {
        copy = new BYTE[bufferSize];
        memcpy(copy, buffer, bufferSize);
    }
    subscription->AddRef();

    CellService *cellService = GetServiceInstance();
    CELL_ASSERT(cellService != nullptr);
    cellService->EnqueueEvent(EventWnfCallback, subscription, copy, (void *)(ULONG_PTR)bufferSize);
    return S_OK;
}

void CellService::Dispatch_WnfCallback(WnfSubscribeHelper *subscription, const BYTE *buffer, ULONG bufferSize)
{
    {
        cellular::SmartCriticalSection lock(&subscription->m_lock);
        if (subscription->m_notifiable != nullptr)
        {
            subscription->m_notifiable->OnWnfNotification(subscription->m_stateName, buffer, bufferSize);
        }
    }
    delete[] buffer;
    subscription->Release();
}

CellService::WnfSubscribeHelper::WnfSubscribeHelper(WNF_STATE_NAME stateName) :
    m_refCount(1), m_stateName(stateName), m_subscription(nullptr), m_unsubscribedEvent(nullptr), m_notifiable(nullptr)
{
    InitializeCriticalSection(&m_lock);
    m_unsubscribedEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
}

CellService::WnfSubscribeHelper::~WnfSubscribeHelper()
{
    DeleteCriticalSection(&m_lock);
    if ((m_unsubscribedEvent != nullptr) && (m_unsubscribedEvent != INVALID_HANDLE_VALUE))
    {
        CloseHandle(m_unsubscribedEvent);
    }
}

HRESULT CellService::WnfSubscribeHelper::Start(IWnfNotifiable *notifiable)
{
    if (m_subscription != nullptr)
    {
        return E_PENDING;
    }

    EnterCriticalSection(&m_lock);
    m_notifiable = notifiable;
    LeaveCriticalSection(&m_lock);

    if (WnfRepository::s_SerializationGroup == (ULONG)-1)
    {
        WnfRepository::s_SerializationGroup = RtlAllocateWnfSerializationGroup();
    }

    NTSTATUS status = RtlSubscribeWnfStateChangeNotification(
        &m_subscription,
        m_stateName,
        0,
        CellService::_WnfCallback,
        this,
        nullptr,
        WnfRepository::s_SerializationGroup,
        4);
    if (!NT_SUCCESS(status))
    {
        return E_PENDING;
    }
    ++g_cActiveWnfNotifications;
    return S_OK;
}

HRESULT CellService::WnfSubscribeHelper::Stop()
{
    HRESULT hr = S_OK;

    EnterCriticalSection(&m_lock);
    m_notifiable = nullptr;
    LeaveCriticalSection(&m_lock);

    if (m_subscription != nullptr)
    {
        NTSTATUS status = RtlUnsubscribeWnfNotificationWithCompletionCallback(
            m_subscription, _UnsubscribeCompleted, m_unsubscribedEvent);
        hr = HResultFromNtStatus(status);
        if (NT_SUCCESS(status))
        {
            if (WaitForSingleObject(m_unsubscribedEvent, INFINITE) == WAIT_TIMEOUT)
            {
                __FatalError(CELLSERVICE_FILE, 2035, "WnfSubscribeHelper::Stop", GetLastError());
            }
            m_subscription = nullptr;
            --g_cActiveWnfNotifications;
        }
    }
    return hr;
}

VOID NTAPI CellService::WnfSubscribeHelper::_UnsubscribeCompleted(PVOID context)
{
    if (context != nullptr)
    {
        SetEvent(context);
    }
}

ULONG CellService::WnfSubscribeHelper::AddRef()
{
    return InterlockedIncrement(&m_refCount);
}

ULONG CellService::WnfSubscribeHelper::Release()
{
    ULONG refCount = InterlockedDecrement(&m_refCount);
    if (refCount == 0)
    {
        delete this;
    }
    return refCount;
}

HRESULT CellService::WnfSubscribeHelper::QueryInterface(REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_NOINTERFACE;
    }
    *object = nullptr;
    if (iid != IID_IUnknown)
    {
        return E_NOINTERFACE;
    }
    *object = this;
    AddRef();
    return S_OK;
}
