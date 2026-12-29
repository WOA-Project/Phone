/*++

Module Name:

    CanContainer.cpp

Abstract:

    An executor of the modem: its life, its lines, its power and the search for
    networks.

--*/

#include "pch.h"
#include "CanContainer.h"
#include "CellularModemContainer.h"
#include "Telemetry.h"

#define FATAL_FILE "onecoreuap\\net\\wwan\\service\\cellmanager\\lib\\ccancontainer.cpp"

CanWnfStates::CanWnfStates() = default;

CanWnfStates::~CanWnfStates() = default;

//
// A setting of the operator, 0 if it is not there.
//
static ULONG GetMVSetting(PCWSTR valueName)
{
    ULONG value = 0;

    if (CellManager::CSettings::_GetRegistryMVSettingDWORD(nullptr, valueName, &value) != ERROR_SUCCESS)
    {
        return 0;
    }
    return value;
}

static ULONG GetCellularSetting(PCWSTR subKey, PCWSTR valueName)
{
    ULONG value = 0;

    if (PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLULAR_SETTINGS, subKey, valueName, &value) != ERROR_SUCCESS)
    {
        return 0;
    }
    return value;
}

CCanContainer::CCanContainer(
    CCellularModemContainer *modemContainer,
    ICellularModem *modem,
    ICan *can,
    CanWnfStates *canWnfStates,
    SlotWnfStates *slotWnfStates,
    std::shared_ptr<CellManager::CSettings> settings,
    Synchronizer *synchronizer) :
    SynchronizedObject(synchronizer),
    m_refCount(1),
    m_modemContainer(modemContainer),
    m_modem(modem),
    m_radioType(RIL_RADIOTYPE_NONE),
    m_canWnfStates(canWnfStates),
    m_slotWnfStates(slotWnfStates),
    m_disableLteWhenRoaming(false),
    m_ignoresRoamingMode(FALSE),
    m_hasExecutorRFControl(FALSE),
    m_firstRFNotificationSeen(false),
    m_registeredForDataChanges(false),
    m_lastReportedRFState(CAN_STATE_IDLE),
    m_settings(settings),
    m_supportedSystemTypes(0),
    m_lastRoamingMcc((ULONG)-1),
    m_lastRoamingMnc((ULONG)-1),
    m_provisionStatusUIHelper(this, settings),
    m_swappedPowerState(true),
    m_lastRegStatus(RIL_REGSTAT_UNKNOWN),
    m_lastSystemTypes(0),
    m_rawSignalQualityCount(0),
    m_rawRegStatusCount(0),
    m_dataSuspended(FALSE),
    m_currentDataRoamingSetting(NoRoaming),
    m_psMediaConfigurationCount(0),
    m_psMediaConfigurationUnknown(true)
{
    m_can = ATL::CComQIPtr<ICanInternal>(can);
    CELL_ASSERT(m_can != nullptr);

    m_canIndex = 0;
    m_can->GetExecutorIndex(&m_canIndex);
    m_can->HasIhvRilCapability((IHVRILCAPABILITIESMASK)0x2000001, &m_ignoresRoamingMode);
    m_can->HasIhvRilCapability((IHVRILCAPABILITIESMASK)0x2000002, &m_hasExecutorRFControl);

    //
    // No card is known yet, so these are the settings for all operators.
    //
    m_avoidStayingInManualSelection =
        (m_canIndex == 0) && (GetMVSetting(L"AvoidStayingInManualSelection") != 0);

    ULONG restrictToGlobalMode = GetCellularSetting(L"IMSISpecific\\Default\\General", L"RestrictToGlobalMode");
    m_restrictToGlobalMode = (restrictToGlobalMode >= 3) ? 0 : restrictToGlobalMode;

    m_disableLteWhenRoaming = (GetMVSetting(L"DisableLTESupportWhenRoaming") != 0);
    m_suggestDataRoamingArd = (GetCellularSetting(L"DeviceSpecific", L"SuggestDataRoamingARD") != 0);
    m_nitzFiltering = GetMVSetting(L"NitzFiltering");

    m_roamingFilter.reset(new CRoamingFilter(m_settings));
    m_suffixFilter.reset(new CSuffixFilter(nullptr));

    m_can->RegisterForRawRegistrationChanges(this);
    m_can->RegisterForRawSignalStrengthChanges(this);
    m_can->RegisterForNitzNotifications(this);
    m_can->RegisterforCapabilitiesChanges(this);
    m_can->RegisterForSystemSelectionPreferences(this);
    m_can->RegisterForIMSStatusChanges(this);
    m_can->RegisterForIMSFailureChanges(this);

    //
    // Other providers of SMS get some time to register before this one does.
    //
    m_modemContainer->EmbeddedDispatch_StartSmsModelRegistrationTimer(m_canIndex);

    m_modemContainer->GetRadioType(&m_radioType);

    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "RILRadioType",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingUInt32(m_canIndex, "executorIndex"),
        TraceLoggingHexUInt32(m_radioType, "radioType"));

    m_settings->SetCdmaProvisioningInProgress(false);
    m_can->RegisterForProvisionStatusNotifications(this);
    m_can->GetPSMediaPreferences(this, 0);
    EventWriteCellularModemContainer_RegisterForNitzNotifications(m_canIndex);

    //
    // An executor whose radio can be switched on its own starts switched off.
    //
    if (m_hasExecutorRFControl)
    {
        m_lastReportedRFState = CAN_STATE_OFF;
        m_can->RegisterForExecutorRFStateChanges(this);
        States().m_canState->Publish(CAN_STATE_OFF);
        EventWriteCanContainer_InitCanState(m_canIndex, 132, CAN_STATE_OFF);
    }
    else
    {
        m_lastReportedRFState = CAN_STATE_IDLE;
        States().m_canState->Publish(CAN_STATE_IDLE);
        EventWriteCanContainer_InitCanState(m_canIndex, 138, CAN_STATE_IDLE);
    }

    WNF_STATE_NAME stateName = WNF_CELL_POSSIBLE_DATA_ACTIVITY_CHANGE_MODEM0;
    CWnfPublisher<ULONG>::LoadOrCreate(m_possibleDataActivityChange, &stateName, L"DWORD");
    WNF_STATE_NAME triggerStateName = WNF_CELL_REGISTRATION_CHANGED_TRIGGER_MV;
    CWnfPublisher<ULONG>::LoadOrCreate(m_registrationChangedTriggerMV, &triggerStateName, L"DWORD");

    std::wstring valueName(L"LastRoamingStatusCan");
    valueName += (WCHAR)(L'0' + m_canIndex);

    ULONG lastStatusWasRoaming = 0;
    if (PersistentRegPathGetDWORD(
            REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, valueName.c_str(), &lastStatusWasRoaming) != ERROR_SUCCESS)
    {
        lastStatusWasRoaming = 0;
    }
    m_lastStatusWasRoaming = (lastStatusWasRoaming != 0);

    ZeroMemory(m_rawRegStatus, sizeof(m_rawRegStatus));
    ZeroMemory(m_rawSignalQuality, sizeof(m_rawSignalQuality));
}

CCanContainer::~CCanContainer()
{
}

HRESULT CCanContainer::QueryInterface(REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_NOINTERFACE;
    }

    *object = nullptr;
    if (!IsEqualGUID(iid, IID_IUnknown))
    {
        return E_NOINTERFACE;
    }

    *object = static_cast<ICanContainer *>(this);
    AddRef();
    return S_OK;
}

ULONG CCanContainer::AddRef()
{
    return (ULONG)InterlockedIncrement(&m_refCount);
}

ULONG CCanContainer::Release()
{
    LONG refCount = InterlockedDecrement(&m_refCount);
    if (refCount == 0)
    {
        delete this;
    }
    return (ULONG)refCount;
}

void CCanContainer::Dispatch(int eventId, void *arg1, void *arg2, void *arg3)
{
    UNREFERENCED_PARAMETER(arg3);

    switch ((unsigned int)eventId)
    {
    case EventRawRegistrationStatus:
    {
        RILREGSTATUSINFO *status = (RILREGSTATUSINFO *)arg1;
        ULONG count = (ULONG)(ULONG_PTR)arg2;

        //
        // Before anything changes it.
        //
        LogUnfilteredRegistrationTelemetry(status, count);
        if (count != 0)
        {
            memcpy_s(m_rawRegStatus, sizeof(m_rawRegStatus), status, sizeof(RILREGSTATUSINFO) * count);
        }
        m_rawRegStatusCount = count;
        EmbeddedDispatch_UpdateRawRegistrationStatus(status, count, false);
        delete[] status;
        break;
    }

    case EventRawSignalStrength:
    {
        RILSIGNALQUALITY *signalQuality = (RILSIGNALQUALITY *)arg1;
        ULONG count = (ULONG)(ULONG_PTR)arg2;

        CELL_ASSERT(IsSynchronized());
        if (count != 0)
        {
            memcpy_s(m_rawSignalQuality, sizeof(m_rawSignalQuality), signalQuality, sizeof(RILSIGNALQUALITY) * count);
        }
        m_rawSignalQualityCount = count;
        EmbeddedDispatch_UpdateRawSignalStrengthChange(signalQuality, count);
        delete[] signalQuality;
        break;
    }

    case EventGeolocationRequest:
        if (arg1 != nullptr)
        {
            if (m_geolocationData == nullptr)
            {
                m_geolocationData.reset(new (std::nothrow) GeolocationData);
            }
            memcpy_s(
                &m_geolocationData->request,
                sizeof(m_geolocationData->request),
                arg1,
                sizeof(RILREQUESTGEOLOCATIONDATA));
        }
        break;

    case EventIgnored:
        break;

    default:
        __FatalError(FATAL_FILE, 210, "OpCode", GetLastError());
        break;
    }
}

//
// All changes of the state of the executor, except those to the state the radio
// has on its own. The line is the one of the change, for the event.
//
HRESULT CCanContainer::ChangeCanState(CANSTATES newState, ULONG line)
{
    CWnfPublisher<ULONG> *canState = States().m_canState.get();
    ULONG oldState = canState->m_Data;

    HRESULT hr = canState->Publish(newState);
    EventWriteCanContainer_ChangeCanState(m_canIndex, line, oldState, newState);
    return hr;
}

HRESULT CCanContainer::OnExecutorConfigChanged(
    const std::vector<CComPtr<ILine>>& lines, CellModemCommandData *commandData)
{
    //
    // Nothing of the old lines may stay visible if there is no new one or if
    // something fails on the way.
    //
    struct ClearLineStatesOnExit
    {
        CCanContainer *canContainer;
        bool armed;

        ~ClearLineStatesOnExit()
        {
            if (armed)
            {
                canContainer->ClearLineStates();
            }
        }
    } clearLineStates = {this, true};

    EventWriteCellularModemContainer_OnFinished_SetExecutorConfig(m_canIndex);

    m_pendingPSMediaPreferences.Invalidate();
    m_lines = lines;
    CELL_ASSERT(m_lines.size() <= 2);

    ULONG slotIndex = commandData->m_slotIndex;
    bool hasRuimLine = false;

    WNF_CELL_CAN_CONFIGURATION_TYPE configuration = {};
    configuration.cbSize = sizeof(configuration);
    configuration.dwSlotIndex = slotIndex;

    for (ULONG i = 0; (i < m_lines.size()) && (i < ARRAYSIZE(configuration.LineIds)); ++i)
    {
        ULONG lineIdLength = sizeof(configuration.LineIds[i]);
        m_lines[i]->GetId(configuration.LineIds[i], &lineIdLength);

        RILUICCAPPTYPE appType = RIL_UICCAPPTYPE_UNKNOWN;
        m_lines[i]->GetType(&appType);
        if (appType == RIL_UICCAPPTYPE_MF_RUIM)
        {
            hasRuimLine = true;
        }
    }
    configuration.cLines = (DWORD)m_lines.size();

    if (!m_lines.empty())
    {
        ULONG lineSlotIndex = 0;
        m_lines[0]->GetSlotIndex(&lineSlotIndex);
        if (lineSlotIndex != slotIndex)
        {
            EventWriteCellularModemContainer_SlotAffinityNotMatch(lineSlotIndex, slotIndex);
            __FatalError(
                FATAL_FILE,
                285,
                "CCanContainer::OnExecutorConfigChanged: Slot index does not match",
                GetLastError());
        }
    }

    bool hasUicc = false;
    ULONG uiccIdLength = sizeof(configuration.UiccId);
    m_modemContainer->EmbeddedDispatch_GetUiccId(slotIndex, configuration.UiccId, &uiccIdLength, &hasUicc);

    bool isVirtualCard = false;
    if (hasUicc)
    {
        if (slotIndex < m_modemContainer->m_vSlots.size())
        {
            for (const auto& entry : m_modemContainer->m_hashUICCs)
            {
                ULONG uiccSlotIndex = 0;
                entry.first->GetSlotIndex(&uiccSlotIndex);
                if (slotIndex == uiccSlotIndex)
                {
                    isVirtualCard = entry.second->m_isVirtualCard;
                    break;
                }
            }
        }
        else
        {
            CELL_ASSERT(FALSE);
        }
    }
    configuration.fVirtualCard = (isVirtualCard && hasRuimLine);

    if (!m_lines.empty())
    {
        BYTE lineUiccId[10] = {};
        ULONG lineUiccIdLength = sizeof(lineUiccId);
        m_lines[0]->GetUiccId(lineUiccId, &lineUiccIdLength);
        CELL_ASSERT(hasUicc);
        if ((uiccIdLength != lineUiccIdLength) ||
            (memcmp(lineUiccId, configuration.UiccId, lineUiccIdLength) != 0))
        {
            EventWriteCellularModemContainer_UiccIccIdNotMatch(slotIndex);
            __FatalError(
                FATAL_FILE,
                317,
                "CCanContainer::OnExecutorConfigChanged: ICCID does not match when there is one configured line",
                GetLastError());
        }
    }

    HRESULT hr;
    CWnfPublisher<WNF_CELL_CAN_CONFIGURATION_TYPE> *configuredLines = States().m_configuredLines.get();
    if (configuredLines->m_fPublished)
    {
        const WNF_CELL_CAN_CONFIGURATION_TYPE previous = configuredLines->m_Data;

        hr = configuredLines->Publish(configuration);
        if (FAILED(hr))
        {
            return hr;
        }

        if (previous.cbSize == sizeof(previous))
        {
            if (previous.dwSlotIndex != configuration.dwSlotIndex)
            {
                //
                // The executors trade their slots. The settings of the other one
                // are used when the second configuration of this swap is done.
                //
                if (commandData->m_registrationPreferences != nullptr)
                {
                    m_swappedPreferences.reset(
                        new WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2(*commandData->m_registrationPreferences));
                    m_swappedPowerState = commandData->m_fExecutorPowerState;
                    m_swappedDataRoamingSetting.reset(
                        new CellularDataRoamingSetting(*commandData->m_dataRoamingSetting));
                }
                EventWriteCellularModemContainer_SlotAffinityChanged(
                    m_canIndex, previous.dwSlotIndex, configuration.dwSlotIndex);
            }
            else if (memcmp(previous.UiccId, configuration.UiccId, sizeof(previous.UiccId)) != 0)
            {
                EventWriteCellularModemContainer_UICCSwapDetected();
                SetExecutorPowerState(hasUicc);
                hr = SetupPreferences(nullptr, RIL_SSSPFLAG_NONE, false);
                if (FAILED(hr))
                {
                    return hr;
                }
            }
            else if (m_swappedPreferences != nullptr)
            {
                EventWriteCanContainer_SwapCanSettingsForSoftSwap(
                    m_canIndex,
                    378,
                    m_swappedPowerState,
                    m_swappedPreferences->Preferences.dwMode,
                    *m_swappedDataRoamingSetting);

                m_swappedPreferences->Preferences.dwExecutor = m_canIndex;
                m_swappedPreferences->Preferences.dwSystemTypes = States().m_supportedSystemTypes->m_Data;
                hr = SetupPreferences(&m_swappedPreferences->Preferences, RIL_SSSPFLAG_NONE, false);
                if (FAILED(hr))
                {
                    return hr;
                }

                SetExecutorPowerState(m_swappedPowerState && hasUicc);

                CellModemCommandData::s_fManualNetworkSelectionArdRequestedForSoftSwap =
                    (m_swappedPreferences->Preferences.dwMode == RIL_OPSELMODE_MANUAL) ||
                    CellModemCommandData::s_fManualNetworkSelectionArdRequestedForSoftSwap;

                m_modemContainer->EmbeddedDispatch_SetDataRoamingState(m_canIndex, *m_swappedDataRoamingSetting);

                //
                // One dialog for both executors.
                //
                if ((++CellModemCommandData::s_dwExecutorConfigDoneCntForSoftSwap == 2) &&
                    CellModemCommandData::s_fManualNetworkSelectionArdRequestedForSoftSwap)
                {
                    m_modemContainer->EmbeddedDispatch_ShowManualNetworkSelectionOnSoftSwapARD();
                    CellModemCommandData::s_dwExecutorConfigDoneCntForSoftSwap = 0;
                    CellModemCommandData::s_fManualNetworkSelectionArdRequestedForSoftSwap = false;
                }

                m_swappedDataRoamingSetting.reset();
                m_swappedPreferences.reset();
            }
            else if (previous.cLines == configuration.cLines)
            {
                if (!m_hasExecutorRFControl)
                {
                    ChangeCanState(CAN_STATE_IDLE, 443);
                }
                SetExecutorPowerState(m_settings->GetCanPowerState(m_canIndex) && hasUicc);

                const WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences =
                    States().m_registrationPreferences->m_Data;
                ULONG possibleSystemTypes = 0;
                GetPossibleSystemTypesFromLinesAndSupportedSystemType(m_lines, possibleSystemTypes);
                if (preferences.dwPossibleSystemTypes == possibleSystemTypes)
                {
                    EventWriteCellularModemContainer_SameUICCNoPreferencesToSet();
                    m_modemContainer->EmbeddedDispatch_OnFinishedConfiguringCan(m_can);
                }
                else
                {
                    EventWriteCellularModemContainer_SameUICCButPreferencesToSet();
                    hr = SetupPreferences(nullptr, RIL_SSSPFLAG_NONE, false);
                    if (FAILED(hr))
                    {
                        return hr;
                    }
                }
            }
            else
            {
                EventWriteCellularModemContainer_CntConfiguredLinesChanged(
                    m_canIndex, previous.cLines, configuration.cLines);
                SetExecutorPowerState(hasUicc);
                hr = SetupPreferences(nullptr, RIL_SSSPFLAG_NONE, false);
                if (FAILED(hr))
                {
                    return hr;
                }
            }
        }
        else
        {
            SetExecutorPowerState(hasUicc);
            EventWriteCellularModemContainer_ConfiguredLineWnfCleared();
            hr = SetupPreferences(nullptr, RIL_SSSPFLAG_NONE, false);
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }
    else
    {
        SetExecutorPowerState(hasUicc);
        EventWriteCellularModemContainer_ConfiguredLineWnfNotPublished();

        hr = States().m_configuredLines->Publish(configuration);
        if (FAILED(hr))
        {
            return hr;
        }
        hr = SetupPreferences(nullptr, RIL_SSSPFLAG_NONE, false);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    UnregisterFromLines();

    if (!m_lines.empty())
    {
        m_firstLine = m_lines[0];
        CELL_ASSERT(m_firstLine != nullptr);

        //
        // The numbers and the IMSI are only asked for when the locks of the
        // phone let the card pass.
        //
        m_firstLine->RegisterForPinStateChange(this);
        m_firstLine->RegisterForPersoStateChange(this);

        ULONG uiccAppHandle = 0;
        m_firstLine->GetUiccAppHandle(&uiccAppHandle);
        EventWriteCellularModemContainer_RequestPersoCheckStatus(uiccAppHandle);
        clearLineStates.armed = false;
    }
    else
    {
        EventWriteCanContainer_ClearAllCanWNFDueToNoConfiguredLine(m_canIndex);
    }

    m_settings->SetLastRoamingPLMN(m_canIndex, 0);
    return S_OK;
}

void CCanContainer::UnregisterFromLines()
{
    if (m_firstLine != nullptr)
    {
        m_firstLine->UnregisterForPersoStateChange(this);
        m_firstLine->UnregisterForPinStateChange(this);
        m_firstLine->UnregisterForDataChanges(this);
        m_registeredForDataChanges = false;
        m_firstLine->UnregisterForIMSIChange(this);
        m_firstLine.Release();
    }

    if (m_registrationLine != nullptr)
    {
        m_registrationLine->UnregisterForVoicemailNumberChange(this);
        m_registrationLine->UnregisterForSubscriberNumbersChange(this);
        m_registrationLine->UnregisterForPRLIDChange(this);
        if (m_firstLine != m_registrationLine)
        {
            m_registrationLine->UnregisterForIMSIChange(this);
        }
        m_registrationLine.Release();
    }
}

void CCanContainer::ClearLineStates()
{
    static const WNF_CELL_PERSO_STATUS_TYPE nullPersoStatus = {};
    static const WNF_CELL_OPERATOR_LIST_TYPE nullOperatorList = {};
    static const WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 nullPreferences = {};

    EventWriteCanContainer_ClearAllCanWNF(m_canIndex);

    States().m_phoneNumber->Publish(WNF_CELL_PHONE_NUMBER_TYPE{});
    States().m_voicemailNumber->Publish(WNF_CELL_PHONE_NUMBER_TYPE{});
    States().m_imsi->Publish(WNF_CELL_IMSI_TYPE{});
    States().m_persoStatus->Publish(nullPersoStatus);
    States().m_availableOperators->Publish(nullOperatorList);
    States().m_registrationPreferences->Publish(nullPreferences);
    States().m_homeOperator->Publish(WNF_CELL_HOME_OPERATOR_INFO_TYPE{});
}

HRESULT CCanContainer::GetConfiguredLines(std::vector<CComPtr<ILine>>& lines)
{
    lines = m_lines;
    return S_OK;
}

HRESULT CCanContainer::ShouldConfigureLines(const std::vector<CComPtr<ILine>>& lines, bool *shouldConfigure)
{
    HRESULT hr = S_OK;
    bool shouldConfigureLines = true;

    if (m_lines.size() == lines.size())
    {
        BYTE configuredUiccId[10] = {};
        BYTE newUiccId[10] = {};
        ULONG configuredUiccIdLength = sizeof(configuredUiccId);
        ULONG newUiccIdLength = sizeof(newUiccId);

        shouldConfigureLines = false;
        if (m_lines.empty())
        {
            //
            // Only radios that work with several cards at once can leave an idle
            // executor without line.
            //
            bool singleRadio =
                (m_radioType == RIL_RADIOTYPE_SGLTE) ||
                ((ULONG)m_radioType <= RIL_RADIOTYPE_SVLTE) ||
                ((ULONG)m_radioType >= RIL_RADIOTYPE_SRLTE);

            if ((States().m_canState->m_Data != CAN_STATE_IDLE) || singleRadio)
            {
                shouldConfigureLines = true;
                EventWriteCanContainer_ShouldConfigureLines_NoLines(m_canIndex, States().m_canState->m_Data);
            }
        }
        else
        {
            hr = m_lines[0]->GetUiccId(configuredUiccId, &configuredUiccIdLength);
            if (FAILED(hr))
            {
                return hr;
            }
            hr = lines[0]->GetUiccId(newUiccId, &newUiccIdLength);
            if (FAILED(hr))
            {
                return hr;
            }

            if ((configuredUiccIdLength != newUiccIdLength) ||
                (memcmp(configuredUiccId, newUiccId, configuredUiccIdLength) != 0))
            {
                shouldConfigureLines = true;
                EventWriteCanContainer_ShouldConfigureLines_DifferentUiccId(
                    m_canIndex, configuredUiccIdLength, configuredUiccId, newUiccIdLength, newUiccId);
            }
        }

        if (!shouldConfigureLines)
        {
            for (ULONG i = 0; i < lines.size(); ++i)
            {
                ULONG newUiccAppHandle = 1;
                ULONG configuredUiccAppHandle = 1;

                hr = m_lines[i]->GetUiccAppHandle(&configuredUiccAppHandle);
                if (FAILED(hr))
                {
                    return hr;
                }
                hr = lines[i]->GetUiccAppHandle(&newUiccAppHandle);
                if (FAILED(hr))
                {
                    return hr;
                }

                if (configuredUiccAppHandle != newUiccAppHandle)
                {
                    shouldConfigureLines = true;
                    EventWriteCanContainer_ShouldConfigureLines_DifferentHUiccApp(
                        m_canIndex, configuredUiccAppHandle, newUiccAppHandle);
                    break;
                }
            }
        }
    }

    *shouldConfigure = shouldConfigureLines;
    return hr;
}

HRESULT CCanContainer::GetCan(ICan **can)
{
    *can = m_can;
    if (m_can == nullptr)
    {
        return E_FAIL;
    }
    (*can)->AddRef();
    return S_OK;
}

HRESULT CCanContainer::GetExecutorPowerState(bool *powerOn)
{
    *powerOn = m_settings->GetCanPowerState(m_canIndex);
    return S_OK;
}

HRESULT CCanContainer::SetExecutorPowerState(bool powerOn)
{
    if (!m_hasExecutorRFControl)
    {
        return E_NOTIMPL;
    }

    ULONG canState = States().m_canState->m_Data;
    CANSTATES newState = CAN_STATE_IDLE;
    bool change = true;

    if (powerOn)
    {
        switch (canState)
        {
        case CAN_STATE_IDLE:
        case CAN_STATE_TURNING_ON:
            change = false;
            break;

        case CAN_STATE_SCANNING:
        case CAN_STATE_SAVING_REGISTRATION_PREFS:
        case CAN_STATE_TURNING_OFF:
        case CAN_STATE_OFF:
            newState = CAN_STATE_TURNING_ON;
            break;

        default:
            __FatalError(FATAL_FILE, 968, "Invalid CAN state", GetLastError());
            break;
        }
    }
    else
    {
        switch (canState)
        {
        case CAN_STATE_TURNING_OFF:
        case CAN_STATE_OFF:
            change = false;
            break;

        case CAN_STATE_IDLE:
        case CAN_STATE_SCANNING:
        case CAN_STATE_SAVING_REGISTRATION_PREFS:
        case CAN_STATE_TURNING_ON:
            newState = CAN_STATE_TURNING_OFF;
            break;

        default:
            __FatalError(FATAL_FILE, 991, "Invalid CAN state", GetLastError());
            break;
        }
    }

    if (!change)
    {
        EventWriteCanContainer_SetExecutorPowerStateNoOp(m_canIndex, 1012, canState, S_FALSE);
        return S_FALSE;
    }

    m_settings->SetCanPowerState(m_canIndex, powerOn);
    CancelScanForAvailableOperators();
    m_lastReportedRFState = newState;
    ChangeCanState(newState, 1006);
    return m_can->SetExecutorRFState(this, powerOn, CommandSetExecutorRFState);
}

HRESULT CCanContainer::OnExecutorRFStateChanged(BOOL rfOn, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    CELL_ASSERT(m_hasExecutorRFControl);

    //
    // The first one is the answer to the registration, not a change.
    //
    if (!m_firstRFNotificationSeen)
    {
        m_firstRFNotificationSeen = true;
        EventWriteCanContainer_FirstExecutorRFnotificationIgnored(m_canIndex, 2696, rfOn);
        return S_OK;
    }

    if (rfOn == TRUE)
    {
        m_lastReportedRFState = CAN_STATE_IDLE;
        ChangeCanState(CAN_STATE_IDLE, 2706);
    }
    else
    {
        m_lastReportedRFState = CAN_STATE_OFF;
        ChangeCanState(CAN_STATE_OFF, 2712);
    }

    SuggestOrAdjustModeAsNeeded(m_modemContainer->m_powerState, false);
    return S_OK;
}

void CCanContainer::RestoreCanStateToLastReportedRfState()
{
    if (m_hasExecutorRFControl)
    {
        ChangeCanState((CANSTATES)m_lastReportedRFState, 2734);
    }
    else
    {
        ChangeCanState(CAN_STATE_IDLE, 2740);
    }
}

HRESULT CCanContainer::ScanForAvailableOperators(RILSYSTEMTYPE systemTypes)
{
    if (States().m_canState->m_Data != CAN_STATE_IDLE)
    {
        return E_PENDING;
    }

    //
    // Data would disturb the search.
    //
    m_modemContainer->Dispatch_SetTransientDataEnabledState(false);
    EventWriteCanContainer_SetTransientDataEnablementPolicy(m_canIndex, FALSE);

    ChangeCanState(CAN_STATE_SCANNING, 581);
    HRESULT hr = m_can->GetOperatorList(this, systemTypes, m_canIndex);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_InvalidHR(586, hr);
        RestoreCanStateToLastReportedRfState();
    }
    return hr;
}

HRESULT CCanContainer::OnAvailableOperatorList(
    HRESULT result, RILOPERATORINFO *operators, ULONG count, LONG64 context)
{
    if (FAILED(result))
    {
        CELL_ASSERT(count == 0);
        count = 0;
    }

    WNF_CELL_OPERATOR_LIST_TYPE operatorList;
    ZeroMemory(operatorList.Operators, sizeof(operatorList.Operators));
    operatorList.cOperators = (std::min)(count, (ULONG)ARRAYSIZE(operatorList.Operators));
    operatorList.hrScan = result;
    operatorList.TickCount = GetTickCount64();
    if ((count != 0) && (operators != nullptr))
    {
        memcpy(operatorList.Operators, operators, sizeof(RILOPERATORINFO) * operatorList.cOperators);
    }

    CELL_ASSERT((ULONG)context == m_canIndex);

    HRESULT hr = States().m_availableOperators->Publish(operatorList);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_OnAvailableOperatorList_CanAvOpsPublish_Failed(hr);
        CELL_ASSERT(FALSE);
    }

    ULONG canState = States().m_canState->m_Data;
    if (canState == CAN_STATE_SCANNING)
    {
        RestoreDataEnabledStateAfterScanNetworks();

        hr = ChangeCanState(CAN_STATE_IDLE, 2631);
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_OnAvailableOperatorList_CanStatePublish_Failed(hr);
            CELL_ASSERT(FALSE);
        }
    }
    else
    {
        EventWriteCanContainer_KeepCurrentCanState(m_canIndex, 2642, canState);
    }
    return S_OK;
}

HRESULT CCanContainer::CancelScanForAvailableOperators()
{
    if (States().m_canState->m_Data != CAN_STATE_SCANNING)
    {
        return S_OK;
    }

    EventWriteCanContainer_CancellingGetOperatorList(m_canIndex);
    return m_can->CancelGetOperatorList(this, CommandCancelGetOperatorList);
}

void CCanContainer::RestoreDataEnabledStateAfterScanNetworks()
{
    m_modemContainer->EnqueueEvent(ModemEvent_SetTransientDataEnabledState, (void *)TRUE);
    EventWriteCanContainer_SetTransientDataEnablementPolicy(m_canIndex, TRUE);
}

HRESULT CCanContainer::AvoidCDMASystem(RILCDMAAVOIDANCEREQUESTYPE requestType)
{
    if (States().m_canState->m_Data != CAN_STATE_IDLE)
    {
        return E_PENDING;
    }

    ChangeCanState(CAN_STATE_SCANNING, 611);
    HRESULT hr = m_can->AvoidCDMASystem(this, requestType, CommandAvoidCDMASystem);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_InvalidHR(616, hr);
        RestoreCanStateToLastReportedRfState();
    }
    return hr;
}

HRESULT CCanContainer::OnFinished(HRESULT result, LONG64 context)
{
    ULONG canState = States().m_canState->m_Data;

    switch ((int)context)
    {
    case CommandSetSystemSelectionPreferences:
        if (canState == CAN_STATE_SAVING_REGISTRATION_PREFS)
        {
            RestoreCanStateToLastReportedRfState();
        }
        else
        {
            EventWriteCanContainer_KeepCurrentCanState(m_canIndex, 1869, canState);
        }

        m_modemContainer->EmbeddedDispatch_OnFinishedConfiguringCan(m_can);
        if (FAILED(result))
        {
            EventWriteCellularModemContainer_OnFinished_SetPreferences_Failed(result);
        }
        else
        {
            EventWriteCellularModemContainer_OnFinished_SetPreferences(m_canIndex);
        }
        break;

    case CommandSetExecutorRFState:
        //
        // The state changes with the notification of the radio.
        //
        EventWriteCanContainer_KeepCurrentCanState(m_canIndex, 1888, canState);
        break;

    case CommandCancelGetOperatorList:
        if (FAILED(result))
        {
            EventWriteCanContainer_CancelGetOperatorListFailed(m_canIndex, result);
        }
        else
        {
            RestoreDataEnabledStateAfterScanNetworks();
        }
        break;

    case CommandAvoidCDMASystem:
        ChangeCanState(CAN_STATE_IDLE, 1908);
        break;
    }
    return S_OK;
}

HRESULT CCanContainer::OnModemPowerState(MODEMPOWERSTATE powerState)
{
    SuggestOrAdjustModeAsNeeded(powerState, true);

    //
    // The user may have changed the setting for calls over Wi-Fi while the modem
    // was off.
    //
    if ((powerState == MODEM_POWER_ON) &&
        (m_modemContainer->m_powerStateChangeReason == PowerStateChangeReason_UserChoice))
    {
        CWnfPublisher<WNF_CELL_IMSI_TYPE> *imsi = States().m_imsi.get();
        if (imsi->m_fPublished)
        {
            ULONG showWifiCalling = 0;
            CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(
                imsi->m_Data.wszImsi[0], L"ShowWiFiCalling", &showWifiCalling);
            ULONG showWifiCallingPreferences = 0;
            CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(
                imsi->m_Data.wszImsi[0], L"ShowWiFiCallingPreferences", &showWifiCallingPreferences);
            if ((showWifiCalling != 0) && (showWifiCallingPreferences != 0))
            {
                m_can->GetPSMediaPreferences(this, 0);
            }
        }
    }
    return S_OK;
}

HRESULT CCanContainer::OnProvisionStatusNotification(RILPROVISIONSTATUS *status, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    RegistrationDialogPhases phase = RegistrationDialogPhase_None;
    CDMA_PROVISION_STATE provisionState = CDMA_PROVISION_STATE_NONE;
    MODEMPOWERSTATE powerState = GetPreferredPowerState();

    HRESULT hr = m_provisionStatusUIHelper.ProvisionStatusUpdate(
        status->dwProvisionStatus, powerState, phase, provisionState);
    if (SUCCEEDED(hr) && (provisionState != CDMA_PROVISION_STATE_NONE))
    {
        WNF_CELL_CDMA_ACTIVATION_TYPE activation = {};
        if (provisionState == CDMA_PROVISION_STATE_SUCCEEDED)
        {
            activation.fActivated = TRUE;
        }
        activation.dwProvisionState = provisionState;
        hr = States().m_cdmaActivation->Publish(activation);
    }

    EventWriteCellularModemContainer_OnProvisionStatusNotification(hr, status->dwProvisionStatus, phase);
    return S_OK;
}

//
// On or off, as the user wants the modem to be or as it soon will be.
//
MODEMPOWERSTATE CCanContainer::GetPreferredPowerState()
{
    MODEMPOWERSTATE powerState = m_modemContainer->m_powerState;

    if (m_modemContainer->m_fUserPreferredPowerStateRestored)
    {
        if (powerState == MODEM_POWER_GOING_OFF)
        {
            return MODEM_POWER_OFF;
        }
        if (powerState == MODEM_POWER_GOING_ON)
        {
            powerState = MODEM_POWER_ON;
        }
    }
    else if (m_modemContainer->m_modemWnfStates.m_userPreferredPowerState->m_fPublished)
    {
        powerState = m_modemContainer->m_modemWnfStates.m_userPreferredPowerState->m_Data;
    }
    else
    {
        m_modemContainer->GetUserPreferredPowerStateFromReg(powerState);
    }

    if ((powerState != MODEM_POWER_OFF) && (powerState != MODEM_POWER_ON))
    {
        powerState = MODEM_POWER_ON;
    }
    return powerState;
}

HRESULT CCanContainer::OnGeolocationRequest(const RILREQUESTGEOLOCATIONDATA *request)
{
    EnqueueEvent(EventGeolocationRequest, (void *)request);
    return S_OK;
}
