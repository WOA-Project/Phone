/*++

Module Name:

    CellularModemContainerUi.cpp

Abstract:

    What a modem asks and tells the user, and the timers of its executors.

--*/

#include "pch.h"
#include "CellularModemContainer.h"

//
// Dialogs that can be turned off in the registry. If the value does not exist or
// is 0, it is set and the dialog comes the next time.
//
bool CCellularModemContainer::IsArdEnabled(PCWSTR valueName)
{
    DWORD value = 0;

    return (PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, valueName, &value) == ERROR_SUCCESS) &&
           (value != 0);
}

void CCellularModemContainer::SetStateValue(PCWSTR valueName, DWORD value)
{
    HKEY key = nullptr;

    if ((PersistentRegPathCreateKey(
             REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr) != ERROR_SUCCESS) ||
        (RegSetValueExW(key, valueName, 0, REG_DWORD, (const BYTE *)&value, sizeof(value)) != ERROR_SUCCESS))
    {
        CELL_ASSERT(FALSE);
    }
    if (key != nullptr)
    {
        RegCloseKey(key);
    }
}

HRESULT CCellularModemContainer::CreateArd(CellManagerArdType type, PCWSTR text1, PCWSTR text2, ICellManagerArd **ard)
{
    // The phone UI factory is optional on desktop. Every caller accepts a missing dialog.
    if (!ard)
    {
        return E_POINTER;
    }
    if (!m_spUiFactory)
    {
        *ard = nullptr;
        return REGDB_E_CLASSNOTREG;
    }
    *ard = nullptr;
    HRESULT hr = m_spUiFactory->CreateArd(type, text1, text2, Dispatch_GetID(), ard);
    return SUCCEEDED(hr) && !*ard ? E_UNEXPECTED : hr;
}

void CCellularModemContainer::DismissArd(ICellManagerArd*& ard)
{
    if (ard != nullptr)
    {
        ard->Dismiss();
        CloseArd(ard);
    }
}

void CCellularModemContainer::CloseArd(ICellManagerArd*& ard)
{
    if (ard != nullptr)
    {
        ard->Release();
        ard = nullptr;
    }
}

void CCellularModemContainer::CancelMediaPrompt(ICanContainer *owner)
{
    if (auto pending = m_mediaPrompt.Cancel(owner))
    {
        auto ard = m_pPSMediaPreferencesArd;
        m_pPSMediaPreferencesArd = nullptr;
        pending->SavePendingPSMediaPreferences(false);
        DismissArd(ard);
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnUiDismissed(
    CellManagerArdType type, LONG64 context, CellManagerUiDismissInfo *dismissInfo)
{
    // The synchronizer may dispatch only after the callback returns.
    if (!dismissInfo)
    {
        return E_POINTER;
    }
    auto copy = new (std::nothrow) CellManagerUiDismissInfo(*dismissInfo);
    if (!copy)
    {
        return E_OUTOFMEMORY;
    }
    EnqueueEvent(ModemEvent_UiDismissed, (void *)(LONG_PTR)type, (void *)context, copy);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnUiDismissed(
    CellManagerArdType type, LONG64 context, CellManagerUiDismissInfo const *dismissInfo)
{
    //
    // The first button is the one that accepts.
    //
    auto isAccepted = [dismissInfo]()
    {
        return (dismissInfo->dwReason == CELLMANAGER_UI_DISMISS_BUTTON) && (dismissInfo->dwButton == 0);
    };

    switch (type)
    {
    case ARD_TYPE_WORLDMODE_GLOBAL:
    case ARD_TYPE_WORLDMODE_GSM:
    case ARD_TYPE_WORLDMODE_CDMA:
        CloseArd(m_pWorldModeArd);
        break;

    case ARD_TYPE_MANUALREGISTRATIONFAILED:
    case ARD_TYPE_SUGGESTGLOBALMODE:
        CloseArd(m_pSuggestModeChangeArds[(ULONG)context]);
        break;

    case ARD_TYPE_SIMCHANGE:
        Dispatch_DataSimChangedArdCallback();
        break;

    case ARD_TYPE_MANUALNETWORKSELECTION_ON_SOFTSWAP:
    {
        bool accepted = isAccepted();

        CELL_ASSERT(m_vCanContainers.size() == CELL_MAX_CANS);
        if (accepted)
        {
            //
            // Back to automatic network selection.
            //
            for (auto& canContainer : m_vCanContainers)
            {
                canContainer->SaveRegistrationPreferences(nullptr, RIL_SSSPFLAG_APPLYIMMEDIATELY, true, false);
            }
        }
        CloseArd(m_pManualNetworkSelectionArd);
        break;
    }

    case ARD_TYPE_DATASIMCHANGEWITHPREFERENCE:
        CloseArd(m_pDataSimChangedWithPreferenceArd);
        break;

    case ARD_TYPE_DATAROAMSETTING_WARNING:
        EmbeddedDispatch_SetDataRoamingState((ULONG)context, isAccepted() ? RoamingAllowed : NoRoaming);
        CloseArd(m_pDataRoamingAllowArd);
        break;

    case ARD_TYPE_PSMEDIAPREFERENCES:
        // The old shell activation supplies zero and cannot identify the batch.
        // Only a callback echoing the current Show context can answer it.
        if (auto pending = m_mediaPrompt.Take(context))
        {
            auto ard = m_pPSMediaPreferencesArd;
            m_pPSMediaPreferencesArd = nullptr;
            pending->SavePendingPSMediaPreferences(isAccepted());
            CloseArd(ard);
        }
        break;

    case ARD_TYPE_WIFICALLING_EMERGENCYCALL_WARNING:
        Dispatch_WifiCallingEmergencyCallWarningArdCallback(dismissInfo);
        break;

    default:
        break;
    }
}

//
// The networks the modem can use now have changed. Only modems with one executor
// that switches between both worlds have the dialog.
//
void CCellularModemContainer::EmbeddedDispatch_ShowWorldModeARD(ULONG systemTypes)
{
    CWnfPublisher<RILRADIOCONFIGURATIONRADIOTYPE> *radioType = m_modemWnfStates.m_radioType.get();
    CellManagerArdType type = ARD_TYPE_UNKNOWN;

    if (!radioType->m_fPublished)
    {
        CELL_ASSERT(FALSE);
        EventWriteCellularModemContainer_RadioTypeWnfNotPublished();
        return;
    }

    if ((m_vCanContainers.size() != 1) || (radioType->m_Data != RIL_RADIOTYPE_MULTIMODE))
    {
        return;
    }

    if (!IsArdEnabled(L"ShowWorldModeARDs"))
    {
        if (PersistentRegPathSetDWORD(REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, L"ShowWorldModeARDs", 1) != ERROR_SUCCESS)
        {
            CELL_ASSERT(FALSE);
        }
        return;
    }

    if (((systemTypes & RIL_SYSTEMTYPE_3GPP) != 0) && ((systemTypes & RIL_SYSTEMTYPE_CDMA) != 0))
    {
        type = ARD_TYPE_WORLDMODE_GLOBAL;
    }
    else if ((systemTypes & RIL_SYSTEMTYPE_3GPP) != 0)
    {
        type = ARD_TYPE_WORLDMODE_GSM;
    }
    else if ((systemTypes & RIL_SYSTEMTYPE_CDMA) != 0)
    {
        type = ARD_TYPE_WORLDMODE_CDMA;
    }
    else
    {
        CELL_ASSERT(FALSE);
    }

    DismissArd(m_pWorldModeArd);
    if (FAILED(CreateArd(type, nullptr, nullptr, &m_pWorldModeArd)))
    {
        EventWriteCellManagerArd_WorldModeArd_LaunchFailed(systemTypes, type);
        return;
    }
    if (FAILED(m_pWorldModeArd->Show(this, 0)))
    {
        EventWriteCellManagerArd_WorldModeArd_LaunchFailed(systemTypes, type);
        CloseArd(m_pWorldModeArd);
        return;
    }
    EventWriteCellManagerArd_WorldModeArd_Launch(systemTypes, type);
}

//
// The phone roams: may it use data? Only worth asking if data is on, comes over
// this executor and roaming is not allowed yet.
//
void CCellularModemContainer::Dispatch_ShowDataRoamingAllowARD(ULONG canIndex)
{
    bool dataEnabled = true;
    CellularDataRoamingSetting setting;

    DismissArd(m_pDataRoamingAllowArd);

    if (SUCCEEDED(EmbeddedDispatch_GetDataEnabledState(&dataEnabled)) && !dataEnabled)
    {
        return;
    }
    if (canIndex != m_dataCanIndex)
    {
        return;
    }
    if (SUCCEEDED(EmbeddedDispatch_GetDataRoamingState(canIndex, &setting)) && (setting == RoamingAllowed))
    {
        return;
    }

    if (SUCCEEDED(CreateArd(ARD_TYPE_DATAROAMSETTING_WARNING, nullptr, nullptr, &m_pDataRoamingAllowArd)) &&
        FAILED(m_pDataRoamingAllowArd->Show(this, canIndex)))
    {
        CloseArd(m_pDataRoamingAllowArd);

        //
        // The event of the other dialog, as in the original.
        //
        EventWriteCellManagerArd_ManualNetworkSelectionOnSoftSwap_LaunchFailed();
    }
}

//
// The executors have swapped their slots, but one of them is still bound to a
// network the user has chosen.
//
void CCellularModemContainer::EmbeddedDispatch_ShowManualNetworkSelectionOnSoftSwapARD()
{
    CELL_ASSERT(m_vCanContainers.size() == CELL_MAX_CANS);

    DismissArd(m_pManualNetworkSelectionArd);
    if (FAILED(CreateArd(
            ARD_TYPE_MANUALNETWORKSELECTION_ON_SOFTSWAP, nullptr, nullptr, &m_pManualNetworkSelectionArd)))
    {
        return;
    }

    if (FAILED(m_pManualNetworkSelectionArd->Show(this, 0)))
    {
        CloseArd(m_pManualNetworkSelectionArd);
        EventWriteCellManagerArd_ManualNetworkSelectionOnSoftSwap_LaunchFailed();
    }
    else
    {
        EventWriteCellManagerArd_ManualNetworkSelectionOnSoftSwap_Launch();
    }
}

void CCellularModemContainer::EmbeddedDispatch_WifiCallingEmergencyCallWarningARD()
{
    DismissArd(m_pWifiCallingWarningArd);
    if (FAILED(CreateArd(
            ARD_TYPE_WIFICALLING_EMERGENCYCALL_WARNING, nullptr, nullptr, &m_pWifiCallingWarningArd)))
    {
        return;
    }

    if (FAILED(m_pWifiCallingWarningArd->Show(this, 0)))
    {
        EventWriteCellManagerArd_WifiCallingEmergencyCallWarningARD_LaunchFailed();
        CloseArd(m_pWifiCallingWarningArd);
    }
    else
    {
        EventWriteCellManagerArd_WifiCallingEmergencyCallWarningARD_Launch();
    }
}

//
// With the second button the warning does not come again.
//
void CCellularModemContainer::Dispatch_WifiCallingEmergencyCallWarningArdCallback(
    CellManagerUiDismissInfo const *dismissInfo)
{
    if ((dismissInfo->dwReason == CELLMANAGER_UI_DISMISS_BUTTON) && (dismissInfo->dwButton == 1))
    {
        SetStateValue(L"ShowWifiCallingEmergencyCallWarningARD", 0);
    }
    CloseArd(m_pWifiCallingWarningArd);
}

//
// Runs on a thread of the pool.
//
void CCellularModemContainer::ModeSuggestionTimeoutCallback(
    _TP_CALLBACK_INSTANCE *instance, void *context, _TP_TIMER *)
{
    TimerContext *timerContext = (TimerContext *)context;

    timerContext->modem->EnqueueEvent(
        ModemEvent_ModeSuggestionTimeout,
        (void *)(ULONG_PTR)timerContext->canIndex,
        instance,
        (void *)(ULONG_PTR)GetCurrentThreadId());
}

void CCellularModemContainer::Dispatch_OnModeSuggestionTimeout(
    ULONG canIndex, _TP_CALLBACK_INSTANCE *instance, ULONG threadId)
{
    //
    // Closing the timer waits for its callbacks. If this is still the thread of
    // the callback, it would wait for itself.
    //
    if (threadId == GetCurrentThreadId())
    {
        DisassociateCurrentThreadFromCallback(instance);
    }
    EmbeddedDispatch_StopModeSuggestionTimer(canIndex, FALSE);

    const RILSYSTEMSELECTIONPREFS_V2& preferences =
        m_canWnfStates[canIndex].m_registrationPreferences->m_Data.Preferences;
    if (((preferences.dwParams & RIL_PARAM_SSP_MODE) == 0) || (preferences.dwMode != RIL_OPSELMODE_MANUAL))
    {
        SuggestModeChangeARD(canIndex, ARD_TYPE_SUGGESTGLOBALMODE);
        return;
    }

    //
    // The user has chosen a network that is not there. If the executor may not
    // stay with it, there is nothing to ask.
    //
    bool enforced = false;
    for (auto& canContainer : m_vCanContainers)
    {
        CComPtr<ICan> can;
        ULONG index = 0;

        canContainer->GetCan(&can);
        can->GetExecutorIndex(&index);
        if (index == canIndex)
        {
            canContainer->EnforceDoNotStayInManualSelectionMode(&enforced);
            break;
        }
    }
    if (!enforced)
    {
        SuggestModeChangeARD(canIndex, ARD_TYPE_MANUALREGISTRATIONFAILED);
    }
}

void CCellularModemContainer::SuggestModeChangeARD(ULONG canIndex, BOOL ardType)
{
    CanWnfStates& states = m_canWnfStates[canIndex];
    CellManagerArdType type = (CellManagerArdType)ardType;
    ICellManagerArd*& ard = m_pSuggestModeChangeArds[canIndex];

    if ((states.m_registrationStatus == nullptr) ||
        (states.m_registrationStatus->m_Data == RIL_REGSTAT_HOME) ||
        (states.m_registrationStatus->m_Data == RIL_REGSTAT_ROAMING))
    {
        return;
    }

    DismissArd(ard);

    ULONG slotIndex = states.m_configuredLines->m_Data.dwSlotIndex;
    if (m_vCanContainers.size() == 1)
    {
        CreateArd(type, nullptr, nullptr, &ard);
    }
    else
    {
        //
        // The text says which SIM card is meant.
        //
        WCHAR slotNumber[2];
        WCHAR friendlyName[CELL_UICC_FRIENDLY_NAME_LENGTH];

        slotNumber[0] = L'\0';
        friendlyName[0] = L'\0';
        if (slotIndex >= CELL_MAX_SLOTS)
        {
            EventWriteCellManagerArd_ManualRegArd_Invalid_SlotIndex(slotIndex, CELL_MAX_SLOTS);
        }
        else
        {
            StringCchPrintfW(slotNumber, ARRAYSIZE(slotNumber), L"%d", slotIndex + 1);
        }

        if (!GetUiccFriendlyNameForSlot(slotIndex, friendlyName))
        {
            EventWriteCellManagerArd_ManualRegArd_NoUiccFriendlyNameFoundError(slotIndex, canIndex);
            CELL_ASSERT(FALSE);
        }
        CreateArd(type, slotNumber, friendlyName, &ard);
    }

    if (ard == nullptr)
    {
        EventWriteCellManagerArd_SuggestModeChangeArd_LaunchFailed(canIndex, slotIndex, type);
        return;
    }
    if (FAILED(ard->Show(this, canIndex)))
    {
        EventWriteCellManagerArd_SuggestModeChangeArd_LaunchFailed(canIndex, slotIndex, type);
        CloseArd(ard);

        //
        // Forgotten without being deleted, but there never is one.
        //
        m_suggestModeChangeArdContexts[canIndex].release();
        return;
    }
    EventWriteCellManagerArd_SuggestModeChangeArd_Launch(canIndex, slotIndex, type);
}

//
// The time is that of SetThreadpoolTimer: negative and in 100 ns from now on.
//
void CCellularModemContainer::EmbeddedDispatch_StartModeSuggestionTimer(ULONG canIndex, LONG64 dueTime)
{
    PTP_TIMER& timer = m_pModeSuggestionTimers[canIndex];
    std::unique_ptr<TimerContext>& context = m_modeSuggestionTimerContexts[canIndex];

    if (timer == nullptr)
    {
        context.reset(new (std::nothrow) TimerContext{this, canIndex});
        timer = CreateThreadpoolTimer(ModeSuggestionTimeoutCallback, context.get(), nullptr);
        CELL_ASSERT(timer != nullptr);
    }

    if (timer != nullptr)
    {
        FILETIME fileTime;
        memcpy(&fileTime, &dueTime, sizeof(fileTime));
        SetThreadpoolTimer(timer, &fileTime, 0, 0);
    }
    else
    {
        context.reset();
        EventWriteCellularModemContainer_CreateThreadpoolTimer_Fail(GetLastError());
    }
}

void CCellularModemContainer::EmbeddedDispatch_StopModeSuggestionTimer(ULONG canIndex, BOOL dismissArd)
{
    PTP_TIMER& timer = m_pModeSuggestionTimers[canIndex];

    if (timer != nullptr)
    {
        SetThreadpoolTimer(timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(timer, TRUE);
        CloseThreadpoolTimer(timer);
        timer = nullptr;
        m_modeSuggestionTimerContexts[canIndex].reset();
    }
    if (dismissArd)
    {
        DismissArd(m_pSuggestModeChangeArds[canIndex]);
    }
}

//
// The executor acknowledges messages nobody takes, but only after the apps had
// time to register for them.
//
void CCellularModemContainer::EmbeddedDispatch_StartSmsModelRegistrationTimer(ULONG canIndex)
{
    const DWORD defaultDelay = 120;     // seconds

    PTP_TIMER& timer = m_pSmsModelRegistrationTimers[canIndex];
    std::unique_ptr<TimerContext>& context = m_smsModelRegistrationTimerContexts[canIndex];

    if (timer == nullptr)
    {
        context.reset(new (std::nothrow) TimerContext{this, canIndex});
        timer = CreateThreadpoolTimer(SmsModelRegistrationTimeoutCallback, context.get(), nullptr);
        CELL_ASSERT(timer != nullptr);
    }

    if (timer != nullptr)
    {
        DWORD delay = defaultDelay;
        if (m_cellManagerReg->GetDWORD(nullptr, L"AutoAckSmsStartDelay", &delay) != ERROR_SUCCESS)
        {
            delay = defaultDelay;
        }

        LONG64 dueTime = delay * -10000000LL;
        FILETIME fileTime;
        memcpy(&fileTime, &dueTime, sizeof(fileTime));
        SetThreadpoolTimer(timer, &fileTime, 0, 0);
    }
    else
    {
        context.reset();
        EventWriteCellularModemContainer_CreateThreadpoolTimer_Fail(GetLastError());
    }
}

void CCellularModemContainer::EmbeddedDispatch_StopSmsModelRegistrationTimer(ULONG canIndex)
{
    PTP_TIMER& timer = m_pSmsModelRegistrationTimers[canIndex];

    if (timer != nullptr)
    {
        SetThreadpoolTimer(timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(timer, TRUE);
        CloseThreadpoolTimer(timer);
        timer = nullptr;
        m_smsModelRegistrationTimerContexts[canIndex].reset();
    }
}

void CCellularModemContainer::SmsModelRegistrationTimeoutCallback(
    _TP_CALLBACK_INSTANCE *instance, void *context, _TP_TIMER *)
{
    TimerContext *timerContext = (TimerContext *)context;

    timerContext->modem->EnqueueEvent(
        ModemEvent_SmsModelRegistrationTimeout,
        (void *)(ULONG_PTR)timerContext->canIndex,
        instance,
        (void *)(ULONG_PTR)GetCurrentThreadId());
}

void CCellularModemContainer::Dispatch_OnSmsModelRegistrationTimeout(
    ULONG canIndex, _TP_CALLBACK_INSTANCE *instance, ULONG threadId)
{
    if (threadId == GetCurrentThreadId())
    {
        DisassociateCurrentThreadFromCallback(instance);
    }
    EmbeddedDispatch_StopSmsModelRegistrationTimer(canIndex);

    for (auto& canContainer : m_vCanContainers)
    {
        CComPtr<ICan> can;
        ULONG index = 0;

        canContainer->GetCan(&can);
        can->GetExecutorIndex(&index);
        if (index == canIndex)
        {
            canContainer->RegisterForSmsModelChanges();
            break;
        }
    }
}

//
// The phone app does not ask for the PIN while the dialog about the changed SIM
// card is open. It is told when the dialog is closed.
//
void CCellularModemContainer::EmbeddedDispatch_ShowPhoneUI(ULONG slotIndex)
{
    CELL_ASSERT(m_phoneHelper != nullptr);
    if (m_pDataSimChangedArd == nullptr)
    {
        m_phoneHelper->ShowPhoneUI(slotIndex);
    }
}

void CCellularModemContainer::Dispatch_DataSimChangedArdCallback()
{
    if (m_pDataSimChangedArd == nullptr)
    {
        return;
    }
    CloseArd(m_pDataSimChangedArd);

    for (ULONG i = 0; i < m_vSlots.size(); i++)
    {
        switch (m_slotWnfStates[i].m_uiccStatus->m_Data)
        {
        case WNF_CELL_UICC_STATUS_PIN_REQUIRED:
        case WNF_CELL_UICC_STATUS_PUK_REQUIRED:
        case WNF_CELL_UICC_STATUS_PUK_BLOCKED:
            EmbeddedDispatch_ShowPhoneUI(i);
            break;

        default:
            break;
        }
    }
}

//
// Another SIM card is used for data now, and data is off because of that.
//
void CCellularModemContainer::EmbeddedDispatch_ShowDataSimChangedARD()
{
    if (!IsArdEnabled(L"ShowSimChangedARDs"))
    {
        SetStateValue(L"ShowSimChangedARDs", 1);
        return;
    }

    DismissArd(m_pDataSimChangedArd);
    if (FAILED(CreateArd(ARD_TYPE_SIMCHANGE, nullptr, nullptr, &m_pDataSimChangedArd)))
    {
        return;
    }

    if (FAILED(m_pDataSimChangedArd->Show(this, 0)))
    {
        EventWriteCellManagerArd_DataSimChangedArd_LaunchFailed();
        CloseArd(m_pDataSimChangedArd);
    }
    else
    {
        EventWriteCellManagerArd_DataSimChangedArd_Launch();
    }
}

//
// Data moved to the SIM card of the preferred provider. The dialog names the
// card, so it waits until the card has a name.
//
void CCellularModemContainer::Dispatch_ShowConfigureDataAffinityOnImsiDetectionArd(ULONG slotIndex)
{
    if (!IsArdEnabled(L"ShowPreferredDataSimChangedARDs"))
    {
        SetStateValue(L"ShowPreferredDataSimChangedARDs", 1);
        return;
    }

    if (!m_vSlots[slotIndex]->m_fHasFriendlyName)
    {
        EventWriteCellManagerArd_DataSimChangedWithPreferenceArd_NoSPN(slotIndex);
        m_fDataSimChangedWithPreferenceArdPending = true;
        return;
    }

    m_fDataSimChangedWithPreferenceArdPending = false;
    DismissArd(m_pDataSimChangedWithPreferenceArd);

    WCHAR friendlyName[CELL_UICC_FRIENDLY_NAME_LENGTH];
    friendlyName[0] = L'\0';
    if (!GetUiccFriendlyNameForSlot(slotIndex, friendlyName))
    {
        CELL_ASSERT(FALSE);
    }

    if (FAILED(CreateArd(
            ARD_TYPE_DATASIMCHANGEWITHPREFERENCE, friendlyName, nullptr, &m_pDataSimChangedWithPreferenceArd)))
    {
        return;
    }

    if (FAILED(m_pDataSimChangedWithPreferenceArd->Show(this, 0)))
    {
        EventWriteCellManagerArd_DataSimChangedWithPreferenceArd_LaunchFailed();
        CloseArd(m_pDataSimChangedWithPreferenceArd);
    }
    else
    {
        EventWriteCellManagerArd_DataSimChangedWithPreferenceArd_Launch();
    }
}

//
// The buffer has room for CELL_UICC_FRIENDLY_NAME_LENGTH characters.
//
bool CCellularModemContainer::GetUiccFriendlyNameForSlot(ULONG slotIndex, PWSTR friendlyName)
{
    SlotWnfStates& states = m_slotWnfStates[slotIndex];

    if (states.m_uiccStatus->m_Data <= WNF_CELL_UICC_STATUS_UNKNOWN)
    {
        friendlyName[0] = L'\0';
        EventWriteCellManagerArd_NoUiccFriendlyNameFoundError(slotIndex);
        return false;
    }

    StringCchCopyW(friendlyName, CELL_UICC_FRIENDLY_NAME_LENGTH, states.m_uiccStatusDetails->m_Data.FriendlyName);
    return true;
}
