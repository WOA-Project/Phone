/*++

Module Name:

    CellService.h

Abstract:

    Entry point of CellManager: finds the modems and passes requests to their containers.

--*/

#pragma once

//
// The arguments of a request on its way to the queue of the service. For a
// request somebody waits for, the first two are the event to set when it is
// done (may be NULL) and where to put the result; the others are values or
// pointers to variables of the waiting thread. Dispatch deletes the object, but
// nothing it points to.
//
class ArgStruct : public std::vector<void *>
{
};

class CellService :
    public ICellularModemExistenceChange,
    public ICellularModemExistenceChangeExtension,
    public IWnfNotifiable,
    public IEmergencyModeChanges,
    public SynchronizedObject
{
public:
    class WnfSubscribeHelper : public IUnknown
    {
    public:
        explicit WnfSubscribeHelper(WNF_STATE_NAME stateName);

        HRESULT Start(IWnfNotifiable *notifiable);
        HRESULT Stop();

        virtual ULONG STDMETHODCALLTYPE AddRef() override;
        virtual ULONG STDMETHODCALLTYPE Release() override;
        virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override;

    private:
        friend class CellService;

        ~WnfSubscribeHelper();

        static VOID NTAPI _UnsubscribeCompleted(PVOID context);

        volatile LONG m_refCount;           // 0x08
        CRITICAL_SECTION m_lock;            // 0x10
        WNF_STATE_NAME m_stateName;         // 0x38
        PVOID m_subscription;               // 0x40
        HANDLE m_unsubscribedEvent;         // 0x48
        IWnfNotifiable *m_notifiable;       // 0x50
    };

    //
    // What Dispatch runs. The gaps are values without a handler.
    //
    enum EventId : unsigned int
    {
        EventInitialize = 0x10000001,
        EventUninitialize = 0x10000002,
        EventModemAdded = 0x10000003,
        EventModemRemoved = 0x10000004,
        EventModemExistenceDone = 0x10000005,
        EventSetPowerStateForAllModems = 0x10000006,
        EventSetPowerState = 0x10000008,
        EventScanForAvailableOperators = 0x1000000A,
        EventSaveRegistrationPreferences = 0x1000000B,
        EventSetCanPowerState = 0x1000000C,
        EventSetFriendlyName = 0x1000000E,
        EventSetDataAffinityForSlot = 0x1000000F,
        EventModemShuttingDown = 0x10000013,
        EventSaveUiccPin = 0x10000014,
        EventSetLocationUpdateFilterOverride = 0x10000015,
        EventGetMccFromSidNid = 0x1000001D,
        EventWnfCallback = 0x1000001E,
        EventSwitchToNextCDMANetwork = 0x10000024,
        EventAsyncCellularCommand = 0x10000027,
        EventDataSuspensionChanged = 0x10000028,
        EventEmergencyModeChanged = 0x10000029,
        EventUpdateIWLANPreferences = 0x1000002A,
        EventDataEnabledChanged = 0x1000002B,
        EventDataRoamingChanged = 0x1000002C,
        EventSavePSMediaPreferences = 0x1000002D,
        EventGet2GSupportSettings = 0x1000002E,
        EventInform2GSettingsChanges = 0x1000002F,
        EventIkeextServiceStatusChanged = 0x10000030,
        EventArdActivated = 0x10000031
    };

    static CellService *GetServiceInstance();

    //
    // For the service: start, stop and shutdown. The event is set when all
    // modems are off after MODEM_POWER_SHUTING_DOWN.
    //
    void Initialize(HANDLE readyToStopEvent);
    HRESULT Uninitialize();
    HRESULT SetPowerStateForAllModems(MODEMPOWERSTATE powerState, PowerStateChangeReason reason);
    void OnIkeextServiceStatusChanged(DWORD notify);

    //
    // Requests that wait until the work is done.
    //
    HRESULT SetPowerState(GUID modemId, MODEMPOWERSTATE powerState, PowerStateChangeReason reason);
    HRESULT ScanForAvailableOperators(GUID modemId, GUID canId, RILSYSTEMTYPE systemTypes);
    HRESULT SaveRegistrationPreferences(
        GUID modemId,
        GUID canId,
        const RILSYSTEMSELECTIONPREFS_V2 *preferences,
        RILSETSYSTEMSELECTIONPREFSFLAG flags);
    HRESULT SavePSMediaPreferences(
        GUID modemId,
        GUID canId,
        const CELLULAR_PS_MEDIA_CONFIGURATION *configurations,
        ULONG configurationCount,
        CellularPSMediaConfigurationSetter setter);
    HRESULT Get2GSupportSettings(GUID modemId, GUID canId, BOOL *disable2GByDefault, BOOL *hideHighestSpeed4G3GOnly);
    HRESULT Inform2GSettingsChanges(GUID modemId, GUID canId);
    HRESULT SetCanPowerState(GUID modemId, GUID canId, BOOL powerOn, PowerStateChangeReason reason);
    HRESULT SetLocationUpdateFilterOverride(GUID modemId, BOOL filterOverride);
    HRESULT SetDataAffinityforSlot(GUID modemId, ULONG slotIndex);
    HRESULT SetFriendlyName(GUID modemId, const BYTE *iccId, ULONG iccIdSize, PCWSTR friendlyName);
    HRESULT SwitchToNextCDMANetwork(GUID modemId, GUID canId, RILCDMAAVOIDANCEREQUESTYPE requestType);
    HRESULT SaveUiccPin(GUID modemId, const BYTE *iccId, ULONG iccIdSize, RILUICCKEYREF keyRef, PCSTR pin);
    HRESULT UpdateIWLANPreferences(GUID modemId, GUID canId, RILPSMEDIAPREFERENCE preference);
    HRESULT GetMccFromSidNid(ULONG sid, ULONG nid, ULONG *mcc);
    HRESULT OnArdActivated(GUID modemId, ULONG ardType, ULONG button);

    //
    // Does not wait. The service owns the command if this succeeds.
    //
    HRESULT EnqueueAsyncCellularCommand(const GUID& modemId, const GUID& canId, AsyncCellularCommand *command);

    //
    // News from the WWAN interface.
    //
    void OnDataSuspensionChanged(ULONG executorIndex, BOOL suspended)
    {
        EnqueueEvent(EventDataSuspensionChanged, (void *)(ULONG_PTR)executorIndex, (void *)(LONG_PTR)suspended);
    }

    void OnDataEnabledChanged(ULONG executorIndex, BOOL enabled)
    {
        EnqueueEvent(EventDataEnabledChanged, (void *)(ULONG_PTR)executorIndex, (void *)(LONG_PTR)enabled);
    }

    void OnDataRoamingChanged(ULONG executorIndex, CellularDataRoamingSetting setting)
    {
        EnqueueEvent(EventDataRoamingChanged, (void *)(ULONG_PTR)executorIndex, (void *)(LONG_PTR)setting);
    }

    //
    // For the containers: a modem is off, the last one lets the service stop.
    //
    void OnModemPoweredOff()
    {
        if (m_modemsToPowerOff != 0)
        {
            if (--m_modemsToPowerOff == 0)
            {
                SetEvent(m_readyToStopEvent);
            }
        }
    }

    bool IsIkeextRunning() const { return m_ikeextRunning; }

    //
    // IUnknown
    //
    virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override;
    virtual ULONG STDMETHODCALLTYPE AddRef() override;
    virtual ULONG STDMETHODCALLTYPE Release() override;

    //
    // ICellularModemExistenceChange
    //
    virtual HRESULT STDMETHODCALLTYPE OnModemAdded(ICellularModem *modem) override;
    virtual HRESULT STDMETHODCALLTYPE OnModemRemoved(ICellularModem *modem) override;
    virtual HRESULT STDMETHODCALLTYPE OnModemExistenceDone() override;
    virtual HRESULT STDMETHODCALLTYPE NonBlockingSetPowerStateForAllModems(
        MODEMPOWERSTATE powerState, PowerStateChangeReason reason) override;

    //
    // ICellularModemExistenceChangeExtension
    //
    virtual HRESULT STDMETHODCALLTYPE OnModemShuttingDown(ICellularModem *modem) override;

    //
    // IWnfNotifiable
    //
    virtual HRESULT STDMETHODCALLTYPE OnWnfNotification(
        WNF_STATE_NAME stateName, const void *buffer, ULONG bufferSize) override;

    //
    // IEmergencyModeChanges
    //
    virtual HRESULT STDMETHODCALLTYPE OnEmergencyModeChanged(ICan *can, BOOL emergencyMode) override;
    virtual HRESULT STDMETHODCALLTYPE OnEmergencyNumberListChanged(
        RILEMERGENCYNUMBERSLIST *numbers, ULONG count) override;

    //
    // SynchronizedObject
    //
    virtual void Dispatch(int eventId, void *arg1, void *arg2, void *arg3) override;

    static CellService *s_Instance;

private:
    CellService();
    virtual ~CellService();

    HRESULT RunRequest(EventId eventId, ArgStruct *args, HANDLE doneEvent, const HRESULT& result, ULONG line);
    static void FinishRequest(ArgStruct *args, HANDLE doneEvent, const char *function, ULONG line);
    CCellularModemContainer *FindModem(const GUID& modemId);
    HRESULT SetNotificationFilterState(ULONG mask, ULONG state);

    void Dispatch_Initialize();
    void Dispatch_OnModemAdded(ICellularModem *modem);
    void Dispatch_OnModemRemoved(ICellularModem *modem);
    void Dispatch_OnModemExistenceDone();
    void Dispatch_OnModemShuttingDown(ICellularModem *modem);
    void Dispatch_SetPowerStateForAllModems(ArgStruct *args);
    void Dispatch_SetPowerState(ArgStruct *args);
    void Dispatch_ScanForAvailableOperators(ArgStruct *args);
    void Dispatch_SaveRegistrationPreferences(ArgStruct *args);
    void Dispatch_SavePSMediaPreferences(ArgStruct *args);
    void Dispatch_Get2GSupportSettings(ArgStruct *args);
    void Dispatch_Inform2GSettingsChanges(ArgStruct *args);
    void Dispatch_SetCanPowerState(ArgStruct *args);
    void Dispatch_SetLocationUpdateFilterOverride(ArgStruct *args);
    void Dispatch_OnBacklightTurnedOn(BOOL turnedOn);
    void Dispatch_OnSaveUiccPin(ArgStruct *args);
    void Dispatch_UpdateIWLANPreferences(ArgStruct *args);
    void Dispatch_SetDataAffinityforSlot(ArgStruct *args);
    void Dispatch_SetFriendlyName(ArgStruct *args);
    void Dispatch_SwitchToNextCDMANetwork(ArgStruct *args);
    void Dispatch_GetMccFromSidNid(ArgStruct *args);
    void Dispatch_WnfCallback(WnfSubscribeHelper *subscription, const BYTE *buffer, ULONG bufferSize);
    void Dispatch_OnIkeextServiceStatusChanged(ULONG notify);
    void Dispatch_OnDataRoamingChanged(ULONG executorIndex, CellularDataRoamingSetting setting);
    void Dispatch_OnArdActivated(ArgStruct *args);

    static HRESULT NTAPI _WnfCallback(
        WNF_STATE_NAME stateName,
        ULONG changeStamp,
        WNF_TYPE_ID *typeId,
        void *context,
        const void *buffer,
        ULONG bufferSize);

    volatile LONG m_refCount;                                               // 0x30
    CComPtr<ICellular> m_cellular;                                          // 0x38
    std::vector<CCellularModemContainer *> m_modems;                        // 0x40
    std::unique_ptr<CWnfPublisher<WNF_CELL_SYSTEM_CONFIG_TYPE>> m_systemConfig;     // 0x58
    std::unique_ptr<CWnfPublisher<ULONG>> m_emergencyCallbackMode;          // 0x60
    ULONG m_modemsToPowerOff;                                               // 0x68
    HANDLE m_readyToStopEvent;                                              // 0x70
    std::shared_ptr<CApnSettingsStore> m_apnSettingsStore;                  // 0x78
    CComPtr<WnfSubscribeHelper> m_monitorSubscription;                      // 0x88
    BOOL m_stopping;                                                        // 0x90
    BOOL m_locationUpdateFilterOverride;                                    // 0x94
    BOOL m_backlightOn;                                                     // 0x98
    std::shared_ptr<CellManager::CSettings> m_settings;                     // 0xA0
    bool m_ikeextRunning;                                                   // 0xB0
};
