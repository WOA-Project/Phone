/*++

Module Name:

    WPRegistrationPolicy.h

Abstract:

    Which slot serves which executor, and which lines each of them gets.

--*/

#pragma once

#include "CanContainer.h"
#include "CellService.h"
#include "PolicyEnforcer.h"
#include "Settings.h"
#include "UICCContainer.h"

//
// Neither a slot nor an executor.
//
const ULONG INVALID_SLOT_OR_CAN_INDEX = 255;

const ULONG MAX_NUMBER_OF_CANS = 2;

//
// Not 0 as soon as the provisioning of the device has new settings of the
// operator.
//
const WNF_STATE_NAME ProvisioningCompleteState = {{0xA3BC5875, 0x0C900B29}};

//
// What happened with the SIM card of a slot since it was found.
//
enum SLOTIDENTITYSTATE : ULONG
{
    SlotIdentityUnknown = 0,
    SlotIdentityLocked = 1,
    SlotIdentityUnlocked = 2,
    SlotIdentityImsiKnown = 3
};

//
// What is known of an executor.
//
struct CANDATA
{
    ULONG slotIndex;                            // 0x00
};

//
// What is known of a slot.
//
struct SLOTDATA
{
    CUICCContainer *uiccContainer = nullptr;    // 0x00, nullptr without a card
    bool has3gppApp = false;                    // 0x08, SIM or USIM
    bool hasUsimApp = false;                    // 0x09
    bool hasRuimApp = false;                    // 0x0A
    bool has3gpp2App = false;                   // 0x0B, R-UIM or CSIM
    bool appFetchDone = false;                  // 0x0C, all applications are known
    ULONG canIndex = INVALID_SLOT_OR_CAN_INDEX; // 0x10
    std::vector<CComPtr<ILine>> usefulLines;    // 0x18
    SLOTIDENTITYSTATE identityState = SlotIdentityUnknown;  // 0x30
};

class CWPRegistrationPolicy :
    public ISetExecutorConfigCompletion,
    public IWnfNotifiable
{
public:
    CWPRegistrationPolicy(
        std::vector<CComPtr<ISlot>> slots,
        std::shared_ptr<CellManager::CSettings>& settings,
        CanWnfStates *canWnfStates,
        ULONG dataCanIndex,
        CCellularModemContainer *modemContainer);

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;

    HRESULT STDMETHODCALLTYPE OnSetExecutorConfigCompletion(
        ULONG result, RILEXECUTORCONFIG *executorConfig, LONG64 context) override;

    HRESULT STDMETHODCALLTYPE OnWnfNotification(WNF_STATE_NAME stateName, const void *buffer, ULONG bufferSize) override;

    //
    // Gives each executor a slot and its lines. Without a change of the cards
    // the last configuration is used again, unless refresh is set. force also
    // configures executors that have the right lines already.
    //
    HRESULT ConfigureCans(
        std::vector<CComPtr<ICanContainer>>& canContainers,
        std::unordered_map<IUICC *, std::unique_ptr<CUICCContainer>>& uiccContainers,
        bool refresh,
        SlotAffinityForInternetData slotAffinity,
        bool force);

    //
    // Moves data to the SIM card of the preferred provider, if this is one.
    //
    HRESULT ConfigureDataAffinityOnImsiDetection(ULONG slotIndex, bool preferredProvider);

    //
    // resetFirst takes the lines away from the executor before it gets the new
    // ones. softSwap also carries over the settings of the other executor.
    //
    HRESULT ConfigureCan(
        ULONG canIndex,
        ULONG slotIndex,
        std::vector<CComPtr<ILine>>& lines,
        bool resetFirst,
        bool softSwap,
        bool force);

    //
    // New settings of the operator are there.
    //
    void ReloadMVSetting();

    //
    // The SIM card of the slot has its PIN verified, or waits for it. Only the
    // first state counts, and only while the data provider is not decided.
    //
    void OnPinStateKnown(ULONG slotIndex, bool unlocked);

protected:
    ~CWPRegistrationPolicy();

private:
    void BuildSlotData(std::unordered_map<IUICC *, std::unique_ptr<CUICCContainer>>& uiccContainers);
    SlotAffinityForInternetData SetSlotSmartAffinity(bool dataUiccUnchanged);
    void SetSlotAffinityForInternetData(ULONG slotIndex);
    void ExtractUsefulLinesOfEachTechnology(ULONG slotIndex);
    bool IsSlotAffinityChanged();
    void IsUiccChanged(bool *uiccChanged, bool *dataUiccUnchanged);
    HRESULT ConfigureCansPerInfoFromUicc(bool resetFirst, bool softSwap, bool force);
    HRESULT ConfigureCansPerInfoFromWnf(bool force);
    bool IsIccidPreferred(ULONG slotIndex);
    bool IccidIinExistInList(PWSTR list, BYTE *iccid, ULONG iccidLength);

    static void FatalError(ULONG line, PCSTR text);

    volatile LONG m_refCount;                                       // 0x10
    std::vector<CComPtr<ICanContainer>> m_canContainers;            // 0x18
    std::unordered_map<ULONG, CANDATA> m_hashCanData;               // 0x30
    std::unordered_map<ULONG, SLOTDATA> m_hashSlotData;             // 0x70
    std::vector<CComPtr<ISlot>> m_slots;                            // 0xB0
    ULONG m_dwDataCanIndex;                                         // 0xC8
    ULONG m_dwNonDataCanIndex;                                      // 0xCC
    ULONG m_supportedSystemTypes[MAX_NUMBER_OF_CANS];               // 0xD0
    CanWnfStates *m_canWnfStates;                                   // 0xD8
    std::shared_ptr<CellManager::CSettings> m_settings;             // 0xE0
    CCellularModemContainer *m_modemContainer;                      // 0xF0
    CComPtr<CPolicyEnforcer> m_policyEnforcers[MAX_NUMBER_OF_CANS]; // 0xF8
    ULONG m_activeConfigRequests[MAX_NUMBER_OF_CANS];               // 0x108
    CComPtr<CellService::WnfSubscribeHelper> m_provisioningState;   // 0x110
    bool m_configRequestPending;                                    // 0x118
    bool m_findPreferredDataProvider;                               // 0x119
    bool m_uiccChanged;                                             // 0x11A
    bool m_dataUiccChanged;                                         // 0x11B
    bool m_lastDataEnabledState;                                    // 0x11C
};
