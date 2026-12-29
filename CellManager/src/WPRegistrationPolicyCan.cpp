/*++

Module Name:

    WPRegistrationPolicyCan.cpp

Abstract:

    Configuration of single executors, and what changes it later: the answer
    of the modem, the IMSI, the PIN and new settings of the operator.

--*/

#include "pch.h"
#include "WPRegistrationPolicy.h"
#include "CellularModemContainer.h"
#include "Diagnostics.h"

namespace
{
const ULONG MaximumConfiguredLines = ARRAYSIZE(RILEXECUTORCONFIG::lphUiccApps);
static_assert(sizeof(RILEXECUTORCONFIG) == 20, "RILEXECUTORCONFIG");

//
// The part of an ICCID that names the issuer, in digits.
//
const ULONG IccIdIinLength = 8;
}

HRESULT CWPRegistrationPolicy::ConfigureDataAffinityOnImsiDetection(ULONG slotIndex, bool preferredProvider)
{
    HRESULT hr = S_OK;

    EventWriteWPRegistrationPolicy_ConfigureDataAffinityOnImsiDetection(
        slotIndex, m_findPreferredDataProvider, m_dataUiccChanged, preferredProvider, m_lastDataEnabledState, false);
    if (!m_findPreferredDataProvider)
    {
        return hr;
    }

    auto slot = m_hashSlotData.find(slotIndex);
    slot->second.identityState = SlotIdentityImsiKnown;

    bool isDataSlot = (slot->second.canIndex == m_dwDataCanIndex);
    EventWriteWPRegistrationPolicy_ConfigureDataAffinityOnImsiDetection(
        slotIndex,
        m_findPreferredDataProvider,
        m_dataUiccChanged,
        preferredProvider,
        m_lastDataEnabledState,
        isDataSlot);

    if (preferredProvider)
    {
        if (isDataSlot)
        {
            if (m_dataUiccChanged)
            {
                m_findPreferredDataProvider = false;
                m_modemContainer->m_dataSimChangedWithPreferenceArdSlot = slotIndex;
                m_modemContainer->GetSynchronizer()->EnqueueEvent(
                    m_modemContainer,
                    ModemEvent_ShowConfigureDataAffinityArd,
                    (void *)(ULONG_PTR)slotIndex,
                    nullptr,
                    nullptr);
                return m_modemContainer->EmbeddedDispatch_SetDataEnabledState(m_lastDataEnabledState, false, false);
            }
        }
        else if (m_uiccChanged)
        {
            m_findPreferredDataProvider = false;
            m_modemContainer->m_dataSimChangedWithPreferenceArdSlot = slotIndex;
            m_modemContainer->GetSynchronizer()->EnqueueEvent(
                m_modemContainer,
                ModemEvent_ShowConfigureDataAffinityArd,
                (void *)(ULONG_PTR)slotIndex,
                nullptr,
                nullptr);
            hr = m_modemContainer->Dispatch_SetDataAffinityforSlot(slotIndex);
            m_modemContainer->EmbeddedDispatch_SetDataEnabledState(m_lastDataEnabledState, false, false);
        }
    }
    else
    {
        //
        // Another card may still be the one of the preferred provider.
        //
        for (auto& other : m_hashSlotData)
        {
            if ((other.second.identityState != SlotIdentityImsiKnown) && (other.second.uiccContainer != nullptr))
            {
                return hr;
            }
        }
        if (m_dataUiccChanged)
        {
            m_modemContainer->EmbeddedDispatch_SetDataEnabledState(false, true, false);
            m_findPreferredDataProvider = false;
        }
    }
    return hr;
}

void CWPRegistrationPolicy::OnPinStateKnown(ULONG slotIndex, bool unlocked)
{
    if (!m_findPreferredDataProvider)
    {
        return;
    }

    auto slot = m_hashSlotData.find(slotIndex);
    if (slot->second.identityState == SlotIdentityUnknown)
    {
        slot->second.identityState = unlocked ? SlotIdentityUnlocked : SlotIdentityLocked;
        if (!unlocked && m_dataUiccChanged)
        {
            m_modemContainer->EmbeddedDispatch_ShowDataSimChangedARD();
        }
    }
}

HRESULT CWPRegistrationPolicy::ConfigureCan(
    ULONG canIndex, ULONG slotIndex, std::vector<CComPtr<ILine>>& lines, bool resetFirst, bool softSwap, bool force)
{
    RILEXECUTORCONFIG executorConfig = {sizeof(executorConfig), 1};
    RILEXECUTORCONFIG emptyConfig = {sizeof(emptyConfig), 1};
    ULONG lineCount = (ULONG)lines.size();

    for (ULONG i = 0; (i < lineCount) && (i < MaximumConfiguredLines); ++i)
    {
        lines[i]->GetUiccAppHandle((ULONG *)&executorConfig.lphUiccApps[i]);
    }
    if (lineCount > MaximumConfiguredLines)
    {
        EventWriteWPRegistrationPolicy_TooManyConfiguredLines(lineCount, MaximumConfiguredLines);
        executorConfig.dwNumApps = MaximumConfiguredLines;
    }
    else
    {
        executorConfig.dwNumApps = lineCount;
    }

    if (force)
    {
        EventWriteWPRegistrationPolicy_ForcingCanConfiguration();
    }
    else
    {
        bool shouldConfigure = true;

        m_canContainers[canIndex]->ShouldConfigureLines(lines, &shouldConfigure);
        EventWriteWPRegistrationPolicy_ShouldConfigureLinesForCan(canIndex, shouldConfigure);
        if (!shouldConfigure)
        {
            return S_OK;
        }
    }

    m_canWnfStates[canIndex].m_canState->Publish(CAN_STATE_SAVING_REGISTRATION_PREFS);

    CComPtr<ICan> can;
    CComPtr<ICanInternal> canInternal;
    m_canContainers[canIndex]->GetCan(&can);
    if (can != nullptr)
    {
        can->QueryInterface(__uuidof(ICanInternal), (void **)&canInternal);
    }

    //
    // If the modem first takes the lines away, the completion finds here what
    // has to follow.
    //
    const RILEXECUTORCONFIG *nextConfig = resetFirst ? &executorConfig : nullptr;
    std::unique_ptr<CellModemCommandData> commandData;
    CellularDataRoamingSetting dataRoamingSetting = NoRoaming;
    bool executorPowerState = true;
    ULONG otherCanIndex = (canIndex == 0) ? 1 : 0;

    if (softSwap)
    {
        CELL_ASSERT(m_canContainers.size() == 2);
        m_canContainers[otherCanIndex]->GetExecutorPowerState(&executorPowerState);

        const WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2& preferences =
            m_canWnfStates[otherCanIndex].m_registrationPreferences->m_Data;
        if ((preferences.cbSize == 0) && (preferences.dwPossibleSystemTypes == 0) && !preferences.fSetByUser)
        {
            //
            // The other executor never had settings that could be swapped.
            //
            softSwap = false;
            EventWriteWPRegistrationPolicy_PreventingSoftswap(canIndex, otherCanIndex);
        }
        m_canContainers[otherCanIndex]->GetCurrentDataRoamingState(&dataRoamingSetting);
    }

    if (softSwap)
    {
        commandData.reset(new (std::nothrow) CellModemCommandData(
            ModemCommand_SetExecutorConfig,
            canIndex,
            slotIndex,
            nextConfig,
            executorPowerState,
            &m_canWnfStates[otherCanIndex].m_registrationPreferences->m_Data,
            &dataRoamingSetting,
            SlotAffinityForInternetData_Automatic));
    }
    else
    {
        commandData.reset(new (std::nothrow) CellModemCommandData(
            ModemCommand_SetExecutorConfig,
            canIndex,
            slotIndex,
            nextConfig,
            false,
            nullptr,
            nullptr,
            SlotAffinityForInternetData_Automatic));
    }
    CellModemCommandData::s_dwExecutorConfigDoneCntForSoftSwap = 0;
    CellModemCommandData::s_fManualNetworkSelectionArdRequestedForSoftSwap = false;

    RILEXECUTORCONFIG& firstConfig = resetFirst ? emptyConfig : executorConfig;
    EventWriteCellularModemContainer_CallingSetExecutorConfig(
        canIndex,
        firstConfig.dwNumApps,
        (ULONG)(ULONG_PTR)firstConfig.lphUiccApps[0],
        (ULONG)(ULONG_PTR)firstConfig.lphUiccApps[1]);
    HRESULT hr = canInternal->SetExecutorConfig(this, &firstConfig, (LONG64)commandData.get());
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_StartCanRegistration_Failed(hr);
    }
    else
    {
        ++m_activeConfigRequests[canIndex];
        if (resetFirst)
        {
            ++m_activeConfigRequests[canIndex];
        }

        //
        // The completion frees it.
        //
        commandData.release();
    }
    return hr;
}

HRESULT CWPRegistrationPolicy::ConfigureCansPerInfoFromUicc(bool resetFirst, bool softSwap, bool force)
{
    for (auto& canContainer : m_canContainers)
    {
        CComPtr<ICan> can;
        ULONG canIndex = 0;

        canContainer->GetCan(&can);
        can->GetExecutorIndex(&canIndex);

        auto canData = m_hashCanData.find(canIndex);
        if (canData != m_hashCanData.end())
        {
            ULONG slotIndex = canData->second.slotIndex;

            auto slot = m_hashSlotData.find(slotIndex);
            if (slot != m_hashSlotData.end())
            {
                ConfigureCan(canIndex, slotIndex, slot->second.usefulLines, resetFirst, softSwap, force);
            }
            else
            {
                EventWriteWPRegistrationPolicy_SlotDataNoFound(slotIndex, 1505);
                FatalError(1506, "Cannot find the SLOTDATA in m_hashSlotData");
            }
        }
        else
        {
            EventWriteWPRegistrationPolicy_CanDataNoFound(canIndex, 1511);
            FatalError(1512, "Cannot find the CANDATA in m_hashCanData");
        }
    }
    return S_OK;
}

HRESULT CWPRegistrationPolicy::ConfigureCansPerInfoFromWnf(bool force)
{
    for (auto& canContainer : m_canContainers)
    {
        CComPtr<ICan> can;
        ULONG canIndex = 0;

        canContainer->GetCan(&can);
        can->GetExecutorIndex(&canIndex);

        WNF_CELL_CAN_CONFIGURATION_TYPE configuration = m_canWnfStates[canIndex].m_configuredLines->m_Data;
        std::vector<CComPtr<ILine>> lines;

        auto canData = m_hashCanData.find(canIndex);
        if (canData != m_hashCanData.end())
        {
            ULONG slotIndex = canData->second.slotIndex;

            auto slot = m_hashSlotData.find(slotIndex);
            if (slot != m_hashSlotData.end())
            {
                std::vector<CComPtr<ILine>>& usefulLines = slot->second.usefulLines;

                for (ULONG i = 0; i < configuration.cLines; ++i)
                {
                    for (auto& line : usefulLines)
                    {
                        BYTE lineId[sizeof(configuration.LineIds[0])] = {};
                        ULONG lineIdSize = sizeof(lineId);

                        line->GetId(lineId, &lineIdSize);
                        if (memcmp(configuration.LineIds[i], lineId, lineIdSize) == 0)
                        {
                            lines.push_back(line);
                            break;
                        }
                    }
                }

                if ((lines.size() == 0) && (usefulLines.size() != 0))
                {
                    EventWriteWPRegistrationPolicy_ZeroWnfConfiguredLinesButNonZeroUsefulLines(
                        (ULONG)usefulLines.size(), slotIndex, canIndex);
                    lines = usefulLines;
                }
                EventWriteWPRegistrationPolicy_ReconfiguringCanPerStoredData(canIndex, (ULONG)lines.size());
                ConfigureCan(canIndex, slotIndex, lines, false, false, force);
            }
            else
            {
                EventWriteWPRegistrationPolicy_SlotDataNoFound(slotIndex, 1586);
                FatalError(1587, "Cannot find the SLOTDATA in m_hashSlotData");
            }
        }
        else
        {
            EventWriteWPRegistrationPolicy_CanDataNoFound(canIndex, 1592);
            FatalError(1593, "Cannot find the CANDATA in m_hashCanData");
        }
    }
    return S_OK;
}

HRESULT CWPRegistrationPolicy::OnSetExecutorConfigCompletion(
    ULONG result, RILEXECUTORCONFIG *executorConfig, LONG64 context)
{
    std::unique_ptr<CellModemCommandData> commandData((CellModemCommandData *)context);
    ULONG canIndex = commandData->m_canIndex;
    ULONG slotIndex = commandData->m_slotIndex;

    if (SUCCEEDED((HRESULT)result))
    {
        std::vector<CComPtr<ILine>> lines;

        for (ULONG i = 0; (i < executorConfig->dwNumApps) && (i < MaximumConfiguredLines); ++i)
        {
            ULONG appHandle = (ULONG)(ULONG_PTR)executorConfig->lphUiccApps[i];
            CComPtr<ILine> line;

            {
                const std::vector<CComPtr<ILine>> availableLines =
                    m_modemContainer->EmbeddedDispatch_GetAllAvailableLines();
                for (auto& availableLine : availableLines)
                {
                    ULONG lineAppHandle = 0;

                    availableLine->GetUiccAppHandle(&lineAppHandle);
                    if (lineAppHandle == appHandle)
                    {
                        line = availableLine;
                        break;
                    }
                }
            }

            if (line != nullptr)
            {
                lines.push_back(line);
            }
            else
            {
                EventWriteCellularModemContainer_NoLineFoundForTheHUICCAPP(
                    (ULONG)(ULONG_PTR)executorConfig->lphUiccApps[i]);
                CELL_ASSERT(FALSE);
            }
        }

        if (m_hashCanData.find(canIndex) != m_hashCanData.end())
        {
            m_canContainers[canIndex]->OnExecutorConfigChanged(lines, commandData.get());
            m_policyEnforcers[canIndex]->SetConfiguredLines(lines);
        }
    }

    CELL_ASSERT(m_activeConfigRequests[canIndex] != 0);
    --m_activeConfigRequests[canIndex];

    bool allDone = true;
    for (ULONG i = 0; i < MAX_NUMBER_OF_CANS; ++i)
    {
        if (m_activeConfigRequests[i] != 0)
        {
            allDone = false;
            break;
        }
    }
    if (allDone)
    {
        //
        // The value stays the same, because the old one is written back. The
        // subscribers are notified all the same.
        //
        CWnfPublisher<ULONG> *setComplete = m_modemContainer->m_modemWnfStates.m_canConfigurationSetComplete.get();
        ULONG oldValue = setComplete->m_Data++;
        HRESULT hr = setComplete->Publish(oldValue);
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_PublishCanConfigurationSetFailure(hr);
        }
        else
        {
            EventWriteCellularModemContainer_CanConfigurationSetComplete();
        }

        if (m_configRequestPending)
        {
            m_configRequestPending = false;
            ConfigureCansPerInfoFromUicc(false, false, false);
            EventWriteWPRegistrationPolicy_ResetCanConfigurationDueToPendingRequest();
        }
        else
        {
            m_modemContainer->GetSynchronizer()->EnqueueEvent(
                m_modemContainer, ModemEvent_CanConfigurationSetComplete, nullptr, nullptr, nullptr);
        }
    }

    if (commandData->m_executorConfig != nullptr)
    {
        //
        // The executor has no lines now and gets the new ones.
        //
        CELL_ASSERT(executorConfig->dwNumApps == 0);

        RILEXECUTORCONFIG nextConfig = *commandData->m_executorConfig;
        CComPtr<ICan> can;
        CComPtr<ICanInternal> canInternal;

        EventWriteCellularModemContainer_CallingSetExecutorConfig(
            canIndex,
            nextConfig.dwNumApps,
            (ULONG)(ULONG_PTR)nextConfig.lphUiccApps[0],
            (ULONG)(ULONG_PTR)nextConfig.lphUiccApps[1]);
        m_canContainers[canIndex]->GetCan(&can);
        if (can != nullptr)
        {
            can->QueryInterface(__uuidof(ICanInternal), (void **)&canInternal);
        }

        commandData.reset(new (std::nothrow) CellModemCommandData(
            ModemCommand_SetExecutorConfig,
            canIndex,
            slotIndex,
            nullptr,
            false,
            nullptr,
            nullptr,
            SlotAffinityForInternetData_Automatic));
        m_canWnfStates[canIndex].m_canState->Publish(CAN_STATE_SAVING_REGISTRATION_PREFS);
        HRESULT hr = canInternal->SetExecutorConfig(this, &nextConfig, (LONG64)commandData.get());
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_StartCanRegistration_Failed(hr);
        }
        else
        {
            commandData.release();
        }
    }
    return S_OK;
}

//
// If the device maker prefers the operator of the card for the faster radio.
//
bool CWPRegistrationPolicy::IsIccidPreferred(ULONG slotIndex)
{
    PWSTR data = nullptr;
    std::unique_ptr<WCHAR[]> list;

    //
    // The number of the slot is used as that of the executor here.
    //
    if (!m_canWnfStates[slotIndex].m_configuredLines->m_fPublished)
    {
        return false;
    }

    if (CellManager::CSettings::_GetRegistryString(
            REG_ROOT_PATH_CELLULAR_SETTINGS, L"DeviceSpecific", L"OperatorPreferredForFasterRadio", &data) != 0)
    {
        list.reset(data);
    }
    if (list == nullptr)
    {
        return false;
    }
    list.reset();

    WNF_CELL_CAN_CONFIGURATION_TYPE configuration = m_canWnfStates[slotIndex].m_configuredLines->m_Data;
    if (configuration.cbSize != sizeof(configuration))
    {
        return false;
    }

    auto slot = m_hashSlotData.find(slotIndex);
    if ((slot == m_hashSlotData.end()) || (slot->second.uiccContainer == nullptr))
    {
        return false;
    }

    BYTE iccId[sizeof(configuration.UiccId)] = {};
    ULONG iccIdSize = sizeof(iccId);
    slot->second.uiccContainer->GetIccId(iccId, &iccIdSize);

    data = nullptr;
    if (CellManager::CSettings::_GetRegistryString(
            REG_ROOT_PATH_CELLULAR_SETTINGS, L"DeviceSpecific", L"OperatorPreferredForFasterRadio", &data) != 0)
    {
        list.reset(data);
    }
    return (list != nullptr) && IccidIinExistInList(list.get(), iccId, iccIdSize);
}

bool CWPRegistrationPolicy::IccidIinExistInList(PWSTR list, BYTE *iccid, ULONG iccidLength)
{
    BYTE iin[IccIdIinLength] = {};
    BYTE listedIin[IccIdIinLength] = {};
    PWSTR context = nullptr;

    if (iccidLength == 0)
    {
        return false;
    }

    for (ULONG i = 0; i < IccIdIinLength; ++i)
    {
        if (iccidLength < (i / 2))
        {
            break;
        }

        //
        // The first digit is in the low nibble.
        //
        iin[i] = (iccid[i / 2] >> (4 * (i & 1))) & 0xF;
    }

    for (PWSTR token = wcstok_s(list, L",", &context); token != nullptr; token = wcstok_s(nullptr, L",", &context))
    {
        ULONG length = (ULONG)wcslen(token);

        if (length < IccIdIinLength)
        {
            //
            // The digits of earlier entries are still there, so only the first
            // entry is sure to be compared as it is written.
            //
            for (ULONG i = 0; i < length; ++i)
            {
                listedIin[i] |= (BYTE)(token[i] - L'0');
            }
            if (memcmp(iin, listedIin, length) == 0)
            {
                return true;
            }
        }
    }
    return false;
}

HRESULT CWPRegistrationPolicy::OnWnfNotification(WNF_STATE_NAME stateName, const void *buffer, ULONG bufferSize)
{
    if ((memcmp(&stateName, &ProvisioningCompleteState, sizeof(stateName)) == 0) && (bufferSize == sizeof(ULONG)))
    {
        ULONG complete = *(const ULONG *)buffer;

        EventWriteCPolicy_DMCSPProvisioningComplete(complete);
        if (complete != 0)
        {
            ReloadMVSetting();
        }
    }
    return S_OK;
}

void CWPRegistrationPolicy::ReloadMVSetting()
{
    for (ULONG i = 0; i < MAX_NUMBER_OF_CANS; ++i)
    {
        if (m_policyEnforcers[i] != nullptr)
        {
            m_policyEnforcers[i]->ReenforcePolicy();
        }
    }
}
