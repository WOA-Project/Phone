/*++

Module Name:

    PolicyEnforcer.h

Abstract:

    Turns slots and applications of SIM cards off as the operator demands.

--*/

#pragma once

#include "Settings.h"

class CPolicyEnforcer :
    public IUICCAppPinStateChange,
    public IIMSICompletion,
    public ICanStateChange,
    public ISlotSetPowerCompletion
{
public:
    CPolicyEnforcer(
        CWPRegistrationPolicy *registrationPolicy,
        std::vector<CComPtr<ISlot>> slots,
        ICan *can,
        std::shared_ptr<CellManager::CSettings>& settings);

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;

    HRESULT STDMETHODCALLTYPE OnUICCPinLockStateChange(RILUICCLOCKSTATE *lockState, IUICCApp *uiccApp) override;
    HRESULT STDMETHODCALLTYPE OnGetIMSICompletion(HRESULT result, RILIMSI *const imsi, LONG64 context) override;
    HRESULT STDMETHODCALLTYPE OnCanStateChange(CANSTATES state, ICan *can) override;
    HRESULT STDMETHODCALLTYPE OnSlotSetPowerCompletion(HRESULT result, LONG64 context) override;

    //
    // The lines the executor has now. Their policy is enforced as soon as the
    // executor is idle and the IMSI is known.
    //
    void SetConfiguredLines(std::vector<CComPtr<ILine>> lines);

    //
    // The lock may have changed with new settings of the operator.
    //
    void ReenforcePolicy();

    void EnforceSprintCardLock();

    //
    // If a list like "310:120,311:*" has the network, or all of its country.
    //
    static bool ExistInList(PCWSTR list, ULONG mcc, ULONG mnc);

protected:
    ~CPolicyEnforcer();

private:
    void HandleGetIMSICompletionOnFailure();
    void HandleGetIMSICompletionOnSuccess(RILIMSI *const imsi);
    void EnforceDisabledApps();
    void RemoveDisabledApps(PCWSTR disabledApps, ULONG slotIndex);

    volatile LONG m_refCount;                               // 0x20
    bool m_unknown24;                                       // 0x24, only ever set to false
    CComPtr<ICan> m_can;                                    // 0x28
    std::vector<CComPtr<ILine>> m_lines;                    // 0x30
    std::shared_ptr<CellManager::CSettings> m_settings;     // 0x48
    std::vector<CComPtr<ISlot>> m_slots;                    // 0x58
    CWPRegistrationPolicy *m_registrationPolicy;            // 0x70
    bool m_cardLockChecked;                                 // 0x78
    bool m_slotTurnedOff;                                   // 0x79
    ULONG m_slotIndex;                                      // 0x7C, of the last check
    ULONG m_mcc;                                            // 0x80
    ULONG m_mnc;                                            // 0x84
    WCHAR m_imsi[16];                                       // 0x88
};
