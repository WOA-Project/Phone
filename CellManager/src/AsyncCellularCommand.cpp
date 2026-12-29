/*++

Module Name:

    AsyncCellularCommand.cpp

Abstract:

    Turns the answers of the modem to requests of the WWAN interface into
    notifications of that interface.

--*/

#include "pch.h"
#include "AsyncCellularCommand.h"

AsyncCellularCommandResponse::AsyncCellularCommandResponse(AsyncCellularCommand *command) :
    m_completed(FALSE), m_refCount(0), m_command(command)
{
}

AsyncCellularCommandResponse::~AsyncCellularCommandResponse()
{
    //
    // Whoever dropped the last reference without an answer owes one.
    //
    if (!m_completed)
    {
        m_command->Failed(E_FAIL);
    }
    delete m_command;
}

AsyncCellularCommandResponse *AsyncCellularCommandResponse::CreateInstance(AsyncCellularCommand *command)
{
    if (command == nullptr)
    {
        return nullptr;
    }

    AsyncCellularCommandResponse *response = new(std::nothrow) AsyncCellularCommandResponse(command);
    if (response != nullptr)
    {
        response->AddRef();
    }
    return response;
}

STDMETHODIMP AsyncCellularCommandResponse::QueryInterface(REFIID iid, void **object)
{
    if (object != nullptr)
    {
        *object = nullptr;
        if (iid == IID_IUnknown)
        {
            *object = static_cast<IRawRegistrationStateChange *>(this);
            AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) AsyncCellularCommandResponse::AddRef()
{
    return InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) AsyncCellularCommandResponse::Release()
{
    ULONG count = InterlockedDecrement(&m_refCount);
    if (count == 0)
    {
        delete this;
    }
    return count;
}

STDMETHODIMP AsyncCellularCommandResponse::OnRawRegistrationStatusChange(RILREGSTATUSINFO *status, ULONG count)
{
    m_command->Succeeded(status, sizeof(RILREGSTATUSINFO) * (ULONG64)count);
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnGetDMProfileConfigCompletion(HRESULT hr, RILDMCONFIGINFOVALUE *value, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(value, sizeof(*value));
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnSetDMProfileConfigCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnEnableModemFiltersCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnDisableModemFiltersCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnStartModemLogsCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnStopModemLogsCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnDrainModemLogsCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnModemOpaqueCommandCompletion(HRESULT hr, BYTE *data, ULONG size, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(E_FAIL);
    }
    else
    {
        m_command->Succeeded(data, size);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnFinished(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnReadRecordCompletion(HRESULT hr, BYTE *data, ULONG size, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(data, size);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnGetRecordStatusCompletion(
    HRESULT hr, RILUICCRECORDSTATUS *status, ULONG size, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(status, size);
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnGetPositionInfoCompletion(HRESULT hr, RILPOSITIONINFO_V2 *position, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(position, sizeof(*position));
    }
    m_completed = TRUE;
    return S_OK;
}

//
// The completions of the PIN operations do not mark the request as answered, so
// that it also fails when the last reference goes away.
//
STDMETHODIMP AsyncCellularCommandResponse::OnUnlockPinCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnEnablePinCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnChangePinCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnGetPinLockStateCompletion(
    HRESULT hr, RILUICCLOCKSTATE *lockState, ULONG, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(lockState, 0);
    }
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnUnblockPinCompletion(HRESULT hr, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnPersoDeactivationCompletion(HRESULT hr, RILPERSODEACTIVATIONSTATE *state, LONG64)
{
    if (FAILED(hr))
    {
        m_command->Failed(hr);
    }
    else
    {
        m_command->Succeeded(state, sizeof(*state));
    }
    m_completed = TRUE;
    return S_OK;
}

STDMETHODIMP AsyncCellularCommandResponse::OnSetExecutorConfigCompletion(ULONG status, RILEXECUTORCONFIG *, LONG64)
{
    if ((status & 0x80000000) != 0)
    {
        m_command->Failed(status);
    }
    else
    {
        m_command->Succeeded(nullptr, 0);
    }
    m_completed = TRUE;
    return S_OK;
}
