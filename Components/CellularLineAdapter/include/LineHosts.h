/*++

Module Name:

    LineHosts.h

Abstract:

    The phone service as the 19564 provider sees it. Its reports go on to the real service,
    after the conversion to the structures of that build.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once

#include "AdapterObjects.h"

//
// What the later services no longer take, for both host objects.
//
class HostBase : public Object<OldLineHost>
{
  protected:
    LineState *m_state;

    explicit HostBase(LineState *state) : m_state(state)
    {
        state->AddRef();
    }

    ~HostBase()
    {
        m_state->Release();
    }

  public:
    STDMETHODIMP
    OnVoicemailProvisioningChanged(int state) override
    {
        m_state->KeepProvisioning(state);
        return S_OK;
    }

    STDMETHODIMP
    OnVoicemailConnectivityChanged(int state) override
    {
        m_state->KeepConnectivity(state);
        return S_OK;
    }

    STDMETHODIMP
    OnVoicemailCountChanged(int count,
                            int announce,
                            LPCWSTR text) override
    {
        m_state->KeepVoicemail(count, announce, text);
        return S_OK;
    }

    STDMETHODIMP
    OnServiceCodeExecutionComplete(IUnknown *result,
                                   int show) override
    {
        std::wstring text;
        bool answer;
        if (!result)
        {
            return E_POINTER;
        }
        m_state->KeepSupplementary(
            *reinterpret_cast<const DWORD *>(reinterpret_cast<const BYTE *>(result) + 28), result);
        ReportForwardingError(result);
        if (!ShowsServiceResult(result, show))
        {
            return S_OK;
        }
        HRESULT hr = ServiceResultText(result, text, answer);
        if (FAILED(hr))
        {
            Log("service code result: %08lx", hr);
            return hr;
        }
        ReportServiceResult(S_OK, text, answer);
        ShowPhoneMessage(text.c_str());
        return S_OK;
    }

    STDMETHODIMP
    OnToneNotification(int tone,
                       LPCWSTR digits,
                       int on,
                       int off) override
    {
        PlayTone(tone, digits, on, off, m_state->Country);
        return S_OK;
    }

  private:
    //
    // As _OnServiceCodeComplete of the old service, which names no line either. Without it a
    // settings page waits for the forwarding state for good, because the provider only reports a
    // new state after a success.
    //
    static void
    ReportForwardingError(IUnknown *object)
    {
        struct Result
        {
            BYTE Reserved[24];
            HRESULT Error;
            DWORD Code, Operation;
        };

        const DWORD forwardingAlways = 0x80021;
        const Result &result = *reinterpret_cast<const Result *>(object);
        if (SUCCEEDED(result.Error) || result.Code != forwardingAlways ||
            result.Operation < ServiceActivate || result.Operation > ServiceErase)
        {
            return;
        }
        ReportChange(ChangeError, GUID(),
                     result.Operation == ServiceInterrogate ? errorForwardingQuery
                                                            : errorForwardingSet);
    }
};

class LineHost : public HostBase
{
    NewLineHost *m_host;

    typedef HRESULT (STDMETHODCALLTYPE NewLineHost::*CallsMethod)(const NewCallUpdate *,
                                                                  UINT);

    HRESULT
    SendCalls(CallsMethod method,
              const OldCallUpdate *updates,
              UINT count)
    {
        if (!updates || !count)
        {
            return (m_host->*method)(nullptr, 0);
        }
        if (count > 64)
        {
            return E_INVALIDARG;
        }
        NewCallUpdate *converted = new NewCallUpdate[count];
        for (UINT i = 0; i < count; i++)
        {
            ConvertCallUpdate(updates[i], converted[i]);
        }
        HRESULT hr = (m_host->*method)(converted, count);
        delete[] converted;
        return hr;
    }

  public:
    LineHost(NewLineHost *host,
             LineState *state)
        : HostBase(state),
          m_host(host)
    {
        host->AddRef();
    }

    ~LineHost()
    {
        m_host->Release();
    }

    STDMETHODIMP
    CreatePhoneCall(DWORD *callId) override
    {
        return m_host->CreatePhoneCall(callId);
    }

    STDMETHODIMP
    OnAlertText(LPCWSTR text) override
    {
        ReportNetworkAlert(text);
        return m_host->OnAlertText(text);
    }

    STDMETHODIMP
    OperationComplete(HRESULT result,
                      OPERATION op) override
    {
        if (CompleteChannelOperation(result, op))
        {
            return S_OK;
        }
        m_state->KeepDialResult(result, op);
        return m_host->OperationComplete(result, op);
    }

    STDMETHODIMP
    OnCallsChanged(const OldCallUpdate *updates,
                   UINT count) override
    {
        m_state->KeepCalls(updates, count);
        return SendCalls(&NewLineHost::OnCallsChanged, updates, count);
    }

    STDMETHODIMP
    OnVoipAppCallStateChanged(const OldCallUpdate *updates,
                              UINT count) override
    {
        return SendCalls(&NewLineHost::OnVoipAppCallStateChanged, updates, count);
    }

    STDMETHODIMP
    OnLineStateChanged(int serviceOn,
                       int p2,
                       int p3,
                       int p4,
                       int p5,
                       int p6,
                       int p7,
                       int p8,
                       int p9) override
    {
        //
        // The new service refuses every call while service is off, emergency calls included. The
        // line is therefore always reported as usable and Line::Dial applies the rule.
        //
        InterlockedExchange(&m_state->ServiceOn, serviceOn != 0);
        m_state->KeepValues({serviceOn, p2, p3, p4, p5, p6, p7, p8, p9});
        return m_host->OnLineStateChanged(TRUE, p2, p4, p5, p6, p7, p8, p9);
    }

    STDMETHODIMP
    OnRegistrationInfoChanged(LPCWSTR a,
                              LPCWSTR b,
                              LPCWSTR c,
                              LPCWSTR d,
                              int e,
                              int f,
                              int g,
                              int *h) override
    {
        return m_host->OnRegistrationInfoChanged(a, b, c, d, e, f, g, h);
    }

    STDMETHODIMP
    OnLockInfoChanged(const void *info) override
    {
        return m_host->OnLockInfoChanged(info);
    }

    STDMETHODIMP
    OnSignalStrengthChanged(int strength) override
    {
        return m_host->OnSignalStrengthChanged(strength);
    }

    STDMETHODIMP
    OnConfigurationChanged(const OldLineConfig *config) override
    {
        if (!config)
        {
            return E_POINTER;
        }
        m_state->Keep(*config);
        NewLineConfig converted;
        ConvertLineConfig(*config, converted);
        return m_host->OnConfigurationChanged(&converted);
    }

    STDMETHODIMP
    OnComponentsChanged() override
    {
        return m_host->OnComponentsChanged();
    }

    STDMETHODIMP
    OnAsyncApiCompleted(int a,
                        int b) override
    {
        return m_host->OnAsyncApiCompleted(a, b);
    }

    //
    // Only app lines answer the first two, and those belong to the service itself.
    //
    STDMETHODIMP
    OnDetermineContactRemoteInfoComplete(LPCWSTR,
                                         UINT64) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnDetermineCallUpgradeSupportLevelComplete(int,
                                               UINT64) override
    {
        return S_OK;
    }

    STDMETHODIMP
    EndUpgradeOriginationCall(const GUID *id) override
    {
        if (!id)
        {
            return E_POINTER;
        }
        EndUpgrade(*id, true);
        return S_OK;
    }

    STDMETHODIMP
    CancelUpgrade(const GUID *id) override
    {
        if (!id)
        {
            return E_POINTER;
        }
        EndUpgrade(*id, false);
        return S_OK;
    }

    STDMETHODIMP
    OnCallMovedToLine(const DWORD *callId) override
    {
        return m_host->OnCallMovedToLine(callId);
    }

    STDMETHODIMP
    OnWiFiCallingDisabled() override
    {
        ShowCallError(CallErrorWifiOff, m_state->Id);
        return S_OK;
    }

    STDMETHODIMP
    OnWifiCallDropWarning() override
    {
        return m_host->OnWifiCallDropWarning();
    }

    STDMETHODIMP
    UpdateLineSecurityPolicy(int policy) override
    {
        return m_host->UpdateLineSecurityPolicy(policy);
    }

    STDMETHODIMP
    OnBluetoothHandsFreeDeviceStateChanged(int a,
                                           int b,
                                           int c) override
    {
        return m_host->OnBluetoothHandsFreeDeviceStateChanged(a, b, c);
    }
};

//
// The same for the middle layout, which kept the call upgrade and Wi-Fi calling notifications.
//
class MidHost : public HostBase
{
    MidLineHost *m_host;

    typedef HRESULT (STDMETHODCALLTYPE MidLineHost::*CallsMethod)(const MidCallUpdate *,
                                                                  UINT);

    HRESULT
    SendCalls(CallsMethod method,
              const OldCallUpdate *updates,
              UINT count)
    {
        if (!updates || !count)
        {
            return (m_host->*method)(nullptr, 0);
        }
        if (count > 64)
        {
            return E_INVALIDARG;
        }
        MidCallUpdate *converted = new MidCallUpdate[count];
        for (UINT i = 0; i < count; i++)
        {
            ConvertCallUpdate(updates[i], converted[i]);
        }
        HRESULT hr = (m_host->*method)(converted, count);
        delete[] converted;
        return hr;
    }

  public:
    MidHost(MidLineHost *host,
            LineState *state)
        : HostBase(state),
          m_host(host)
    {
        host->AddRef();
    }

    ~MidHost()
    {
        m_host->Release();
    }

    STDMETHODIMP
    CreatePhoneCall(DWORD *callId) override
    {
        return m_host->CreatePhoneCall(callId);
    }

    STDMETHODIMP
    OnAlertText(LPCWSTR text) override
    {
        ReportNetworkAlert(text);
        return m_host->OnAlertText(text);
    }

    STDMETHODIMP
    OperationComplete(HRESULT result,
                      OPERATION op) override
    {
        if (CompleteChannelOperation(result, op))
        {
            return S_OK;
        }
        m_state->KeepDialResult(result, op);
        return m_host->OperationComplete(result, op);
    }

    STDMETHODIMP
    OnCallsChanged(const OldCallUpdate *updates,
                   UINT count) override
    {
        m_state->KeepCalls(updates, count);
        return SendCalls(&MidLineHost::OnCallsChanged, updates, count);
    }

    STDMETHODIMP
    OnVoipAppCallStateChanged(const OldCallUpdate *updates,
                              UINT count) override
    {
        return SendCalls(&MidLineHost::OnVoipAppCallStateChanged, updates, count);
    }

    STDMETHODIMP
    OnLineStateChanged(int serviceOn,
                       int p2,
                       int p3,
                       int p4,
                       int p5,
                       int p6,
                       int p7,
                       int p8,
                       int p9) override
    {
        InterlockedExchange(&m_state->ServiceOn, serviceOn != 0);
        m_state->KeepValues({serviceOn, p2, p3, p4, p5, p6, p7, p8, p9});
        return m_host->OnLineStateChanged(TRUE, p2, p3, p4, p5, p6, p7, p8, p9);
    }

    STDMETHODIMP
    OnRegistrationInfoChanged(LPCWSTR a,
                              LPCWSTR b,
                              LPCWSTR c,
                              LPCWSTR d,
                              int e,
                              int f,
                              int g,
                              int *h) override
    {
        return m_host->OnRegistrationInfoChanged(a, b, c, d, e, f, g, h);
    }

    STDMETHODIMP
    OnLockInfoChanged(const void *info) override
    {
        return m_host->OnLockInfoChanged(info);
    }

    STDMETHODIMP
    OnSignalStrengthChanged(int strength) override
    {
        return m_host->OnSignalStrengthChanged(strength);
    }

    STDMETHODIMP
    OnConfigurationChanged(const OldLineConfig *config) override
    {
        if (!config)
        {
            return E_POINTER;
        }
        m_state->Keep(*config);
        MidLineConfig converted;
        ConvertLineConfig(*config, converted);
        return m_host->OnConfigurationChanged(&converted);
    }

    STDMETHODIMP
    OnComponentsChanged() override
    {
        return m_host->OnComponentsChanged();
    }

    STDMETHODIMP
    OnAsyncApiCompleted(int a,
                        int b) override
    {
        return m_host->OnAsyncApiCompleted(a, b);
    }

    STDMETHODIMP
    OnDetermineContactRemoteInfoComplete(LPCWSTR a,
                                         UINT64 b) override
    {
        return m_host->OnDetermineContactRemoteInfoComplete(a, b);
    }

    STDMETHODIMP
    OnDetermineCallUpgradeSupportLevelComplete(int a,
                                               UINT64 b) override
    {
        return m_host->OnDetermineCallUpgradeSupportLevelComplete(a, b);
    }

    STDMETHODIMP
    EndUpgradeOriginationCall(const GUID *id) override
    {
        return m_host->EndUpgradeOriginationCall(id);
    }

    STDMETHODIMP
    CancelUpgrade(const GUID *id) override
    {
        return m_host->CancelUpgrade(id);
    }

    STDMETHODIMP
    OnCallMovedToLine(const DWORD *callId) override
    {
        return m_host->OnCallMovedToLine(callId);
    }

    STDMETHODIMP
    OnWiFiCallingDisabled() override
    {
        return m_host->OnWiFiCallingDisabled();
    }

    STDMETHODIMP
    OnWifiCallDropWarning() override
    {
        return m_host->OnWifiCallDropWarning();
    }

    STDMETHODIMP
    UpdateLineSecurityPolicy(int policy) override
    {
        return m_host->UpdateLineSecurityPolicy(policy);
    }

    STDMETHODIMP
    OnBluetoothHandsFreeDeviceStateChanged(int a,
                                           int b,
                                           int c) override
    {
        return m_host->OnBluetoothHandsFreeDeviceStateChanged(a, b, c);
    }
};
