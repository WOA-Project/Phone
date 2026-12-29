/*++

Module Name:

    ProvisionStatusUIHelper.h

Abstract:

    Shows how the activation of a CDMA phone goes.

--*/

#pragma once

#include "CellManagerUi.h"
#include "Settings.h"
#include "StateSeparation.h"

//
// What the first run of the phone (OOBE) leaves in the registry.
//
const _REG_ROOT_PATH REG_ROOT_PATH_OOBE_STATE = (_REG_ROOT_PATH)18;     // Done, CdmaActivationDone

//
// How far the dialogs are. A dialog waits as long as OOBE runs, and none is
// shown again once a later one was.
//
enum RegistrationDialogPhases
{
    RegistrationDialogPhase_None = 0,
    RegistrationDialogPhase_NeededWaitsForOobe = 1,
    RegistrationDialogPhase_NeededShown = 2,
    RegistrationDialogPhase_StartedWaitsForOobe = 3,
    RegistrationDialogPhase_StartedShown = 4,
    RegistrationDialogPhase_FailedWaitsForOobe = 5,
    RegistrationDialogPhase_FailedShown = 6,
    RegistrationDialogPhase_SucceededWaitsForOobe = 7,
    RegistrationDialogPhase_SucceededShown = 8
};

//
// WNF_CELL_CDMA_ACTIVATION_TYPE.dwProvisionState
//
enum CDMA_PROVISION_STATE
{
    CDMA_PROVISION_STATE_NONE = 0,
    CDMA_PROVISION_STATE_IN_PROGRESS = 1,
    CDMA_PROVISION_STATE_SUCCEEDED = 2,
    CDMA_PROVISION_STATE_FAILED = 3,
    CDMA_PROVISION_STATE_FAILED_RETRY = 4
};

class CProvisionStatusUIHelper : public ICellManagerArdCallback
{
public:
    CProvisionStatusUIHelper(CCanContainer *canContainer, std::shared_ptr<CellManager::CSettings> settings);
    ~CProvisionStatusUIHelper();

    HRESULT ProvisionStatusUpdate(
        RILPROVISIONSTATUSPROVISIONSTATUS provisionStatus,
        MODEMPOWERSTATE powerState,
        RegistrationDialogPhases& phase,
        CDMA_PROVISION_STATE& provisionState);

    HRESULT ExitDialogAndWaitingThread();
    HRESULT DisplayDialog(RegistrationDialogPhases phase);
    HRESULT WaitForOOBE(RILPROVISIONSTATUSPROVISIONSTATUS provisionStatus);

    //
    // IUnknown
    //
    virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override;
    virtual ULONG STDMETHODCALLTYPE AddRef() override;
    virtual ULONG STDMETHODCALLTYPE Release() override;

private:
    //
    // ICellManagerArdCallback
    //
    virtual HRESULT STDMETHODCALLTYPE OnUiDismissed(
        CellManagerArdType type, LONG64 context, CellManagerUiDismissInfo *dismissInfo) override;

    HRESULT LaunchThread(LPTHREAD_START_ROUTINE threadProc);
    static DWORD WINAPI s_WaitForOOBEToComplete(void *context);
    DWORD WaitForOOBEToComplete();
    static DWORD WINAPI s_WaitForTimeout(void *context);

    void ReportProvisionStatus();
    static bool IsOobeDone();
    static bool IsCdmaActivationDone();

    volatile LONG m_refCount;                                   // 0x08
    CCanContainer *m_canContainer;                              // 0x10
    std::shared_ptr<CellManager::CSettings> m_settings;         // 0x18
    RegistrationDialogPhases m_phase;                           // 0x28
    BOOL m_waitedForOobe;                                       // 0x2C: the phone is activated, not a new SIM
    BOOL m_activationWasDone;                                   // 0x30: before the thread began to wait
    RILPROVISIONSTATUSPROVISIONSTATUS m_statusToReport;         // 0x34: by the thread, when it is done
    ATL::CHandle m_exitEvent;                                   // 0x38
    ATL::CHandle m_thread;                                      // 0x40
    DWORD m_threadId;                                           // 0x48
    ICellManagerArd *m_ard;                                     // 0x50
    CRITICAL_SECTION m_lock;                                    // 0x58
    std::unique_ptr<StateSeparation> m_registry;                // 0x80
};

static_assert(sizeof(CProvisionStatusUIHelper) == 0x88, "CProvisionStatusUIHelper");
