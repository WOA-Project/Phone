/*++

Module Name:

    CanContainerLines.cpp

Abstract:

    What an executor learns from the card: locks, IMSI, numbers and names.

--*/

#include "pch.h"
#include "CanContainer.h"
#include "CellularModemContainer.h"
#include "Telemetry.h"

#define FATAL_FILE "onecoreuap\\net\\wwan\\service\\cellmanager\\lib\\ccancontainer.cpp"

//
// EF CSP of the card is a list of service groups, each with a byte of flags. In
// the group 0xC0 the highest bit allows the user to choose a network.
//
#define CSP_SIZE 22
#define CSP_VALUE_ADDED_SERVICES_OFFSET 18
#define CSP_VALUE_ADDED_SERVICES 0xC0
#define CSP_PLMN_MODE 0x80

static bool IsRuimLine(RILUICCAPPTYPE appType)
{
    return (appType == RIL_UICCAPPTYPE_MF_RUIM) || (appType == RIL_UICCAPPTYPE_CSIM);
}

static bool IsSimLine(RILUICCAPPTYPE appType)
{
    return (appType == RIL_UICCAPPTYPE_MF_SIM) || (appType == RIL_UICCAPPTYPE_USIM);
}

PCWSTR CCanContainer::GetPublishedImsi() const
{
    CWnfPublisher<WNF_CELL_IMSI_TYPE> *imsi = States().m_imsi.get();

    return imsi->m_fPublished ? imsi->m_Data.wszImsi[0] : nullptr;
}

void CCanContainer::PublishPersoStatus(DWORD state, DWORD persoFeature)
{
    WNF_CELL_PERSO_STATUS_TYPE persoStatus;

    persoStatus.dwState = state;
    persoStatus.dwPersoFeature = persoFeature;
    States().m_persoStatus->Publish(persoStatus);
}

//
// The next lock the modem knows, 0 after the last one. It starts with 0.
//
DWORD CCanContainer::NextSupportedPersoFeature(DWORD persoFeature) const
{
    DWORD next = (persoFeature == RIL_PERSOFEATURE_NONE) ? RIL_PERSOFEATURE_3GPP_NET : (persoFeature * 2);

    if (((next & RIL_PERSOFEATURE_ALL) == 0) || ((next & ~(DWORD)RIL_PERSOFEATURE_ALL) != 0))
    {
        return RIL_PERSOFEATURE_NONE;
    }
    for (; next <= RIL_PERSOFEATURE_3GPP2_UIM; next *= 2)
    {
        if ((next & m_modemContainer->m_supportedPersoFeatures) != 0)
        {
            return next;
        }
    }
    return RIL_PERSOFEATURE_NONE;
}

HRESULT CCanContainer::OnUICCPersoCheckStatusChange(RILUICCAPPPERSOCHECKSTATUS *status, IUICCApp *app)
{
    if (((status->dwParams & RIL_PARAM_UAPCS_PERSOCHECKSTATE) == 0) ||
        (status->dwPersoCheckState == RIL_PERSOCHECKSTATE_NOTREADY))
    {
        return S_OK;
    }

    if (status->dwPersoCheckState == RIL_PERSOCHECKSTATE_PASS)
    {
        //
        // The card may be used, but the locks can still be there. The user is
        // told about the first one that is.
        //
        std::unique_ptr<PersoCheckContext> context(new PersoCheckContext);
        context->checkState = (RILUICCAPPPERSOCHECKSTATUSSTATE)0;
        EventWriteCellularModemContainer_OnUICCPersoCheckStatusChange_Pass(context->persoFeature);

        context->persoFeature = NextSupportedPersoFeature(RIL_PERSOFEATURE_NONE);
        if (context->persoFeature != RIL_PERSOFEATURE_NONE)
        {
            context->checkState = status->dwPersoCheckState;
            if (SUCCEEDED(m_modem->GetPersoDeactivationState(
                    this, (RILPERSOFEATURE)context->persoFeature, (LONG64)context.get())))
            {
                context.release();
            }
        }
        else
        {
            EventWriteCellularModemContainer_OnGetPersoDeactivationStateCompletion_EndChecks();
            PublishPersoStatus(WNF_CELL_PERSO_STATE_NONE, RIL_PERSOFEATURE_NONE);
        }
    }
    else if (status->dwPersoCheckState == RIL_PERSOCHECKSTATE_FAIL)
    {
        CELL_ASSERT((status->dwParams & RIL_PARAM_UAPCS_PERSOFEATURE) != 0);
        EventWriteCellularModemContainer_OnUICCPersoCheckStatusChange_Fail(status->dwPersoFeature);
        PublishPersoStatus(WNF_CELL_PERSO_STATE_LOCKED, status->dwPersoFeature);

        ULONG slotIndex = 0;
        app->GetSlotIndex(&slotIndex);
        m_modemContainer->EmbeddedDispatch_ShowPhoneUI(slotIndex);
    }
    else
    {
        __FatalError(FATAL_FILE, 1236, "unexpected", GetLastError());
    }

    if (!m_lines.empty())
    {
        ULONG slotIndex = 0;
        app->GetSlotIndex(&slotIndex);

        m_registrationLine = m_lines.back();
        CELL_ASSERT(m_registrationLine != nullptr);

        m_registrationLine->RegisterForSubscriberNumbersChange(this, slotIndex);
        m_registrationLine->RegisterForVoicemailNumberChange(this, (LONG64)States().m_voicemailNumber.get());
        m_registrationLine->RegisterForPRLIDChange(this, (LONG64)States().m_homePrlId.get());

        //
        // The IMSI of the next line is asked for when that of this one is there.
        //
        ATL::CComQIPtr<ILineInternal> line(app);
        CELL_ASSERT(line == m_firstLine);
        line->RegisterForIMSIChange(this, 0);
    }
    return S_OK;
}

HRESULT CCanContainer::OnGetPersoDeactivationStateCompletion(
    HRESULT result, RILPERSODEACTIVATIONSTATE *state, LONG64 context)
{
    std::unique_ptr<PersoCheckContext> checkContext((PersoCheckContext *)context);

    if (SUCCEEDED(result) && ((state->dwParams & RIL_PARAM_PDS_STATE) != 0))
    {
        if (state->dwDePersoState != RIL_DEPERSOSTATE_READY)
        {
            EventWriteCellularModemContainer_OnGetPersoDeactivationStateCompletion_NotReady(
                checkContext->persoFeature, state->dwDePersoState);
            PublishPersoStatus(
                (checkContext->checkState == RIL_PERSOCHECKSTATE_FAIL) ? WNF_CELL_PERSO_STATE_LOCKED :
                                                                         WNF_CELL_PERSO_STATE_ACTIVE,
                checkContext->persoFeature);
            return S_OK;
        }

        DWORD persoFeature = NextSupportedPersoFeature(checkContext->persoFeature);
        if (persoFeature != RIL_PERSOFEATURE_NONE)
        {
            EventWriteCellularModemContainer_OnGetPersoDeactivationStateCompletion_Ready(checkContext->persoFeature);
            checkContext->persoFeature = persoFeature;
            EventWriteCellularModemContainer_GetPersoDeactivationState(persoFeature);
            if (SUCCEEDED(m_modem->GetPersoDeactivationState(
                    this, (RILPERSOFEATURE)persoFeature, (LONG64)checkContext.get())))
            {
                checkContext.release();
            }
        }
        else
        {
            EventWriteCellularModemContainer_OnGetPersoDeactivationStateCompletion_EndChecks();
            PublishPersoStatus(WNF_CELL_PERSO_STATE_NONE, RIL_PERSOFEATURE_NONE);
        }
    }
    else if ((result != RIL_E_RADIONOTPRESENT) && (result != RIL_E_RADIOOFF))
    {
        EventWriteCellularModemContainer_OnGetPersoDeactivationStateCompletion_Failure(
            checkContext->persoFeature, result);
        if (result != RIL_E_TIMEDOUT)
        {
            __FatalError(FATAL_FILE, 1321, "Perso State must be defined!", GetLastError());
        }
    }
    return S_OK;
}

HRESULT CCanContainer::OnUICCPinLockStateChange(RILUICCLOCKSTATE *lockState, IUICCApp *app)
{
    const DWORD pinParams = RIL_PARAM_UICCLOCKSTATE_UICCLOCK | RIL_PARAM_UICCLOCKSTATE_LOCKSTATE;
    const DWORD enabledAndVerified = RIL_UICCLOCKSTATE_ENABLED | RIL_UICCLOCKSTATE_VERIFIED;

    ULONG slotIndex = 0;
    WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE pinDetails = {};
    WNF_CELL_UICC_STATUS_TYPE uiccStatus = WNF_CELL_UICC_STATUS_UNKNOWN;

    app->GetSlotIndex(&slotIndex);

    if ((lockState->dwParams & pinParams) == pinParams)
    {
        if ((lockState->dwLockState & RIL_UICCLOCKSTATE_BLOCKED) != 0)
        {
            uiccStatus = WNF_CELL_UICC_STATUS_PUK_REQUIRED;
            if (((lockState->dwParams & RIL_PARAM_UICCLOCKSTATE_UNBLOCKATTEMPTSLEFT) != 0) &&
                (lockState->dwUnblockAttemptsLeft == 0))
            {
                uiccStatus = WNF_CELL_UICC_STATUS_PUK_BLOCKED;
            }
            m_modemContainer->EmbeddedDispatch_ShowPhoneUI(slotIndex);
        }
        else if ((lockState->dwLockState & enabledAndVerified) == enabledAndVerified)
        {
            uiccStatus = WNF_CELL_UICC_STATUS_PIN_VERIFIED;
        }
        else if ((lockState->dwLockState & enabledAndVerified) == RIL_UICCLOCKSTATE_ENABLED)
        {
            //
            // The user need not enter a PIN that is still known.
            //
            if (FAILED(m_modemContainer->EmbeddedDispatch_VerifyPinIfCached(app)))
            {
                m_modemContainer->EmbeddedDispatch_ShowPhoneUI(slotIndex);
            }
            uiccStatus = WNF_CELL_UICC_STATUS_PIN_REQUIRED;
        }
        else if ((lockState->dwLockState == RIL_UICCLOCKSTATE_NONE) ||
                 ((lockState->dwLockState & RIL_UICCLOCKSTATE_ENABLED) == 0))
        {
            uiccStatus = WNF_CELL_UICC_STATUS_NO_PIN;
        }
        else
        {
            __FatalError(FATAL_FILE, 1389, "PinLockState", GetLastError());
        }

        pinDetails.KeyRef = lockState->rilUiccLock.dwKeyRef;
        if ((lockState->dwParams & RIL_PARAM_UICCLOCKSTATE_VERIFYATTEMPTSLEFT) != 0)
        {
            pinDetails.VerifyAttemptsLeft = lockState->dwVerifyAttemptsLeft;
        }
        if ((lockState->dwParams & RIL_PARAM_UICCLOCKSTATE_UNBLOCKATTEMPTSLEFT) != 0)
        {
            pinDetails.UnblockAttemptsLeft = lockState->dwUnblockAttemptsLeft;
        }
    }

    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "RILPinLockStateChange",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingUInt32(slotIndex, "slotIndex"),
        TraceLoggingHexUInt32(uiccStatus, "uiccStatus"));

    EventWriteCellularModemContainer_UICCSlotLockStateChange(slotIndex, uiccStatus);
    m_slotWnfStates[slotIndex].m_uiccStatus->Publish(uiccStatus);
    m_slotWnfStates[slotIndex].m_uiccPinStateDetails->Publish(pinDetails);
    return S_OK;
}

HRESULT CCanContainer::OnUICCAppDataChange(ULONG dataChange, IUICCApp *app)
{
    WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 preferences = States().m_registrationPreferences->m_Data;
    ULONG uiccAppHandle;
    bool plmnUnset;

    if (dataChange == RIL_UICCAPP_DATACHANGE_EF_CSP_PLMN_UNSET)
    {
        plmnUnset = true;
        preferences.dwFlags |= WNF_CELL_REGISTRATION_PREFERENCES_PLMN_UNSET;
    }
    else if (dataChange == RIL_UICCAPP_DATACHANGE_EF_CSP_PLMN_SET)
    {
        plmnUnset = false;
        preferences.dwFlags &= ~WNF_CELL_REGISTRATION_PREFERENCES_PLMN_UNSET;
    }
    else
    {
        CELL_ASSERT(FALSE);
        app->GetUiccAppHandle(&uiccAppHandle);
        EventWriteCellularModemContainer_OnUICCAppDataChange(uiccAppHandle, dataChange);
        return E_INVALIDARG;
    }

    preferences.cbSize = sizeof(preferences);

    //
    // The operator does not let the user choose a network any more.
    //
    if (plmnUnset && (preferences.Preferences.dwMode == RIL_OPSELMODE_MANUAL))
    {
        preferences.Preferences.dwMode = RIL_OPSELMODE_AUTOMATIC;
        m_can->SetSystemSelectionPreferences(
            this, &preferences.Preferences, RIL_SSSPFLAG_APPLYIMMEDIATELY, CommandSetSystemSelectionPreferences);
    }

    HRESULT hr = States().m_registrationPreferences->Publish(preferences);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_SaveRegPrefs_WNFPublish_Failed(m_canIndex, hr);
        CELL_ASSERT(FALSE);
    }
    else
    {
        app->GetUiccAppHandle(&uiccAppHandle);
        EventWriteCellularModemContainer_OnDataChangePublish(
            m_canIndex, uiccAppHandle, preferences.dwFlags & WNF_CELL_REGISTRATION_PREFERENCES_PLMN_UNSET);
    }
    return S_OK;
}

HRESULT CCanContainer::OnReadRecordCompletion(HRESULT result, BYTE *record, ULONG recordSize, LONG64 context)
{
    IUICCApp *app = (IUICCApp *)context;

    if (SUCCEEDED(result) &&
        (record != nullptr) &&
        (recordSize >= CSP_SIZE) &&
        (record[CSP_VALUE_ADDED_SERVICES_OFFSET] == CSP_VALUE_ADDED_SERVICES))
    {
        ULONG dataChange = ((record[CSP_VALUE_ADDED_SERVICES_OFFSET + 1] & CSP_PLMN_MODE) != 0) ?
                               RIL_UICCAPP_DATACHANGE_EF_CSP_PLMN_SET :
                               RIL_UICCAPP_DATACHANGE_EF_CSP_PLMN_UNSET;

        EventWriteCellularModemContainer_OnReadRecordCompletion((ULONG)context, dataChange);
        OnUICCAppDataChange(dataChange, app);
        app->Release();
        return S_OK;
    }

    EventWriteCellularModemContainer_OnReadRecordCompletionFailure((ULONG)context, result, recordSize, record);
    return E_UNEXPECTED;
}

HRESULT CCanContainer::OnSubscriberNumbersChange(
    HRESULT result, RILUICCSUBSCRIBERNUMBERS *numbers, IUICCApp *app, LONG64 context)
{
    if ((m_registrationLine == nullptr) || (app == nullptr))
    {
        return E_FAIL;
    }

    BYTE lineUiccId[10] = {};
    ULONG lineUiccIdLength = sizeof(lineUiccId);
    m_registrationLine->GetUiccId(lineUiccId, &lineUiccIdLength);

    BYTE appUiccId[10] = {};
    ULONG appUiccIdLength = sizeof(appUiccId);
    app->GetUiccId(appUiccId, &appUiccIdLength);

    if (memcmp(lineUiccId, appUiccId, sizeof(lineUiccId)) != 0)
    {
        return E_FAIL;
    }

    WNF_CELL_PHONE_NUMBER_TYPE phoneNumber = {};
    if (SUCCEEDED(result) && (numbers->dwNumSubscribers != 0))
    {
        EventWriteCanContainer_SubscriberNumberChanged(m_canIndex, numbers->dwNumSubscribers);

        const RILSUBSCRIBERINFO subscriber = numbers->rsiInfo[0];
        if ((subscriber.dwParams & RIL_PARAM_SI_ADDRESS) != 0)
        {
            const RILADDRESS address = subscriber.raAddress;
            if (((address.dwParams & RIL_PARAM_A_ADDRESS) != 0) && (address.wszAddress[0] != L'\0'))
            {
                if (((address.dwParams & RIL_PARAM_A_TYPE) != 0) &&
                    (address.dwType == RIL_ADDRTYPE_INTERNATIONAL) &&
                    (address.wszAddress[0] != L'+'))
                {
                    wcsncpy_s(phoneNumber.wszNumber, ARRAYSIZE(phoneNumber.wszNumber), L"+", 1);
                    wcsncat_s(
                        phoneNumber.wszNumber,
                        ARRAYSIZE(phoneNumber.wszNumber) - 1,
                        address.wszAddress,
                        ARRAYSIZE(address.wszAddress));
                }
                else
                {
                    wcsncpy_s(
                        phoneNumber.wszNumber,
                        ARRAYSIZE(phoneNumber.wszNumber),
                        address.wszAddress,
                        ARRAYSIZE(address.wszAddress));
                }

                //
                // The number is part of the name of the card.
                //
                CWnfPublisher<WNF_CELL_UICC_STATUS_DETAILS_TYPE> *uiccStatusDetails =
                    m_slotWnfStates[(ULONG)context].m_uiccStatusDetails.get();
                if (uiccStatusDetails->m_fPublished &&
                    (wcslen(uiccStatusDetails->m_Data.BaseFriendlyName) != 0))
                {
                    UpdateFriendlyName(uiccStatusDetails->m_Data.BaseFriendlyName, phoneNumber.wszNumber);
                }
            }
        }
    }

    States().m_phoneNumber->Publish(phoneNumber);
    return S_OK;
}

HRESULT CCanContainer::OnVoicemailNumberChange(HRESULT result, RILADDRESS *number, IUICCApp *app, LONG64 context)
{
    UNREFERENCED_PARAMETER(app);
    UNREFERENCED_PARAMETER(context);

    //
    // Without a number the state is emptied.
    //
    WNF_CELL_PHONE_NUMBER_TYPE voicemailNumber = {};
    if (SUCCEEDED(result) && (number != nullptr) && ((number->dwParams & RIL_PARAM_A_ADDRESS) != 0))
    {
        wcsncpy_s(
            voicemailNumber.wszNumber,
            ARRAYSIZE(voicemailNumber.wszNumber),
            number->wszAddress,
            ARRAYSIZE(voicemailNumber.wszNumber));
    }
    States().m_voicemailNumber->Publish(voicemailNumber);
    return S_OK;
}

HRESULT CCanContainer::OnIMSIChange(RILIMSI *imsi, IUICCApp *app, LONG64 context)
{
    m_pendingPSMediaPreferences.Invalidate();
    UNREFERENCED_PARAMETER(context);

    WNF_CELL_HOME_OPERATOR_INFO_TYPE& homeOperator = States().m_homeOperator->m_Data;
    WNF_CELL_IMSI_TYPE& publishedImsi = States().m_imsi->m_Data;

    RILUICCAPPTYPE appType = RIL_UICCAPPTYPE_UNKNOWN;
    app->GetType(&appType);

    //
    // The first line starts anew.
    //
    if ((m_lines.size() == 1) || IsSimLine(appType))
    {
        ZeroMemory(&publishedImsi, sizeof(publishedImsi));
        ZeroMemory(&homeOperator, sizeof(homeOperator));
        for (ULONG i = 0; i < ARRAYSIZE(homeOperator.Operators); ++i)
        {
            homeOperator.Operators[i].cbSize = sizeof(homeOperator.Operators[i]);
            homeOperator.Operators[i].dwParams |= RIL_PARAM_NETWORKCODE_EXECUTOR;
            homeOperator.Operators[i].dwExecutor = m_canIndex;
        }
    }

    ++publishedImsi.cImsi;
    if (IsRuimLine(appType) && (m_lines.size() == 2))
    {
        publishedImsi.cImsi = 2;
    }
    CELL_ASSERT(publishedImsi.cImsi <= ARRAYSIZE(publishedImsi.wszImsi));

    if ((imsi->dwParams & RIL_PARAM_IMSI_IMSI) != 0)
    {
        wcsncpy_s(
            publishedImsi.wszImsi[publishedImsi.cImsi - 1],
            ARRAYSIZE(publishedImsi.wszImsi[0]),
            imsi->wszImsi,
            ARRAYSIZE(imsi->wszImsi));
    }

    homeOperator.cOperators = publishedImsi.cImsi;
    if ((imsi->dwParams & RIL_PARAM_IMSI_MCC) != 0)
    {
        homeOperator.Operators[homeOperator.cOperators - 1].dwParams |= RIL_PARAM_NETWORKCODE_MCC;
        homeOperator.Operators[homeOperator.cOperators - 1].dwMCC = imsi->dwMcc;
    }
    if ((imsi->dwParams & RIL_PARAM_IMSI_MNC) != 0)
    {
        homeOperator.Operators[homeOperator.cOperators - 1].dwParams |= RIL_PARAM_NETWORKCODE_MNC;
        homeOperator.Operators[homeOperator.cOperators - 1].dwMNC = imsi->dwMnc;
    }

    //
    // Nothing is published before the IMSI of the last line is there.
    //
    if (publishedImsi.cImsi < m_lines.size())
    {
        CComPtr<ILine> nextLine(m_lines[publishedImsi.cImsi]);
        nextLine->RegisterForIMSIChange(this, 0);
        return S_OK;
    }

    if (IsRuimLine(appType))
    {
        //
        // The home operator is published with the answer.
        //
        ATL::CComQIPtr<ILine> line(app);
        CELL_ASSERT(line != nullptr);
        line->GetSIDNID(this, 0);
    }
    else
    {
        States().m_homeOperator->Publish();
    }

    EventWriteCellularModemContainer_IMSIChange();
    States().m_imsi->Publish();

    ULONG slotIndex = 0;
    app->GetSlotIndex(&slotIndex);
    ATL::CComQIPtr<ILineInternal> line(app);
    CELL_ASSERT(line != nullptr);
    line->GetServiceProviderName(this, slotIndex);

    ReloadMVSetting(false);
    return S_OK;
}

HRESULT CCanContainer::OnIMSIInvalid(IUICCApp *app, LONG64 context)
{
    m_pendingPSMediaPreferences.Invalidate();
    UNREFERENCED_PARAMETER(context);

    CELL_ASSERT(app != nullptr);

    WNF_CELL_IMSI_TYPE& publishedImsi = States().m_imsi->m_Data;
    WNF_CELL_HOME_OPERATOR_INFO_TYPE& homeOperator = States().m_homeOperator->m_Data;

    RILUICCAPPTYPE appType = RIL_UICCAPPTYPE_UNKNOWN;
    app->GetType(&appType);

    if ((m_lines.size() == 1) || IsSimLine(appType))
    {
        ZeroMemory(&publishedImsi, sizeof(publishedImsi));
        ZeroMemory(&homeOperator, sizeof(homeOperator));
        for (ULONG i = 0; i < ARRAYSIZE(homeOperator.Operators); ++i)
        {
            homeOperator.Operators[i].cbSize = sizeof(homeOperator.Operators[i]);
        }
    }

    ++publishedImsi.cImsi;
    if (IsRuimLine(appType) && (m_lines.size() == 2))
    {
        publishedImsi.cImsi = 2;
    }
    CELL_ASSERT(publishedImsi.cImsi <= ARRAYSIZE(publishedImsi.wszImsi));
    homeOperator.cOperators = publishedImsi.cImsi;

    if (publishedImsi.cImsi < m_lines.size())
    {
        CComPtr<ILine> nextLine(m_lines[publishedImsi.cImsi]);
        nextLine->RegisterForIMSIChange(this, 0);
        return S_OK;
    }

    ATL::CComQIPtr<ILine> line(app);
    if (line != nullptr)
    {
        RILUICCAPPTYPE lineType = RIL_UICCAPPTYPE_UNKNOWN;
        if (SUCCEEDED(app->GetType(&lineType)) && IsRuimLine(lineType))
        {
            line->GetSIDNID(this, (LONG64)States().m_homeOperator.get());
            return S_OK;
        }
    }
    else
    {
        CELL_ASSERT(FALSE);
    }
    States().m_homeOperator->Publish();
    return S_OK;
}

HRESULT CCanContainer::OnPRLIDChange(HRESULT result, ULONG prlId, LONG64 context)
{
    UNREFERENCED_PARAMETER(context);

    if (FAILED(result))
    {
        prlId = (ULONG)-1;
    }
    States().m_homePrlId->Publish(prlId);
    return S_OK;
}

HRESULT CCanContainer::OnGetSIDNIDCompletion(HRESULT result, RILSIDNID *sidNid, LONG64 context)
{
    UNREFERENCED_PARAMETER(context);

    CWnfPublisher<WNF_CELL_HOME_OPERATOR_INFO_TYPE> *homeOperator = States().m_homeOperator.get();
    ULONG index = (homeOperator->m_Data.cOperators != 0) ? (homeOperator->m_Data.cOperators - 1) : 0;
    RILNETWORKCODE& networkCode = homeOperator->m_Data.Operators[index];

    if (SUCCEEDED(result))
    {
        if ((sidNid->dwParams & 1) != 0)
        {
            networkCode.dwParams |= RIL_PARAM_NETWORKCODE_SID;
            networkCode.dwSID = sidNid->dwSID;
        }
        if ((sidNid->dwParams & 2) != 0)
        {
            networkCode.dwParams |= RIL_PARAM_NETWORKCODE_NID;
            networkCode.dwNID = sidNid->dwNID;
        }
    }
    homeOperator->Publish();
    return S_OK;
}

HRESULT CCanContainer::OnGetServiceProviderNameCompletion(
    HRESULT result, PWSTR name, ULONG nameLength, LONG64 context)
{
    ULONG slotIndex = (ULONG)context;
    ULONG lineSlotIndex;

    if (m_registrationLine == nullptr)
    {
        return S_OK;
    }

    m_registrationLine->GetSlotIndex(&lineSlotIndex);
    if (lineSlotIndex != slotIndex)
    {
        return S_OK;
    }

    HRESULT hr = S_OK;
    PCWSTR imsi = States().m_imsi->m_Data.wszImsi[0];

    //
    // The name in the settings of the operator comes before that of the card.
    //
    std::unique_ptr<WCHAR[]> provisionedName = m_settings->GetMultivariantProvisionedSPN(imsi);
    if ((provisionedName != nullptr) || (SUCCEEDED(result) && (nameLength != 0)))
    {
        CWnfPublisher<WNF_CELL_UICC_STATUS_DETAILS_TYPE> *uiccStatusDetails =
            m_slotWnfStates[slotIndex].m_uiccStatusDetails.get();
        PCWSTR phoneNumber = States().m_phoneNumber->m_Data.wszNumber;
        PWSTR providerName = uiccStatusDetails->m_Data.BaseFriendlyName;

        if (provisionedName != nullptr)
        {
            StringCchCopyW(
                providerName, ARRAYSIZE(uiccStatusDetails->m_Data.BaseFriendlyName), provisionedName.get());
        }
        else
        {
            WCHAR nameWithoutLineBreaks[16] = {};
            if (name != nullptr)
            {
                size_t remaining = ARRAYSIZE(nameWithoutLineBreaks);
                PWSTR target = nameWithoutLineBreaks;
                for (PCWSTR source = name; (*source != L'\0') && (remaining > 1); ++source)
                {
                    if ((*source != L'\r') && (*source != L'\n'))
                    {
                        *target++ = *source;
                        --remaining;
                    }
                }
                *target = L'\0';
            }
            StringCchCopyW(
                providerName, ARRAYSIZE(uiccStatusDetails->m_Data.BaseFriendlyName), nameWithoutLineBreaks);
        }
        m_slotWnfStates[slotIndex].m_uiccStatusDetails->Publish();

        ULONG nameWithoutNumber = 0;
        if (CellManager::CSettings::_GetRegistryMVSettingDWORD(
                imsi, L"SimNameWithoutMSISDNEnabled", &nameWithoutNumber) != ERROR_SUCCESS)
        {
            nameWithoutNumber = 0;
        }
        hr = UpdateFriendlyName(providerName, (nameWithoutNumber != 0) ? L"" : phoneNumber);
    }
    return hr;
}

//
// "<operator> <last four digits>", for users with several cards.
//
HRESULT CCanContainer::UpdateFriendlyName(PCWSTR providerName, PCWSTR phoneNumber)
{
    if (m_registrationLine == nullptr)
    {
        return E_FAIL;
    }

    WCHAR friendlyName[17] = {};
    size_t phoneNumberLength = wcslen(phoneNumber);
    size_t digits = (std::min)(phoneNumberLength, (size_t)4);

    StringCchCopyW(friendlyName, ARRAYSIZE(friendlyName) - digits, providerName);
    if (phoneNumberLength != 0)
    {
        StringCchCatW(friendlyName, ARRAYSIZE(friendlyName) - digits, L" ");
        StringCchCatW(friendlyName, ARRAYSIZE(friendlyName), phoneNumber + phoneNumberLength - digits);
    }

    ULONG slotIndex = 255;
    HRESULT hr = m_registrationLine->GetSlotIndex(&slotIndex);
    if (SUCCEEDED(hr))
    {
        bool hasUicc = false;
        BYTE uiccId[10] = {};
        ULONG uiccIdLength = sizeof(uiccId);
        hr = m_modemContainer->EmbeddedDispatch_GetUiccId(slotIndex, uiccId, &uiccIdLength, &hasUicc);
        if (SUCCEEDED(hr) && hasUicc)
        {
            hr = m_modemContainer->Dispatch_SetFriendlyName(uiccId, uiccIdLength, friendlyName, FALSE);
        }
    }
    return hr;
}
