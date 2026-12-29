/*++

Module Name:

    CellularModemContainerSlots.cpp

Abstract:

    The slots of a modem.

--*/

#include "pch.h"
#include "CellularModemContainer.h"
#include "WPRegistrationPolicy.h"

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnSlotAdded(ISlot *slot, ICellularModem *modem)
{
    slot->AddRef();
    modem->AddRef();
    EnqueueEvent(ModemEvent_SlotAdded, slot, modem);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnSlotAdded(ISlot *slot, ICellularModem *modem)
{
    CComPtr<ISlot> spSlot;
    CComPtr<ICellularModem> spModem;
    spSlot.Attach(slot);
    spModem.Attach(modem);

    ULONG slotIndex;

    m_vSlots.push_back(std::unique_ptr<CSlotContainer>(new (std::nothrow) CSlotContainer(slot)));

    ULONG modemIndex = Dispatch_GetIndex();
    slot->GetSlotIndex(&slotIndex);
    EventWriteCellularModemContainer_OnSlotAdded(slotIndex, modemIndex);
    CELL_ASSERT(m_vSlots.size() - 1 == slotIndex);

    WNF_CELL_MODEM_CONFIG_TYPE& modemConfig = m_modemWnfStates.m_modemConfig->m_Data;
    if (slotIndex >= CELL_MAX_SLOTS)
    {
        CELL_ASSERT(FALSE);
        return;
    }
    if (slotIndex >= modemConfig.SlotCount)
    {
        modemConfig.SlotCount = slotIndex + 1;
    }

    //
    // A configuration left by another version has another size and is not used.
    //
    WNF_STATE_NAME& configName = modemConfig.SlotConfig[slotIndex];
    if ((configName.Data[0] != 0) && (configName.Data[1] != 0))
    {
        ULONG oldConfigSize = 0;
        std::unique_ptr<BYTE[]> oldConfig(new (std::nothrow) BYTE[sizeof(WNF_CELL_SLOT_CONFIG_TYPE)]);

        WnfRepository::_ReadValue(
            configName, oldConfig.get(), sizeof(WNF_CELL_SLOT_CONFIG_TYPE), oldConfigSize, nullptr);
        if (oldConfigSize != sizeof(WNF_CELL_SLOT_CONFIG_TYPE))
        {
            configName = {};
        }
    }

    SlotWnfStates& states = m_slotWnfStates[slotIndex];
    CWnfPublisher<WNF_CELL_SLOT_CONFIG_TYPE>::LoadOrCreate(
        states.m_slotConfig, &configName, L"WNF_CELL_SLOT_CONFIG_TYPE");

    //
    // The states of the first two slots have fixed names.
    //
    WNF_CELL_SLOT_CONFIG_TYPE& config = states.m_slotConfig->m_Data;
    if (slotIndex == 0)
    {
        if (modemIndex == 1)
        {
            config.UiccStatus = WNF_CELL_UICC_STATUS_SLOT0;
            config.UiccStatusDetails = WNF_CELL_UICC_STATUS_DETAILS_SLOT0;
            config.PreferredLanguages = WNF_CELL_PREFERRED_LANGUAGES_SLOT0;
            config.UiccPinState = WNF_CELL_UICC_PIN_STATE_SLOT0;
        }
    }
    else if (slotIndex == 1)
    {
        config.UiccStatus = WNF_CELL_UICC_STATUS_SLOT1;
        config.UiccStatusDetails = WNF_CELL_UICC_STATUS_DETAILS_SLOT1;
        config.PreferredLanguages = WNF_CELL_PREFERRED_LANGUAGES_SLOT1;
        config.UiccPinState = WNF_CELL_UICC_PIN_STATE_SLOT1;
    }

    CWnfPublisher<WNF_CELL_UICC_STATUS_TYPE>::LoadOrCreate(
        states.m_uiccStatus, &config.UiccStatus, L"WNF_CELL_UICC_STATUS_TYPE");
    CWnfPublisher<WNF_CELL_UICC_STATUS_DETAILS_TYPE>::LoadOrCreate(
        states.m_uiccStatusDetails, &config.UiccStatusDetails, L"WNF_CELL_UICC_STATUS_DETAILS_TYPE");
    CWnfPublisher<WNF_CELL_PREFERRED_LANGUAGES_TYPE>::LoadOrCreate(
        states.m_preferredLanguages, &config.PreferredLanguages, L"WNF_CELL_PREFERRED_LANGAUAGES_TYPE");
    CWnfPublisher<WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE>::LoadOrCreate(
        states.m_uiccPinStateDetails, &config.UiccPinState, L"WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE");

    states.m_slotConfig->Publish();
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnSlotRemoved(ISlot *slot, ICellularModem *modem)
{
    slot->AddRef();
    modem->AddRef();
    EnqueueEvent(ModemEvent_SlotRemoved, slot, modem);
    return S_OK;
}

//
// Slots go away only together, with their modem.
//
void CCellularModemContainer::Dispatch_OnSlotRemoved(ISlot *slot, ICellularModem *modem)
{
    CComPtr<ISlot> spSlot;
    CComPtr<ICellularModem> spModem;
    spSlot.Attach(slot);
    spModem.Attach(modem);

    ULONG slotIndex;

    m_vSlots.clear();
    slot->GetSlotIndex(&slotIndex);
    EventWriteCellularModemContainer_OnSlotRemoved(slotIndex, Dispatch_GetIndex());

    if (m_pRegistrationPolicy != nullptr)
    {
        m_pRegistrationPolicy->Release();
        m_pRegistrationPolicy = nullptr;
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnSlotExistenceDone(ICellularModem *modem)
{
    modem->AddRef();
    EnqueueEvent(ModemEvent_SlotExistenceDone, modem);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnSlotExistenceDone(ICellularModem *modem)
{
    CComPtr<ICellularModem> spModem;
    spModem.Attach(modem);

    for (auto& slot : m_vSlots)
    {
        slot->m_spSlot->RegisterForChanges(this);
    }
    if (m_modemWnfStates.m_modemConfig != nullptr)
    {
        m_modemWnfStates.m_modemConfig->Publish();
    }
    EventWriteCellularModemContainer_OnSlotExistanceDone();
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnSlotStateChanged(RILUICCSLOTSTATE state, ISlot *slot)
{
    slot->AddRef();
    EnqueueEvent(ModemEvent_SlotStateChanged, (void *)(ULONG_PTR)(ULONG)state, slot);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnSlotStateChanged(RILUICCSLOTSTATE state, ISlot *slot)
{
    CComPtr<ISlot> spSlot;
    spSlot.Attach(slot);

    ULONG slotIndex = 0;

    slot->GetSlotIndex(&slotIndex);
    EventWriteCellularModemContainer_OnSlotStateChange(Dispatch_GetIndex(), slotIndex, state);

    if (slotIndex < CELL_MAX_SLOTS)
    {
        WNF_CELL_UICC_STATUS_TYPE status;

        switch (state)
        {
        case RIL_UICCSLOT_OFF_EMPTY:
        case RIL_UICCSLOT_OFF:
        case RIL_UICCSLOT_EMPTY:
        case RIL_UICCSLOT_NOT_READY:
            status = WNF_CELL_UICC_STATUS_NOT_AVAILABLE;
            break;

        case RIL_UICCSLOT_ACTIVE:
            //
            // The applications of the card tell the rest.
            //
            return;

        default:
            status = WNF_CELL_UICC_STATUS_UNKNOWN;
            break;
        }

        if (m_slotWnfStates[slotIndex].m_uiccStatus != nullptr)
        {
            EventWriteCellularModemContainer_UICCSlotLockStateChange(slotIndex, status);
            m_slotWnfStates[slotIndex].m_uiccStatus->Publish(status);
        }
    }

    if (!m_fUiccAppsFetched)
    {
        return;
    }

    if (state == RIL_UICCSLOT_NOT_READY)
    {
        m_vSlots[slotIndex]->m_fUiccChanged = true;
    }
    else if ((state != RIL_UICCSLOT_ACTIVE) && (m_pRegistrationPolicy != nullptr))
    {
        //
        // The card is gone. Nobody has to choose a mode for it anymore.
        //
        for (ULONG canIndex = 0; canIndex < m_vCanContainers.size(); canIndex++)
        {
            WNF_CELL_CAN_CONFIGURATION_TYPE lines = m_canWnfStates[canIndex].m_configuredLines->m_Data;

            if (lines.dwSlotIndex == slotIndex)
            {
                EmbeddedDispatch_StopModeSuggestionTimer(canIndex, TRUE);
                break;
            }
        }

        if (slotIndex < CELL_MAX_SLOTS)
        {
            m_slotWnfStates[slotIndex].m_uiccStatusDetails->Publish(WNF_CELL_UICC_STATUS_DETAILS_TYPE{});
            m_slotWnfStates[slotIndex].m_uiccPinStateDetails->Publish(
                WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE{RIL_UICCKEYREF_NEV, 0, 0});
        }

        CELL_ASSERT(slotIndex < m_vSlots.size());
        m_vSlots[slotIndex]->m_fUiccChanged = false;
        m_pRegistrationPolicy->ConfigureCans(
            m_vCanContainers, m_hashUICCs, false, SlotAffinityForInternetData_Automatic, false);
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnFirstSnapshotDone(ISlot *slot)
{
    slot->AddRef();
    EnqueueEvent(ModemEvent_FirstSnapshotDone, slot);
    return S_OK;
}

//
// It is known now whether there is a card in the slot. When this is known of all
// slots, the applications of the cards come next.
//
void CCellularModemContainer::Dispatch_OnFirstSnapshotDone(ISlot *slot)
{
    CComPtr<ISlot> spSlot;
    spSlot.Attach(slot);

    if (m_fShuttingDown)
    {
        return;
    }

    ULONG slotIndex;

    slot->GetSlotIndex(&slotIndex);
    CELL_ASSERT(slotIndex < m_vSlots.size());
    m_vSlots[slotIndex]->m_fFirstSnapshotDone = true;

    bool hasUicc = false;
    for (auto& entry : m_hashUICCs)
    {
        ULONG uiccSlotIndex = (ULONG)-1;

        entry.second->m_uicc->GetSlotIndex(&uiccSlotIndex);
        if (uiccSlotIndex == slotIndex)
        {
            hasUicc = true;
            break;
        }
    }
    if (!hasUicc)
    {
        RILUICCATRINFO noAtr = {};

        EmbeddedDispatch_PublishATRForSlot(slotIndex, &noAtr);
    }

    for (auto& other : m_vSlots)
    {
        if (!other->m_fFirstSnapshotDone)
        {
            return;
        }
    }

    if (CellService::WnfSubscribeHelper *subscription = m_spWwanObjectListSubscription)
    {
        subscription->Start(this);
    }

    if (m_pRegistrationPolicy == nullptr)
    {
        std::vector<CComPtr<ISlot>> slots;

        for (auto& other : m_vSlots)
        {
            slots.push_back(CComPtr<ISlot>(other->m_spSlot));
        }
        m_pRegistrationPolicy = new (std::nothrow)
            CWPRegistrationPolicy(slots, m_spSettings, m_canWnfStates, m_dataCanIndex, this);
    }

    if (!m_hashUICCs.empty())
    {
        for (auto& entry : m_hashUICCs)
        {
            CELL_ASSERT(!entry.second->m_fetchStarted);
            entry.second->m_fetchStarted = true;
            entry.second->m_uicc->RegisterForChanges(this);
        }
    }
    else
    {
        //
        // No card, so nothing to wait for.
        //
        m_fUiccAppsFetched = true;
        SetStateValue(L"CopyApnSettingsFromCmService", 0);
        EventWriteApnUpdate_Stops();

        if (m_pRegistrationPolicy != nullptr)
        {
            m_pRegistrationPolicy->ConfigureCans(
                m_vCanContainers, m_hashUICCs, false, SlotAffinityForInternetData_Automatic, false);
        }
        else
        {
            CELL_ASSERT(m_vCans.empty());
        }
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnGetATRCompletion(
    HRESULT result, RILUICCATRINFO *atrInfo, LONG64 context)
{
    RILUICCATRINFO *copy = new (std::nothrow) RILUICCATRINFO();

    if ((ULONG)context >= CELL_MAX_CANS)
    {
        EventWriteCellularModemContainer_InvalidSlotIndexOnGetATRCompletion((ULONG)context);
        return E_FAIL;
    }

    if (FAILED(result) || (atrInfo == nullptr))
    {
        *copy = {};
    }
    else
    {
        memcpy_s(copy, sizeof(*copy), atrInfo, sizeof(*atrInfo));
    }
    EnqueueEvent(ModemEvent_AtrRead, (void *)(LONG_PTR)result, copy, (void *)context);
    return S_OK;
}

//
// The answer to reset (ATR) of the card in a slot. Only two slots have a state
// for it.
//
HRESULT CCellularModemContainer::EmbeddedDispatch_PublishATRForSlot(ULONG slotIndex, RILUICCATRINFO *atrInfo)
{
    HRESULT hr = E_FAIL;

    if (slotIndex >= CELL_MAX_CANS)
    {
        EventWriteCellularModemContainer_InvalidSlotIndexOnGetATRCompletion(slotIndex);
        return hr;
    }

    std::unique_ptr<CWnfPublisher<RILUICCATRINFO>> publisher;
    WNF_STATE_NAME stateName = (slotIndex == 0) ? WNF_CELL_UICC_ATR_SLOT0 : WNF_CELL_UICC_ATR_SLOT1;

    hr = CWnfPublisher<RILUICCATRINFO>::LoadOrCreate(publisher, &stateName, L"WNF_CELL_UICC_ATR_TYPE");
    if (SUCCEEDED(hr))
    {
        hr = publisher->Publish(*atrInfo);
    }
    if (FAILED(hr))
    {
        CELL_ASSERT(FALSE);
    }
    else
    {
        EventWriteCellularModemContainer_UICCATRPublished(slotIndex, atrInfo->dwATRlength, atrInfo->bATR);
    }
    return hr;
}
