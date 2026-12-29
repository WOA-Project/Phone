/*++

Module Name:

    WPRegistrationPolicy.cpp

Abstract:

    Which slot serves which executor, and which lines each of them gets.

--*/

#include "pch.h"
#include "WPRegistrationPolicy.h"
#include "CellularModemContainer.h"
#include "Diagnostics.h"

namespace
{
//
// What two executors can do together. The first one is always the better one.
//
enum CANCAPABILITIES
{
    CanCapabilitiesOther = 0,
    CanCapabilitiesCdmaAndGsm = 1,
    CanCapabilitiesUmtsAndGsm = 2,
    CanCapabilitiesLteAndGsm = 3
};

//
// The slot the device maker wants data on, SlotAffinityForInternetData_Automatic
// if there is no wish.
//
SlotAffinityForInternetData GetDefaultSlotAffinity()
{
    ULONG value = 0;

    if (PersistentRegPathGetDWORD(
            REG_ROOT_PATH_CELLULAR_SETTINGS, L"IMSISpecific\\Default\\General", L"DefaultSlotAffinity", &value) !=
        ERROR_SUCCESS)
    {
        value = 0;
    }
    if (value > SlotAffinityForInternetData_Slot1)
    {
        value = 0;
    }
    return (SlotAffinityForInternetData)value;
}
}

void CWPRegistrationPolicy::FatalError(ULONG line, PCSTR text)
{
    __FatalError(
        "onecoreuap\\net\\wwan\\service\\cellmanager\\lib\\cwpregistrationpolicy.cpp", line, text, GetLastError());
}

CWPRegistrationPolicy::CWPRegistrationPolicy(
    std::vector<CComPtr<ISlot>> slots,
    std::shared_ptr<CellManager::CSettings>& settings,
    CanWnfStates *canWnfStates,
    ULONG dataCanIndex,
    CCellularModemContainer *modemContainer) :
    m_refCount(1),
    m_slots(slots),
    m_dwDataCanIndex(INVALID_SLOT_OR_CAN_INDEX),
    m_dwNonDataCanIndex(INVALID_SLOT_OR_CAN_INDEX),
    m_canWnfStates(canWnfStates),
    m_settings(settings),
    m_modemContainer(modemContainer),
    m_activeConfigRequests{},
    m_configRequestPending(false),
    m_uiccChanged(false),
    m_dataUiccChanged(false),
    m_lastDataEnabledState(false)
{
    //
    // This is the number of entries, not of bytes. ConfigureCans sets the
    // entries before it uses them.
    //
    memset(m_supportedSystemTypes, 0, MAX_NUMBER_OF_CANS);

    m_dwDataCanIndex = dataCanIndex;
    m_dwNonDataCanIndex = (dataCanIndex == 0) ? 1 : 0;

    m_provisioningState.Attach(new (std::nothrow) CellService::WnfSubscribeHelper(ProvisioningCompleteState));
    if (CellService::WnfSubscribeHelper *subscription = m_provisioningState)
    {
        subscription->Start(this);
    }

    m_findPreferredDataProvider = (m_settings->GetPreferredDataProviderList() != nullptr);
}

CWPRegistrationPolicy::~CWPRegistrationPolicy()
{
    for (ULONG i = 0; i < MAX_NUMBER_OF_CANS; ++i)
    {
        m_policyEnforcers[i].Release();
    }
    if (CellService::WnfSubscribeHelper *subscription = m_provisioningState)
    {
        subscription->Stop();
    }
}

HRESULT CWPRegistrationPolicy::QueryInterface(REFIID riid, void **object)
{
    if (object == nullptr)
    {
        return E_NOINTERFACE;
    }

    *object = nullptr;
    if (!IsEqualIID(riid, IID_IUnknown))
    {
        return E_NOINTERFACE;
    }

    *object = this;
    AddRef();
    return S_OK;
}

ULONG CWPRegistrationPolicy::AddRef()
{
    return InterlockedIncrement(&m_refCount);
}

ULONG CWPRegistrationPolicy::Release()
{
    ULONG refCount = InterlockedDecrement(&m_refCount);
    if (refCount == 0)
    {
        delete this;
    }
    return refCount;
}

HRESULT CWPRegistrationPolicy::ConfigureCans(
    std::vector<CComPtr<ICanContainer>>& canContainers,
    std::unordered_map<IUICC *, std::unique_ptr<CUICCContainer>>& uiccContainers,
    bool refresh,
    SlotAffinityForInternetData slotAffinity,
    bool force)
{
    HRESULT hr;

    for (ULONG i = 0; i < MAX_NUMBER_OF_CANS; ++i)
    {
        if (m_activeConfigRequests[i] != 0)
        {
            //
            // Done again when the modem has finished what it does now.
            //
            m_configRequestPending = true;
            EventWriteWPRegistrationPolicy_NewConfigCansRequestWhenActiveRequestAlive();
            return E_PENDING;
        }
    }

    m_canContainers = canContainers;
    if (m_canContainers.size() == 0)
    {
        return E_ABORT;
    }
    if (m_canContainers.size() != m_slots.size())
    {
        FatalError(170, "The number of cans does not match the number of slots!!");
    }

    for (CComPtr<ICanContainer> canContainer : canContainers)
    {
        CComPtr<ICan> can;
        ULONG canIndex = 0;

        canContainer->GetCan(&can);
        can->GetExecutorIndex(&canIndex);
        if (m_policyEnforcers[canIndex] == nullptr)
        {
            m_policyEnforcers[canIndex].Attach(
                new (std::nothrow) CPolicyEnforcer(this, m_slots, can, m_settings));
        }
        m_supportedSystemTypes[canIndex] = m_canWnfStates[canIndex].m_supportedSystemTypes->m_Data;
        EventWriteWPRegistrationPolicy_SupportedSystemTypes(canIndex, m_supportedSystemTypes[canIndex]);
    }

    BuildSlotData(uiccContainers);
    if (uiccContainers.size() == 0)
    {
        m_modemContainer->EmbeddedDispatch_ShowPhoneUI(0);
    }

    bool uiccChanged = false;
    bool dataUiccUnchanged = true;
    IsUiccChanged(&uiccChanged, &dataUiccUnchanged);
    m_uiccChanged = uiccChanged;

    bool dataCanOff = !m_settings->GetCanPowerState(m_dwDataCanIndex);
    EventWriteWPRegistrationPolicy_DataCanPowerState(m_dwDataCanIndex, !dataCanOff);

    if ((m_hashSlotData.size() == 2) && (slotAffinity == SlotAffinityForInternetData_Automatic))
    {
        slotAffinity = SetSlotSmartAffinity(dataUiccUnchanged);
    }

    //
    // Data goes to the first executor, except when only the second one can
    // serve the card, or when its operator is preferred there.
    //
    ULONG oldDataCanIndex = m_dwDataCanIndex;
    m_dwDataCanIndex = 0;
    if (m_canContainers.size() == 2)
    {
        ULONG dataSlotIndex = (slotAffinity != SlotAffinityForInternetData_Slot0) ? 1 : 0;
        ULONG otherSlotIndex = (slotAffinity == SlotAffinityForInternetData_Slot0) ? 1 : 0;
        auto dataSlot = m_hashSlotData.find(dataSlotIndex);
        auto otherSlot = m_hashSlotData.find(otherSlotIndex);

        if ((dataSlot != m_hashSlotData.end()) && (otherSlot != m_hashSlotData.end()))
        {
            if ((m_supportedSystemTypes[0] & RIL_SYSTEMTYPE_CDMA) &&
                (m_supportedSystemTypes[1] & RIL_SYSTEMTYPE_3GPP) &&
                !dataSlot->second.has3gpp2App &&
                otherSlot->second.has3gpp2App)
            {
                m_dwDataCanIndex = 1;
            }
            if (!IsIccidPreferred(dataSlotIndex) && IsIccidPreferred(otherSlotIndex))
            {
                m_dwDataCanIndex = 1;
            }
        }
        m_dwNonDataCanIndex = (m_dwDataCanIndex == 0) ? 1 : 0;
    }
    m_modemContainer->m_dataCanIndex = m_dwDataCanIndex;

    ULONG newDataCanIndex = m_dwDataCanIndex;
    bool dataCanChanged = (oldDataCanIndex != newDataCanIndex);
    EventWriteWPRegistrationPolicy_DataSlotAndCanSelection(slotAffinity, newDataCanIndex, dataCanChanged);

    m_hashCanData.clear();
    if (m_canContainers.size() == 1)
    {
        if (m_dwDataCanIndex == INVALID_SLOT_OR_CAN_INDEX)
        {
            FatalError(525, "m_dwDataCanIndex is invalid for single-slot devices!!");
        }
        SetSlotAffinityForInternetData(0);
    }
    else
    {
        if (m_dwDataCanIndex == INVALID_SLOT_OR_CAN_INDEX)
        {
            FatalError(535, "m_dwDataCanIndex is invalid for dual-slot devices!!");
        }
        if (m_dwNonDataCanIndex == INVALID_SLOT_OR_CAN_INDEX)
        {
            FatalError(539, "m_dwNonDataCanIndex is invalid for dual-slot devices!!");
        }
        CELL_ASSERT(m_canContainers.size() == 2);
        CELL_ASSERT(m_slots.size() == 2);
        CELL_ASSERT(slotAffinity != SlotAffinityForInternetData_Automatic);
        if (slotAffinity == SlotAffinityForInternetData_Slot0)
        {
            SetSlotAffinityForInternetData(0);
        }
        else if (slotAffinity == SlotAffinityForInternetData_Slot1)
        {
            SetSlotAffinityForInternetData(1);
        }
    }

    for (ULONG i = 0; i < m_slots.size(); ++i)
    {
        ExtractUsefulLinesOfEachTechnology(i);
    }

    if (m_canContainers.size() == 1)
    {
        CELL_ASSERT(m_slots.size() == 1);
        if (!uiccChanged && !refresh)
        {
            hr = ConfigureCansPerInfoFromWnf(force);
        }
        else
        {
            hr = ConfigureCansPerInfoFromUicc(false, false, force);
        }
        m_modemContainer->m_wwanHelper->RestoreLastDataEnabledState((ULONG)m_modemContainer->m_vCans.size());
        return hr;
    }

    CELL_ASSERT(m_canContainers.size() == 2);
    CELL_ASSERT(m_slots.size() == 2);
    bool slotAffinityChanged = IsSlotAffinityChanged();
    if (FAILED(m_modemContainer->EmbeddedDispatch_GetDataEnabledState(&m_lastDataEnabledState)))
    {
        m_lastDataEnabledState = false;
    }
    EventWriteWPRegistrationPolicy_CanConfigurationDetails(
        uiccChanged, dataUiccUnchanged, dataCanChanged, slotAffinityChanged, refresh);

    if (uiccChanged)
    {
        hr = ConfigureCansPerInfoFromUicc(slotAffinityChanged, dataCanChanged, force);
        if (!dataUiccUnchanged && (uiccContainers.size() != 0))
        {
            //
            // Nobody pays for data of a new card without a question. If the
            // card may be the one of the preferred provider, the question
            // waits until the IMSI is known.
            //
            m_dataUiccChanged = true;
            m_modemContainer->EmbeddedDispatch_SetDataEnabledState(false, !m_findPreferredDataProvider, false);
        }
        else
        {
            m_modemContainer->m_wwanHelper->RestoreLastDataEnabledState((ULONG)m_modemContainer->m_vCans.size());
            if (dataUiccUnchanged)
            {
                if (dataCanChanged)
                {
                    m_modemContainer->EmbeddedDispatch_SetDataEnabledState(m_lastDataEnabledState, false, false);
                }
                else if (slotAffinityChanged)
                {
                    m_modemContainer->EmbeddedDispatch_SetDataEnabledState(false, true, false);
                }
            }
        }

        EventWriteWPRegistrationPolicy_DisableDataRoaming();
        for (ULONG i = 0; i < m_canContainers.size(); ++i)
        {
            m_modemContainer->EmbeddedDispatch_SetDataRoamingState(i, NoRoaming);
        }
        return hr;
    }

    if (slotAffinityChanged)
    {
        hr = ConfigureCansPerInfoFromUicc(true, true, force);
    }
    else
    {
        if (refresh)
        {
            return ConfigureCansPerInfoFromUicc(false, false, force);
        }
        if (!dataCanChanged)
        {
            hr = ConfigureCansPerInfoFromUicc(false, false, force);
            m_modemContainer->m_wwanHelper->RestoreLastDataEnabledState((ULONG)m_modemContainer->m_vCans.size());
            return hr;
        }

        RILRADIOCONFIGURATIONRADIOTYPE radioType = RIL_RADIOTYPE_NONE;
        m_modemContainer->GetRadioType(&radioType);
        hr = ConfigureCansPerInfoFromUicc(false, false, true);
        if ((m_supportedSystemTypes[0] & RIL_SYSTEMTYPE_CDMA) &&
            (m_supportedSystemTypes[1] & RIL_SYSTEMTYPE_GSM) &&
            (radioType == RIL_RADIOTYPE_DUALSTANDBY))
        {
            m_modemContainer->EmbeddedDispatch_SetDataEnabledState(false, true, false);
            return hr;
        }
    }

    m_modemContainer->EmbeddedDispatch_SetDataEnabledState(
        m_lastDataEnabledState && !dataCanOff, dataCanOff, false);
    return hr;
}

void CWPRegistrationPolicy::BuildSlotData(
    std::unordered_map<IUICC *, std::unique_ptr<CUICCContainer>>& uiccContainers)
{
    m_hashSlotData.clear();

    for (auto& uicc : uiccContainers)
    {
        ULONG slotIndex = 0;
        SLOTDATA slotData;
        RILUICCAPPTYPE type = RIL_UICCAPPTYPE_UNKNOWN;

        uicc.first->GetSlotIndex(&slotIndex);
        slotData.uiccContainer = uicc.second.get();
        {
            std::vector<CComPtr<ILine>> lines = uicc.second->GetLines();

            for (ULONG i = 0; i < lines.size(); ++i)
            {
                lines[i]->GetType(&type);
                switch (type)
                {
                case RIL_UICCAPPTYPE_USIM:
                    slotData.has3gppApp = true;
                    slotData.hasUsimApp = true;
                    break;

                case RIL_UICCAPPTYPE_MF_SIM:
                    slotData.has3gppApp = true;
                    break;

                case RIL_UICCAPPTYPE_MF_RUIM:
                    slotData.has3gpp2App = true;
                    slotData.hasRuimApp = true;
                    break;

                case RIL_UICCAPPTYPE_CSIM:
                    slotData.has3gpp2App = true;
                    break;

                default:
                    break;
                }
            }
        }
        slotData.canIndex = INVALID_SLOT_OR_CAN_INDEX;
        slotData.appFetchDone = uicc.second->m_fetchDone;

        if (!m_hashSlotData.insert(std::pair<ULONG, SLOTDATA>(slotIndex, slotData)).second)
        {
            EventWriteWPRegistrationPolicy_MoreThanOneUiccInOneSlot(slotIndex);
            FatalError(481, "There is more than one UICC in a single slot");
        }
    }

    //
    // The slots without a card.
    //
    for (ULONG i = 0; i < m_slots.size(); ++i)
    {
        if (m_hashSlotData.find(i) == m_hashSlotData.end())
        {
            SLOTDATA slotData;

            slotData.canIndex = INVALID_SLOT_OR_CAN_INDEX;
            if (!m_hashSlotData.insert(std::pair<ULONG, SLOTDATA>(i, slotData)).second)
            {
                EventWriteWPRegistrationPolicy_SlotDataInsertionFailed(i);
                CELL_ASSERT(FALSE);
            }
        }
    }
}

SlotAffinityForInternetData CWPRegistrationPolicy::SetSlotSmartAffinity(bool dataUiccUnchanged)
{
    CELL_ASSERT(m_canContainers.size() == 2);
    CELL_ASSERT(m_slots.size() == 2);

    auto slot0 = m_hashSlotData.find(0);
    auto slot1 = m_hashSlotData.find(1);
    RILRADIOCONFIGURATIONRADIOTYPE radioType = RIL_RADIOTYPE_NONE;
    CANCAPABILITIES capabilities = CanCapabilitiesOther;

    m_modemContainer->GetRadioType(&radioType);
    if (m_canContainers.size() == 2)
    {
        bool secondHasGsm = (m_supportedSystemTypes[1] & RIL_SYSTEMTYPE_GSM) != 0;

        if ((m_supportedSystemTypes[0] & RIL_SYSTEMTYPE_CDMA) && secondHasGsm)
        {
            capabilities = CanCapabilitiesCdmaAndGsm;
        }
        else if ((m_supportedSystemTypes[0] & RIL_SYSTEMTYPE_UMTS) && secondHasGsm)
        {
            capabilities = CanCapabilitiesUmtsAndGsm;
        }
        else if ((m_supportedSystemTypes[0] & RIL_SYSTEMTYPE_LTE) && secondHasGsm)
        {
            capabilities = CanCapabilitiesLteAndGsm;
        }
    }

    //
    // The slot that had data before.
    //
    if (m_canWnfStates[m_dwDataCanIndex].m_configuredLines->m_fPublished &&
        m_canWnfStates[m_dwNonDataCanIndex].m_configuredLines->m_fPublished)
    {
        WNF_CELL_CAN_CONFIGURATION_TYPE configuration = m_canWnfStates[m_dwDataCanIndex].m_configuredLines->m_Data;

        if (!m_settings->GetCanPowerState(m_dwDataCanIndex) && m_settings->GetCanPowerState(m_dwNonDataCanIndex))
        {
            //
            // The user turned it off, so data goes to the other one.
            //
            return (configuration.dwSlotIndex != 0) ? SlotAffinityForInternetData_Slot0 :
                                                      SlotAffinityForInternetData_Slot1;
        }

        if ((configuration.cbSize == sizeof(configuration)) && dataUiccUnchanged &&
            (GetDefaultSlotAffinity() == SlotAffinityForInternetData_Automatic))
        {
            bool cdmaDualStandby =
                (radioType == RIL_RADIOTYPE_DUALSTANDBY) && (capabilities == CanCapabilitiesCdmaAndGsm);

            if (!cdmaDualStandby || (!m_uiccChanged && !m_settings->GetCanPowerState(m_dwNonDataCanIndex)))
            {
                return (configuration.dwSlotIndex != 0) ? SlotAffinityForInternetData_Slot1 :
                                                          SlotAffinityForInternetData_Slot0;
            }
        }
    }

    if ((slot0 == m_hashSlotData.end()) || (slot1 == m_hashSlotData.end()))
    {
        if (slot0 == m_hashSlotData.end())
        {
            EventWriteWPRegistrationPolicy_SlotDataNoFound(0, 787);
        }
        if (slot1 == m_hashSlotData.end())
        {
            EventWriteWPRegistrationPolicy_SlotDataNoFound(1, 791);
        }
        FatalError(793, "Cannot find the SLOTDATA in m_hashSlotData");
        return SlotAffinityForInternetData_Automatic;
    }

    if ((slot0->second.uiccContainer == nullptr) || (slot1->second.uiccContainer == nullptr))
    {
        if ((slot0->second.uiccContainer == nullptr) && (slot1->second.uiccContainer != nullptr))
        {
            return SlotAffinityForInternetData_Slot1;
        }
        return SlotAffinityForInternetData_Slot0;
    }

    SlotAffinityForInternetData slotAffinity = GetDefaultSlotAffinity();
    if (slotAffinity == SlotAffinityForInternetData_Automatic)
    {
        if (capabilities == CanCapabilitiesCdmaAndGsm)
        {
            //
            // Only the executor for data can serve a CDMA card.
            //
            if (slot0->second.has3gpp2App && !slot1->second.has3gpp2App)
            {
                return SlotAffinityForInternetData_Slot0;
            }
            if (slot1->second.has3gpp2App && !slot0->second.has3gpp2App)
            {
                return SlotAffinityForInternetData_Slot1;
            }
        }
        if ((slot1->second.hasUsimApp && !slot0->second.hasUsimApp) ||
            (slot1->second.has3gppApp && !slot0->second.has3gppApp))
        {
            return SlotAffinityForInternetData_Slot1;
        }
        return SlotAffinityForInternetData_Slot0;
    }
    return slotAffinity;
}

void CWPRegistrationPolicy::SetSlotAffinityForInternetData(ULONG slotIndex)
{
    if (m_canContainers.size() == 1)
    {
        CELL_ASSERT(m_slots.size() == 1);

        auto slot = m_hashSlotData.find(0);
        if (slot != m_hashSlotData.end())
        {
            slot->second.canIndex = 0;
            if (!m_hashCanData.insert(std::pair<ULONG, CANDATA>(0, CANDATA{0})).second)
            {
                EventWriteWPRegistrationPolicy_CanDataInsertionFailed(0, 820);
                CELL_ASSERT(FALSE);
            }
        }
        else
        {
            EventWriteWPRegistrationPolicy_SlotDataNoFound(0, 826);
            FatalError(827, "Cannot find the SLOTDATA in m_hashSlotData");
        }
        return;
    }

    CELL_ASSERT(m_canContainers.size() == 2);
    CELL_ASSERT(m_slots.size() == 2);
    CELL_ASSERT(m_dwDataCanIndex != INVALID_SLOT_OR_CAN_INDEX);

    auto slot0 = m_hashSlotData.find(0);
    auto slot1 = m_hashSlotData.find(1);
    if ((slot0 != m_hashSlotData.end()) && (slot1 != m_hashSlotData.end()))
    {
        ULONG dataSlotIndex;
        ULONG otherSlotIndex;

        if (slotIndex == 0)
        {
            slot0->second.canIndex = m_dwDataCanIndex;
            dataSlotIndex = 0;
            slot1->second.canIndex = m_dwNonDataCanIndex;
            otherSlotIndex = 1;
        }
        else
        {
            slot0->second.canIndex = m_dwNonDataCanIndex;
            dataSlotIndex = 1;
            slot1->second.canIndex = m_dwDataCanIndex;
            otherSlotIndex = 0;
        }

        if (!m_hashCanData.insert(std::pair<ULONG, CANDATA>(m_dwDataCanIndex, CANDATA{dataSlotIndex})).second)
        {
            EventWriteWPRegistrationPolicy_CanDataInsertionFailed(m_dwDataCanIndex, 866);
            CELL_ASSERT(FALSE);
        }
        if (!m_hashCanData.insert(std::pair<ULONG, CANDATA>(m_dwNonDataCanIndex, CANDATA{otherSlotIndex})).second)
        {
            EventWriteWPRegistrationPolicy_CanDataInsertionFailed(m_dwNonDataCanIndex, 873);
            CELL_ASSERT(FALSE);
        }
    }
    else
    {
        if (slot0 == m_hashSlotData.end())
        {
            EventWriteWPRegistrationPolicy_SlotDataNoFound(0, 881);
        }
        if (slot1 == m_hashSlotData.end())
        {
            EventWriteWPRegistrationPolicy_SlotDataNoFound(1, 886);
        }
        FatalError(889, "Cannot find the SLOTDATA in m_hashSlotData");
    }
}

//
// A card may have an old and a new application for the same technology (SIM and
// USIM, R-UIM and CSIM). The executor gets the new one, and only for the
// technologies it supports.
//
void CWPRegistrationPolicy::ExtractUsefulLinesOfEachTechnology(ULONG slotIndex)
{
    auto slot = m_hashSlotData.find(slotIndex);
    if (slot == m_hashSlotData.end())
    {
        EventWriteWPRegistrationPolicy_SlotDataNoFound(slotIndex, 1055);
        FatalError(1056, "Cannot find the SLOTDATA in m_hashSlotData");
        return;
    }

    SLOTDATA& slotData = slot->second;
    slotData.usefulLines.clear();
    if (slotData.uiccContainer == nullptr)
    {
        return;
    }

    std::vector<CComPtr<ILine>> lines = slotData.uiccContainer->GetLines();
    if (lines.size() == 0)
    {
        return;
    }

    CComPtr<ILine> line3gpp;
    CComPtr<ILine> line3gpp2;
    ULONG supportedSystemTypes = m_canWnfStates[slotData.canIndex].m_supportedSystemTypes->m_Data;
    CELL_ASSERT(supportedSystemTypes != 0);

    for (ULONG i = 0; i < lines.size(); ++i)
    {
        RILUICCAPPTYPE type = RIL_UICCAPPTYPE_UNKNOWN;

        lines[i]->GetType(&type);
        EventWriteWPRegistrationPolicy_FoundAppInLines(slotIndex, type);
        switch (type)
        {
        case RIL_UICCAPPTYPE_MF_SIM:
            if (line3gpp == nullptr)
            {
                line3gpp = lines[i];
            }
            break;

        case RIL_UICCAPPTYPE_MF_RUIM:
            if (line3gpp2 == nullptr)
            {
                line3gpp2 = lines[i];
            }
            break;

        case RIL_UICCAPPTYPE_USIM:
        {
            RILUICCAPPTYPE foundType = RIL_UICCAPPTYPE_UNKNOWN;

            if (line3gpp != nullptr)
            {
                line3gpp->GetType(&foundType);
            }
            if ((line3gpp == nullptr) || (foundType == RIL_UICCAPPTYPE_UNKNOWN) ||
                (foundType == RIL_UICCAPPTYPE_MF_SIM))
            {
                line3gpp = lines[i];
            }
            else
            {
                CELL_ASSERT(foundType == RIL_UICCAPPTYPE_USIM);
            }
            break;
        }

        case RIL_UICCAPPTYPE_CSIM:
        {
            RILUICCAPPTYPE foundType = RIL_UICCAPPTYPE_UNKNOWN;

            if (line3gpp2 != nullptr)
            {
                line3gpp2->GetType(&foundType);
            }
            if ((line3gpp2 == nullptr) || (foundType == RIL_UICCAPPTYPE_UNKNOWN) ||
                (foundType == RIL_UICCAPPTYPE_MF_RUIM))
            {
                line3gpp2 = lines[i];
            }
            else
            {
                CELL_ASSERT(foundType == RIL_UICCAPPTYPE_CSIM);
            }
            break;
        }

        default:
            break;
        }
    }

    if ((line3gpp != nullptr) && (supportedSystemTypes & RIL_SYSTEMTYPE_3GPP))
    {
        RILUICCAPPTYPE type = RIL_UICCAPPTYPE_UNKNOWN;

        slotData.usefulLines.push_back(line3gpp);
        line3gpp->GetType(&type);
        EventWriteWPRegistrationPolicy_AppAddedToUsefulLines(slotIndex, type);
    }
    if ((line3gpp2 != nullptr) && (supportedSystemTypes & RIL_SYSTEMTYPE_CDMA))
    {
        RILUICCAPPTYPE type = RIL_UICCAPPTYPE_UNKNOWN;

        slotData.usefulLines.push_back(line3gpp2);
        line3gpp2->GetType(&type);
        EventWriteWPRegistrationPolicy_AppAddedToUsefulLines(slotIndex, type);
    }
}

bool CWPRegistrationPolicy::IsSlotAffinityChanged()
{
    CELL_ASSERT(m_canContainers.size() == 2);
    CELL_ASSERT(m_slots.size() == 2);

    const CWnfPublisher<WNF_CELL_CAN_CONFIGURATION_TYPE> *configuredLines =
        m_canWnfStates[m_dwDataCanIndex].m_configuredLines.get();
    if (configuredLines->m_fPublished)
    {
        WNF_CELL_CAN_CONFIGURATION_TYPE configuration = configuredLines->m_Data;

        auto can = m_hashCanData.find(m_dwDataCanIndex);
        if (can == m_hashCanData.end())
        {
            EventWriteWPRegistrationPolicy_CanDataNoFound(m_dwDataCanIndex, 1087);
            FatalError(1088, "Cannot find the CANDATA in m_hashCanData");
        }
        else if (configuration.cbSize == sizeof(configuration))
        {
            return can->second.slotIndex != configuration.dwSlotIndex;
        }
    }
    return false;
}

//
// Compares the cards with those the executors were configured with last. This
// was before a restart, perhaps.
//
void CWPRegistrationPolicy::IsUiccChanged(bool *uiccChanged, bool *dataUiccUnchanged)
{
    ULONG dataCanIndex = m_dwDataCanIndex;

    *uiccChanged = false;
    *dataUiccUnchanged = true;

    for (auto& canContainer : m_canContainers)
    {
        CComPtr<ICan> can;
        ULONG canIndex = 0;

        canContainer->GetCan(&can);
        can->GetExecutorIndex(&canIndex);

        const CWnfPublisher<WNF_CELL_CAN_CONFIGURATION_TYPE> *configuredLines =
            m_canWnfStates[canIndex].m_configuredLines.get();
        if (!configuredLines->m_fPublished)
        {
            *uiccChanged = true;
            *dataUiccUnchanged = false;
            return;
        }

        WNF_CELL_CAN_CONFIGURATION_TYPE configuration = configuredLines->m_Data;
        if (configuration.cbSize != sizeof(configuration))
        {
            *uiccChanged = true;
            *dataUiccUnchanged = false;
            return;
        }

        auto slot = m_hashSlotData.find(configuration.dwSlotIndex);
        if (slot == m_hashSlotData.end())
        {
            EventWriteWPRegistrationPolicy_SlotDataNoFound(configuration.dwSlotIndex, 1177);
            FatalError(1178, "Cannot find the SLOTDATA in m_hashSlotData");
            continue;
        }

        SLOTDATA& slotData = slot->second;
        if (slotData.uiccContainer == nullptr)
        {
            BYTE noIccId[sizeof(configuration.UiccId)] = {};

            if (memcmp(noIccId, configuration.UiccId, sizeof(noIccId)) != 0)
            {
                *uiccChanged = true;
            }

            //
            // No card counts as another card, even if there was none before.
            //
            if (canIndex == m_dwDataCanIndex)
            {
                *dataUiccUnchanged = false;
            }
            continue;
        }

        bool sameUicc = false;
        if (slotData.uiccContainer->GetLines().size() != 0)
        {
            BYTE iccId[sizeof(configuration.UiccId)] = {};
            ULONG iccIdSize = sizeof(iccId);

            sameUicc = SUCCEEDED(slotData.uiccContainer->GetIccId(iccId, &iccIdSize)) &&
                       (memcmp(iccId, configuration.UiccId, iccIdSize) == 0);
        }

        if (!sameUicc)
        {
            *uiccChanged = true;
            if (canIndex == m_dwDataCanIndex)
            {
                *dataUiccUnchanged = false;
            }
        }
        else if (slotData.appFetchDone && (slotData.hasRuimApp != (configuration.fVirtualCard == TRUE)))
        {
            *uiccChanged = true;
            if (canIndex == dataCanIndex)
            {
                *dataUiccUnchanged = false;
            }
        }
    }
}
