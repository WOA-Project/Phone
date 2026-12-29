/*++

Module Name:

    CanContainerRegistration.cpp

Abstract:

    Registration, signal and time of the network as the radio reports them.

--*/

#include "pch.h"
#include "CanContainer.h"
#include "CellularModemContainer.h"
#include "Telemetry.h"

//
// Whether the registration status of the data connection is wanted, because the
// radio reports none. All executors share it.
//
static bool s_registeredForPSRegistrationStatus = false;

static bool IsRegistered(RILREGSTAT regStatus)
{
    return (regStatus == RIL_REGSTAT_HOME) ||
           (regStatus == RIL_REGSTAT_ROAMING) ||
           (regStatus == RIL_REGSTAT_ROAMING_DOMESTIC);
}

HRESULT CCanContainer::OnRawRegistrationStatusChange(RILREGSTATUSINFO *status, ULONG count)
{
    size_t size = sizeof(RILREGSTATUSINFO) * count;
    RILREGSTATUSINFO *copy = new RILREGSTATUSINFO[count];

    if (size != 0)
    {
        memcpy_s(copy, size, status, size);
    }
    EnqueueEvent(EventRawRegistrationStatus, copy, (void *)(ULONG_PTR)count);
    return S_OK;
}

HRESULT CCanContainer::UpdateRegistrationStatusFromPS(RILREGSTATUSINFO *status, ULONG count)
{
    return EmbeddedDispatch_UpdateRawRegistrationStatus(status, count, true);
}

//
// Remembers for the next start whether the last network was a foreign one.
//
static void SaveLastStatusWasRoaming(ULONG canIndex, bool roaming)
{
    HKEY key = nullptr;
    LSTATUS status = PersistentRegPathCreateKey(
        REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr);

    if (status == ERROR_SUCCESS)
    {
        DWORD value = roaming;
        std::wstring valueName(L"LastRoamingStatusCan");
        valueName += (WCHAR)(L'0' + canIndex);
        status = RegSetValueExW(key, valueName.c_str(), 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    }
    CELL_ASSERT(status == ERROR_SUCCESS);
    if (key != nullptr)
    {
        RegCloseKey(key);
    }
}

static ULONG GetLastRoamingPLMN(ULONG canIndex)
{
    std::wstring valueName(L"LastRoamingPlmn");
    WCHAR number[2] = {};
    if (_itow_s((int)(canIndex + 1), number, ARRAYSIZE(number), 10) == 0)
    {
        valueName += L"Can";
        valueName += number;
    }

    ULONG plmn = 0;
    if (PersistentRegPathGetDWORD(
            REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, valueName.c_str(), &plmn) != ERROR_SUCCESS)
    {
        plmn = 0;
    }
    return plmn;
}

HRESULT CCanContainer::EmbeddedDispatch_UpdateRawRegistrationStatus(
    RILREGSTATUSINFO *status, ULONG count, bool fromPS)
{
    CanWnfStates& states = States();
    RILOPERATORNAMES operatorNames = {};
    operatorNames.cbSize = sizeof(operatorNames);
    PCWSTR publishedOperatorName = nullptr;
    ULONG systemTypes = 0;
    bool imsiKnown = false;

    if (!fromPS)
    {
        imsiKnown = RunRoamingFilter(status, count);
        if (!imsiKnown)
        {
            EventWriteCanContainer_NoImsiForRoamingFilter(m_canIndex);
        }
        if (m_suffixFilter->HasNetworkSuffixes())
        {
            m_suffixFilter->ApplyNetworkSuffix(status, count);
        }

        if ((status[0].dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY) != 0)
        {
            systemTypes = status[0].ratAccessTechnology.dwSystemType;
        }
        if (count == 2)
        {
            systemTypes |= ((status[1].dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY) != 0) ?
                               status[1].ratAccessTechnology.dwSystemType :
                               0;
        }

        //
        // While data is suspended by a call, the network for data does not count
        // and only 1x is shown.
        //
        if (m_dataSuspended)
        {
            bool overwrite = false;

            if (((systemTypes & RIL_SYSTEMTYPE_LTE) != 0) &&
                (count > 1) &&
                IsRegistered(status[1].dwRegStatus) &&
                IsRegistered(status[0].dwRegStatus))
            {
                status[0] = status[1];
                overwrite = true;
            }
            else if (((systemTypes & RIL_SYSTEMTYPE_EVDO) != 0) &&
                     (count != 0) &&
                     IsRegistered(status[0].dwRegStatus))
            {
                overwrite = true;
            }

            if (overwrite)
            {
                EventWriteCanContainer_RegistrationStatusOverwritten(
                    m_canIndex, status[0].ratAccessTechnology.dwSystemType);
                status[0].ratAccessTechnology.dwSystemType = RIL_SYSTEMTYPE_1XRTT;
                systemTypes = RIL_SYSTEMTYPE_1XRTT;
                count = 1;
            }
        }

        if (states.m_systemType != nullptr)
        {
            states.m_systemType->Publish(systemTypes);
        }
    }

    //
    // One registration is enough to be registered.
    //
    RILREGSTAT regStatus = RIL_REGSTAT_UNKNOWN;
    for (int i = (int)count - 1; (i >= 0) && !IsRegistered(regStatus); --i)
    {
        if ((status[i].dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0)
        {
            regStatus = status[i].dwRegStatus;
        }
    }

    if (fromPS)
    {
        if (!s_registeredForPSRegistrationStatus)
        {
            return S_OK;
        }
    }
    else
    {
        GUID canId;
        m_can->GetId(&canId);
        if (IsRegistered(regStatus))
        {
            if (s_registeredForPSRegistrationStatus)
            {
                m_modemContainer->RegisterForPSRegistrationSatus(canId, false);
                s_registeredForPSRegistrationStatus = false;
            }
        }
        else if (!s_registeredForPSRegistrationStatus)
        {
            m_modemContainer->RegisterForPSRegistrationSatus(canId, true);
            s_registeredForPSRegistrationStatus = true;
        }
    }

    //
    // If the radio is not registered, only the status of the data connection
    // changes the states.
    //
    if (fromPS || IsRegistered(regStatus))
    {
        if (states.m_registrationStatus != nullptr)
        {
            states.m_registrationStatus->Publish(regStatus);
        }

        const DWORD anyName = RIL_PARAM_ON_LONGNAME | RIL_PARAM_ON_SHORTNAME | RIL_PARAM_ON_NUMNAME;
        for (int i = (int)count; (i > 0) && ((operatorNames.dwParams & anyName) == 0); --i)
        {
            if ((status[i - 1].dwParams & RIL_PARAM_REGSI_CURRENTOPERATOR) != 0)
            {
                operatorNames = status[0].ronCurrentOperator;
            }
        }

        if (states.m_operatorName != nullptr)
        {
            WNF_CELL_OPERATOR_NAME_TYPE& operatorName = states.m_operatorName->m_Data;
            publishedOperatorName = operatorName.wszOperatorName;

            if (!IsRegistered(regStatus))
            {
                StringCchCopyW(operatorName.wszOperatorName, ARRAYSIZE(operatorName.wszOperatorName), L"");
            }
            else if ((operatorNames.dwParams & RIL_PARAM_ON_LONGNAME) != 0)
            {
                StringCchCopyW(
                    operatorName.wszOperatorName,
                    ARRAYSIZE(operatorName.wszOperatorName),
                    operatorNames.wszLongName);
            }
            else if ((operatorNames.dwParams & RIL_PARAM_ON_SHORTNAME) != 0)
            {
                StringCchCopyW(
                    operatorName.wszOperatorName,
                    ARRAYSIZE(operatorName.wszOperatorName),
                    operatorNames.wszShortName);
            }
            else if ((operatorNames.dwParams & RIL_PARAM_ON_NUMNAME) != 0)
            {
                StringCchCopyW(
                    operatorName.wszOperatorName,
                    ARRAYSIZE(operatorName.wszOperatorName),
                    operatorNames.wszNumName);
            }
            states.m_operatorName->Publish();
        }

        if (states.m_registrationStatusDetails != nullptr)
        {
            WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE details = {};
            details.cStatus = count;
            if (count != 0)
            {
                memcpy_s(details.Status, sizeof(details.Status), status, sizeof(RILREGSTATUSINFO) * count);
            }
            states.m_registrationStatusDetails->Publish(details);
        }

        EventWriteCanContainer_RegistrationStatusReported(
            m_canIndex, regStatus, systemTypes, publishedOperatorName);

        if (fromPS)
        {
            return S_OK;
        }
    }

    //
    // Calls over Wi-Fi can be set differently at home and abroad.
    //
    if (IsRegistered(regStatus))
    {
        ApplyPSMediaPreferences();
    }

    if ((m_lastRegStatus != regStatus) &&
        ((m_restrictToGlobalMode == 2) ||
         ((m_restrictToGlobalMode == 1) &&
          ((regStatus == RIL_REGSTAT_HOME) || (regStatus == RIL_REGSTAT_ROAMING_DOMESTIC)))))
    {
        ULONG possibleSystemTypes = 0;
        GetPossibleSystemTypesFromLinesAndSupportedSystemType(m_lines, possibleSystemTypes);
        if (((possibleSystemTypes & RIL_SYSTEMTYPE_CDMA) != 0) &&
            ((possibleSystemTypes & RIL_SYSTEMTYPE_GSMUMTSTDS) != 0))
        {
            WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences = states.m_registrationPreferences->m_Data;
            RILSYSTEMSELECTIONPREFS_V2 defaultPreferences = {};
            GetDefaultSystemSelectionPrefs(defaultPreferences, possibleSystemTypes);
            if (defaultPreferences.dwSystemTypes != preferences.Preferences.dwSystemTypes)
            {
                preferences.Preferences.dwSystemTypes = defaultPreferences.dwSystemTypes;
                HRESULT hr = states.m_registrationPreferences->Publish(preferences);
                if (FAILED(hr))
                {
                    EventWriteCellularModemContainer_SaveRegPrefs_WNFPublish_Failed(m_canIndex, hr);
                    CELL_ASSERT(FALSE);
                }
                EventWriteCellularModemContainer_SetPreferences_Parameters(
                    preferences.Preferences.dwSystemTypes,
                    preferences.Preferences.dwMode,
                    preferences.Preferences.dwRoamingMode);
                m_can->SetSystemSelectionPreferences(
                    this,
                    &preferences.Preferences,
                    RIL_SSSPFLAG_APPLYIMMEDIATELY,
                    CommandSetSystemSelectionPreferences);
            }
        }
    }

    if (IsRegistered(regStatus))
    {
        //
        // The settings of the operator can depend on the country.
        //
        if ((count != 0) &&
            ((status[0].dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0) &&
            IsRegistered(status[0].dwRegStatus))
        {
            bool triggerMV = false;
            bool roaming = (status[0].dwRegStatus != RIL_REGSTAT_HOME);

            if (m_lastStatusWasRoaming != roaming)
            {
                triggerMV = true;
                m_lastStatusWasRoaming = roaming;
                SaveLastStatusWasRoaming(m_canIndex, roaming);
            }
            if (roaming && ((status[0].dwParams & RIL_PARAM_REGSI_NETWORKCODE) != 0))
            {
                const RILNETWORKCODE& networkCode = status[0].rncNetworkCode;
                if (((networkCode.dwParams & RIL_PARAM_NETWORKCODE_MCC) != 0) &&
                    (m_lastRoamingMcc != networkCode.dwMCC))
                {
                    m_lastRoamingMcc = networkCode.dwMCC;
                    triggerMV = true;
                }
                if (((networkCode.dwParams & RIL_PARAM_NETWORKCODE_MNC) != 0) &&
                    (m_lastRoamingMnc != networkCode.dwMNC))
                {
                    m_lastRoamingMnc = networkCode.dwMNC;
                    triggerMV = true;
                }
            }

            if (triggerMV)
            {
                HRESULT hr = m_registrationChangedTriggerMV->Publish(m_canIndex);
                CELL_ASSERT(SUCCEEDED(hr));
                EventWriteCanContainer_RegistrationTriggerMV(
                    m_canIndex, m_lastStatusWasRoaming, m_lastRoamingMcc, m_lastRoamingMnc);
            }
        }

        //
        // The user is asked once for each foreign network.
        //
        if (m_suggestDataRoamingArd && imsiKnown && (regStatus == RIL_REGSTAT_ROAMING))
        {
            ULONG plmn = (m_lastRoamingMcc << 16) | m_lastRoamingMnc;
            if (GetLastRoamingPLMN(m_canIndex) != plmn)
            {
                m_settings->SetLastRoamingPLMN(m_canIndex, plmn);
                m_modemContainer->EnqueueEvent(
                    ModemEvent_ShowDataRoamingAllowArd, (void *)(ULONG_PTR)m_canIndex);
            }
        }

        bool stopModeSuggestionTimer = true;
        if (m_avoidStayingInManualSelection)
        {
            stopModeSuggestionTimer = false;

            //
            // Once the network the user chose is found, automatic selection
            // starts there.
            //
            const WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences = states.m_registrationPreferences->m_Data;
            const RILOPERATORNAMES& chosen = preferences.Preferences.plmnInfo;
            if (preferences.Preferences.dwMode == RIL_OPSELMODE_MANUAL)
            {
                DWORD commonNames = operatorNames.dwParams & chosen.dwParams;
                bool found = false;

                if ((commonNames & RIL_PARAM_ON_NUMNAME) != 0)
                {
                    found = (wcsncmp(
                                 operatorNames.wszNumName, chosen.wszNumName, ARRAYSIZE(chosen.wszNumName)) == 0);
                }
                else if ((commonNames & RIL_PARAM_ON_LONGNAME) != 0)
                {
                    found = (wcsncmp(
                                 operatorNames.wszLongName, chosen.wszLongName, ARRAYSIZE(chosen.wszLongName)) == 0);
                }
                else if ((commonNames & RIL_PARAM_ON_SHORTNAME) != 0)
                {
                    found = (wcsncmp(
                                 operatorNames.wszShortName,
                                 chosen.wszShortName,
                                 ARRAYSIZE(chosen.wszShortName)) == 0);
                }

                if (found)
                {
                    ChangeToAutomaticRegistrationPreferences();
                    stopModeSuggestionTimer = true;
                }
            }
        }
        if (stopModeSuggestionTimer)
        {
            m_modemContainer->EmbeddedDispatch_StopModeSuggestionTimer(m_canIndex, FALSE);
        }

        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "RILFilteredRegistrationState",
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingUInt32(m_canIndex, "executorIndex"),
            TraceLoggingHexUInt32(regStatus, "regState"),
            TraceLoggingHexUInt32(m_radioType, "radioType"),
            TraceLoggingWideString(publishedOperatorName, "operatorName"));
    }

    if (m_disableLteWhenRoaming)
    {
        AdjustLteAsNeeded(regStatus);
    }
    if (m_modemContainer->m_dataCanIndex == m_canIndex)
    {
        PublishDataActivityFlagAsNeeded(status, count);
    }

    m_lastRegStatus = regStatus;
    m_lastSystemTypes = systemTypes;
    return S_OK;
}

//
// Changes home and roaming as the operator sees it. Without an IMSI its tables
// are not known.
//
bool CCanContainer::RunRoamingFilter(RILREGSTATUSINFO *status, ULONG count)
{
    CELL_ASSERT(count != 0);
    CELL_ASSERT(status != nullptr);

    RILREGSTAT regStatus = RIL_REGSTAT_UNKNOWN;
    if ((count != 0) && ((status[0].dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0))
    {
        regStatus = status[0].dwRegStatus;
    }
    if (!IsRegistered(regStatus))
    {
        return true;
    }

    CELL_ASSERT((status[0].dwParams & RIL_PARAM_REGSI_HUICCAPP) != 0);
    CELL_ASSERT((status[0].dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0);
    CELL_ASSERT(IsRegistered(status[0].dwRegStatus));

    if (!m_roamingFilter->HasImsi())
    {
        return false;
    }

    ULONG systemType = RIL_SYSTEMTYPE_NONE;
    if (((status[0].dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY) != 0) &&
        ((status[0].ratAccessTechnology.dwParams & 1) != 0))
    {
        systemType = status[0].ratAccessTechnology.dwSystemType;
    }
    if ((systemType & RIL_SYSTEMTYPE_CDMA) != 0)
    {
        m_roamingFilter->MapSidtoMccFor3GPP2(status[0]);
    }

    if (m_roamingFilter->IsEnabled())
    {
        m_roamingFilter->GetRoamingClass(&status[0], status[0].dwRegStatus);
        for (ULONG i = 1; i < count; ++i)
        {
            if (IsRegistered(status[i].dwRegStatus))
            {
                status[i].dwRegStatus = status[0].dwRegStatus;
            }
        }
    }
    return true;
}

//
// Counts up when the data connection may have changed, so that others look at it
// again.
//
void CCanContainer::PublishDataActivityFlagAsNeeded(RILREGSTATUSINFO *status, ULONG count)
{
    if (count == 0)
    {
        return;
    }

    RILREGSTAT regStatus = RIL_REGSTAT_UNKNOWN;
    if ((status[0].dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0)
    {
        regStatus = status[0].dwRegStatus;
    }

    bool wasRegistered = IsRegistered(m_lastRegStatus);
    bool isRegistered = IsRegistered(regStatus);
    bool changed = (wasRegistered != isRegistered);
    ULONG systemTypes = 0;

    if (!changed && isRegistered)
    {
        for (ULONG i = 0; i < count; ++i)
        {
            if (((status[i].dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0) &&
                IsRegistered(status[i].dwRegStatus) &&
                ((status[i].dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY) != 0) &&
                ((status[i].ratAccessTechnology.dwParams & 1) != 0))
            {
                systemTypes |= status[i].ratAccessTechnology.dwSystemType;
            }
        }

        //
        // Only the technologies where data and calls exclude each other matter.
        //
        const ULONG relevantTypes = (count != 1) ? (RIL_SYSTEMTYPE_CDMA | RIL_SYSTEMTYPE_LTE) :
                                                   (RIL_SYSTEMTYPE_1XRTT | RIL_SYSTEMTYPE_GSM);
        changed = (((m_lastSystemTypes ^ systemTypes) & relevantTypes) != 0);
    }

    if (changed)
    {
        ULONG changeCount = ++m_possibleDataActivityChange->m_Data;
        EventWriteCanContainer_DataActivityPossiblyChanged(m_canIndex, m_lastSystemTypes, systemTypes, changeCount);
        HRESULT hr = m_possibleDataActivityChange->Publish(changeCount);
        CELL_ASSERT(SUCCEEDED(hr));
    }
}

HRESULT CCanContainer::OnRawSignalStrengthChange(RILSIGNALQUALITY *signalQuality, ULONG count)
{
    size_t size = sizeof(RILSIGNALQUALITY) * count;
    RILSIGNALQUALITY *copy = new RILSIGNALQUALITY[count];

    if (size != 0)
    {
        memcpy_s(copy, size, signalQuality, size);
    }
    EnqueueEvent(EventRawSignalStrength, copy, (void *)(ULONG_PTR)count);
    return S_OK;
}

HRESULT CCanContainer::EmbeddedDispatch_UpdateRawSignalStrengthChange(RILSIGNALQUALITY *signalQuality, ULONG count)
{
    const DWORD neededParams = RIL_PARAM_SQ_EXECUTOR | RIL_PARAM_SQ_SYSTEMTYPE | RIL_PARAM_SQ_NUMSIGNALBARS;
    HRESULT hrBars = E_FAIL;
    HRESULT hrDetails = E_FAIL;

    CELL_ASSERT(IsSynchronized());

    if ((count < 1) || (count > 2) || ((signalQuality[0].dwParams & neededParams) != neededParams))
    {
        return hrBars;
    }

    ULONG canIndex = signalQuality[0].dwExecutor;
    if (canIndex >= CELL_MAX_CANS)
    {
        return hrBars;
    }
    if ((count != 1) &&
        (((signalQuality[1].dwParams & neededParams) != neededParams) || (canIndex != signalQuality[1].dwExecutor)))
    {
        return hrBars;
    }

    //
    // The second one is that of the data connection.
    //
    if (m_dataSuspended && (count > 1))
    {
        --count;
    }

    ULONG bars = 0;
    if (signalQuality[count - 1].dwSystemType != RIL_SYSTEMTYPE_NONE)
    {
        bars = signalQuality[count - 1].nNumSignalBars;
    }
    else if ((count > 1) && (signalQuality[0].dwSystemType != RIL_SYSTEMTYPE_NONE))
    {
        bars = signalQuality[0].nNumSignalBars;
    }

    CanWnfStates& states = m_canWnfStates[canIndex];
    if (states.m_signalStrengthBars != nullptr)
    {
        hrBars = states.m_signalStrengthBars->Publish(bars);
        EventWriteCellularModemContainer_OnSignalQualityChanged(bars);
    }
    if (states.m_signalStrengthDetails != nullptr)
    {
        WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE details;
        details.cSignalQuality = count;
        if (count != 0)
        {
            memcpy(details.SignalQuality, signalQuality, sizeof(RILSIGNALQUALITY) * count);
        }
        hrDetails = states.m_signalStrengthDetails->Publish(details);
    }
    return (hrBars == S_OK) ? hrDetails : hrBars;
}

//
// While data is suspended, the last reports are looked at in another way.
//
HRESULT CCanContainer::OnDataSuspensionChanged(BOOL suspended)
{
    CELL_ASSERT(IsSynchronized());

    m_dataSuspended = suspended;

    //
    // Copies, because the functions change what they get.
    //
    ULONG signalQualityCount = m_rawSignalQualityCount;
    ULONG regStatusCount = m_rawRegStatusCount;
    RILSIGNALQUALITY signalQuality[2];
    RILREGSTATUSINFO regStatus[2];
    memcpy_s(signalQuality, sizeof(signalQuality), m_rawSignalQuality, sizeof(m_rawSignalQuality));
    memcpy_s(regStatus, sizeof(regStatus), m_rawRegStatus, sizeof(m_rawRegStatus));

    EmbeddedDispatch_UpdateRawRegistrationStatus(regStatus, regStatusCount, false);
    EmbeddedDispatch_UpdateRawSignalStrengthChange(signalQuality, signalQualityCount);
    return S_OK;
}

HRESULT CCanContainer::OnNitzNotification(RILNITZINFO_V2 *nitzInfo, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    CELL_ASSERT(nitzInfo->dwExecutor == m_canIndex);

    //
    // Some networks send a wrong time.
    //
    if (((nitzInfo->dwParams & RIL_PARAM_NITZ_SYSTEMTYPE) != 0) &&
        ((nitzInfo->dwSystemTypes & ~m_nitzFiltering) == 0))
    {
        return S_OK;
    }

    EventWriteCellularModemContainer_OnNitzNotification();

    CELLNITZINFO networkTime;
    networkTime.NitzInfo = *nitzInfo;
    networkTime.TickCount = GetTickCount64();

    HRESULT hr = E_FAIL;
    if ((nitzInfo->dwParams & RIL_PARAM_NITZ_EXECUTOR) != 0)
    {
        hr = States().m_networkTime->Publish(networkTime);
    }
    return hr;
}

void CCanContainer::LogUnfilteredRegistrationTelemetry(RILREGSTATUSINFO *status, ULONG count)
{
    static const RILREGSTATUSINFO noStatus = {};
    const RILREGSTATUSINFO *first = &noStatus;
    const RILREGSTATUSINFO *second = &noStatus;

    if (count == 0)
    {
        return;
    }
    if (count == 1)
    {
        first = &status[0];
    }
    else if (count == 2)
    {
        first = &status[0];
        second = &status[1];
    }
    else
    {
        CELL_ASSERT(FALSE);
    }

    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "RILUnfilteredRegistrationState",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingUInt32(m_canIndex, "executorIndex"),
        TraceLoggingUInt32(count, "rilRegStatusInfoCount"),
        TraceLoggingHexUInt32(first->dwRegStatus, "regStat0"),
        TraceLoggingHexUInt32(second->dwRegStatus, "regStat1"),
        TraceLoggingHexUInt32(first->dwRegRejectReason, "rejectReason0"),
        TraceLoggingHexUInt32(second->dwRegRejectReason, "rejectReason1"),
        TraceLoggingHexUInt32(first->rncNetworkCode.dwMCC, "mcc0"),
        TraceLoggingHexUInt32(first->rncNetworkCode.dwMNC, "mnc0"),
        TraceLoggingHexUInt32(second->rncNetworkCode.dwMCC, "mcc1"),
        TraceLoggingHexUInt32(second->rncNetworkCode.dwMNC, "mnc1"),
        TraceLoggingHexUInt32(first->dwVoiceDomain, "voiceClass0"),
        TraceLoggingHexUInt32(second->dwVoiceDomain, "voiceClass1"),
        TraceLoggingHexUInt32(first->ratAccessTechnology.dwSystemType, "systemType0"),
        TraceLoggingHexUInt32(second->ratAccessTechnology.dwSystemType, "systemType1"),
        TraceLoggingHexUInt32(m_radioType, "radioType"));
}

HRESULT CCanContainer::SetCurrentDataRoamingState(CellularDataRoamingSetting setting)
{
    m_currentDataRoamingSetting = setting;
    return S_OK;
}

HRESULT CCanContainer::GetCurrentDataRoamingState(CellularDataRoamingSetting *setting)
{
    *setting = m_currentDataRoamingSetting;
    return S_OK;
}

HRESULT CCanContainer::SetIntendedDataRoamingStateOnWwanReady(CellularDataRoamingSetting *setting)
{
    if (setting != nullptr)
    {
        m_intendedDataRoamingSetting.reset(new CellularDataRoamingSetting(*setting));
    }
    else
    {
        m_intendedDataRoamingSetting.reset();
    }
    return S_OK;
}

HRESULT CCanContainer::GetIntendedDataRoamingStateOnWwanReady(CellularDataRoamingSetting *setting)
{
    if (m_intendedDataRoamingSetting == nullptr)
    {
        *setting = NoRoaming;
        return E_FAIL;
    }
    *setting = *m_intendedDataRoamingSetting;
    return S_OK;
}
