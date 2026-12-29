/*++

Module Name:

    CellularModemContainerPower.cpp

Abstract:

    The power of a modem and of its executors, and the move of data from one
    slot to the other, for which the modem is turned off.

--*/

#include "pch.h"
#include "CellularModemContainer.h"
#include "Telemetry.h"
#include "WPRegistrationPolicy.h"

#ifndef MICROSOFT_KEYWORD_TELEMETRY
#define MICROSOFT_KEYWORD_TELEMETRY 0x0000200000000000
#endif

//
// The meaning is not public. Modems that have it are set to minimum before they
// are shut down.
//
const IHVRILCAPABILITIESMASK IHVRILCAPABILITY_MINIMUM_BEFORE_SHUTDOWN = (IHVRILCAPABILITIESMASK)0x2000800;

//
// Values of Map.APMState in the events.
//
enum AIRPLANEMODESTATE : DWORD
{
    AIRPLANEMODE_OFF = 0,
    AIRPLANEMODE_ON = 1,
    AIRPLANEMODE_GOING_OFF = 2,
    AIRPLANEMODE_GOING_ON = 3
};

//
// What the radio manager publishes, and what it returns if it does not.
//
struct SYSTEM_RADIO_CHANGED
{
    BOOL fRadiosEnabled;
    BOOL fDone;                 // all radios have followed
    DWORD dwChangeReason;
};

struct __declspec(uuid("db3afbfb-08e6-46c6-aa70-bf9a34c30ab7")) IRadioManager : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE IsRMSupported(DWORD *state) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUIRadioInstances(IUnknown **radioInstances) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSystemRadioState(BOOL *enabled, BOOL *done, DWORD *changeReason) = 0;
};

//
// AirplaneModeAPI of CellularAPI.dll. The name of the method is ours.
//
// {677561f9-50fc-4b24-921d-eacb89706059}
//
static const CLSID CLSID_AirplaneModeAPI =
    {0x677561f9, 0x50fc, 0x4b24, {0x92, 0x1d, 0xea, 0xcb, 0x89, 0x70, 0x60, 0x59}};

struct __declspec(uuid("d484ee3b-3cef-47bf-b5b5-2f1d6bb77750")) IAirplaneMode : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE SetAirplaneMode(BOOL on) = 0;
};

static AIRPLANEMODESTATE LoadAirplaneModeState()
{
    SYSTEM_RADIO_CHANGED published = {};
    ULONG publishedSize = 0;
    BOOL radiosEnabled = TRUE;
    BOOL done = TRUE;

    if (SUCCEEDED(WnfRepository::_ReadValue(
            WNF_SRC_SYSTEM_RADIO_CHANGED, &published, sizeof(published), publishedSize, nullptr)) &&
        (publishedSize == sizeof(published)))
    {
        radiosEnabled = published.fRadiosEnabled;
        done = published.fDone;
    }
    else if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
    {
        {
            CComPtr<IRadioManager> radioManager;
            DWORD changeReason = 0;

            if (SUCCEEDED(CoCreateInstance(
                    CLSID_RadioManagementAPI,
                    nullptr,
                    CLSCTX_LOCAL_SERVER,
                    __uuidof(IRadioManager),
                    (void **)&radioManager)))
            {
                radioManager->GetSystemRadioState(&radiosEnabled, &done, &changeReason);
            }
        }
        CoUninitialize();
    }

    AIRPLANEMODESTATE state;
    if (done)
    {
        state = radiosEnabled ? AIRPLANEMODE_OFF : AIRPLANEMODE_ON;
    }
    else
    {
        state = radiosEnabled ? AIRPLANEMODE_GOING_OFF : AIRPLANEMODE_GOING_ON;
    }
    EventWriteAPMService_LoadAirplaneModeState(state);
    return state;
}

HRESULT CCellularModemContainer::EmbeddedDispatch_SetAndPublishPowerState(MODEMPOWERSTATE powerState)
{
    HRESULT hr = S_OK;

    m_powerState = powerState;
    EventWriteCellularModemContainer_ModemPowerStateChange(Dispatch_GetIndex(), powerState);

    if (m_modemWnfStates.m_powerState != nullptr)
    {
        hr = m_modemWnfStates.m_powerState->Publish(powerState);
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_InvalidHR(1605, hr);
        }
    }

    for (CComPtr<ICanContainer> canContainer : m_vCanContainers)
    {
        canContainer->OnModemPowerState(powerState);
    }

    if ((powerState == MODEM_POWER_GOING_ON) || (powerState == MODEM_POWER_ON))
    {
        //
        // Airplane mode ends when the modem is turned on.
        //
        if (LoadAirplaneModeState() != AIRPLANEMODE_OFF)
        {
            HRESULT hrInitialize = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (FAILED(hrInitialize))
            {
                hr = hrInitialize;
            }
            else
            {
                {
                    CComPtr<IAirplaneMode> airplaneMode;

                    hr = CoCreateInstance(
                        CLSID_AirplaneModeAPI,
                        nullptr,
                        CLSCTX_INPROC_SERVER,
                        __uuidof(IAirplaneMode),
                        (void **)&airplaneMode);
                    if (SUCCEEDED(hr))
                    {
                        hr = airplaneMode->SetAirplaneMode(FALSE);
                    }
                }
                CoUninitialize();
            }
        }
    }
    return hr;
}

//
// Returns S_FALSE if there is nothing to do.
//
HRESULT CCellularModemContainer::Dispatch_SetCanPowerState(GUID canId, BOOL powerOn, PowerStateChangeReason reason)
{
    RILRADIOCONFIGURATIONRADIOTYPE radioType = RIL_RADIOTYPE_SINGLE;
    ULONG canIndex = 0;
    ULONG slotIndex = 0;
    HRESULT hr = E_INVALIDARG;

    GetRadioType(&radioType);

    for (auto& canContainer : m_vCanContainers)
    {
        CComPtr<ICan> can;
        GUID id;

        canContainer->GetCan(&can);
        can->GetId(&id);
        if (id != canId)
        {
            continue;
        }
        can->GetExecutorIndex(&canIndex);

        //
        // With dual standby, the second executor is not changed for an emergency
        // call if it has no SIM card. If the first one knows CDMA and the second
        // one GSM, it is.
        //
        if ((radioType == RIL_RADIOTYPE_DUALSTANDBY) &&
            !((m_vCanContainers.size() == CELL_MAX_CANS) &&
              ((m_canWnfStates[0].m_supportedSystemTypes->m_Data & RIL_SYSTEMTYPE_CDMA) != 0) &&
              ((m_canWnfStates[1].m_supportedSystemTypes->m_Data & RIL_SYSTEMTYPE_GSM) != 0)) &&
            (canIndex != 0) &&
            FAILED(GetUiccSlotIndexForCan(&id, &slotIndex)) &&
            (reason == PowerStateChangeReason_EmergencyCall))
        {
            return S_FALSE;
        }

        bool currentPowerOn = false;
        bool newPowerOn = (powerOn == TRUE);

        hr = canContainer->GetExecutorPowerState(&currentPowerOn);
        if (SUCCEEDED(hr))
        {
            if (newPowerOn == currentPowerOn)
            {
                hr = S_FALSE;
            }
            else
            {
                hr = canContainer->SetExecutorPowerState(newPowerOn);
                if ((reason == PowerStateChangeReason_UserChoice) && (m_pRegistrationPolicy != nullptr))
                {
                    m_pRegistrationPolicy->ConfigureCans(
                        m_vCanContainers, m_hashUICCs, false, SlotAffinityForInternetData_Automatic, false);
                }
            }
        }
    }
    return hr;
}

//
// The slot for data is only for MODEM_POWER_OFF: the executors are configured for
// it as soon as the modem is off, and then the modem is turned on again.
//
HRESULT CCellularModemContainer::Dispatch_SetPowerState(
    MODEMPOWERSTATE powerState,
    PowerStateChangeReason reason,
    bool setByUser,
    SlotAffinityForInternetData slotAffinity)
{
    if ((powerState == MODEM_POWER_GOING_ON) || (powerState == MODEM_POWER_GOING_OFF) ||
        (m_powerState == MODEM_POWER_SHUTING_DOWN))
    {
        return E_INVALIDARG;
    }

    m_powerStateChangeReason = reason;
    switch (powerState)
    {
    case MODEM_POWER_OFF:
        if ((m_powerState == MODEM_POWER_GOING_OFF) || (m_powerState == MODEM_POWER_OFF))
        {
            break;
        }
        if (m_powerState == MODEM_POWER_GOING_ON)
        {
            return E_FAIL;
        }

        EmbeddedDispatch_SetAndPublishPowerState(MODEM_POWER_GOING_OFF);
        if (setByUser)
        {
            m_modemWnfStates.m_userPreferredPowerState->Publish(MODEM_POWER_OFF);
            PersistUserPreferredPowerStateToReg();
        }
        for (CComPtr<ICanContainer> canContainer : m_vCanContainers)
        {
            canContainer->CancelScanForAvailableOperators();
        }
        m_spModem->SetEquipmentState(
            RIL_EQSTATE_MINIMUM,
            this,
            (LONG64)new (std::nothrow) CellModemCommandData(ModemCommand_PowerOff, slotAffinity));
        break;

    case MODEM_POWER_ON:
        if ((m_powerState == MODEM_POWER_GOING_ON) || (m_powerState == MODEM_POWER_ON))
        {
            break;
        }
        if (m_powerState == MODEM_POWER_GOING_OFF)
        {
            return E_FAIL;
        }

        EmbeddedDispatch_SetAndPublishPowerState(MODEM_POWER_GOING_ON);
        if (setByUser)
        {
            m_modemWnfStates.m_userPreferredPowerState->Publish(MODEM_POWER_ON);
            PersistUserPreferredPowerStateToReg();
        }
        m_spModem->SetEquipmentState(
            RIL_EQSTATE_FULL, this, (LONG64)new (std::nothrow) CellModemCommandData(ModemCommand_PowerOn));
        break;

    case MODEM_POWER_SHUTING_DOWN:
    {
        BOOL minimumFirst = FALSE;

        EmbeddedDispatch_SetAndPublishPowerState(MODEM_POWER_SHUTING_DOWN);
        for (CComPtr<ICanContainer> canContainer : m_vCanContainers)
        {
            canContainer->CancelScanForAvailableOperators();
        }

        m_spModem->HasIhvRilCapability(IHVRILCAPABILITY_MINIMUM_BEFORE_SHUTDOWN, &minimumFirst);
        if (minimumFirst)
        {
            m_spModem->SetEquipmentState(
                RIL_EQSTATE_MINIMUM, this, (LONG64)new (std::nothrow) CellModemCommandData(ModemCommand_PowerOff));
        }
        m_spModem->SetEquipmentState(
            RIL_EQSTATE_SHUTDOWN, this, (LONG64)new (std::nothrow) CellModemCommandData(ModemCommand_ShutDown));
        break;
    }

    default:
        EventWriteCellularModemContainer_SetPowerState_InvalidState(powerState);
        return E_INVALIDARG;
    }
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnEquipmentStateChange(RILEQUIPMENTSTATE equipmentState)
{
    EnqueueEvent(ModemEvent_EquipmentStateChanged, (void *)(LONG_PTR)equipmentState);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnEquipmentStateChanged(RILEQUIPMENTSTATE equipmentState)
{
    switch (equipmentState)
    {
    case RIL_EQSTATE_MINIMUM:
        EmbeddedDispatch_SetAndPublishPowerState(MODEM_POWER_OFF);
        break;

    case RIL_EQSTATE_FULL:
        EmbeddedDispatch_SetAndPublishPowerState(MODEM_POWER_ON);
        break;

    case RIL_EQSTATE_SHUTDOWN:
        CellService::GetServiceInstance()->OnModemPoweredOff();
        break;

    default:
        CELL_ASSERT(FALSE);
        break;
    }

    GUID modemId = Dispatch_GetID();
    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "MBBRadioPowerStateChange",
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingString("RIL", "ModemInterface"),
        TraceLoggingGuid(modemId, "ModemId"),
        TraceLoggingHexInt32(equipmentState, "RadioPowerState"));
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnFinished(HRESULT result, LONG64 context)
{
    EnqueueEvent(ModemEvent_Finished, (void *)(LONG_PTR)result, (void *)context);
    return S_OK;
}

//
// The command of the modem is done. The change of the power itself comes as
// OnEquipmentStateChange.
//
void CCellularModemContainer::Dispatch_OnFinished(HRESULT result, LONG64 context)
{
    std::unique_ptr<CellModemCommandData> commandData((CellModemCommandData *)context);

    switch (commandData->m_command)
    {
    case ModemCommand_PowerOn:
    case ModemCommand_PowerOff:
        if (FAILED(result))
        {
            //
            // The modem is still as it was.
            //
            if (m_powerState == MODEM_POWER_GOING_OFF)
            {
                EmbeddedDispatch_SetAndPublishPowerState(MODEM_POWER_ON);
            }
            else if (m_powerState == MODEM_POWER_GOING_ON)
            {
                EmbeddedDispatch_SetAndPublishPowerState(MODEM_POWER_OFF);
            }
            break;
        }

        if ((commandData->m_command == ModemCommand_PowerOff) &&
            (commandData->m_slotAffinity != SlotAffinityForInternetData_Automatic) &&
            (m_pRegistrationPolicy != nullptr))
        {
            m_fRestorePowerStateAfterSoftSwap = true;
            EventWriteCellularModemContainer_DataAffinityForSlotBeingChanged(commandData->m_slotAffinity);
            m_pRegistrationPolicy->ConfigureCans(
                m_vCanContainers, m_hashUICCs, false, commandData->m_slotAffinity, false);
        }

        if ((commandData->m_command == ModemCommand_PowerOn) && m_fKeepCan0OnWithoutUicc && (m_vSlots.size() == 1))
        {
            m_vCanContainers[0]->SetExecutorPowerState(true);
        }
        break;

    case ModemCommand_ShutDown:
        break;

    default:
        return;
    }

    if (FAILED(result))
    {
        EventWriteCellularModemContainer_OnFinished_SetEQState_Failed(result);
    }
    else
    {
        EventWriteCellularModemContainer_OnFinished_SetEQState();
    }
}

//
// Data moves to another slot (soft swap). The executors have to be idle or off.
//
HRESULT CCellularModemContainer::Dispatch_SetDataAffinityforSlot(ULONG slotIndex)
{
    if ((m_vCanContainers.size() <= 1) || (slotIndex >= CELL_MAX_CANS))
    {
        return E_INVALIDARG;
    }
    if (m_pRegistrationPolicy == nullptr)
    {
        return E_FAIL;
    }
    for (ULONG i = 0; i < m_vCanContainers.size(); i++)
    {
        ULONG canState = m_canWnfStates[i].m_canState->m_Data;
        if ((canState != CAN_STATE_IDLE) && (canState != CAN_STATE_OFF))
        {
            return E_PENDING;
        }
    }

    if (IsDataSlot(slotIndex))
    {
        EventWriteCellularModemContainer_SetSlotDataAffinityIgnored(slotIndex);
        return S_OK;
    }

    SlotAffinityForInternetData slotAffinity =
        (slotIndex != 0) ? SlotAffinityForInternetData_Slot1 : SlotAffinityForInternetData_Slot0;
    if (m_powerState == MODEM_POWER_OFF)
    {
        EventWriteCellularModemContainer_DataAffinityForSlotBeingChanged(slotIndex);
        return m_pRegistrationPolicy->ConfigureCans(m_vCanContainers, m_hashUICCs, false, slotAffinity, false);
    }
    if (m_powerState != MODEM_POWER_ON)
    {
        EventWriteCellularModemContainer_SoftSwapFailsDueToTransientModemState(slotIndex, m_powerState);
        return E_PENDING;
    }

    EventWriteCellularModemContainer_TurnOffModemForSoftSwap();
    return Dispatch_SetPowerState(MODEM_POWER_OFF, PowerStateChangeReason_UserChoice, false, slotAffinity);
}

//
// The modem gets back the power the user has chosen, but only once: after that
// it stays as it is.
//
void CCellularModemContainer::EmbeddedDispatch_OnFinishedConfiguringCan(ICanInternal *can)
{
    if (m_hashUICCs.empty() && m_fKeepCan0OnWithoutUicc)
    {
        ULONG canIndex = 0;

        EventWriteCellularModemContainer_TurningOnCan0DualSlotNoSim();
        can->GetExecutorIndex(&canIndex);
        if (canIndex == 0)
        {
            CELL_ASSERT(!m_vCanContainers.empty());
            m_vCanContainers[0]->SetExecutorPowerState(true);
        }
    }

    if (!m_fUserPreferredPowerStateRestored && SUCCEEDED(EmbeddedDispatch_RestoreUserPreferredPowerState()))
    {
        m_fUserPreferredPowerStateRestored = true;
    }
}

HRESULT CCellularModemContainer::EmbeddedDispatch_RestoreUserPreferredPowerState()
{
    MODEMPOWERSTATE powerState = MODEM_POWER_ON;

    if (m_modemWnfStates.m_userPreferredPowerState->m_fPublished)
    {
        powerState = m_modemWnfStates.m_userPreferredPowerState->m_Data;
    }
    else
    {
        GetUserPreferredPowerStateFromReg(powerState);
    }

    HRESULT hr = Dispatch_SetPowerState(
        powerState, PowerStateChangeReason_UserChoice, true, SlotAffinityForInternetData_Automatic);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_RestoreModemPowerStateFailed(powerState, hr);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnModemResetStateChanged(RILMODEMRESETSTATE resetState)
{
    EnqueueEvent(ModemEvent_ModemResetStateChanged, (void *)(LONG_PTR)resetState);
    return S_OK;
}

HRESULT CCellularModemContainer::Dispatch_OnModemResetStateChanged(RILMODEMRESETSTATE resetState)
{
    HRESULT hr = E_FAIL;

    if (m_modemWnfStates.m_modemResetState != nullptr)
    {
        GUID modemId = {};
        if (m_spModem != nullptr)
        {
            m_spModem->GetId(&modemId);
        }

        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "ModemResetState",
            TraceLoggingKeyword(MICROSOFT_KEYWORD_TELEMETRY),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingString("RIL", "ModemInterface"),
            TraceLoggingGuid(modemId, "ModemId"),
            TraceLoggingUInt32(resetState, "ResetState"));

        hr = m_modemWnfStates.m_modemResetState->Publish(resetState);
        if (SUCCEEDED(hr))
        {
            EventWriteCellularModemContainer_ModemResetStatePublished(resetState);
        }
    }
    return hr;
}

//
// Data of the executor stands still during a call. Only radios with SVLTE are
// concerned.
//
void CCellularModemContainer::EmbeddedDispatch_OnDataSuspensionChanged(ULONG canIndex, BOOL suspended)
{
    RILRADIOCONFIGURATIONRADIOTYPE radioType = RIL_RADIOTYPE_NONE;

    GetRadioType(&radioType);
    if ((radioType != RIL_RADIOTYPE_SVLTE) && (radioType != RIL_RADIOTYPE_SVLTE_DUALACTIVE))
    {
        return;
    }

    for (auto& canContainer : m_vCanContainers)
    {
        CComPtr<ICan> can;
        ULONG index = 0;

        canContainer->GetCan(&can);
        can->GetExecutorIndex(&index);
        if (index == canIndex)
        {
            canContainer->OnDataSuspensionChanged(suspended);
        }
    }
}
