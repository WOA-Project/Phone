/*++

Module Name:

    WwanHelper.cpp

Abstract:

    Data and roaming switches of the WWAN service.

--*/

#include "pch.h"
#include "WwanHelper.h"

namespace
{
//
// The states of all profile sets of an interface. The WWAN service allocates
// the list.
//
class ProfileSetStates
{
public:
    ULONG Query(const GUID& interfaceId, WWAN_INTF_OPCODE opcode)
    {
        BYTE *data = nullptr;
        ULONG error = WwanSapQueryInterface(nullptr, &interfaceId, opcode, &m_size, &data, nullptr, nullptr);

        m_data.reset(data);
        return error;
    }

    bool IsValid() const
    {
        //
        // An empty list is not valid either.
        //
        return (m_size >= sizeof(WWAN_PROFILE_SET_STATE_LIST)) &&
               ((ULONG64)sizeof(WWAN_PROFILE_SET_STATE) * (ULONG)(List()->count - 1) <= m_size);
    }

    const WWAN_PROFILE_SET_STATE_LIST *List() const
    {
        return (const WWAN_PROFILE_SET_STATE_LIST *)m_data.get();
    }

private:
    std::unique_ptr<BYTE> m_data;
    ULONG m_size = 0;
};
}

HRESULT CWwanHelper::getModemEntry(const WWAN_MODEM_ENTRY **modemEntry)
{
    if (m_modemList == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }

    for (ULONG i = 0; i < m_modemList->count; ++i)
    {
        const WWAN_MODEM_ENTRY *entry = &m_modemList->entries[i];

        if (IsEqualGUID(entry->modemId, m_modemId))
        {
            *modemEntry = entry;
            CELL_ASSERT(entry->executorCount != 0);
            return S_OK;
        }
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT CWwanHelper::RestoreLastDataEnabledState(ULONG canCount)
{
    const WWAN_MODEM_ENTRY *modemEntry = nullptr;

    HRESULT hr = getModemEntry(&modemEntry);
    if (FAILED(hr))
    {
        return hr;
    }
    if (canCount != modemEntry->executorCount)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }

    for (ULONG i = 0; i < modemEntry->executorCount; ++i)
    {
        ULONG error = WwanSapSetInterface(
            nullptr, &modemEntry->interfaceIds[i], WWAN_INTF_OPCODE_PROFILE_SET_ENABLEMENT, 0, nullptr, nullptr,
            nullptr, TRUE);
        if (error != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(error);
        }
    }
    return S_OK;
}

HRESULT CWwanHelper::SetDataEnabledState(bool enabled, bool dualSlot, ULONG canIndex)
{
    const WWAN_MODEM_ENTRY *modemEntry = nullptr;

    HRESULT hr = getModemEntry(&modemEntry);
    if (FAILED(hr))
    {
        return hr;
    }
    if (dualSlot && (modemEntry->executorCount < 2))
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    if (canIndex >= modemEntry->executorCount)
    {
        return E_INVALIDARG;
    }

    WWAN_PROFILE_SET_STATE state = {WWAN_PROFILE_SET_GUID_INTERNET_AO, FALSE};
    for (ULONG i = 0; i < modemEntry->executorCount; ++i)
    {
        //
        // Only one executor has data, all others go off.
        //
        state.state = (i == canIndex) ? enabled : FALSE;
        ULONG error = WwanSapSetInterface(
            nullptr, &modemEntry->interfaceIds[i], WWAN_INTF_OPCODE_PROFILE_SET_ENABLEMENT, sizeof(state),
            (const BYTE *)&state, nullptr, nullptr, FALSE);
        if (error != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(error);
        }
    }
    return S_OK;
}

HRESULT CWwanHelper::GetDataEnabledState(bool& enabled, bool dualSlot)
{
    const WWAN_MODEM_ENTRY *modemEntry = nullptr;

    HRESULT hr = getModemEntry(&modemEntry);
    if (FAILED(hr))
    {
        return hr;
    }

    enabled = false;
    if (dualSlot && (modemEntry->executorCount < 2))
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }

    for (ULONG i = 0; i < modemEntry->executorCount; ++i)
    {
        ProfileSetStates states;

        ULONG error = states.Query(modemEntry->interfaceIds[i], WWAN_INTF_OPCODE_PROFILE_SET_ENABLEMENT);
        if ((error != ERROR_SUCCESS) || !states.IsValid())
        {
            //
            // A list that is not valid is no error.
            //
            return HRESULT_FROM_WIN32(error);
        }

        for (ULONG j = states.List()->count; j > 0; --j)
        {
            const WWAN_PROFILE_SET_STATE& state = states.List()->states[j - 1];

            if (IsEqualGUID(state.profileSet, WWAN_PROFILE_SET_GUID_INTERNET_AO) ||
                IsEqualGUID(state.profileSet, WWAN_PROFILE_SET_GUID_ALL_HOST_PROFILES))
            {
                enabled = (state.state != 0);
                break;
            }
        }
        if (enabled)
        {
            break;
        }
    }
    return S_OK;
}

HRESULT CWwanHelper::SetExecutorDataRoamingState(ULONG canIndex, bool dualSlot, CellularDataRoamingSetting setting)
{
    const WWAN_MODEM_ENTRY *modemEntry = nullptr;
    WWAN_PROFILE_SET_STATE state = {WWAN_PROFILE_SET_GUID_INTERNET_AO, 0};

    HRESULT hr = getModemEntry(&modemEntry);
    if (FAILED(hr))
    {
        return hr;
    }
    if (dualSlot && (modemEntry->executorCount < 2))
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    if (canIndex >= modemEntry->executorCount)
    {
        return E_INVALIDARG;
    }

    switch (setting)
    {
    case NoRoaming:
        state.state = 0;
        break;

    case RoamingDomesticOnly:
        state.state = 1;
        break;

    case RoamingAllowed:
        state.state = 2;
        break;

    default:
        return E_INVALIDARG;
    }

    return HRESULT_FROM_WIN32(WwanSapSetInterface(
        nullptr, &modemEntry->interfaceIds[canIndex], WWAN_INTF_OPCODE_PROFILE_SET_ROAM_CONTROL, sizeof(state),
        (const BYTE *)&state, nullptr, nullptr, FALSE));
}

HRESULT CWwanHelper::GetExecutorDataRoamingState(ULONG canIndex, bool dualSlot, CellularDataRoamingSetting& setting)
{
    const WWAN_MODEM_ENTRY *modemEntry = nullptr;
    ProfileSetStates states;
    ULONG roamControl = 0;

    setting = NoRoaming;

    HRESULT hr = getModemEntry(&modemEntry);
    if (FAILED(hr))
    {
        return hr;
    }
    if (dualSlot && (modemEntry->executorCount < 2))
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    if (canIndex >= modemEntry->executorCount)
    {
        return E_INVALIDARG;
    }

    ULONG error = states.Query(modemEntry->interfaceIds[canIndex], WWAN_INTF_OPCODE_PROFILE_SET_ROAM_CONTROL);
    if ((error != ERROR_SUCCESS) || !states.IsValid())
    {
        return HRESULT_FROM_WIN32(error);
    }

    for (ULONG i = 0; i < states.List()->count; ++i)
    {
        const WWAN_PROFILE_SET_STATE& state = states.List()->states[i];

        if (IsEqualGUID(state.profileSet, WWAN_PROFILE_SET_GUID_INTERNET_AO))
        {
            roamControl = state.state;
        }
    }

    switch (roamControl)
    {
    case 0:
        setting = NoRoaming;
        return S_OK;

    case 1:
        setting = RoamingDomesticOnly;
        return S_OK;

    case 2:
        setting = RoamingAllowed;
        return S_OK;

    default:
        return E_INVALIDARG;
    }
}

void CPhoneHelper::ShowPhoneUI(ULONG slotIndex)
{
    WNF_STATE_NAME stateName = {};
    std::unique_ptr<CWnfPublisher<ULONG>> simSec;

    if (slotIndex == 0)
    {
        stateName = WNF_CELL_UICC_SIMSEC_SLOT0;
    }
    else if (slotIndex == 1)
    {
        stateName = WNF_CELL_UICC_SIMSEC_SLOT1;
    }
    CWnfPublisher<ULONG>::LoadOrCreate(simSec, &stateName, L"DWORD");

    //
    // The phone app only watches for a change, the number means nothing.
    //
    simSec->Publish(simSec->m_Data + 1);
    EventWriteCPhoneHelper_PublishingSimSecWnfState(slotIndex);
}
