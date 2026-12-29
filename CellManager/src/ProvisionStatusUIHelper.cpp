/*++

Module Name:

    ProvisionStatusUIHelper.cpp

Abstract:

    Tells the user how the activation of a CDMA phone goes on. While the first
    run of the phone (OOBE) is not done, a thread waits with it.

--*/

#include "pch.h"
#include "ProvisionStatusUIHelper.h"
#include "CanContainer.h"

CProvisionStatusUIHelper::CProvisionStatusUIHelper(
    CCanContainer *canContainer, std::shared_ptr<CellManager::CSettings> settings) :
    m_refCount(1),
    m_canContainer(canContainer),
    m_settings(settings),
    m_phase(RegistrationDialogPhase_None),
    m_waitedForOobe(FALSE),
    m_activationWasDone(FALSE),
    m_statusToReport(RIL_PROVISIONSTAT_FAILURE_END),
    m_threadId(0),
    m_ard(nullptr)
{
    InitializeCriticalSection(&m_lock);
    m_registry.reset(new StateSeparation(REG_ROOT_PATH_CELLMANAGER_STATE));
}

CProvisionStatusUIHelper::~CProvisionStatusUIHelper()
{
    ExitDialogAndWaitingThread();
    DeleteCriticalSection(&m_lock);
}

bool CProvisionStatusUIHelper::IsOobeDone()
{
    ULONG done = 0;

    return (PersistentRegPathGetDWORD(REG_ROOT_PATH_OOBE_STATE, nullptr, L"Done", &done) == ERROR_SUCCESS) &&
           (done != 0);
}

bool CProvisionStatusUIHelper::IsCdmaActivationDone()
{
    ULONG done = 0;

    return (PersistentRegPathGetDWORD(REG_ROOT_PATH_OOBE_STATE, nullptr, L"CdmaActivationDone", &done) ==
            ERROR_SUCCESS) &&
           (done != 0);
}

HRESULT CProvisionStatusUIHelper::ProvisionStatusUpdate(
    RILPROVISIONSTATUSPROVISIONSTATUS provisionStatus,
    MODEMPOWERSTATE powerState,
    RegistrationDialogPhases& phase,
    CDMA_PROVISION_STATE& provisionState)
{
    HRESULT hr = S_OK;
    cellular::SmartCriticalSection lock(&m_lock);
    bool oobeDone = IsOobeDone();

    switch (provisionStatus)
    {
    case RIL_PROVISIONSTAT_STARTED:
    case RIL_PROVISIONSTAT_BIP_STARTED:
        m_settings->SetCdmaProvisioningInProgress(true);
        if (oobeDone)
        {
            if (m_phase < RegistrationDialogPhase_StartedShown)
            {
                DisplayDialog(RegistrationDialogPhase_StartedShown);
                m_phase = RegistrationDialogPhase_StartedShown;

                //
                // If no result comes in time, the thread reports a failure.
                //
                m_statusToReport = RIL_PROVISIONSTAT_FAILURE_RETRY;
                LaunchThread(s_WaitForTimeout);
            }
        }
        else if (m_phase < RegistrationDialogPhase_StartedWaitsForOobe)
        {
            WaitForOOBE(provisionStatus);
            m_phase = RegistrationDialogPhase_StartedWaitsForOobe;
        }
        provisionState = CDMA_PROVISION_STATE_IN_PROGRESS;
        break;

    case RIL_PROVISIONSTAT_SUCCESS:
        provisionState = CDMA_PROVISION_STATE_IN_PROGRESS;
        break;

    case RIL_PROVISIONSTAT_FAILURE_END:
    case RIL_PROVISIONSTAT_FAILURE_RETRY:
        m_settings->SetCdmaProvisioningInProgress(false);
        if (oobeDone)
        {
            if (m_phase < RegistrationDialogPhase_FailedShown)
            {
                DisplayDialog(RegistrationDialogPhase_FailedShown);
                m_phase = RegistrationDialogPhase_FailedShown;
            }
        }
        else if (m_phase < RegistrationDialogPhase_FailedWaitsForOobe)
        {
            WaitForOOBE(provisionStatus);
            m_phase = RegistrationDialogPhase_FailedWaitsForOobe;
        }
        provisionState = (provisionStatus == RIL_PROVISIONSTAT_FAILURE_RETRY) ? CDMA_PROVISION_STATE_FAILED_RETRY :
                                                                                CDMA_PROVISION_STATE_FAILED;
        break;

    case RIL_PROVISIONSTAT_NEEDED:
        //
        // The user can only help if the modem is off.
        //
        if (powerState == MODEM_POWER_OFF)
        {
            if (oobeDone)
            {
                if (m_phase < RegistrationDialogPhase_NeededShown)
                {
                    DisplayDialog(RegistrationDialogPhase_NeededShown);
                    m_phase = RegistrationDialogPhase_NeededShown;
                }
            }
            else if (m_phase < RegistrationDialogPhase_NeededWaitsForOobe)
            {
                WaitForOOBE(RIL_PROVISIONSTAT_NEEDED);
                m_phase = RegistrationDialogPhase_NeededWaitsForOobe;
            }
        }
        provisionState = CDMA_PROVISION_STATE_IN_PROGRESS;
        break;

    case RIL_PROVISIONSTAT_BIP_SUCCESS:
        m_settings->SetCdmaProvisioningInProgress(false);
        if (oobeDone)
        {
            if (m_phase < RegistrationDialogPhase_SucceededShown)
            {
                DisplayDialog(RegistrationDialogPhase_SucceededShown);
                m_phase = RegistrationDialogPhase_SucceededShown;
            }
        }
        else if (m_phase < RegistrationDialogPhase_SucceededWaitsForOobe)
        {
            WaitForOOBE(RIL_PROVISIONSTAT_BIP_SUCCESS);
            m_phase = RegistrationDialogPhase_SucceededWaitsForOobe;
        }
        provisionState = CDMA_PROVISION_STATE_SUCCEEDED;
        break;

    default:
        hr = E_FAIL;
        break;
    }

    phase = m_phase;
    return hr;
}

HRESULT CProvisionStatusUIHelper::ExitDialogAndWaitingThread()
{
    {
        cellular::SmartCriticalSection lock(&m_lock);
        if (m_ard != nullptr)
        {
            m_ard->Dismiss();
            m_ard->Release();
            m_ard = nullptr;
        }
    }

    if ((m_thread != nullptr) && (m_thread != INVALID_HANDLE_VALUE))
    {
        SetEvent(m_exitEvent);

        //
        // The thread itself gets here when it reports the status.
        //
        if (GetCurrentThreadId() != m_threadId)
        {
            WaitForSingleObject(m_thread, 20000);
        }
        m_thread.Close();
        m_exitEvent.Close();
        m_threadId = 0;
    }
    return S_OK;
}

HRESULT CProvisionStatusUIHelper::DisplayDialog(RegistrationDialogPhases phase)
{
    HRESULT hr = ExitDialogAndWaitingThread();
    if (FAILED(hr))
    {
        return hr;
    }
    CELL_ASSERT(m_ard == nullptr);

    CellManagerArdType phoneArdType;
    CellManagerArdType simArdType;
    switch (phase)
    {
    case RegistrationDialogPhase_NeededShown:
        phoneArdType = ARD_TYPE_PROVUPDATE_AIRPLANEFAILED_PHONE;
        simArdType = ARD_TYPE_PROVUPDATE_AIRPLANEFAILED_SIM;
        break;

    case RegistrationDialogPhase_StartedShown:
        phoneArdType = ARD_TYPE_PROVUPDATE_ACTIVATING_PHONE;
        simArdType = ARD_TYPE_PROVUPDATE_ACTIVATING_SIM;
        break;

    case RegistrationDialogPhase_FailedShown:
        phoneArdType = ARD_TYPE_PROVUPDATE_FAILED_PHONE;
        simArdType = ARD_TYPE_PROVUPDATE_FAILED_SIM;
        break;

    case RegistrationDialogPhase_SucceededShown:
        phoneArdType = ARD_TYPE_PROVUPDATE_SUCCEEDED_PHONE;
        simArdType = ARD_TYPE_PROVUPDATE_SUCCEEDED_SIM;
        break;

    default:
        return E_FAIL;
    }

    CComPtr<ICellManagerUiFactory> uiFactory;
    hr = CoCreateInstance(
        CLSID_CCellManagerUiFactory, nullptr, CLSCTX_ALL, __uuidof(ICellManagerUiFactory), (void **)&uiFactory);
    if (FAILED(hr) || !uiFactory)
    {
        // Desktop can report provisioning state without the phone dialog provider.
        if (SUCCEEDED(hr))
        {
            hr = E_UNEXPECTED;
        }
        EventWriteCellService_ICellularCoCreateInstance_Failed(hr);
        return hr;
    }

    hr = uiFactory->CreateArd(m_waitedForOobe ? phoneArdType : simArdType, nullptr, nullptr, GUID_NULL, &m_ard);
    if (FAILED(hr) || !m_ard)
    {
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }

    hr = m_ard->Show(this, 0);
    if (FAILED(hr))
    {
        m_ard->Release();
        m_ard = nullptr;
        return hr;
    }
    return S_OK;
}

HRESULT CProvisionStatusUIHelper::OnUiDismissed(
    CellManagerArdType type, LONG64 context, CellManagerUiDismissInfo *dismissInfo)
{
    UNREFERENCED_PARAMETER(type);
    UNREFERENCED_PARAMETER(context);
    UNREFERENCED_PARAMETER(dismissInfo);

    cellular::SmartCriticalSection lock(&m_lock);
    if (m_ard != nullptr)
    {
        m_ard->Release();
        m_ard = nullptr;
    }
    return S_OK;
}

HRESULT CProvisionStatusUIHelper::WaitForOOBE(RILPROVISIONSTATUSPROVISIONSTATUS provisionStatus)
{
    ExitDialogAndWaitingThread();
    m_statusToReport = provisionStatus;
    m_waitedForOobe = TRUE;
    if (IsCdmaActivationDone())
    {
        m_activationWasDone = TRUE;
    }
    LaunchThread(s_WaitForOOBEToComplete);
    return S_OK;
}

HRESULT CProvisionStatusUIHelper::LaunchThread(LPTHREAD_START_ROUTINE threadProc)
{
    CELL_ASSERT(m_thread == nullptr);

    HANDLE exitEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    m_exitEvent.Close();
    m_exitEvent.Attach(exitEvent);

    HANDLE thread = CreateThread(nullptr, 0, threadProc, this, 0, &m_threadId);
    m_thread.Close();
    m_thread.Attach(thread);
    return S_OK;
}

//
// Gives the status to the executor again, as if the radio reported it now.
//
void CProvisionStatusUIHelper::ReportProvisionStatus()
{
    RILPROVISIONSTATUS status;
    status.cbSize = sizeof(status);
    status.dwExecutor = 0;
    status.dwProvisionStatus = m_statusToReport;

    CComPtr<ICan> can;
    m_canContainer->GetCan(&can);
    static_cast<IProvisionStatusNotification *>(m_canContainer)->OnProvisionStatusNotification(&status, can);
}

DWORD CProvisionStatusUIHelper::s_WaitForOOBEToComplete(void *context)
{
    CELL_ASSERT(context != nullptr);
    return static_cast<CProvisionStatusUIHelper *>(context)->WaitForOOBEToComplete();
}

DWORD CProvisionStatusUIHelper::WaitForOOBEToComplete()
{
    ATL::CHandle changeEvent;
    ATL::CRegKey oobeKey;

    for (;;)
    {
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (event == nullptr)
        {
            return GetLastError();
        }
        changeEvent.Close();
        changeEvent.Attach(event);

        oobeKey.Close();
        DWORD error = PersistentRegPathOpenKey(REG_ROOT_PATH_OOBE_STATE, nullptr, 0, KEY_NOTIFY, &oobeKey.m_hKey);
        if (error != ERROR_SUCCESS)
        {
            return error;
        }
        error = RegNotifyChangeKeyValue(oobeKey, FALSE, REG_NOTIFY_CHANGE_LAST_SET, changeEvent, TRUE);
        if (error != ERROR_SUCCESS)
        {
            return error;
        }

        //
        // If OOBE itself has shown the activation, there is nothing to tell.
        //
        if (!m_activationWasDone && IsCdmaActivationDone())
        {
            return ERROR_SUCCESS;
        }
        if (IsOobeDone())
        {
            break;
        }

        HANDLE handles[] = {m_exitEvent, changeEvent};
        DWORD waitResult = WaitForMultipleObjects(ARRAYSIZE(handles), handles, FALSE, INFINITE);
        if (waitResult == WAIT_OBJECT_0)
        {
            return ERROR_SUCCESS;
        }
        if (waitResult == WAIT_FAILED)
        {
            return GetLastError();
        }
    }

    ReportProvisionStatus();
    return ERROR_SUCCESS;
}

DWORD CProvisionStatusUIHelper::s_WaitForTimeout(void *context)
{
    CProvisionStatusUIHelper *helper = static_cast<CProvisionStatusUIHelper *>(context);
    const ULONG defaultTimeout = 480;
    ULONG timeout;

    CELL_ASSERT(helper != nullptr);

    //
    // In seconds, from five seconds to an hour.
    //
    if ((helper->m_registry->GetDWORD(nullptr, L"ProvisioningTimeOut", &timeout) != ERROR_SUCCESS) ||
        (timeout < 5) ||
        (timeout > 3600))
    {
        timeout = defaultTimeout;
    }

    DWORD waitResult = WaitForSingleObject(helper->m_exitEvent, timeout * 1000);
    if (waitResult == WAIT_TIMEOUT)
    {
        helper->ReportProvisionStatus();
    }
    if (waitResult == WAIT_FAILED)
    {
        return GetLastError();
    }
    return ERROR_SUCCESS;
}

HRESULT CProvisionStatusUIHelper::QueryInterface(REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_NOINTERFACE;
    }

    *object = nullptr;
    if (!IsEqualGUID(iid, IID_IUnknown))
    {
        return E_NOINTERFACE;
    }

    *object = static_cast<ICellManagerArdCallback *>(this);
    AddRef();
    return S_OK;
}

ULONG CProvisionStatusUIHelper::AddRef()
{
    return (ULONG)InterlockedIncrement(&m_refCount);
}

ULONG CProvisionStatusUIHelper::Release()
{
    LONG refCount = InterlockedDecrement(&m_refCount);
    if (refCount == 0)
    {
        delete this;
    }
    return (ULONG)refCount;
}
