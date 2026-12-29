/*++

Module Name:

    CanContainerPreferences.cpp

Abstract:

    Which networks and technologies an executor may use: the choice of the user,
    the settings of the operator and those for calls over Wi-Fi.

--*/

#include "pch.h"
#include "CanContainer.h"
#include "CellularModemContainer.h"
#include "PolicyEnforcer.h"

//
// Flags in CSettings::GetCanStateFlags.
//
#define CAN_STATE_FLAG_LTE_REMOVED_WHILE_ROAMING 0x1
#define CAN_STATE_FLAG_PREFERRED_SYSTEM_TYPES_CACHED 0x2

//
// The service of a media preference that calls over Wi-Fi depend on.
//
#define PS_MEDIA_SERVICE_TYPE_VOICE 0x2
#define PS_MEDIA_SERVICE_TYPE_ALL 0xFF

//
// EF CSP in the USIM application.
//
static const WCHAR EF_CSP_PATH[] = {0x7FFF, 0x6F15, 0};

//
// The one who set the media preferences: read from the modem. Setter 3 has to be
// confirmed by the user.
//
#define PS_MEDIA_SETTER_MODEM 2
#define PS_MEDIA_SETTER_TO_BE_CONFIRMED ((CellularPSMediaConfigurationSetter)3)

static ULONG GetMVSetting(PCWSTR imsi, PCWSTR valueName, ULONG defaultValue = 0)
{
    ULONG value = defaultValue;

    if (CellManager::CSettings::_GetRegistryMVSettingDWORD(imsi, valueName, &value) != ERROR_SUCCESS)
    {
        return defaultValue;
    }
    return value;
}

static ULONG GetCellularSetting(PCWSTR subKey, PCWSTR valueName, ULONG defaultValue = 0)
{
    ULONG value = defaultValue;

    if (PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLULAR_SETTINGS, subKey, valueName, &value) != ERROR_SUCCESS)
    {
        return defaultValue;
    }
    return value;
}

//
// A time in seconds as relative time for a timer. Up to ten minutes are allowed.
//
static LONG64 GetTimeoutFromSeconds(ULONG seconds)
{
    if ((seconds < 1) || (seconds > 600))
    {
        seconds = 60;
    }
    return -10000000 * (LONG64)seconds;
}

HRESULT CCanContainer::SaveRegistrationPreferences(
    const RILSYSTEMSELECTIONPREFS_V2 *preferences,
    RILSETSYSTEMSELECTIONPREFSFLAG flags,
    bool force,
    bool setByUser)
{
    if (!force && (States().m_canState->m_Data != CAN_STATE_IDLE))
    {
        return E_PENDING;
    }

    ChangeCanState(CAN_STATE_SAVING_REGISTRATION_PREFS, 663);

    if (m_disableLteWhenRoaming)
    {
        ULONG canStateFlags = m_settings->GetCanStateFlags(m_canIndex);
        if ((canStateFlags & CAN_STATE_FLAG_LTE_REMOVED_WHILE_ROAMING) != 0)
        {
            m_settings->SetCanStateFlags(
                m_canIndex, canStateFlags & ~CAN_STATE_FLAG_LTE_REMOVED_WHILE_ROAMING);
        }
    }

    return SetupPreferences(preferences, flags, setByUser);
}

HRESULT CCanContainer::EnforceDoNotStayInManualSelectionMode(bool *enforced)
{
    if (enforced == nullptr)
    {
        return E_INVALIDARG;
    }

    *enforced = m_avoidStayingInManualSelection;
    if (m_avoidStayingInManualSelection)
    {
        ChangeToAutomaticRegistrationPreferences();
    }
    return S_OK;
}

//
// Without preferences the default ones are used.
//
HRESULT CCanContainer::SetupPreferences(
    const RILSYSTEMSELECTIONPREFS_V2 *preferences, RILSETSYSTEMSELECTIONPREFSFLAG flags, bool setByUser)
{
    WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 newPreferences = States().m_registrationPreferences->m_Data;
    ULONG possibleSystemTypes = 0;

    GetPossibleSystemTypesFromLinesAndSupportedSystemType(m_lines, possibleSystemTypes);
    newPreferences.cbSize = sizeof(newPreferences);
    newPreferences.dwPossibleSystemTypes = possibleSystemTypes;

    if (preferences != nullptr)
    {
        if (preferences->cbSize != sizeof(*preferences))
        {
            EventWriteCanContainer_InvalidSystemPreference(m_canIndex);
            CELL_ASSERT(FALSE);
        }
        CELL_ASSERT(preferences->dwExecutor == m_canIndex);

        newPreferences.Preferences = *preferences;
        newPreferences.fSetByUser = setByUser;
        if (setByUser)
        {
            //
            // What was kept to return to later is not wanted any more.
            //
            if ((m_settings->GetCanStateFlags(m_canIndex) & CAN_STATE_FLAG_PREFERRED_SYSTEM_TYPES_CACHED) != 0)
            {
                ULONG canStateFlags = m_settings->GetCanStateFlags(m_canIndex);
                m_settings->SetCanStateFlags(
                    m_canIndex, canStateFlags & ~CAN_STATE_FLAG_PREFERRED_SYSTEM_TYPES_CACHED);
            }
        }

        newPreferences.Preferences.dwSystemTypes &=
            States().m_supportedSystemTypes->m_Data & possibleSystemTypes;

        if (newPreferences.Preferences.dwMode == RIL_OPSELMODE_MANUAL)
        {
            m_modemContainer->EmbeddedDispatch_StartModeSuggestionTimer(
                m_canIndex, GetManualRegistrationDefaultTimeout());
        }
    }
    else
    {
        RILSYSTEMSELECTIONPREFS_V2 defaultPreferences = {};
        HRESULT hr = GetDefaultSystemSelectionPrefs(defaultPreferences, possibleSystemTypes);
        if (FAILED(hr))
        {
            return hr;
        }
        if ((newPreferences.Preferences.dwSystemTypes != defaultPreferences.dwSystemTypes) &&
            (defaultPreferences.dwSystemTypes != 0))
        {
            m_modemContainer->EmbeddedDispatch_ShowWorldModeARD(defaultPreferences.dwSystemTypes);
        }
        newPreferences.Preferences = defaultPreferences;
    }

    EventWriteCellularModemContainer_PossibleSystemTypes(possibleSystemTypes);
    States().m_registrationPreferences->Publish(newPreferences);

    if (preferences != nullptr)
    {
        newPreferences.Preferences.dwRoamingMode =
            m_ignoresRoamingMode ? RIL_ROAMMODE_AUTOMATIC : newPreferences.Preferences.dwRoamingMode;
    }
    m_can->SetSystemSelectionPreferences(
        this, &newPreferences.Preferences, flags, CommandSetSystemSelectionPreferences);
    return S_OK;
}

HRESULT CCanContainer::GetDefaultSystemSelectionPrefs(
    RILSYSTEMSELECTIONPREFS_V2& preferences, ULONG possibleSystemTypes)
{
    preferences.dwParams =
        RIL_PARAM_SSP_EXECUTOR | RIL_PARAM_SSP_SYSTEMTYPES | RIL_PARAM_SSP_MODE | RIL_PARAM_SSP_ROAMINGMODE;
    preferences.dwMode = RIL_OPSELMODE_AUTOMATIC;
    preferences.dwExecutor = m_canIndex;
    preferences.dwRoamingMode = m_ignoresRoamingMode ? RIL_ROAMMODE_HOMEONLY : RIL_ROAMMODE_AUTOMATIC;
    preferences.cbSize = sizeof(preferences);
    preferences.dwSystemTypes = States().m_supportedSystemTypes->m_Data;

    PCWSTR imsi = GetPublishedImsi();
    preferences.dwSystemTypes &= ~GetMVSetting(imsi, L"ExcludedSystemTypesByDefault");
    if ((GetMVSetting(imsi, L"LTEForced") != 0) && (GetMVSetting(imsi, L"LTEEnabled", 1) == 0))
    {
        preferences.dwSystemTypes &= ~RIL_SYSTEMTYPE_LTE;
    }
    preferences.dwSystemTypes &= possibleSystemTypes;

    if (!m_lines.empty())
    {
        ULONG slotIndex = 0;
        m_lines[0]->GetSlotIndex(&slotIndex);
        ULONG disabledSystemTypes = m_settings->GetDisabledSystemTypes(slotIndex);
        if (!m_modemContainer->IsDataSlot(slotIndex))
        {
            disabledSystemTypes |= RIL_SYSTEMTYPE_TDSCDMA;
        }
        preferences.dwSystemTypes &= ~disabledSystemTypes;
    }

    //
    // The choice of networks is for the GSM family, the one of roaming for CDMA.
    //
    if ((preferences.dwSystemTypes & RIL_SYSTEMTYPE_CDMA) != 0)
    {
        preferences.dwParams &= ~RIL_PARAM_SSP_MODE;
    }
    else
    {
        preferences.dwParams &= ~RIL_PARAM_SSP_ROAMINGMODE;
    }

    const ULONG lteAndTdscdma = RIL_SYSTEMTYPE_LTE | RIL_SYSTEMTYPE_TDSCDMA;
    if ((States().m_supportedSystemTypes->m_Data & lteAndTdscdma) == lteAndTdscdma)
    {
        const DWORD acquisitionOrder[] = {
            RIL_SYSTEMTYPE_LTE,
            RIL_SYSTEMTYPE_1XRTT,
            RIL_SYSTEMTYPE_EVDO,
            RIL_SYSTEMTYPE_TDSCDMA,
            RIL_SYSTEMTYPE_UMTS,
            RIL_SYSTEMTYPE_GSM
        };

        preferences.dwParams |= RIL_PARAM_SSP_ACQUISITIONORDERSIZE | RIL_PARAM_SSP_ACQUISITIONORDER;
        preferences.dwAcquisitionOrderSize = ARRAYSIZE(acquisitionOrder);
        memcpy_s(
            preferences.AcquisitionOrder,
            sizeof(preferences.AcquisitionOrder),
            acquisitionOrder,
            sizeof(acquisitionOrder));
    }
    return S_OK;
}

HRESULT CCanContainer::ChangeToAutomaticRegistrationPreferences()
{
    WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences = States().m_registrationPreferences->m_Data;

    if (preferences.Preferences.dwMode == RIL_OPSELMODE_MANUAL)
    {
        preferences.cbSize = sizeof(preferences);
        preferences.Preferences.dwMode = RIL_OPSELMODE_AUTOMATIC;
        ZeroMemory(&preferences.Preferences.plmnInfo, sizeof(preferences.Preferences.plmnInfo));
        preferences.Preferences.dwParams &= ~RIL_PARAM_SSP_PLMNINFO;

        ChangeCanState(CAN_STATE_SAVING_REGISTRATION_PREFS, 2947);
        States().m_registrationPreferences->Publish(preferences);
        EventWriteCellularModemContainer_SetPreferences_Parameters(
            preferences.Preferences.dwSystemTypes,
            preferences.Preferences.dwMode,
            preferences.Preferences.dwRoamingMode);

        preferences.Preferences.dwRoamingMode =
            m_ignoresRoamingMode ? RIL_ROAMMODE_AUTOMATIC : preferences.Preferences.dwRoamingMode;
        m_can->SetSystemSelectionPreferences(
            this, &preferences.Preferences, RIL_SSSPFLAG_APPLYIMMEDIATELY, CommandSetSystemSelectionPreferences);
    }
    return S_OK;
}

//
// What the radio, the applications of the card and the device allow together.
//
void CCanContainer::GetPossibleSystemTypesFromLinesAndSupportedSystemType(
    const std::vector<CComPtr<ILine>>& lines, ULONG& systemTypes)
{
    const ULONG lteAndTdscdma = RIL_SYSTEMTYPE_LTE | RIL_SYSTEMTYPE_TDSCDMA;
    ULONG supportedSystemTypes = States().m_supportedSystemTypes->m_Data;
    ULONG lineSystemTypes = 0;

    for (ULONG i = 0; i < lines.size(); ++i)
    {
        RILUICCAPPTYPE appType = RIL_UICCAPPTYPE_UNKNOWN;
        lines[i]->GetType(&appType);
        switch (appType)
        {
        case RIL_UICCAPPTYPE_MF_SIM:
            //
            // On radios with TD-SCDMA an old SIM card does not get LTE.
            //
            lineSystemTypes |= ((States().m_supportedSystemTypes->m_Data & lteAndTdscdma) == lteAndTdscdma) ?
                                   RIL_SYSTEMTYPE_GSMUMTSTDS :
                                   RIL_SYSTEMTYPE_3GPP;
            break;

        case RIL_UICCAPPTYPE_USIM:
            lineSystemTypes |= RIL_SYSTEMTYPE_3GPP;
            break;

        case RIL_UICCAPPTYPE_MF_RUIM:
        case RIL_UICCAPPTYPE_CSIM:
            lineSystemTypes |= RIL_SYSTEMTYPE_CDMA;
            break;

        default:
            break;
        }
    }

    ULONG disabledSystemTypes = 0;
    if (!lines.empty())
    {
        ULONG slotIndex = 0;
        lines[0]->GetSlotIndex(&slotIndex);
        disabledSystemTypes = m_settings->GetDisabledSystemTypes(slotIndex);
        if (!m_modemContainer->IsDataSlot(slotIndex))
        {
            disabledSystemTypes |= RIL_SYSTEMTYPE_TDSCDMA;
        }
    }

    systemTypes = ~disabledSystemTypes & lineSystemTypes & supportedSystemTypes;
}

HRESULT CCanContainer::OnSupportedSystemTypesChange(ULONG systemTypes, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    ULONG previousSystemTypes = m_supportedSystemTypes;

    m_supportedSystemTypes = systemTypes;
    States().m_supportedSystemTypes->Publish(systemTypes);

    if ((previousSystemTypes != 0) && !m_lines.empty() && (previousSystemTypes != systemTypes))
    {
        AdjustPreferredSystemTypes(systemTypes);
    }
    return S_OK;
}

HRESULT CCanContainer::OnSystemSelectionPreferenceChanged(RILSYSTEMSELECTIONPREFS_V2 *preferences, ICan *can)
{
    UNREFERENCED_PARAMETER(preferences);
    UNREFERENCED_PARAMETER(can);

    return S_OK;
}

//
// The choice of the user is kept the first time the radio changes what it
// supports, and comes back the second time.
//
void CCanContainer::AdjustPreferredSystemTypes(ULONG supportedSystemTypes)
{
    WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences = States().m_registrationPreferences->m_Data;
    bool setByUser = (preferences.fSetByUser == TRUE);
    ULONG canStateFlags = m_settings->GetCanStateFlags(m_canIndex);
    ULONG systemTypes = 0;

    if (setByUser)
    {
        if ((canStateFlags & CAN_STATE_FLAG_PREFERRED_SYSTEM_TYPES_CACHED) != 0)
        {
            canStateFlags &= ~CAN_STATE_FLAG_PREFERRED_SYSTEM_TYPES_CACHED;
            systemTypes = m_settings->GetCachedPreferredSystemTypes(m_canIndex) & supportedSystemTypes;
        }
        else
        {
            m_settings->SetCachedPreferredSystemTypes(m_canIndex, preferences.Preferences.dwSystemTypes);
            systemTypes = preferences.Preferences.dwSystemTypes & supportedSystemTypes;
            canStateFlags |= CAN_STATE_FLAG_PREFERRED_SYSTEM_TYPES_CACHED;
        }
    }
    if (systemTypes == 0)
    {
        systemTypes = supportedSystemTypes;
    }

    preferences.Preferences.dwSystemTypes = systemTypes;
    SetupPreferences(&preferences.Preferences, RIL_SSSPFLAG_APPLYIMMEDIATELY, setByUser);

    //
    // SetupPreferences forgets the choice of the user.
    //
    m_settings->SetCanStateFlags(m_canIndex, canStateFlags);
}

//
// Some operators have no LTE for their customers abroad.
//
void CCanContainer::AdjustLteAsNeeded(RILREGSTAT regStatus)
{
    CELL_ASSERT(m_disableLteWhenRoaming);

    if (m_lastRegStatus == regStatus)
    {
        return;
    }

    ULONG canStateFlags = 0;
    bool setPreferences = false;
    WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences = States().m_registrationPreferences->m_Data;

    if (regStatus == RIL_REGSTAT_HOME)
    {
        canStateFlags = m_settings->GetCanStateFlags(m_canIndex);
        if (((m_supportedSystemTypes & RIL_SYSTEMTYPE_LTE) == 0) ||
            ((preferences.dwPossibleSystemTypes & RIL_SYSTEMTYPE_LTE) != 0))
        {
            return;
        }

        preferences.cbSize = sizeof(preferences);
        preferences.dwPossibleSystemTypes |= RIL_SYSTEMTYPE_LTE;
        if ((canStateFlags & CAN_STATE_FLAG_LTE_REMOVED_WHILE_ROAMING) != 0)
        {
            canStateFlags &= ~CAN_STATE_FLAG_LTE_REMOVED_WHILE_ROAMING;
            preferences.Preferences.dwSystemTypes |= RIL_SYSTEMTYPE_LTE;
            setPreferences = true;
        }
    }
    else
    {
        if (((regStatus != RIL_REGSTAT_ROAMING) && (regStatus != RIL_REGSTAT_ROAMING_DOMESTIC)) ||
            ((preferences.dwPossibleSystemTypes & RIL_SYSTEMTYPE_LTE) == 0))
        {
            return;
        }

        preferences.cbSize = sizeof(preferences);
        preferences.dwPossibleSystemTypes &= ~RIL_SYSTEMTYPE_LTE;
        if ((preferences.Preferences.dwSystemTypes & RIL_SYSTEMTYPE_LTE) != 0)
        {
            canStateFlags = CAN_STATE_FLAG_LTE_REMOVED_WHILE_ROAMING;
            preferences.Preferences.dwSystemTypes &= ~RIL_SYSTEMTYPE_LTE;
            setPreferences = true;
        }
    }

    HRESULT hr = States().m_registrationPreferences->Publish(preferences);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_SaveRegPrefs_WNFPublish_Failed(m_canIndex, hr);
        CELL_ASSERT(FALSE);
    }
    if (setPreferences)
    {
        EventWriteCellularModemContainer_SetModifiedPreferences_Parameters(
            preferences.Preferences.dwSystemTypes,
            preferences.Preferences.dwMode,
            preferences.Preferences.dwRoamingMode);
        m_can->SetSystemSelectionPreferences(
            this, &preferences.Preferences, RIL_SSSPFLAG_APPLYIMMEDIATELY, CommandSetSystemSelectionPreferences);
    }
    m_settings->SetCanStateFlags(m_canIndex, canStateFlags);
}

LONG64 CCanContainer::GetManualRegistrationDefaultTimeout()
{
    return GetTimeoutFromSeconds(GetMVSetting(GetPublishedImsi(), L"ManualNetworkSelectionTimeout", 60));
}

//
// The user gets the suggestion to choose automatic selection, or all
// technologies, if the executor finds no network in time.
//
void CCanContainer::SuggestOrAdjustModeAsNeeded(MODEMPOWERSTATE powerState, bool suggestGlobalMode)
{
    const RILSYSTEMSELECTIONPREFS_V2& preferences = States().m_registrationPreferences->m_Data.Preferences;
    bool manualSelection =
        ((preferences.dwParams & RIL_PARAM_SSP_MODE) != 0) && (preferences.dwMode == RIL_OPSELMODE_MANUAL);
    bool notGlobalMode = false;

    if (suggestGlobalMode)
    {
        ULONG supportedSystemTypes = States().m_supportedSystemTypes->m_Data;
        if (((supportedSystemTypes & RIL_SYSTEMTYPE_GSMUMTSTDS) != 0) &&
            ((supportedSystemTypes & RIL_SYSTEMTYPE_CDMA) != 0) &&
            (GetCellularSetting(L"DeviceSpecific", L"SuggestGlobalModeARD") != 0))
        {
            notGlobalMode =
                ((preferences.dwSystemTypes & RIL_SYSTEMTYPE_3GPP) == 0) ||
                ((preferences.dwSystemTypes & RIL_SYSTEMTYPE_CDMA) == 0);
        }
    }

    if (manualSelection || notGlobalMode)
    {
        if ((powerState == MODEM_POWER_ON) && (m_lastReportedRFState == CAN_STATE_IDLE))
        {
            LONG64 timeout;
            if (manualSelection)
            {
                EventWriteCellularModemContainer_SameUICCInManualSelectionMode();
                timeout = GetManualRegistrationDefaultTimeout();
            }
            else
            {
                timeout = GetTimeoutFromSeconds(
                    GetCellularSetting(L"DeviceSpecific", L"SuggestGlobalModeTimeout", 60));
            }
            m_modemContainer->EmbeddedDispatch_StartModeSuggestionTimer(m_canIndex, timeout);
        }
        else
        {
            m_modemContainer->EmbeddedDispatch_StopModeSuggestionTimer(m_canIndex, TRUE);
        }
    }
}

HRESULT CCanContainer::Inform2GSettingsChanges()
{
    ReloadMVSetting(true);
    return S_OK;
}

//
// The settings of the operator are there, or the IMSI they belong to.
//
HRESULT CCanContainer::ReloadMVSetting(bool forceResend)
{
    const WNF_CELL_IMSI_TYPE& publishedImsi = States().m_imsi->m_Data;
    PCWSTR imsi = publishedImsi.wszImsi[0];

    if (publishedImsi.cImsi == 0)
    {
        EventWriteCanContainer_MVProviCompleteImsiUnpublished(m_canIndex);
        return S_OK;
    }

    EventWriteCanContainer_ReloadMVSettingWithImsi(
        m_canIndex, publishedImsi.cImsi, publishedImsi.wszImsi[0], publishedImsi.wszImsi[1]);
    if (*imsi == L'\0')
    {
        EventWriteCanContainer_MVProviCompleteImsiUnpublished(m_canIndex);
        return S_OK;
    }

    m_avoidStayingInManualSelection =
        (m_canIndex == 0) && (GetMVSetting(imsi, L"AvoidStayingInManualSelection") != 0);
    m_disableLteWhenRoaming = (GetMVSetting(imsi, L"DisableLTESupportWhenRoaming") != 0);
    m_nitzFiltering = GetMVSetting(imsi, L"NitzFiltering");

    ULONG restrictToGlobalMode = GetCellularSetting(L"IMSISpecific\\Default\\General", L"RestrictToGlobalMode");
    m_restrictToGlobalMode = (restrictToGlobalMode >= 3) ? 0 : restrictToGlobalMode;
    m_suggestDataRoamingArd = (GetCellularSetting(L"DeviceSpecific", L"SuggestDataRoamingARD") != 0);

    if (States().m_registrationPreferences->m_fPublished)
    {
        ULONG excludedPossibleSystemTypes = 0;
        ULONG excludedSystemTypes = GetMVSetting(imsi, L"ExcludedSystemTypesByDefault");
        if ((GetMVSetting(imsi, L"LTEForced") != 0) && (GetMVSetting(imsi, L"LTEEnabled", 1) == 0))
        {
            excludedSystemTypes |= RIL_SYSTEMTYPE_LTE;
        }

        PWSTR operatorListString = nullptr;
        std::unique_ptr<WCHAR[]> operatorList;
        if (CellManager::CSettings::_GetRegistryString(
                REG_ROOT_PATH_CELLULAR_SETTINGS,
                L"DeviceSpecific",
                L"OperatorListForExcludedSystemTypes",
                &operatorListString) != 0)
        {
            operatorList.reset(operatorListString);
        }

        const WNF_CELL_HOME_OPERATOR_INFO_TYPE& homeOperator = States().m_homeOperator->m_Data;
        for (ULONG i = 0; i < homeOperator.cOperators; ++i)
        {
            if (CPolicyEnforcer::ExistInList(
                    operatorList.get(), homeOperator.Operators[i].dwMCC, homeOperator.Operators[i].dwMNC))
            {
                excludedSystemTypes |= GetCellularSetting(L"DeviceSpecific", L"ExcludedSystemTypesPerOperator");
                excludedPossibleSystemTypes |=
                    GetCellularSetting(L"DeviceSpecific", L"ExcludedSystemTypesPerOperator");
            }
        }

        WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences = States().m_registrationPreferences->m_Data;
        if (forceResend ||
            (!preferences.fSetByUser &&
             (((preferences.Preferences.dwSystemTypes & excludedSystemTypes) != 0) ||
              ((preferences.dwPossibleSystemTypes & excludedPossibleSystemTypes) != 0))))
        {
            EventWriteCanContainer_ResendSystemPreferences(
                m_canIndex, excludedSystemTypes, preferences.Preferences.dwSystemTypes);
            preferences.Preferences.dwSystemTypes &= ~excludedSystemTypes;
            preferences.dwPossibleSystemTypes &= ~excludedPossibleSystemTypes;
            preferences.cbSize = sizeof(preferences);
            States().m_registrationPreferences->Publish(preferences);
            m_can->SetSystemSelectionPreferences(
                this, &preferences.Preferences, RIL_SSSPFLAG_APPLYIMMEDIATELY, CommandSetSystemSelectionPreferences);
        }
    }

    //
    // The card of this operator tells whether the user may choose a network.
    //
    ULONG isAttSpecific = 0;
    if ((CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(imsi, L"IsATTSpecific", &isAttSpecific) == 0) &&
        (isAttSpecific != 0) &&
        (m_firstLine != nullptr))
    {
        RILUICCAPPTYPE appType = RIL_UICCAPPTYPE_UNKNOWN;
        m_firstLine->GetType(&appType);
        if (appType == RIL_UICCAPPTYPE_USIM)
        {
            ULONG uiccAppHandle = 0;
            m_firstLine->GetUiccAppHandle(&uiccAppHandle);
            EventWriteCellularModemContainer_RegisterForDataChange(uiccAppHandle, appType);
            if (!m_registeredForDataChanges)
            {
                m_firstLine->RegisterForDataChanges(this);
                m_registeredForDataChanges = true;
            }

            //
            // OnReadRecordCompletion releases the line.
            //
            m_firstLine.p->AddRef();
            m_firstLine->ReadRecordOnFilePath(this, EF_CSP_PATH, 2, 1, (LONG64)m_firstLine.p);
        }
    }

    if ((m_settings->GetMultivariantProvisionedSPN(imsi) != nullptr) && (m_firstLine != nullptr))
    {
        ULONG slotIndex = 0;
        m_firstLine->GetSlotIndex(&slotIndex);
        m_firstLine->GetServiceProviderName(this, slotIndex);
    }

    const WNF_CELL_HOME_OPERATOR_INFO_TYPE& homeOperator = States().m_homeOperator->m_Data;
    ULONG homeOperatorIndex = (homeOperator.cOperators != 0) ? (homeOperator.cOperators - 1) : 0;
    m_roamingFilter->Reinitialize(
        homeOperator.Operators[homeOperatorIndex].dwMCC, homeOperator.Operators[homeOperatorIndex].dwMNC, imsi);
    m_suffixFilter->Reinitialize(imsi);

    //
    // The filters may see the last registration in another way now.
    //
    m_can->GetRawRegistrationStatus(this);

    ULONG showWifiCalling = 0;
    CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(imsi, L"ShowWiFiCalling", &showWifiCalling);
    ULONG showWifiCallingPreferences = 0;
    CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(
        imsi, L"ShowWiFiCallingPreferences", &showWifiCallingPreferences);

    WNF_CELL_WIFI_CALLING_SETTINGS_TYPE wifiCallingSettings;
    wifiCallingSettings.fShowPreferences = (showWifiCalling != 0) && (showWifiCallingPreferences != 0);
    States().m_wifiCallingSettings->Publish(wifiCallingSettings);
    return S_OK;
}

HRESULT CCanContainer::SavePSMediaPreferences(
    const CELLULAR_PS_MEDIA_CONFIGURATION *configurations, ULONG count, CellularPSMediaConfigurationSetter setter)
{
    if (!MediaBatch::Valid(configurations, count))
    {
        return E_INVALIDARG;
    }

    if (setter != PS_MEDIA_SETTER_TO_BE_CONFIRMED)
    {
        m_modemContainer->CancelMediaPrompt(this);
        return SavePSMediaPreferencesInternal(configurations, count, setter);
    }

    const LONG64 revision = m_pendingPSMediaPreferences.Revision();
    m_modemContainer->CancelMediaPrompt();
    auto& prompt = m_modemContainer->m_mediaPrompt;
    const LONG64 context = prompt.Begin(this);
    if (context == 0)
    {
        return HRESULT_FROM_WIN32(ERROR_BUSY);
    }

    CComPtr<ICellManagerArd> ard;
    HRESULT hr = m_pendingPSMediaPreferences.Assign(configurations, count, revision);
    if (SUCCEEDED(hr))
    {
        hr = m_modemContainer->CreateArd(ARD_TYPE_PSMEDIAPREFERENCES, nullptr, nullptr, &ard);
    }
    if (SUCCEEDED(hr))
    {
        if (!prompt.Pending(context))
        {
            return HRESULT_FROM_WIN32(ERROR_CANCELLED);
        }
        // Keep a local reference through Show even if a callback closes the dialog.
        ard.CopyTo(&m_modemContainer->m_pPSMediaPreferencesArd);
        hr = ard->Show(m_modemContainer, context);
    }
    if (FAILED(hr) && prompt.Take(context))
    {
        SavePendingPSMediaPreferences(false);
        CCellularModemContainer::CloseArd(m_modemContainer->m_pPSMediaPreferencesArd);
    }
    return hr;
}

//
// The user has answered.
//
HRESULT CCanContainer::SavePendingPSMediaPreferences(bool save)
{
    auto pending = m_pendingPSMediaPreferences.Take(save);
    if (pending)
    {
        return SavePSMediaPreferencesInternal(
            pending->values, pending->count, PS_MEDIA_SETTER_TO_BE_CONFIRMED);
    }
    return S_OK;
}

HRESULT CCanContainer::SavePSMediaPreferencesInternal(
    const CELLULAR_PS_MEDIA_CONFIGURATION *configurations, ULONG count, CellularPSMediaConfigurationSetter setter)
{
    WNF_CELL_PS_MEDIA_PREFERENCES_TYPE preferences = {};
    static_assert(
        sizeof(preferences.Preferences[0]) == sizeof(CELLULAR_PS_MEDIA_CONFIGURATION), "same layout");

    if (!MediaBatch::Valid(configurations, count))
    {
        return E_INVALIDARG;
    }

    preferences.dwSetter = setter;
    preferences.cPreferences = count;
    if ((count != 0) && (configurations != nullptr))
    {
        size_t size = sizeof(CELLULAR_PS_MEDIA_CONFIGURATION) * count;
        memcpy_s(preferences.Preferences, size, configurations, size);
    }

    HRESULT hr = States().m_psMediaPreferences->Publish(preferences);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_OnAvailableOperatorList_CanAvOpsPublish_Failed(hr);
        CELL_ASSERT(FALSE);
    }
    return ApplyPSMediaPreferences();
}

//
// Gives the radio the preferences for where the phone is. If the user wants
// calls over Wi-Fi only, the modem goes off.
//
HRESULT CCanContainer::ApplyPSMediaPreferences()
{
    HRESULT hr = S_OK;

    if (m_psMediaConfigurationUnknown)
    {
        return S_OK;
    }

    RILREGSTAT regStatus = States().m_registrationStatus->m_Data;
    if ((regStatus != RIL_REGSTAT_HOME) &&
        (regStatus != RIL_REGSTAT_ROAMING) &&
        (regStatus != RIL_REGSTAT_ROAMING_DOMESTIC))
    {
        regStatus = m_lastRegStatus;
    }

    DWORD registration = WNF_CELL_PS_MEDIA_HOME;
    switch (regStatus)
    {
    case RIL_REGSTAT_HOME:
        registration = WNF_CELL_PS_MEDIA_HOME;
        break;

    case RIL_REGSTAT_ROAMING:
        registration = WNF_CELL_PS_MEDIA_ROAMING;
        break;

    case RIL_REGSTAT_ROAMING_DOMESTIC:
        registration = WNF_CELL_PS_MEDIA_ROAMING_DOMESTIC;
        break;

    default:
        break;
    }

    const WNF_CELL_PS_MEDIA_PREFERENCES_TYPE preferences = States().m_psMediaPreferences->m_Data;
    ULONG configurationCount = 0;
    for (ULONG i = 0; i < preferences.cPreferences; ++i)
    {
        if ((preferences.Preferences[i].dwRegistrations & registration) != 0)
        {
            ++configurationCount;
        }
    }

    std::unique_ptr<RILPSMEDIACONFIGURATION[]> configurations(new RILPSMEDIACONFIGURATION[configurationCount]);
    ULONG copiedCount = 0;
    ULONG voicePreference = RIL_PSMPREF_UNKNOWN;
    for (ULONG i = 0; (i < preferences.cPreferences) && (copiedCount < configurationCount); ++i)
    {
        if ((preferences.Preferences[i].dwRegistrations & registration) != 0)
        {
            configurations[copiedCount] = preferences.Preferences[i].Configuration;
            if ((preferences.Preferences[i].Configuration.dwServiceType & PS_MEDIA_SERVICE_TYPE_VOICE) != 0)
            {
                voicePreference = preferences.Preferences[i].Configuration.dwMediaPreference;
            }
            ++copiedCount;
        }
    }
    CELL_ASSERT(copiedCount == configurationCount);

    //
    // The service for VPN connections and calls over Wi-Fi need the same ports.
    //
    if (CellService::GetServiceInstance()->IsIkeextRunning() && (voicePreference != RIL_PSMPREF_WIFIONLY))
    {
        configurationCount = 1;
        configurations.reset(new RILPSMEDIACONFIGURATION[1]);
        configurations[0].dwMediaPreference = RIL_PSMPREF_CELLONLY;
        configurations[0].dwServiceType = PS_MEDIA_SERVICE_TYPE_ALL;
        voicePreference = RIL_PSMPREF_CELLONLY;
        EventWriteCanContainer_WifiCallingSetToCellOnlyDueToIkeService(m_canIndex);
    }

    //
    // The third argument is a number of bytes, so only the beginning is compared.
    //
    bool changed = true;
    if (configurationCount == m_psMediaConfigurationCount)
    {
        changed = (memcmp(m_psMediaConfiguration.get(), configurations.get(), configurationCount) != 0);
    }

    ULONG previousVoicePreference = RIL_PSMPREF_UNKNOWN;
    for (ULONG i = 0; i < m_psMediaConfigurationCount; ++i)
    {
        if ((m_psMediaConfiguration[i].dwServiceType & PS_MEDIA_SERVICE_TYPE_VOICE) != 0)
        {
            previousVoicePreference = m_psMediaConfiguration[i].dwMediaPreference;
            break;
        }
    }

    if (changed)
    {
        hr = m_can->SetPSMediaPreferences(this, configurations.get(), configurationCount, 0);
        EventWriteCanContainer_SetWifiCallingPreferences(hr, voicePreference);
    }

    ULONG keepOnRadio = 0;
    CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(
        States().m_imsi->m_Data.wszImsi[0], L"KeepOnRadioInWifiOnlyMode", &keepOnRadio);

    MODEMPOWERSTATE powerState = m_modemContainer->m_powerState;
    if (voicePreference != previousVoicePreference)
    {
        if ((voicePreference == RIL_PSMPREF_WIFIONLY) && (keepOnRadio == 0))
        {
            if ((powerState == MODEM_POWER_GOING_ON) || (powerState == MODEM_POWER_ON))
            {
                EventWriteCanContainer_ChangingModemPowerBecauseOfWifiCalling(m_canIndex, MODEM_POWER_OFF);
                m_modemContainer->Dispatch_SetPowerState(
                    MODEM_POWER_OFF, PowerStateChangeReason_WifiCall, true, SlotAffinityForInternetData_Automatic);
            }
        }
        else if ((previousVoicePreference == RIL_PSMPREF_WIFIONLY) && (keepOnRadio == 0))
        {
            if ((powerState == MODEM_POWER_OFF) || (powerState == MODEM_POWER_GOING_OFF))
            {
                EventWriteCanContainer_ChangingModemPowerBecauseOfWifiCalling(m_canIndex, MODEM_POWER_ON);
                m_modemContainer->Dispatch_SetPowerState(
                    MODEM_POWER_ON, PowerStateChangeReason_WifiCall, true, SlotAffinityForInternetData_Automatic);
            }
        }
    }
    return hr;
}

HRESULT CCanContainer::OnSetPSMediaPreferencesCompletion(
    HRESULT result, RILPSMEDIACONFIGURATIONSET *configuration, LONG64 context)
{
    return OnPSMediaPreferencesCompletion(result, configuration, context, true);
}

HRESULT CCanContainer::OnGetPSMediaPreferencesCompletion(
    HRESULT result, RILPSMEDIACONFIGURATIONSET *configuration, LONG64 context)
{
    return OnPSMediaPreferencesCompletion(result, configuration, context, false);
}

HRESULT CCanContainer::OnPSMediaPreferencesCompletion(
    HRESULT result, RILPSMEDIACONFIGURATIONSET *configuration, LONG64 context, bool afterSet)
{
    UNREFERENCED_PARAMETER(context);

    if (FAILED(result))
    {
        return S_OK;
    }

    if ((configuration != nullptr) && (configuration->dwNumMediaConfiguration != 0))
    {
        m_psMediaConfigurationCount = configuration->dwNumMediaConfiguration;
        m_psMediaConfiguration.reset(new RILPSMEDIACONFIGURATION[m_psMediaConfigurationCount]);

        size_t size = sizeof(RILPSMEDIACONFIGURATION) * m_psMediaConfigurationCount;
        if (size != 0)
        {
            memcpy_s(m_psMediaConfiguration.get(), size, configuration->stMediaConfiguration, size);
        }

        if (m_psMediaConfigurationUnknown)
        {
            m_psMediaConfigurationUnknown = false;

            //
            // Nobody has set preferences yet: those of the radio are used
            // everywhere.
            //
            CWnfPublisher<WNF_CELL_PS_MEDIA_PREFERENCES_TYPE> *psMediaPreferences =
                States().m_psMediaPreferences.get();
            WNF_CELL_PS_MEDIA_PREFERENCES_TYPE preferences = psMediaPreferences->m_Data;
            if (preferences.cPreferences == 0)
            {
                if (m_psMediaConfigurationCount > ARRAYSIZE(preferences.Preferences))
                {
                    CELL_ASSERT(FALSE);
                    return E_FAIL;
                }

                preferences.dwSetter = PS_MEDIA_SETTER_MODEM;
                preferences.cPreferences = m_psMediaConfigurationCount;
                for (ULONG i = 0; i < m_psMediaConfigurationCount; ++i)
                {
                    preferences.Preferences[i].dwRegistrations = WNF_CELL_PS_MEDIA_ALL;
                    preferences.Preferences[i].Configuration = configuration->stMediaConfiguration[i];
                }
                HRESULT hr = psMediaPreferences->Publish(preferences);
                CELL_ASSERT(SUCCEEDED(hr));
            }
            ApplyPSMediaPreferences();
        }
    }
    else
    {
        m_psMediaConfigurationCount = 0;
        m_psMediaConfiguration.reset();
    }

    if (afterSet)
    {
        return S_OK;
    }

    for (ULONG i = 0; i < m_psMediaConfigurationCount; ++i)
    {
        if ((configuration->stMediaConfiguration[i].dwServiceType & PS_MEDIA_SERVICE_TYPE_VOICE) != 0)
        {
            GUID canId;
            m_can->GetId(&canId);
            m_modemContainer->UpdateIWLANPreferences(
                canId, configuration->stMediaConfiguration[i].dwMediaPreference);
            break;
        }
    }

    CELL_ASSERT(configuration != nullptr);

    //
    // With the modem on, calls over Wi-Fi only cannot be what the user wants.
    //
    bool setPreferences = false;
    for (ULONG i = 0; i < configuration->dwNumMediaConfiguration; ++i)
    {
        RILPSMEDIACONFIGURATION& mediaConfiguration = configuration->stMediaConfiguration[i];
        if (((mediaConfiguration.dwServiceType & PS_MEDIA_SERVICE_TYPE_VOICE) != 0) &&
            (mediaConfiguration.dwMediaPreference == RIL_PSMPREF_WIFIONLY) &&
            (m_modemContainer->m_powerState == MODEM_POWER_ON))
        {
            //
            // Bits of the preferences the user can choose, numbered like
            // RILPSMEDIAPREFERENCE from 1.
            //
            ULONG selectablePreferences = 0;
            CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(
                States().m_imsi->m_Data.wszImsi[0], L"ShowWiFiCallingPreferences", &selectablePreferences);
            if ((selectablePreferences & 0x2) != 0)
            {
                mediaConfiguration.dwMediaPreference = RIL_PSMPREF_WIFIPREFERRED;
            }
            else if ((selectablePreferences & 0x4) != 0)
            {
                mediaConfiguration.dwMediaPreference = RIL_PSMPREF_CELLPREFERRED;
            }
            else
            {
                mediaConfiguration.dwMediaPreference = RIL_PSMPREF_CELLONLY;
            }
            setPreferences = true;
            EventWriteCanContainer_AvoidStayInWifiOnlyMode_APMOFF(
                m_canIndex, mediaConfiguration.dwServiceType, mediaConfiguration.dwMediaPreference);
        }
    }
    if (setPreferences)
    {
        m_can->SetPSMediaPreferences(
            this, configuration->stMediaConfiguration, configuration->dwNumMediaConfiguration, 0);
    }
    return S_OK;
}
