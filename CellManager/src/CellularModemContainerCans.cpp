/*++

Module Name:

    CellularModemContainerCans.cpp

Abstract:

    The executors of a modem and what the modem tells about its radio.

--*/

#include "pch.h"
#include "CellularModemContainer.h"
#include "DeviceInfoContainer.h"
#include "WPRegistrationPolicy.h"

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnCanAdded(ICan *can, ICellularModem *)
{
    can->AddRef();
    EnqueueEvent(ModemEvent_CanAdded, can);
    return S_OK;
}

//
// The states of the executors of the first modem have fixed names. The voicemail
// number is that of the first executor for both, as in the original.
//
static void SetFixedStateNames(WNF_CELL_CAN_CONFIG_TYPE& config, ULONG canIndex)
{
    if (canIndex == 0)
    {
        config.SignalStrengthBars = WNF_CELL_SIGNAL_STRENGTH_BARS_CAN0;
        config.SignalStrengthDetails = WNF_CELL_SIGNAL_STRENGTH_DETAILS_CAN0;
        config.SystemType = WNF_CELL_SYSTEM_TYPE_CAN0;
        config.RegistrationStatus = WNF_CELL_REGISTRATION_STATUS_CAN0;
        config.RegistrationStatusDetails = WNF_CELL_REGISTRATION_STATUS_DETAILS_CAN0;
        config.OperatorName = WNF_CELL_OPERATOR_NAME_CAN0;
        config.NetworkTime = WNF_CELL_NETWORK_TIME_CAN0;
        config.AvailableOperators = WNF_CELL_AVAILABLE_OPERATORS_CAN0;
        config.CdmaActivation = WNF_CELL_CDMA_ACTIVATION_CAN0;
        config.DeviceInfo = WNF_CELL_DEVICE_INFO_CAN0;
        config.Imsi = WNF_CELL_IMSI_CAN0;
        config.PhoneNumber = WNF_CELL_PHONE_NUMBER_CAN0;
        config.ConfiguredLines = WNF_CELL_CONFIGURED_LINES_CAN0;
        config.RegistrationPreferences = WNF_CELL_REGISTRATION_PREFERENCES_CAN0;
        config.CanState = WNF_CELL_CAN_STATE_CAN0;
        config.SupportedSystemTypes = WNF_CELL_SUPPORTED_SYSTEM_TYPES_CAN0;
        config.PersoStatus = WNF_CELL_PERSO_STATUS_CAN0;
        config.HomeOperator = WNF_CELL_HOME_OPERATOR_CAN0;
        config.HomePrlId = WNF_CELL_HOME_PRL_ID_CAN0;
        config.ImsStatus = WNF_CELL_IMS_STATUS_CAN0;
        config.PSMediaPreferences = WNF_CELL_PS_MEDIA_PREFERENCES_CAN0;
        config.WifiCallingSettings = WNF_CELL_WIFI_CALL_SETTINGS_CAN0;
    }
    else
    {
        config.SignalStrengthBars = WNF_CELL_SIGNAL_STRENGTH_BARS_CAN1;
        config.SignalStrengthDetails = WNF_CELL_SIGNAL_STRENGTH_DETAILS_CAN1;
        config.SystemType = WNF_CELL_SYSTEM_TYPE_CAN1;
        config.RegistrationStatus = WNF_CELL_REGISTRATION_STATUS_CAN1;
        config.RegistrationStatusDetails = WNF_CELL_REGISTRATION_STATUS_DETAILS_CAN1;
        config.OperatorName = WNF_CELL_OPERATOR_NAME_CAN1;
        config.NetworkTime = WNF_CELL_NETWORK_TIME_CAN1;
        config.AvailableOperators = WNF_CELL_AVAILABLE_OPERATORS_CAN1;
        config.CdmaActivation = WNF_CELL_CDMA_ACTIVATION_CAN1;
        config.DeviceInfo = WNF_CELL_DEVICE_INFO_CAN1;
        config.Imsi = WNF_CELL_IMSI_CAN1;
        config.PhoneNumber = WNF_CELL_PHONE_NUMBER_CAN1;
        config.ConfiguredLines = WNF_CELL_CONFIGURED_LINES_CAN1;
        config.RegistrationPreferences = WNF_CELL_REGISTRATION_PREFERENCES_CAN1;
        config.CanState = WNF_CELL_CAN_STATE_CAN1;
        config.SupportedSystemTypes = WNF_CELL_SUPPORTED_SYSTEM_TYPES_CAN1;
        config.PersoStatus = WNF_CELL_PERSO_STATUS_CAN1;
        config.HomeOperator = WNF_CELL_HOME_OPERATOR_CAN1;
        config.HomePrlId = WNF_CELL_HOME_PRL_ID_CAN1;
        config.ImsStatus = WNF_CELL_IMS_STATUS_CAN1;
        config.PSMediaPreferences = WNF_CELL_PS_MEDIA_PREFERENCES_CAN1;
        config.WifiCallingSettings = WNF_CELL_WIFI_CALL_SETTINGS_CAN1;
    }
    config.VoicemailNumber = WNF_CELL_VOICEMAIL_NUMBER_CAN0;
}

void CCellularModemContainer::Dispatch_OnCanAdded(ICan *can)
{
    CComPtr<ICan> spCan;
    spCan.Attach(can);

    CComPtr<ICanInternal> canInternal;
    can->QueryInterface(__uuidof(ICanInternal), (void **)&canInternal);
    m_vCans.push_back(canInternal);

    ULONG modemIndex = 1;
    GUID canId;
    ULONG canIndex = 0;

    m_spModem->GetModemIndex(&modemIndex);
    can->GetId(&canId);
    can->GetExecutorIndex(&canIndex);
    EventWriteCellularModemContainer_OnCanAdded(canIndex, &canId);

    WNF_CELL_MODEM_CONFIG_TYPE& modemConfig = m_modemWnfStates.m_modemConfig->m_Data;
    if (canIndex >= CELL_MAX_CANS)
    {
        CELL_ASSERT(FALSE);
        return;
    }
    if (canIndex >= modemConfig.CanCount)
    {
        modemConfig.CanCount = canIndex + 1;
    }

    //
    // A configuration left by another version has another size and is not used.
    //
    WNF_STATE_NAME& configName = modemConfig.CanConfig[canIndex];
    if ((configName.Data[0] != 0) && (configName.Data[1] != 0))
    {
        std::unique_ptr<BYTE[]> oldConfig(new BYTE[sizeof(WNF_CELL_CAN_CONFIG_TYPE)]);
        ULONG oldConfigSize = 0;

        HRESULT hr = WnfRepository::_ReadValue(
            configName, oldConfig.get(), sizeof(WNF_CELL_CAN_CONFIG_TYPE), oldConfigSize, nullptr);
        if (SUCCEEDED(hr) && (oldConfigSize != sizeof(WNF_CELL_CAN_CONFIG_TYPE)) &&
            SUCCEEDED(WnfRepository::_DeleteState(configName)))
        {
            configName = {};
        }
    }

    CanWnfStates& states = m_canWnfStates[canIndex];
    std::unique_ptr<CWnfPublisher<WNF_CELL_CAN_CONFIG_TYPE>> canConfig;

    CWnfPublisher<WNF_CELL_CAN_CONFIG_TYPE>::LoadOrCreate(canConfig, &configName, L"WNF_CELL_CAN_CONFIG_TYPE");
    states.m_canConfig = std::move(canConfig);

    WNF_CELL_CAN_CONFIG_TYPE& config = states.m_canConfig->m_Data;
    if (config.CanId == GUID_NULL)
    {
        can->GetId(&config.CanId);
    }
    if (modemIndex == 1)
    {
        SetFixedStateNames(config, canIndex);
    }

    CWnfPublisher<ULONG>::LoadOrCreate(
        states.m_signalStrengthBars, &config.SignalStrengthBars, L"WNF_CELL_SIGNAL_STRENGTH_BARS_TYPE");
    CWnfPublisher<WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE>::LoadOrCreate(
        states.m_signalStrengthDetails, &config.SignalStrengthDetails, L"WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE");
    CWnfPublisher<ULONG>::LoadOrCreate(states.m_systemType, &config.SystemType, L"WNF_CELL_SYSTEM_TYPE_TYPE");
    CWnfPublisher<RILREGSTAT>::LoadOrCreate(
        states.m_registrationStatus, &config.RegistrationStatus, L"WNF_CELL_REGISTRATION_STATUS_TYPE");
    CWnfPublisher<WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE>::LoadOrCreate(
        states.m_registrationStatusDetails,
        &config.RegistrationStatusDetails,
        L"WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE");
    CWnfPublisher<WNF_CELL_OPERATOR_NAME_TYPE>::LoadOrCreate(
        states.m_operatorName, &config.OperatorName, L"WNF_CELL_OPERATOR_NAME_TYPE");
    CWnfPublisher<CELLNITZINFO>::LoadOrCreate(
        states.m_networkTime, &config.NetworkTime, L"WNF_CELL_NETWORK_TIME_TYPE");
    CWnfPublisher<WNF_CELL_OPERATOR_LIST_TYPE>::LoadOrCreate(
        states.m_availableOperators, &config.AvailableOperators, L"WNF_CELL_OPERATOR_LIST_TYPE");
    CWnfPublisher<WNF_CELL_CDMA_ACTIVATION_TYPE>::LoadOrCreate(
        states.m_cdmaActivation, &config.CdmaActivation, L"WNF_CELL_CDMA_ACTIVATION_TYPE");
    CWnfPublisher<WNF_CELL_DEVICE_INFO_TYPE>::LoadOrCreate(
        states.m_deviceInfo, &config.DeviceInfo, L"WNF_CELL_DEVICE_INFO_TYPE");
    CWnfPublisher<WNF_CELL_IMSI_TYPE>::LoadOrCreate(states.m_imsi, &config.Imsi, L"WNF_CELL_IMSI_TYPE");
    CWnfPublisher<WNF_CELL_PHONE_NUMBER_TYPE>::LoadOrCreate(
        states.m_phoneNumber, &config.PhoneNumber, L"WNF_CELL_PHONE_NUMBER_TYPE");
    CWnfPublisher<WNF_CELL_PHONE_NUMBER_TYPE>::LoadOrCreate(
        states.m_voicemailNumber, &config.VoicemailNumber, L"WNF_CELL_PHONE_NUMBER_TYPE");
    CWnfPublisher<WNF_CELL_CAN_CONFIGURATION_TYPE>::LoadOrCreate(
        states.m_configuredLines, &config.ConfiguredLines, L"WNF_CELL_CAN_CONFIGURATION_TYPE");
    CWnfPublisher<WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2>::LoadOrCreate(
        states.m_registrationPreferences,
        &config.RegistrationPreferences,
        L"WNF_CELL_REGISTRATION_PREFERENCES_TYPE");
    CWnfPublisher<ULONG>::LoadOrCreate(states.m_canState, &config.CanState, L"WNF_CELL_CAN_STATE_TYPE");
    CWnfPublisher<ULONG>::LoadOrCreate(
        states.m_supportedSystemTypes, &config.SupportedSystemTypes, L"WNF_CELL_SYSTEM_TYPE_TYPE");
    CWnfPublisher<WNF_CELL_PERSO_STATUS_TYPE>::LoadOrCreate(
        states.m_persoStatus, &config.PersoStatus, L"WNF_CELL_PERSO_STATUS_TYPE");
    CWnfPublisher<WNF_CELL_HOME_OPERATOR_INFO_TYPE>::LoadOrCreate(
        states.m_homeOperator, &config.HomeOperator, L"WNF_CELL_HOME_OPERATOR_INFO_TYPE");
    CWnfPublisher<ULONG>::LoadOrCreate(states.m_homePrlId, &config.HomePrlId, L"WNF_CELL_PRL_ID_TYPE");
    CWnfPublisher<WNF_CELL_IMS_STATUS_TYPE>::LoadOrCreate(
        states.m_imsStatus, &config.ImsStatus, L"WNF_CELL_IMS_STATUS_TYPE");
    CWnfPublisher<WNF_CELL_PS_MEDIA_PREFERENCES_TYPE>::LoadOrCreate(
        states.m_psMediaPreferences, &config.PSMediaPreferences, L"WNF_CELL_PS_MEDIA_PREFERENCES_TYPE");
    CWnfPublisher<WNF_CELL_WIFI_CALLING_SETTINGS_TYPE>::LoadOrCreate(
        states.m_wifiCallingSettings, &config.WifiCallingSettings, L"WNF_CELL_WIFI_CALLING_SETTINGS_TYPE");

    states.m_canConfig->Publish();

    CComPtr<ICanContainer> canContainer;
    canContainer.Attach(new (std::nothrow) CCanContainer(
        this, m_spModem, can, m_canWnfStates, m_slotWnfStates, m_spSettings, m_synchronizer));
    m_vCanContainers.push_back(canContainer);

    if (states.m_deviceInfo != nullptr)
    {
        CDeviceInfoContainer::_GetDeviceInfo(can, this, states.m_deviceInfo.get());
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnGetDeviceInfoDone(
    HRESULT result, WNF_CELL_DEVICE_INFO_TYPE const *deviceInfo, void *context)
{
    WNF_CELL_DEVICE_INFO_TYPE *copy = nullptr;

    if (SUCCEEDED(result))
    {
        copy = new (std::nothrow) WNF_CELL_DEVICE_INFO_TYPE(*deviceInfo);
    }
    EnqueueEvent(ModemEvent_DeviceInfoDone, (void *)(LONG_PTR)result, copy, context);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnCanRemoved(ICan *can, ICellularModem *)
{
    can->AddRef();
    EnqueueEvent(ModemEvent_CanRemoved, can);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnCanRemoved(ICan *can)
{
    CComPtr<ICan> spCan;
    spCan.Attach(can);

    GUID modemId = Dispatch_GetID();
    ULONG canIndex = 0;

    can->GetExecutorIndex(&canIndex);
    EventWriteCellularModemContainer_OnCanRemoved(canIndex, &modemId);

    auto it = std::find_if(m_vCans.begin(), m_vCans.end(), [can](const CComPtr<ICanInternal>& other)
    {
        return other.p == can;
    });
    if (it == m_vCans.end())
    {
        CELL_ASSERT(FALSE);
        return;
    }
    m_vCans.erase(it);

    for (auto container = m_vCanContainers.begin(); container != m_vCanContainers.end(); ++container)
    {
        CComPtr<ICan> containerCan;

        (*container)->GetCan(&containerCan);
        if (containerCan == can)
        {
            CancelMediaPrompt((*container).p);
            m_vCanContainers.erase(container);
            break;
        }
    }

    if (m_pRegistrationPolicy != nullptr)
    {
        m_pRegistrationPolicy->Release();
        m_pRegistrationPolicy = nullptr;
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnCanDone(ICellularModem *)
{
    EnqueueEvent(ModemEvent_CanDone);
    return S_OK;
}

//
// All executors are known, now come the slots. The state of the WWAN service is
// used from the time on when all slots are known, too.
//
void CCellularModemContainer::Dispatch_OnCanDone()
{
    EventWriteCellularModemContainer_OnCanDone(Dispatch_GetIndex());

    CellService::WnfSubscribeHelper *subscription =
        new (std::nothrow) CellService::WnfSubscribeHelper(WNF_WWAN_OBJECT_LIST);
    m_spWwanObjectListSubscription.Attach(subscription);

    m_spModem->RegisterForSlotChanges(this);
    EventWriteCellularModemContainer_RegisterForSlotChanges(Dispatch_GetIndex());
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnRadioConfigInUseChanged(RILRADIOCONFIGURATION *radioConfiguration)
{
    EnqueueEvent(
        ModemEvent_RadioConfigInUseChanged, new (std::nothrow) RILRADIOCONFIGURATION(*radioConfiguration));
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnRadioConfigInUseChanged(RILRADIOCONFIGURATION *radioConfiguration)
{
    std::unique_ptr<RILRADIOCONFIGURATION> spRadioConfiguration(radioConfiguration);
    CWnfPublisher<RILRADIOCONFIGURATIONRADIOTYPE> *publisher = m_modemWnfStates.m_radioType.get();
    RILRADIOCONFIGURATIONRADIOTYPE radioType = radioConfiguration->dwRadioType;
    bool changed = false;
    bool firstDualSlot = false;

    if (publisher->m_fPublished)
    {
        changed = (radioType != publisher->m_Data);
    }
    else
    {
        firstDualSlot = (radioType == RIL_RADIOTYPE_DUALSTANDBY) || (radioType == RIL_RADIOTYPE_DUALACTIVE) ||
                        (radioType == RIL_RADIOTYPE_SVLTE_DUALACTIVE) ||
                        (radioType == RIL_RADIOTYPE_SGLTE_DUALACTIVE);
    }

    if (changed || firstDualSlot)
    {
        //
        // The executors do not know anymore which lines they had.
        //
        WNF_STATE_NAME configuredLines[CELL_MAX_CANS] = {
            WNF_CELL_CONFIGURED_LINES_CAN0,
            WNF_CELL_CONFIGURED_LINES_CAN1,
        };

        for (WNF_STATE_NAME& stateName : configuredLines)
        {
            std::unique_ptr<CWnfPublisher<WNF_CELL_CAN_CONFIGURATION_TYPE>> lines;

            if (FAILED(CWnfPublisher<WNF_CELL_CAN_CONFIGURATION_TYPE>::LoadOrCreate(
                    lines, &stateName, L"WNF_CELL_CAN_CONFIGURATION_TYPE")))
            {
                return;
            }
            if ((lines != nullptr) && FAILED(lines->Publish(WNF_CELL_CAN_CONFIGURATION_TYPE{})))
            {
                return;
            }
        }
    }

    if (FAILED(publisher->Publish(radioType)))
    {
        return;
    }
    EventWriteCellularModemContainer_RadioTypePublished(radioType);

    if (!m_vCans.empty())
    {
        if (changed && (m_pRegistrationPolicy != nullptr))
        {
            m_pRegistrationPolicy->ConfigureCans(
                m_vCanContainers, m_hashUICCs, false, SlotAffinityForInternetData_Automatic, true);
        }
    }
    else
    {
        //
        // The start of the modem goes on: locks, executors, slots, cards.
        //
        m_modemWnfStates.m_modemConfig->m_Data.CanCount = 0;
        m_modemWnfStates.m_modemConfig->m_Data.SlotCount = 0;
        m_spModem->GetSupportedPersoFeatures(this, 0);
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnGetSupportedPersoFeaturesCompletion(
    HRESULT result, ULONG persoFeatures, LONG64)
{
    EventWriteCellularModemContainer_SupportedPersoFeatures(result, m_supportedPersoFeatures);
    EnqueueEvent(ModemEvent_SupportedPersoFeatures, (void *)(ULONG_PTR)(FAILED(result) ? 0 : persoFeatures));
    return S_OK;
}
