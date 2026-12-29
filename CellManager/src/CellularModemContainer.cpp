/*++

Module Name:

    CellularModemContainer.cpp

Abstract:

    The modem as a whole: its life, the states published for it and the work it
    does one after the other. The other parts are in the files
    CellularModemContainer*.cpp.

--*/

#include "pch.h"
#include "CellularModemContainer.h"
#include "RoamingFilter.h"
#include "WPRegistrationPolicy.h"

//
// The meaning is not public. Modems that have it need the first executor
// powered on even if there is no SIM card.
//
const IHVRILCAPABILITIESMASK IHVRILCAPABILITY_KEEP_CAN0_ON = (IHVRILCAPABILITIESMASK)0x2000002;

SlotWnfStates::SlotWnfStates() = default;

SlotWnfStates::~SlotWnfStates() = default;

CCellularModemContainer::ModemWnfStates::~ModemWnfStates() = default;

bool CellModemCommandData::s_fManualNetworkSelectionArdRequestedForSoftSwap = false;
ULONG CellModemCommandData::s_dwExecutorConfigDoneCntForSoftSwap = 0;

CellModemCommandData::CellModemCommandData(
    ModemCommands command,
    ULONG canIndex,
    ULONG slotIndex,
    RILEXECUTORCONFIG const *executorConfig,
    bool executorPowerState,
    WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 const *registrationPreferences,
    CellularDataRoamingSetting const *dataRoamingSetting,
    SlotAffinityForInternetData slotAffinity) :
    m_command(command),
    m_canIndex(canIndex),
    m_slotIndex(slotIndex),
    m_fExecutorPowerState(executorPowerState),
    m_slotAffinity(slotAffinity)
{
    if (executorConfig != nullptr)
    {
        m_executorConfig.reset(new (std::nothrow) RILEXECUTORCONFIG(*executorConfig));
    }
    if (registrationPreferences != nullptr)
    {
        m_registrationPreferences.reset(
            new (std::nothrow) WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2(*registrationPreferences));
    }
    if (dataRoamingSetting != nullptr)
    {
        m_dataRoamingSetting.reset(new (std::nothrow) CellularDataRoamingSetting(*dataRoamingSetting));
    }
}

CellModemCommandData::CellModemCommandData(ModemCommands command, SlotAffinityForInternetData slotAffinity) :
    m_command(command),
    m_canIndex(0),
    m_slotIndex(0),
    m_fExecutorPowerState(false),
    m_slotAffinity(slotAffinity)
{
}

//
// Initialize the two fields left unset by the phone constructor. Desktop can
// receive a warning before a UI provider is available.
//
CCellularModemContainer::CCellularModemContainer(
    ICellularModemInternal *modem,
    ICellular *cellular,
    CWnfPublisher<WNF_CELL_MODEM_CONFIG_TYPE> *modemConfig,
    std::shared_ptr<CellManager::CSettings>& settings,
    std::shared_ptr<CApnSettingsStore>& apnSettingsStore,
    Synchronizer *synchronizer) :
    SynchronizedObject(synchronizer),
    m_refCount(1),
    m_fUiccAppsFetched(false),
    m_spModem(modem),
    m_spCellular(cellular),
    m_pRegistrationPolicy(nullptr),
    m_supportedPersoFeatures(0),
    m_dataCanIndex(0),
    m_powerState(MODEM_POWER_OFF),
    m_pWorldModeArd(nullptr),
    m_pSuggestModeChangeArds{},
    m_pModeSuggestionTimers{},
    m_pDataSimChangedArd(nullptr),
    m_pManualNetworkSelectionArd(nullptr),
    m_pDataRoamingAllowArd(nullptr),
    m_pDataSimChangedWithPreferenceArd(nullptr),
    m_pPSMediaPreferencesArd(nullptr),
    m_pWifiCallingWarningArd(nullptr),
    m_fDataSimChangedWithPreferenceArdPending(false),
    m_dataSimChangedWithPreferenceArdSlot(INVALID_SLOT_OR_CAN_INDEX),
    m_pSmsModelRegistrationTimers{},
    m_spSettings(settings),
    m_spApnSettingsStore(apnSettingsStore),
    m_fShuttingDown(false),
    m_fShowDataSimChangedArdWhenDataSet(false),
    m_fUserPreferredPowerStateRestored(false),
    m_fRestorePowerStateAfterSoftSwap(false),
    m_powerStateChangeReason(PowerStateChangeReason_UserChoice)
{
    GUID modemId;

    m_spModem->GetId(&modemId);
    m_spModem->HasIhvRilCapability(IHVRILCAPABILITY_KEEP_CAN0_ON, &m_fKeepCan0OnWithoutUicc);
    m_wwanHelper.reset(new (std::nothrow) CWwanHelper(modemId));

    //
    // The configuration of the last run is used again. The other states are made
    // new if it has no name for them.
    //
    m_modemWnfStates.m_modemConfig.reset(modemConfig);

    WNF_CELL_MODEM_CONFIG_TYPE& config = modemConfig->m_Data;
    if (config.ModemId == GUID_NULL)
    {
        config.ModemId = modemId;
        config.ModemResetState = {};
    }

    ULONG modemIndex = 1;
    HRESULT hr = modem->GetModemIndex(&modemIndex);
    CELL_ASSERT(SUCCEEDED(hr) && (modemIndex != 0));
    if (modemIndex == 1)
    {
        //
        // The states of the first modem have fixed names.
        //
        config.PowerState = WNF_CELL_POWER_STATE_MODEM0;
        config.UserPreferredPowerState = WNF_CELL_USER_PREFERRED_POWER_STATE_MODEM0;
        config.RadioType = WNF_CELL_RADIO_TYPE_MODEM0;
        config.DataEnabledByUser = WNF_CELL_DATA_ENABLED_BY_USER_MODEM0;
        config.CanConfigurationSetComplete = WNF_CELL_CAN_CONFIGURATION_SET_COMPLETE_MODEM0;
    }

    hr = CWnfPublisher<MODEMPOWERSTATE>::LoadOrCreate(
        m_modemWnfStates.m_powerState, &config.PowerState, L"WNF_CELL_POWER_STATE_TYPE");
    CELL_ASSERT(SUCCEEDED(hr));

    hr = CWnfPublisher<MODEMPOWERSTATE>::LoadOrCreate(
        m_modemWnfStates.m_userPreferredPowerState, &config.UserPreferredPowerState, L"WNF_CELL_POWER_STATE_TYPE");
    CELL_ASSERT(SUCCEEDED(hr));

    hr = CWnfPublisher<RILRADIOCONFIGURATIONRADIOTYPE>::LoadOrCreate(
        m_modemWnfStates.m_radioType, &config.RadioType, L"WNF_CELL_RADIO_TYPE_TYPE");
    CELL_ASSERT(SUCCEEDED(hr));

    hr = CWnfPublisher<WNF_CELL_DATA_STATE_TYPE>::LoadOrCreate(
        m_modemWnfStates.m_dataEnabledByUser, &config.DataEnabledByUser, L"WNF_CELL_DATA_STATE_TYPE");
    CELL_ASSERT(SUCCEEDED(hr));

    hr = CWnfPublisher<ULONG>::LoadOrCreate(
        m_modemWnfStates.m_canConfigurationSetComplete, &config.CanConfigurationSetComplete, L"DWORD");
    CELL_ASSERT(SUCCEEDED(hr));

    hr = CWnfPublisher<RILMODEMRESETSTATE>::LoadOrCreate(
        m_modemWnfStates.m_modemResetState, &config.ModemResetState, L"WNF_CELL_MODEM_RESET_STATE_TYPE");
    CELL_ASSERT(SUCCEEDED(hr));

    if (m_modemWnfStates.m_dataEnabledByUser->m_fPublished)
    {
        m_dataCanIndex = m_modemWnfStates.m_dataEnabledByUser->m_Data.CanIndex;
    }

    m_phoneHelper.reset(new (std::nothrow) CPhoneHelper());

    hr = CoCreateInstance(
        CLSID_CCellManagerUiFactory, nullptr, CLSCTX_ALL, __uuidof(ICellManagerUiFactory), (void **)&m_spUiFactory);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_UiFactoryCoCreateInstanceFailed(hr);
        CELL_ASSERT(FALSE);
    }

    hr = CoCreateInstance(
        CLSID_CCellManagerProductFeatures,
        nullptr,
        CLSCTX_ALL,
        __uuidof(ICellManagerProductFeatures),
        (void **)&m_spProductFeatures);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_ProductFeaturesCoCreateInstanceFailed(hr);
        CELL_ASSERT(FALSE);
    }

    m_cellManagerReg.reset(new (std::nothrow) StateSeparation(REG_ROOT_PATH_CELLMANAGER_STATE));
}

CCellularModemContainer::~CCellularModemContainer()
{
    CELL_ASSERT(m_refCount == 0);

    DismissArd(m_pWorldModeArd);
    for (ULONG i = 0; i < CELL_MAX_CANS; i++)
    {
        EmbeddedDispatch_StopModeSuggestionTimer(i, TRUE);
        EmbeddedDispatch_StopSmsModelRegistrationTimer(i);
    }
    DismissArd(m_pDataSimChangedArd);
    DismissArd(m_pDataSimChangedWithPreferenceArd);
    DismissArd(m_pManualNetworkSelectionArd);
    DismissArd(m_pDataRoamingAllowArd);
    CancelMediaPrompt();
    DismissArd(m_pWifiCallingWarningArd);

    if (CellService::WnfSubscribeHelper *subscription = m_spWwanObjectListSubscription)
    {
        subscription->Stop();
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::QueryInterface(GUID const& iid, void **object)
{
    if (object != nullptr)
    {
        *object = nullptr;
        if (iid == IID_IUnknown)
        {
            *object = static_cast<ICellularEquipmentStateChange *>(this);
            AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE CCellularModemContainer::AddRef()
{
    return (ULONG)InterlockedIncrement(&m_refCount);
}

ULONG STDMETHODCALLTYPE CCellularModemContainer::Release()
{
    LONG refCount = InterlockedDecrement(&m_refCount);

    if (refCount == 0)
    {
        delete this;
    }
    return (ULONG)refCount;
}

GUID CCellularModemContainer::Dispatch_GetID()
{
    GUID modemId;

    m_spModem->GetId(&modemId);
    return modemId;
}

ULONG CCellularModemContainer::Dispatch_GetIndex()
{
    ULONG modemIndex = 0;

    m_spModem->GetModemIndex(&modemIndex);
    return modemIndex;
}

HRESULT CCellularModemContainer::Dispatch_Initialize()
{
    HRESULT hr = m_spModem->RegisterForEquipmentStateChanges(this, 0);
    if (FAILED(hr))
    {
        return hr;
    }
    EventWriteCellularModemContainer_RegisterForEquipmentStateChanges(Dispatch_GetIndex());

    hr = m_spModem->RegisterForRadioConfigInUseChanges(this);
    if (FAILED(hr))
    {
        return hr;
    }
    EventWriteCellularModemContainer_RegisterForRadioConfigInUseChanges(Dispatch_GetIndex());

    hr = m_spModem->RegisterForModemResetStateChanges(this);
    if (FAILED(hr))
    {
        return hr;
    }
    EventWriteCellularModemContainer_RegisterForModemResetChanges(Dispatch_GetIndex());
    return S_OK;
}

void CCellularModemContainer::Dispatch(int eventId, void *arg1, void *arg2, void *arg3)
{
    switch ((unsigned int)eventId)
    {
    case ModemEvent_EquipmentStateChanged:
        Dispatch_OnEquipmentStateChanged((RILEQUIPMENTSTATE)(LONG_PTR)arg1);
        break;

    case ModemEvent_Finished:
        Dispatch_OnFinished((HRESULT)(LONG_PTR)arg1, (LONG64)arg2);
        break;

    case ModemEvent_CanAdded:
        Dispatch_OnCanAdded((ICan *)arg1);
        break;

    case ModemEvent_CanRemoved:
        Dispatch_OnCanRemoved((ICan *)arg1);
        break;

    case ModemEvent_CanDone:
        Dispatch_OnCanDone();
        break;

    case ModemEvent_SlotAdded:
        Dispatch_OnSlotAdded((ISlot *)arg1, (ICellularModem *)arg2);
        break;

    case ModemEvent_SlotRemoved:
        Dispatch_OnSlotRemoved((ISlot *)arg1, (ICellularModem *)arg2);
        break;

    case ModemEvent_SlotExistenceDone:
        Dispatch_OnSlotExistenceDone((ICellularModem *)arg1);
        break;

    case ModemEvent_SlotStateChanged:
        Dispatch_OnSlotStateChanged((RILUICCSLOTSTATE)(LONG_PTR)arg1, (ISlot *)arg2);
        break;

    case ModemEvent_UiccAdded:
        Dispatch_OnUICCAdded((IUICC *)arg1, (ISlot *)arg2);
        break;

    case ModemEvent_UiccRemoved:
        Dispatch_OnUICCRemoved((IUICC *)arg1, (ISlot *)arg2);
        break;

    case ModemEvent_FirstSnapshotDone:
        Dispatch_OnFirstSnapshotDone((ISlot *)arg1);
        break;

    case ModemEvent_UiccAppAdded:
        Dispatch_OnUICCAppAdded((IUICCApp *)arg1, (IUICC *)arg2);
        break;

    case ModemEvent_UiccAppRemoved:
        Dispatch_OnUICCAppRemoved((IUICCApp *)arg1, (IUICC *)arg2);
        break;

    case ModemEvent_UiccAppFetchDone:
        Dispatch_OnUICCAppFetchDone((IUICC *)arg1);
        break;

    case ModemEvent_DeviceInfoDone:
    {
        static const WNF_CELL_DEVICE_INFO_TYPE noDeviceInfo = {};

        std::unique_ptr<WNF_CELL_DEVICE_INFO_TYPE> deviceInfo((WNF_CELL_DEVICE_INFO_TYPE *)arg2);
        CWnfPublisher<WNF_CELL_DEVICE_INFO_TYPE> *publisher = (CWnfPublisher<WNF_CELL_DEVICE_INFO_TYPE> *)arg3;
        const WNF_CELL_DEVICE_INFO_TYPE *published =
            SUCCEEDED((HRESULT)(LONG_PTR)arg1) ? deviceInfo.get() : &noDeviceInfo;

        if ((published != nullptr) && (publisher != nullptr))
        {
            publisher->Publish(*published);
        }
        else
        {
            CELL_ASSERT(FALSE);
        }
        break;
    }

    case ModemEvent_ModeSuggestionTimeout:
        Dispatch_OnModeSuggestionTimeout(
            (ULONG)(ULONG_PTR)arg1, (_TP_CALLBACK_INSTANCE *)arg2, (ULONG)(ULONG_PTR)arg3);
        break;

    case ModemEvent_UiDismissed:
    {
        std::unique_ptr<CellManagerUiDismissInfo> info(static_cast<CellManagerUiDismissInfo *>(arg3));
        Dispatch_OnUiDismissed(
            (CellManagerArdType)(LONG_PTR)arg1, (LONG64)arg2, info.get());
        break;
    }

    case ModemEvent_UiccIccId:
        Dispatch_UICCIccID((BYTE *)arg1, (ULONG)(ULONG_PTR)arg2, (IUICC *)arg3);
        break;

    case ModemEvent_RadioConfigInUseChanged:
        Dispatch_OnRadioConfigInUseChanged((RILRADIOCONFIGURATION *)arg1);
        break;

    case ModemEvent_UiccIsVirtual:
        Dispatch_IsVirtualCardFlag((BOOL)(LONG_PTR)arg1, (IUICC *)arg2);
        break;

    case ModemEvent_SupportedPersoFeatures:
        //
        // The executors need to know the locks of the phone, so they are asked
        // for only now.
        //
        m_supportedPersoFeatures = (ULONG)(ULONG_PTR)arg1;
        if (SUCCEEDED(m_spModem->RegisterForCanAvailabilityChanges(this)))
        {
            EventWriteCellularModemContainer_RegisterForCanAvailabilityChanges(Dispatch_GetIndex());
        }
        break;

    case ModemEvent_AtrRead:
    {
        std::unique_ptr<RILUICCATRINFO> atrInfo((RILUICCATRINFO *)arg2);

        EmbeddedDispatch_PublishATRForSlot((ULONG)(ULONG_PTR)arg3, atrInfo.get());
        break;
    }

    case ModemEvent_SmsModelRegistrationTimeout:
        Dispatch_OnSmsModelRegistrationTimeout(
            (ULONG)(ULONG_PTR)arg1, (_TP_CALLBACK_INSTANCE *)arg2, (ULONG)(ULONG_PTR)arg3);
        break;

    case ModemEvent_CanConfigurationSetComplete:
        //
        // The modem was turned off to swap the slots.
        //
        if (m_fRestorePowerStateAfterSoftSwap)
        {
            m_fRestorePowerStateAfterSoftSwap = false;
            if (SUCCEEDED(EmbeddedDispatch_RestoreUserPreferredPowerState()))
            {
                EventWriteCellularModemContainer_RestoreModemPowerAfterSoftSwap();
            }
        }
        break;

    case ModemEvent_ShowConfigureDataAffinityArd:
        Dispatch_ShowConfigureDataAffinityOnImsiDetectionArd((ULONG)(ULONG_PTR)arg1);
        break;

    case ModemEvent_ConfigureCans:
        if (m_pRegistrationPolicy != nullptr)
        {
            m_pRegistrationPolicy->ConfigureCans(
                m_vCanContainers, m_hashUICCs, false, SlotAffinityForInternetData_Automatic, false);
        }
        break;

    case ModemEvent_ShowDataRoamingAllowArd:
        Dispatch_ShowDataRoamingAllowARD((ULONG)(ULONG_PTR)arg1);
        break;

    case ModemEvent_ModemResetStateChanged:
        Dispatch_OnModemResetStateChanged((RILMODEMRESETSTATE)(LONG_PTR)arg1);
        break;

    case ModemEvent_SetTransientDataEnabledState:
        Dispatch_SetTransientDataEnabledState((BYTE)(ULONG_PTR)arg1 != 0);
        break;

    default:
        __FatalError(MODEMCONTAINER_FILE, 1579, "OpCode", GetLastError());
        break;
    }
}

HRESULT CCellularModemContainer::GetRadioType(RILRADIOCONFIGURATIONRADIOTYPE *radioType)
{
    if (!m_modemWnfStates.m_radioType->m_fPublished)
    {
        CELL_ASSERT(FALSE);
        return E_FAIL;
    }
    *radioType = m_modemWnfStates.m_radioType->m_Data;
    return S_OK;
}

//
// Both executors can register at the same time.
//
bool CCellularModemContainer::IsDualSlot()
{
    RILRADIOCONFIGURATIONRADIOTYPE radioType = RIL_RADIOTYPE_SINGLE;

    GetRadioType(&radioType);
    return (radioType == RIL_RADIOTYPE_DUALSTANDBY) || (radioType == RIL_RADIOTYPE_DUALACTIVE) ||
           (radioType == RIL_RADIOTYPE_SVLTE_DUALACTIVE) || (radioType == RIL_RADIOTYPE_SGLTE_DUALACTIVE);
}

//
// Whether the executor for data is configured with the slot. With one slot that
// is always the first.
//
bool CCellularModemContainer::IsDataSlot(ULONG slotIndex)
{
    ULONG dataSlotIndex = 0;

    if (IsDualSlot())
    {
        dataSlotIndex = m_canWnfStates[m_dataCanIndex].m_configuredLines->m_Data.dwSlotIndex;
    }
    return slotIndex == dataSlotIndex;
}

//
// The NID is not needed for it.
//
HRESULT CCellularModemContainer::EmbeddedDispatch_GetMccFromSidNid(ULONG sid, ULONG, ULONG *mcc)
{
    std::unique_ptr<C3GPP2RoamingFilter> roamingFilter(new (std::nothrow) C3GPP2RoamingFilter(m_spSettings));

    return roamingFilter->MapSidToMcc(sid, mcc) ? S_OK : E_FAIL;
}

//
// Modems\{ID of the modem}
//
HRESULT CCellularModemContainer::DeriveModemPersistentRegSubKey(std::wstring& subKey) const
{
    GUID modemId;
    WCHAR modemIdText[39];

    subKey.clear();
    subKey.append(L"Modems\\");

    HRESULT hr = m_spModem->GetId(&modemId);
    if (FAILED(hr))
    {
        return hr;
    }
    if (StringFromGUID2(modemId, modemIdText, ARRAYSIZE(modemIdText)) != ARRAYSIZE(modemIdText))
    {
        return E_ABORT;
    }
    subKey.append(modemIdText);
    return S_OK;
}

HRESULT CCellularModemContainer::PersistUserPreferredPowerStateToReg() const
{
    std::wstring subKey;

    HRESULT hr = DeriveModemPersistentRegSubKey(subKey);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!m_modemWnfStates.m_userPreferredPowerState->m_fPublished)
    {
        return E_ABORT;
    }
    return HRESULT_FROM_WIN32(m_cellManagerReg->SetDWORD(
        subKey.c_str(), L"UserPreferredPowerState", m_modemWnfStates.m_userPreferredPowerState->m_Data));
}

HRESULT CCellularModemContainer::GetUserPreferredPowerStateFromReg(MODEMPOWERSTATE& powerState) const
{
    std::wstring subKey;
    DWORD value = 0;

    HRESULT hr = DeriveModemPersistentRegSubKey(subKey);
    if (FAILED(hr))
    {
        return hr;
    }

    LSTATUS error = m_cellManagerReg->GetDWORD(subKey.c_str(), L"UserPreferredPowerState", &value);
    if (error != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(error);
    }
    powerState = (MODEMPOWERSTATE)value;
    return S_OK;
}
