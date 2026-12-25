/*++

Module Name:

    Line.h

Abstract:

    A line as the later phone services see it. It passes their calls on to the line of the 19564
    provider.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once

#include "AdapterObjects.h"
#include "LineHosts.h"

//
// The line for the full and middle layouts. Their other interfaces have the slots of the provider,
// so they are the provider's own.
//
template <bool Middle, class... Device> class WideLine : public Object<WideLineInterface<Device...>>
{
    LineState *m_state = new LineState;
    EmergencyNumbers *m_emergency;
    OldLine *m_line = nullptr;
    OldCellularLine *m_cellular = nullptr;

  public:
    explicit WideLine(EmergencyNumbers *emergency) : m_emergency(emergency)
    {
        emergency->AddRef();
    }

    ~WideLine()
    {
        SafeRelease(m_cellular);
        SafeRelease(m_line);
        m_emergency->Release();
        m_state->Release();
    }

    static HRESULT
    Create(IUnknown *old,
           EmergencyNumbers *emergency,
           IUnknown **result,
           LineState **state)
    {
        *result = nullptr;
        WideLine *line = new WideLine(emergency);
        HRESULT hr = old->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&line->m_line));
        if (SUCCEEDED(hr))
        {
            hr =
                old->QueryInterface(IID_CellularLine, reinterpret_cast<void **>(&line->m_cellular));
        }
        if (FAILED(hr))
        {
            line->Release();
        }
        else
        {
            *result = line;
            *state = line->m_state;
        }
        return hr;
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        if (iid != __uuidof(IUnknown) && iid != IID_PhoneLine)
        {
            return m_line->QueryInterface(iid, object);
        }
        *object = this;
        this->AddRef();
        return S_OK;
    }

    STDMETHODIMP
    Dial(const DWORD *callId,
         int options,
         LPCWSTR number,
         int flags,
         LPCWSTR text,
         OPERATION op) override
    {
        return Middle ? DialNumber(m_line, m_cellular, m_emergency, m_state, callId, options,
                                   number, flags, text, false, op)
                      : m_line->Dial(callId, options, number, flags, text, op);
    }

    STDMETHODIMP
    End(const DWORD *callId,
        int reason,
        OPERATION op) override
    {
        return m_line->End(callId, reason, op);
    }

    STDMETHODIMP
    AcceptIncoming(const DWORD *callId,
                   int options,
                   Device...,
                   OPERATION op) override
    {
        return m_line->AcceptIncoming(callId, options, op);
    }

    STDMETHODIMP
    RejectIncoming(const DWORD *callId,
                   UINT64 reason,
                   OPERATION op) override
    {
        return m_line->RejectIncoming(callId, reason, op);
    }

    STDMETHODIMP
    Hold(const DWORD *callId,
         OPERATION op) override
    {
        return m_line->Hold(callId, op);
    }

    STDMETHODIMP
    Unhold(const DWORD *callId,
           OPERATION op) override
    {
        return m_line->Unhold(callId, op);
    }

    STDMETHODIMP
    SendRealTimeTextData(const DWORD *callId,
                         LPCWSTR text,
                         OPERATION op) override
    {
        return m_line->SendRealTimeTextData(callId, text, op);
    }

    STDMETHODIMP
    AcceptUpgradingRealTimeTextCall(const DWORD *callId,
                                    OPERATION op) override
    {
        return m_line->AcceptUpgradingRealTimeTextCall(callId, op);
    }

    STDMETHODIMP
    UpgradeToRealTimeTextCall(const DWORD *callId,
                              OPERATION op) override
    {
        return m_line->UpgradeToRealTimeTextCall(callId, op);
    }

    STDMETHODIMP
    DowngradeFromRealTimeTextCall(const DWORD *callId,
                                  OPERATION op) override
    {
        return m_line->DowngradeFromRealTimeTextCall(callId, op);
    }

    STDMETHODIMP
    SendDtmf(const DWORD *callId,
             LPCWSTR digits,
             OPERATION op) override
    {
        return m_line->SendDtmf(callId, digits, op);
    }

    STDMETHODIMP
    StartDtmf(const DWORD *callId,
              WCHAR digit,
              OPERATION op) override
    {
        return m_line->StartDtmf(callId, digit, op);
    }

    STDMETHODIMP
    StopDtmf(const DWORD *callId,
             WCHAR digit,
             OPERATION op) override
    {
        return m_line->StopDtmf(callId, digit, op);
    }

    STDMETHODIMP
    Initialize(IUnknown *host) override
    {
        if (!host)
        {
            return E_POINTER;
        }
        if (!Middle)
        {
            return m_line->Initialize(static_cast<OldLineHost *>(host));
        }
        MidHost *wrapper = new MidHost(static_cast<MidLineHost *>(host), m_state);
        m_state->SetHost(wrapper);
        HRESULT hr = m_line->Initialize(wrapper);
        if (FAILED(hr))
        {
            m_state->SetHost(nullptr);
        }
        wrapper->Release();
        return hr;
    }

    STDMETHODIMP
    Uninitialize() override
    {
        HRESULT hr = m_line->Uninitialize();
        m_state->SetHost(nullptr);
        return hr;
    }

    STDMETHODIMP
    Mute(OPERATION op) override
    {
        return m_line->Mute(op);
    }

    STDMETHODIMP
    Unmute(OPERATION op) override
    {
        return m_line->Unmute(op);
    }

    STDMETHODIMP
    IsServiceBlocked(DWORD *reason) override
    {
        if (!Middle)
        {
            return m_line->IsServiceBlocked(reason);
        }
        if (!reason)
        {
            return E_POINTER;
        }
        *reason = 0; // DialNumber applies the rule
        return S_OK;
    }

    STDMETHODIMP
    IsVideoChargesEnabled(BOOL *enabled) override
    {
        return m_line->IsVideoChargesEnabled(enabled);
    }

    STDMETHODIMP
    SetVideoChargesEnabled(BOOL enabled) override
    {
        return m_line->SetVideoChargesEnabled(enabled);
    }

    STDMETHODIMP
    IsLineSecuritySupported(BOOL *supported) override
    {
        *supported = FALSE;
        return S_OK;
    }

    STDMETHODIMP
    IsAppOwnershipPolicySupported(bool *supported) override
    {
        *supported = false;
        return S_OK;
    }

    STDMETHODIMP
    AppOwnershipPolicyCheck(LPCWSTR a,
                            LPCWSTR b) override
    {
        return CheckOwner(a, b);
    }

    STDMETHODIMP
    GetCallControlOwnershipAppIdAndType(void *appId,
                                        DWORD *type) override
    {
        return GetOwner(appId, type);
    }
};

class Line : public NewLine, public NewMultiCall, public NewLineSettings
{
    LONG m_references = 1;
    LineState *m_state = new LineState;
    EmergencyNumbers *m_emergency;
    OldLine *m_line = nullptr;
    OldMultiCall *m_multiCall = nullptr;
    OldLineSettings *m_settings = nullptr;
    OldCellularLine *m_cellular = nullptr;

    ~Line()
    {
        SafeRelease(m_cellular);
        SafeRelease(m_settings);
        SafeRelease(m_multiCall);
        SafeRelease(m_line);
        m_emergency->Release();
        m_state->Release();
    }

    explicit Line(EmergencyNumbers *emergency) : m_emergency(emergency)
    {
        emergency->AddRef();
    }

  public:
    static HRESULT
    Create(IUnknown *old,
           EmergencyNumbers *emergency,
           IUnknown **result,
           LineState **state)
    {
        *result = nullptr;
        Line *line = new Line(emergency);
        HRESULT hr = old->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&line->m_line));
        if (SUCCEEDED(hr))
        {
            hr =
                old->QueryInterface(IID_CellularLine, reinterpret_cast<void **>(&line->m_cellular));
        }
        if (FAILED(hr))
        {
            static_cast<NewLine *>(line)->Release();
            return hr;
        }
        old->QueryInterface(IID_MultiCall, reinterpret_cast<void **>(&line->m_multiCall));
        old->QueryInterface(IID_LineSettings, reinterpret_cast<void **>(&line->m_settings));
        *result = static_cast<NewLine *>(line);
        *state = line->m_state;
        return S_OK;
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown) || iid == IID_PhoneLine)
        {
            *object = static_cast<NewLine *>(this);
        }
        else if (iid == IID_MultiCall && m_multiCall)
        {
            *object = static_cast<NewMultiCall *>(this);
        }
        else if (iid == IID_LineSettings && m_settings)
        {
            *object = static_cast<NewLineSettings *>(this);
        }
        else
        {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        LONG count = InterlockedDecrement(&m_references);
        if (!count)
        {
            delete this;
        }
        return count;
    }

    STDMETHODIMP
    Dial(const DWORD *callId,
         int options,
         LPCWSTR number,
         int flags,
         LPCWSTR text,
         OPERATION op) override
    {
        return DialNumber(m_line, m_cellular, m_emergency, m_state, callId, options, number, flags,
                          text, true, op);
    }

    STDMETHODIMP
    End(const DWORD *callId,
        int reason,
        OPERATION op) override
    {
        return m_line->End(callId, reason, op);
    }

    STDMETHODIMP
    AcceptIncoming(const DWORD *callId,
                   int options,
                   LPCWSTR,
                   OPERATION op) override
    {
        return m_line->AcceptIncoming(callId, options, op);
    }

    STDMETHODIMP
    RejectIncoming(const DWORD *callId,
                   UINT64 reason,
                   OPERATION op) override
    {
        return m_line->RejectIncoming(callId, reason, op);
    }

    STDMETHODIMP
    Hold(const DWORD *callId,
         OPERATION op) override
    {
        return m_line->Hold(callId, op);
    }

    STDMETHODIMP
    Unhold(const DWORD *callId,
           OPERATION op) override
    {
        return m_line->Unhold(callId, op);
    }

    STDMETHODIMP
    SendDtmf(const DWORD *callId,
             LPCWSTR digits,
             OPERATION op) override
    {
        return m_line->SendDtmf(callId, digits, op);
    }

    STDMETHODIMP
    StartDtmf(const DWORD *callId,
              WCHAR digit,
              OPERATION op) override
    {
        return m_line->StartDtmf(callId, digit, op);
    }

    STDMETHODIMP
    StopDtmf(const DWORD *callId,
             WCHAR digit,
             OPERATION op) override
    {
        return m_line->StopDtmf(callId, digit, op);
    }

    STDMETHODIMP
    Initialize(NewLineHost *host) override
    {
        if (!host)
        {
            return E_POINTER;
        }
        LineHost *wrapper = new LineHost(host, m_state);
        m_state->SetHost(wrapper);
        HRESULT hr = m_line->Initialize(wrapper);
        if (FAILED(hr))
        {
            m_state->SetHost(nullptr);
        }
        wrapper->Release();
        return hr;
    }

    STDMETHODIMP
    Uninitialize() override
    {
        HRESULT hr = m_line->Uninitialize();
        m_state->SetHost(nullptr);
        return hr;
    }

    STDMETHODIMP
    Mute(OPERATION op) override
    {
        return m_line->Mute(op);
    }

    STDMETHODIMP
    Unmute(OPERATION op) override
    {
        return m_line->Unmute(op);
    }

    //
    // Always free, for the same reason as the service state above.
    //
    STDMETHODIMP
    IsServiceBlocked(DWORD *reason) override
    {
        if (!reason)
        {
            return E_POINTER;
        }
        *reason = 0;
        return S_OK;
    }

    STDMETHODIMP
    IsLineSecuritySupported(BOOL *supported) override
    {
        *supported = FALSE;
        return S_OK;
    }

    STDMETHODIMP
    IsAppOwnershipPolicySupported(bool *supported) override
    {
        *supported = false;
        return S_OK;
    }

    STDMETHODIMP
    AppOwnershipPolicyCheck(LPCWSTR a,
                            LPCWSTR b) override
    {
        return CheckOwner(a, b);
    }

    STDMETHODIMP
    GetCallControlOwnershipAppIdAndType(void *appId,
                                        DWORD *type) override
    {
        return GetOwner(appId, type);
    }

    STDMETHODIMP
    Swap(const DWORD *a,
         const DWORD *b,
         OPERATION op) override
    {
        return m_multiCall->Swap(a, b, op);
    }

    STDMETHODIMP
    DropActiveAcceptHeld(const DWORD *a,
                         const DWORD *b,
                         int reason,
                         OPERATION op) override
    {
        return m_multiCall->DropActiveAcceptHeld(a, b, reason, op);
    }

    STDMETHODIMP
    SetCallerId(DWORD setting,
                OPERATION op) override
    {
        return m_settings->SetCallerId(setting, op);
    }
};
