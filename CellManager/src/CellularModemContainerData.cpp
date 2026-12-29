/*++

Module Name:

    CellularModemContainerData.cpp

Abstract:

    Cellular data of a modem: whether it is on, which executor carries it and
    where it may roam. The WWAN service does the work.

--*/

#include "pch.h"
#include "WwanTypes.h"
#include "CellularModemContainer.h"
#include "WPRegistrationPolicy.h"

//
// More settings of an interface of the WWAN service. They take four bytes.
//
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_TRANSIENT_DATA_ENABLEMENT = (WWAN_INTF_OPCODE)0x1E;

HRESULT CCellularModemContainer::SetWwanInterface(GUID canId, WWAN_INTF_OPCODE opcode, DWORD value)
{
    ULONG canIndex = 0;

    for (auto& canContainer : m_vCanContainers)
    {
        CComPtr<ICan> can;
        GUID id;

        canContainer->GetCan(&can);
        can->GetId(&id);
        if ((id != canId) || FAILED(can->GetExecutorIndex(&canIndex)))
        {
            continue;
        }

        const WWAN_MODEM_ENTRY *modemEntry = nullptr;
        HRESULT hr = m_wwanHelper->getModemEntry(&modemEntry);
        if (SUCCEEDED(hr))
        {
            if (canIndex < modemEntry->executorCount)
            {
                hr = HRESULT_FROM_WIN32(WwanSapSetInterface(
                    nullptr, &modemEntry->interfaceIds[canIndex], opcode, sizeof(value), (const BYTE *)&value,
                    nullptr, nullptr, FALSE));
            }
            else
            {
                hr = HRESULT_FROM_WIN32(ERROR_NOT_READY);
            }
        }
        return hr;
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT CCellularModemContainer::UpdateIWLANPreferences(GUID canId, RILPSMEDIAPREFERENCE preference)
{
    return SetWwanInterface(canId, WWAN_INTF_OPCODE_IWLAN_PREFERENCE, (DWORD)preference);
}

HRESULT CCellularModemContainer::RegisterForPSRegistrationSatus(GUID canId, bool enable)
{
    return SetWwanInterface(canId, WWAN_INTF_OPCODE_PS_REGISTRATION_STATUS, enable);
}

HRESULT CCellularModemContainer::EmbeddedDispatch_SetDataEnabledState(
    bool enabled, bool showDataSimChangedArd, bool)
{
    CELL_ASSERT(IsSynchronized());

    EventWriteCellularModemContainer_WillDisableCellularData(enabled, showDataSimChangedArd, TRUE);

    ULONG canIndex = m_dataCanIndex;
    HRESULT hr = m_wwanHelper->SetDataEnabledState(enabled, IsDualSlot(), canIndex);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_SetDataEnabledStateFailed(hr, canIndex);

        //
        // Done as soon as the WWAN service has its interfaces.
        //
        m_fShowDataSimChangedArdWhenDataSet = showDataSimChangedArd;
        m_pendingDataEnabledState.reset(new (std::nothrow) bool(enabled));
        return hr;
    }

    EventWriteCellularModemContainer_SetCellularDataState(enabled);

    //
    // Only the executor changes here.
    //
    m_modemWnfStates.m_dataEnabledByUser->m_Data.CanIndex = (BYTE)canIndex;
    m_modemWnfStates.m_dataEnabledByUser->Publish();

    if (enabled)
    {
        //
        // The user has data again, there is nothing left to tell.
        //
        if (m_pDataSimChangedArd != nullptr)
        {
            m_pDataSimChangedArd->Dismiss();
            Dispatch_DataSimChangedArdCallback();
        }
        EventWriteCellService_DismissDataSimChangedArd();
    }
    else if (showDataSimChangedArd)
    {
        EmbeddedDispatch_ShowDataSimChangedARD();
    }

    m_fShowDataSimChangedArdWhenDataSet = false;
    m_pendingDataEnabledState.reset();
    return hr;
}

void CCellularModemContainer::Dispatch_SetTransientDataEnabledState(bool enabled)
{
    const WWAN_MODEM_ENTRY *modemEntry = nullptr;

    if (FAILED(m_wwanHelper->getModemEntry(&modemEntry)))
    {
        return;
    }

    DWORD value = enabled;
    for (ULONG i = 0; i < modemEntry->executorCount; i++)
    {
        ULONG error = WwanSapSetInterface(
            nullptr, &modemEntry->interfaceIds[i], WWAN_INTF_OPCODE_TRANSIENT_DATA_ENABLEMENT, sizeof(value),
            (const BYTE *)&value, nullptr, nullptr, TRUE);
        if (error != ERROR_SUCCESS)
        {
            return;
        }
    }
}

HRESULT CCellularModemContainer::EmbeddedDispatch_GetDataEnabledState(bool *enabled)
{
    CELL_ASSERT(IsSynchronized());

    if (m_modemWnfStates.m_dataEnabledByUser->m_fPublished)
    {
        *enabled = (m_modemWnfStates.m_dataEnabledByUser->m_Data.DataEnabled != 0);
        EventWriteCellularModemContainer_GetDataEnabledStateFromWnf(*enabled);
        return S_OK;
    }

    HRESULT hr = m_wwanHelper->GetDataEnabledState(*enabled, IsDualSlot());
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_GetDataEnabledStateFromWwanFailed(hr);
    }
    else
    {
        EventWriteCellularModemContainer_GetDataEnabledStateFromWwan(*enabled);
    }
    return hr;
}

HRESULT CCellularModemContainer::EmbeddedDispatch_SetDataRoamingState(ULONG canIndex, CellularDataRoamingSetting setting)
{
    CELL_ASSERT(IsSynchronized());

    HRESULT hr = m_wwanHelper->SetExecutorDataRoamingState(canIndex, IsDualSlot(), setting);
    if (FAILED(hr))
    {
        //
        // The executor keeps it until the WWAN service is ready.
        //
        EventWriteCellularModemContainer_SetDataRoamingStateFailed(hr, canIndex, setting);
        m_vCanContainers[canIndex]->SetIntendedDataRoamingStateOnWwanReady(&setting);
    }
    else
    {
        EventWriteCellularModemContainer_SetCellularDataRoamingState(canIndex, setting);
        m_vCanContainers[canIndex]->SetIntendedDataRoamingStateOnWwanReady(nullptr);
    }
    return hr;
}

HRESULT CCellularModemContainer::EmbeddedDispatch_GetDataRoamingState(ULONG canIndex, CellularDataRoamingSetting *setting)
{
    CELL_ASSERT(IsSynchronized());

    HRESULT hr = m_wwanHelper->GetExecutorDataRoamingState(canIndex, IsDualSlot(), *setting);

    //
    // Success is told with the same event, but with other arguments.
    //
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_GetDataRoamingStateFailed(hr, canIndex);
    }
    else
    {
        EventWriteCellularModemContainer_GetDataRoamingStateFailed(canIndex, *setting);
    }
    return hr;
}

//
// The WWAN service tells which interfaces its modems have. Whatever it could not
// do before is done now.
//
HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnWnfNotification(
    WNF_STATE_NAME stateName, void const *buffer, ULONG bufferSize)
{
    if (stateName == WNF_WWAN_OBJECT_LIST)
    {
        CELL_ASSERT(bufferSize >= sizeof(WWAN_MODEM_LIST));

        const WWAN_MODEM_LIST *modemList = (const WWAN_MODEM_LIST *)buffer;
        EventWriteCellularModemContainer_WwanWnfReceived(modemList->count);

        m_wwanHelper->SetModemList(std::unique_ptr<WWAN_MODEM_LIST>(new (std::nothrow) WWAN_MODEM_LIST(*modemList)));

        EmbeddedDispatch_SetDataEnabledStateOnWwanIndication();
        EmbeddedDispatch_GetAndSetDataRoamingStateOnWwanIndication();
    }
    else
    {
        EventWriteCellularModemContainer_UnexpectedWnfName(stateName.Data[0], stateName.Data[1]);
    }
    return S_OK;
}

void CCellularModemContainer::EmbeddedDispatch_SetDataEnabledStateOnWwanIndication()
{
    if (m_fShuttingDown)
    {
        return;
    }

    bool dualSlot = IsDualSlot();
    ULONG canIndex = m_dataCanIndex;

    if (m_pendingDataEnabledState != nullptr)
    {
        HRESULT hr = m_wwanHelper->SetDataEnabledState(*m_pendingDataEnabledState, dualSlot, canIndex);
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_SetDataEnabledStateFailed(hr, canIndex);
            if ((hr != HRESULT_FROM_WIN32(ERROR_NOT_READY)) && (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)))
            {
                __FatalError(
                    MODEMCONTAINER_FILE, 664,
                    "EmbeddedDispatch_SetDataEnabledStateOnWwanIndication::SetDataEnabledState() failed even though WWAN reports that it's ready",
                    GetLastError());
            }
            return;
        }

        EventWriteCellularModemContainer_SetCellularDataState(*m_pendingDataEnabledState);
        if (m_fShowDataSimChangedArdWhenDataSet)
        {
            if (!*m_pendingDataEnabledState)
            {
                EmbeddedDispatch_ShowDataSimChangedARD();
            }
            m_fShowDataSimChangedArdWhenDataSet = false;
        }
        m_pendingDataEnabledState.reset();
    }
    else
    {
        m_wwanHelper->RestoreLastDataEnabledState((ULONG)m_vCans.size());
    }

    WNF_CELL_DATA_STATE_TYPE& dataState = m_modemWnfStates.m_dataEnabledByUser->m_Data;
    bool enabled = false;

    dataState.CanIndex = (BYTE)canIndex;
    HRESULT hr = m_wwanHelper->GetDataEnabledState(enabled, dualSlot);
    if (FAILED(hr))
    {
        EventWriteCellularModemContainer_GetDataEnabledStateFromWwanFailed(hr);
    }
    else
    {
        EventWriteCellularModemContainer_GetDataEnabledStateFromWwan(enabled);
        dataState.DataEnabled = enabled;
        m_modemWnfStates.m_dataEnabledByUser->Publish();
    }
}

void CCellularModemContainer::EmbeddedDispatch_GetAndSetDataRoamingStateOnWwanIndication()
{
    if (m_fShuttingDown)
    {
        return;
    }

    bool dualSlot = IsDualSlot();
    for (ULONG i = 0; i < m_vCanContainers.size(); i++)
    {
        CellularDataRoamingSetting current = NoRoaming;
        CellularDataRoamingSetting intended = NoRoaming;

        HRESULT hr = m_wwanHelper->GetExecutorDataRoamingState(i, dualSlot, current);
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_GetDataRoamingStateFailed(hr, i);
            continue;
        }

        EventWriteCellularModemContainer_UpdateCurrRoamingState(i, current);
        m_vCanContainers[i]->SetCurrentDataRoamingState(current);

        if (FAILED(m_vCanContainers[i]->GetIntendedDataRoamingStateOnWwanReady(&intended)))
        {
            EventWriteCellularModemContainer_NoCachedIntendedRoamingState(i);
        }
        else if (intended == current)
        {
            EventWriteCellularModemContainer_SameRoamingStateNoChange(i, current);
        }
        else
        {
            hr = m_wwanHelper->SetExecutorDataRoamingState(i, dualSlot, intended);
            if (SUCCEEDED(hr))
            {
                EventWriteCellularModemContainer_SetCellularDataRoamingState(i, intended);
                m_vCanContainers[i]->SetIntendedDataRoamingStateOnWwanReady(nullptr);
            }
            else
            {
                EventWriteCellularModemContainer_SetDataRoamingStateFailed(hr, i, intended);
            }
        }
    }
}
