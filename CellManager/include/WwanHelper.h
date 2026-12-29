/*++

Module Name:

    WwanHelper.h

Abstract:

    Data and roaming switches of the WWAN service.

--*/

#pragma once

#include "WwanTypes.h"

class CWwanHelper
{
public:
    explicit CWwanHelper(REFGUID modemId) : m_modemId(modemId)
    {
    }

    //
    // The number of executors has to be the one the WWAN service knows.
    //
    HRESULT RestoreLastDataEnabledState(ULONG canCount);

    HRESULT SetDataEnabledState(bool enabled, bool dualSlot, ULONG canIndex);
    HRESULT GetDataEnabledState(bool& enabled, bool dualSlot);
    HRESULT SetExecutorDataRoamingState(ULONG canIndex, bool dualSlot, CellularDataRoamingSetting setting);
    HRESULT GetExecutorDataRoamingState(ULONG canIndex, bool dualSlot, CellularDataRoamingSetting& setting);

    //
    // Fails with ERROR_NOT_READY before the WWAN service has told its modems
    // and with ERROR_NOT_FOUND if this one is not among them.
    //
    HRESULT getModemEntry(const WWAN_MODEM_ENTRY **modemEntry);

    void SetModemList(std::unique_ptr<WWAN_MODEM_LIST> modemList) { m_modemList = std::move(modemList); }

private:
    GUID m_modemId;                                 // 0x00
    std::unique_ptr<WWAN_MODEM_LIST> m_modemList;   // 0x10
};

class CPhoneHelper
{
public:
    //
    // Has the phone app ask for the PIN of the SIM card.
    //
    void ShowPhoneUI(ULONG slotIndex);
};
