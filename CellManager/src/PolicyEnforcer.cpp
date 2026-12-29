/*++

Module Name:

    PolicyEnforcer.cpp

Abstract:

    Turns slots and applications of SIM cards off as the operator demands.

--*/

#include "pch.h"
#include "PolicyEnforcer.h"
#include "CellularModemContainer.h"
#include "Diagnostics.h"
#include "WPRegistrationPolicy.h"

namespace
{
//
// What the operator says about networks a SIM card may be of. The values are
// those of the event.
//
enum SIMPERSOLOCK : ULONG
{
    SimPersoLockNone = 0,
    SimPersoLockAllowList = 1,      // only those in CardAllowList
    SimPersoLockBlockList = 2       // all but those in CardBlockList
};

//
// The modem reports this if the slot has the wanted state already.
//
const HRESULT SLOT_POWER_STATE_UNCHANGED = (HRESULT)0x81010010;

std::unique_ptr<WCHAR[]> CopyList(PCWSTR list)
{
    size_t size = wcslen(list) + 1;
    std::unique_ptr<WCHAR[]> copy(new WCHAR[size]);

    StringCchCopyW(copy.get(), size, list);
    return copy;
}
}

CPolicyEnforcer::CPolicyEnforcer(
    CWPRegistrationPolicy *registrationPolicy,
    std::vector<CComPtr<ISlot>> slots,
    ICan *can,
    std::shared_ptr<CellManager::CSettings>& settings) :
    m_refCount(1),
    m_unknown24(false),
    m_can(can),
    m_settings(settings),
    m_slots(slots),
    m_registrationPolicy(registrationPolicy),
    m_cardLockChecked(false),
    m_slotTurnedOff(false),
    m_slotIndex(0),
    m_mcc(0),
    m_mnc(0),
    m_imsi{}
{
}

CPolicyEnforcer::~CPolicyEnforcer()
{
}

HRESULT CPolicyEnforcer::QueryInterface(REFIID riid, void **object)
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

ULONG CPolicyEnforcer::AddRef()
{
    return InterlockedIncrement(&m_refCount);
}

ULONG CPolicyEnforcer::Release()
{
    ULONG refCount = InterlockedDecrement(&m_refCount);
    if (refCount == 0)
    {
        delete this;
    }
    return refCount;
}

void CPolicyEnforcer::SetConfiguredLines(std::vector<CComPtr<ILine>> lines)
{
    m_lines = lines;
    m_unknown24 = false;
    if (m_lines.size() != 0)
    {
        m_can->RegisterForCanStateChanges(this);
    }
}

HRESULT CPolicyEnforcer::OnCanStateChange(CANSTATES state, ICan *)
{
    if (state != CAN_STATE_IDLE)
    {
        EventWriteCPolicy_CanStateNotIdle(state);
        return E_PENDING;
    }

    //
    // Once is enough. The lines are there now, so wait for the PIN.
    //
    m_can->UnregisterForCanStateChanges(this);
    if (m_lines.size() != 0)
    {
        RILUICCAPPTYPE type = RIL_UICCAPPTYPE_UNKNOWN;

        m_lines[0]->GetType(&type);
        if ((type == RIL_UICCAPPTYPE_MF_SIM) || (type == RIL_UICCAPPTYPE_USIM))
        {
            m_lines[0]->RegisterForPinStateChange(this);
        }
    }
    else
    {
        CELL_ASSERT(FALSE);
    }
    return S_OK;
}

HRESULT CPolicyEnforcer::OnUICCPinLockStateChange(RILUICCLOCKSTATE *lockState, IUICCApp *uiccApp)
{
    bool unlocked = false;
    ULONG slotIndex = 0;
    CComPtr<ILine> line;

    if (lockState->dwParams & RIL_PARAM_UICCLOCKSTATE_LOCKSTATE)
    {
        if ((lockState->dwLockState == RIL_UICCLOCKSTATE_NONE) ||
            (lockState->dwLockState & RIL_UICCLOCKSTATE_VERIFIED))
        {
            unlocked = true;
        }
    }

    if (m_lines.size() != 0)
    {
        m_lines[0]->GetSlotIndex(&slotIndex);
    }
    else
    {
        CELL_ASSERT(FALSE);
    }
    m_registrationPolicy->OnPinStateKnown(slotIndex, unlocked);

    if (uiccApp != nullptr)
    {
        uiccApp->QueryInterface(__uuidof(ILine), (void **)&line);
        if ((line != nullptr) && unlocked)
        {
            //
            // The IMSI can only be read now.
            //
            line->GetIMSI(this, 0);
        }
    }
    return S_OK;
}

HRESULT CPolicyEnforcer::OnGetIMSICompletion(HRESULT result, RILIMSI *const imsi, LONG64)
{
    if (FAILED(result))
    {
        HandleGetIMSICompletionOnFailure();
    }
    else
    {
        HandleGetIMSICompletionOnSuccess(imsi);
    }
    return S_OK;
}

void CPolicyEnforcer::HandleGetIMSICompletionOnFailure()
{
    //
    // Cards of China Telecom have a SIM application without IMSI next to the
    // R-UIM application. Only the second is of use.
    //
    EventWriteCPolicy_CT_RUIM_Detected();
    if (m_lines.size() == 2)
    {
        ULONG canIndex = 0;
        ULONG slotIndex = 0;

        m_lines.erase(m_lines.begin());
        m_can->GetExecutorIndex(&canIndex);
        if (m_lines.size() != 0)
        {
            m_lines[0]->GetSlotIndex(&slotIndex);
        }
        else
        {
            CELL_ASSERT(FALSE);
        }
        m_registrationPolicy->ConfigureCan(canIndex, slotIndex, m_lines, false, false, false);
    }
}

void CPolicyEnforcer::HandleGetIMSICompletionOnSuccess(RILIMSI *const imsi)
{
    const DWORD networkParams = RIL_PARAM_IMSI_MCC | RIL_PARAM_IMSI_MNC;

    m_mcc = 0;
    m_mnc = 0;
    if ((imsi->dwParams & networkParams) != networkParams)
    {
        return;
    }

    m_mcc = imsi->dwMcc;
    m_mnc = imsi->dwMnc;
    if (imsi->dwParams & RIL_PARAM_IMSI_IMSI)
    {
        memcpy(m_imsi, imsi->wszImsi, sizeof(m_imsi));
    }
    else
    {
        ZeroMemory(m_imsi, sizeof(m_imsi));
    }

    std::unique_ptr<WCHAR[]> preferredProviders = m_settings->GetPreferredDataProviderList();
    EnforceSprintCardLock();
    if (m_settings->GetPreferredDataProviderList() != nullptr)
    {
        ULONG slotIndex = 0;

        EventWriteWPRegistrationPolicy_PreferredDataProviderKeyValue(
            m_settings->GetPreferredDataProviderList().get());
        if (m_lines.size() != 0)
        {
            m_lines[0]->GetSlotIndex(&slotIndex);
        }
        else
        {
            CELL_ASSERT(FALSE);
        }
        m_registrationPolicy->ConfigureDataAffinityOnImsiDetection(
            slotIndex, ExistInList(m_settings->GetPreferredDataProviderList().get(), m_mcc, m_mnc));
    }
    EnforceDisabledApps();
}

void CPolicyEnforcer::EnforceDisabledApps()
{
    ULONG slotIndex = 0;
    PWSTR data = nullptr;
    std::unique_ptr<WCHAR[]> disabledApps;

    m_lines[0]->GetSlotIndex(&slotIndex);
    if (CellManager::CSettings::_GetRegistryString(
            REG_ROOT_PATH_CELLULAR_SETTINGS,
            L"DeviceSpecific",
            CellManager::CSettings::GetSlotSpecificValue(L"DisableAppsList", slotIndex).c_str(),
            &data) != 0)
    {
        disabledApps.reset(data);
    }
    RemoveDisabledApps(disabledApps.get(), slotIndex);
}

//
// The list has values of RILUICCAPPTYPE, separated by commas.
//
void CPolicyEnforcer::RemoveDisabledApps(PCWSTR disabledApps, ULONG slotIndex)
{
    RILUICCAPPTYPE type = RIL_UICCAPPTYPE_UNKNOWN;
    ULONG canIndex = 0;
    ULONG removed = 0;

    if (disabledApps == nullptr)
    {
        return;
    }

    m_can->GetExecutorIndex(&canIndex);
    for (auto line = m_lines.begin(); line != m_lines.end();)
    {
        bool disabled = false;
        PWSTR context = nullptr;

        (*line)->GetType(&type);
        std::unique_ptr<WCHAR[]> list = CopyList(disabledApps);
        for (PWSTR token = wcstok_s(list.get(), L",", &context); token != nullptr;
             token = wcstok_s(nullptr, L",", &context))
        {
            if (_wtoi(token) == type)
            {
                disabled = true;
                break;
            }
        }

        if (disabled)
        {
            EventWriteCPolicy_DisabledApp_Detected(type, slotIndex, canIndex);
            ++removed;
            line = m_lines.erase(line);
        }
        else
        {
            ++line;
        }
    }

    if (removed != 0)
    {
        m_registrationPolicy->ConfigureCan(canIndex, slotIndex, m_lines, false, false, false);
    }
}

void CPolicyEnforcer::EnforceSprintCardLock()
{
    ULONG mcc = m_mcc;
    ULONG mnc = m_mnc;
    PCWSTR imsi = (m_imsi[0] != L'\0') ? m_imsi : nullptr;
    SIMPERSOLOCK cardLock = SimPersoLockNone;
    ULONG value;
    ULONG slotIndex = 0;
    bool locked = false;

    if (CellManager::CSettings::_GetRegistryMVSettingDWORD(imsi, L"CardLock", &value) == ERROR_SUCCESS)
    {
        if (value == 0)
        {
            cardLock = SimPersoLockAllowList;
        }
        else if (value == 1)
        {
            cardLock = SimPersoLockBlockList;
        }
    }
    EventWriteCPolicy_SprintSimPersoLock(cardLock);

    if (cardLock == SimPersoLockAllowList)
    {
        //
        // Without a list no card is allowed.
        //
        std::unique_ptr<WCHAR[]> allowList =
            CellManager::CSettings::GetSimPersoListWithImsi(imsi, L"CardAllowList");
        if (ExistInList(allowList.get(), mcc, mnc))
        {
            EventWriteCPolicy_SprintFoundinAllowList(mcc, mnc);
        }
        else
        {
            locked = true;
        }
    }
    else if (cardLock == SimPersoLockBlockList)
    {
        std::unique_ptr<WCHAR[]> blockList =
            CellManager::CSettings::GetSimPersoListWithImsi(imsi, L"CardBlockList");
        if (ExistInList(blockList.get(), mcc, mnc))
        {
            EventWriteCPolicy_SprintFoundinBlockList(mcc, mnc);
            locked = true;

            //
            // A country can be blocked with single networks left out.
            //
            std::unique_ptr<WCHAR[]> allowList =
                CellManager::CSettings::GetSimPersoListWithImsi(imsi, L"CardAllowList");
            if (ExistInList(allowList.get(), mcc, mnc))
            {
                EventWriteCPolicy_SprintFoundinAllowList(mcc, mnc);
                locked = false;
            }
        }
    }

    m_lines[0]->GetSlotIndex(&slotIndex);
    CELL_ASSERT(slotIndex < m_slots.size());
    m_slots[slotIndex]->SetPowerState(!locked, this, 0);
    m_slotTurnedOff = locked;
    m_cardLockChecked = true;
    m_slotIndex = slotIndex;
}

void CPolicyEnforcer::ReenforcePolicy()
{
    EventWriteCPolicy_CheckReenforcePolicy(m_cardLockChecked, m_slotTurnedOff, m_slotIndex, (ULONG)m_lines.size());
    if (m_cardLockChecked)
    {
        if (m_slotTurnedOff)
        {
            //
            // The card is read again and then checked against the new settings.
            //
            m_slots[m_slotIndex]->SetPowerState(TRUE, this, 0);
        }
        else if (m_lines.size() != 0)
        {
            EnforceSprintCardLock();
        }
    }
}

bool CPolicyEnforcer::ExistInList(PCWSTR list, ULONG mcc, ULONG mnc)
{
    PWSTR context = nullptr;

    if (list == nullptr)
    {
        return false;
    }

    std::unique_ptr<WCHAR[]> copy = CopyList(list);
    for (PWSTR token = wcstok_s(copy.get(), L",", &context); token != nullptr;
         token = wcstok_s(nullptr, L",", &context))
    {
        ULONG tokenMcc = 0;
        WCHAR tokenMnc[4] = {};

        if ((swscanf_s(token, L"%d:%s", (int *)&tokenMcc, tokenMnc, (unsigned)ARRAYSIZE(tokenMnc)) == 2) &&
            (tokenMcc == mcc) &&
            ((tokenMnc[0] == L'*') || ((ULONG)_wtoi(tokenMnc) == mnc)))
        {
            return true;
        }
    }
    return false;
}

HRESULT CPolicyEnforcer::OnSlotSetPowerCompletion(HRESULT result, LONG64)
{
    CELL_ASSERT(SUCCEEDED(result) || (result == SLOT_POWER_STATE_UNCHANGED));
    return S_OK;
}
