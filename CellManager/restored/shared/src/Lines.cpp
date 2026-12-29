/*++

Module Name:

    Lines.cpp

Abstract:

    A line of an old provider as the phone services since 25227 expect it.

    Lines of a SIM dial through CodeDialer, which knows emergency numbers and service codes. Lines
    of an IMS client have neither, so nothing changes for them.

    The answers to the methods an old line lacks are those of VoipProvider::Line in
    PhoneProviders.dll of 20150 to 29712.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "LineHost.h"

namespace
{
template <class Interface>
class LineBase : public Object<Interface>
{
protected:
    OldLine *m_line = nullptr;
    CodeDialer *m_dialer = nullptr;     // null: a line of an IMS client, or the service does it
    CallProgress *m_progress = nullptr; // null: this PC has no lines of a SIM, or the service does it
    CallHistory *m_history = nullptr;   // null: this PC has no lines of a SIM
    PhoneWnfPublisher *m_publisher = nullptr;
    SystemEventTriggers *m_triggers = nullptr;
    ComPtr<RecordingControl> m_recording;
    ComPtr<PhoneCommands> m_commands;
    ComPtr<LineFacts> m_facts;
    ComPtr<EmergencyMode> m_emergency;
    CallNames *m_names = nullptr; // of the host that the line has now
    GUID m_lineId = {};

    ~LineBase()
    {
        ForgetNames();
        if (m_dialer != nullptr)
        {
            m_dialer->SetHost(nullptr);
        }
        SafeRelease(m_dialer);
        SafeRelease(m_triggers);
        SafeRelease(m_publisher);
        SafeRelease(m_history);
        SafeRelease(m_progress);
        SafeRelease(m_line);
    }

    void ForgetNames()
    {
        if (m_names != nullptr)
        {
            m_names->SetLine(nullptr);
        }
        SafeRelease(m_names);
    }

    template <class Host>
    HRESULT InitializeWith(Host *host)
    {
        if (host == nullptr)
        {
            return E_POINTER;
        }

        auto lineHost = new (std::nothrow) LineHost<Host>(host, m_dialer, m_progress, m_history, m_publisher, m_triggers,
                                               m_recording.Get(), m_commands.Get(), m_facts.Get(),
                                               m_emergency.Get(), m_lineId);
        if (lineHost == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        if (m_dialer != nullptr)
        {
            m_dialer->SetHost(lineHost);
        }
        ForgetNames();
        m_names = lineHost->GetNames();
        if (m_names != nullptr)
        {
            m_names->AddRef();
            m_names->SetLine(m_line);
        }
        const HRESULT hr = m_line->Initialize(lineHost);
        if (FAILED(hr) && (m_dialer != nullptr))
        {
            m_dialer->SetHost(nullptr);
        }
        lineHost->Release();
        return hr;
    }

public:
    virtual HRESULT Attach(IUnknown *provider, const LineContext& context)
    {
        m_lineId = context.LineId;
        m_recording = context.Recording;
        m_commands = context.Commands;
        m_facts = context.Facts;
        m_emergency = context.Emergency;
        m_progress = DoesCallHistory(context.Shape) ? nullptr : context.Progress;
        if (m_progress != nullptr)
        {
            m_progress->AddRef();
        }
        m_history = context.History;
        if (m_history != nullptr)
        {
            m_history->AddRef();
        }
        m_publisher = context.Publisher;
        if (m_publisher != nullptr)
        {
            m_publisher->AddRef();
        }
        m_triggers = context.Triggers;
        if (m_triggers != nullptr)
        {
            m_triggers->AddRef();
        }

        const HRESULT hr = provider->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&m_line));
        if (FAILED(hr))
        {
            return hr;
        }
        if (DoesServiceCodes(context.Shape))
        {
            return S_OK;
        }
        OldCellularLine *cellular;
        if (SUCCEEDED(provider->QueryInterface(IID_CellularLine, reinterpret_cast<void **>(&cellular))))
        {
            m_dialer = new (std::nothrow) CodeDialer(m_line, cellular, context);
            cellular->Release();
            if (m_dialer == nullptr)
            {
                return E_OUTOFMEMORY;
            }
        }
        return S_OK;
    }

    STDMETHODIMP Dial(const DWORD *callId, int options, LPCWSTR number, int callerId, LPCWSTR text,
                      OPERATION op) override
    {
        if (m_dialer != nullptr)
        {
            return m_dialer->Dial(callId, options, number, callerId, text, op);
        }
        if ((m_history != nullptr) && (callId != nullptr))
        {
            m_history->OnDial(m_lineId, *callId, number);
        }
        const HRESULT hr = m_line->Dial(callId, options, number, callerId, text, op);
        if (FAILED(hr) && (m_history != nullptr) && (callId != nullptr))
        {
            m_history->OnDialFailed(*callId);
        }
        return hr;
    }

    STDMETHODIMP End(const DWORD *callId, int reason, OPERATION op) override
    {
        if ((m_progress != nullptr) && (callId != nullptr))
        {
            m_progress->OnEnd(*callId);
        }
        if ((m_dialer != nullptr) && (callId != nullptr) && m_dialer->End(*callId, op))
        {
            return S_OK;
        }
        return m_line->End(callId, reason, op);
    }

    STDMETHODIMP RejectIncoming(const DWORD *callId, UINT64 reason, OPERATION op) override
    {
        return m_line->RejectIncoming(callId, reason, op);
    }

    STDMETHODIMP Hold(const DWORD *callId, OPERATION op) override
    {
        if ((m_commands != nullptr) && (callId != nullptr))
        {
            m_commands->OnHold(*callId);
        }
        return m_line->Hold(callId, op);
    }

    STDMETHODIMP Unhold(const DWORD *callId, OPERATION op) override
    {
        return m_line->Unhold(callId, op);
    }

    STDMETHODIMP SendDtmf(const DWORD *callId, LPCWSTR digits, OPERATION op) override
    {
        return m_line->SendDtmf(callId, digits, op);
    }

    STDMETHODIMP StartDtmf(const DWORD *callId, WCHAR digit, OPERATION op) override
    {
        return m_line->StartDtmf(callId, digit, op);
    }

    STDMETHODIMP StopDtmf(const DWORD *callId, WCHAR digit, OPERATION op) override
    {
        return m_line->StopDtmf(callId, digit, op);
    }

    STDMETHODIMP Uninitialize() override
    {
        ForgetNames();
        const HRESULT hr = m_line->Uninitialize();
        if (m_dialer != nullptr)
        {
            m_dialer->SetHost(nullptr);
        }
        return hr;
    }

    STDMETHODIMP Mute(OPERATION op) override
    {
        return m_line->Mute(op);
    }

    STDMETHODIMP Unmute(OPERATION op) override
    {
        return m_line->Unmute(op);
    }

    //
    // A line of a SIM is never reported blocked, for the reason given at OnLineStateChanged.
    //
    STDMETHODIMP IsServiceBlocked(DWORD *reason) override
    {
        if (m_dialer == nullptr)
        {
            return m_line->IsServiceBlocked(reason);
        }
        if (reason == nullptr)
        {
            return E_POINTER;
        }
        *reason = 0;
        return S_OK;
    }

    STDMETHODIMP IsLineSecuritySupported(BOOL *supported) override
    {
        return m_line->IsLineSecuritySupported(supported);
    }

    STDMETHODIMP IsAppOwnershipPolicySupported(bool *supported) override
    {
        *supported = false;
        return S_OK;
    }

    STDMETHODIMP AppOwnershipPolicyCheck(LPCWSTR, LPCWSTR) override
    {
        return S_OK;
    }

    STDMETHODIMP GetCallControlOwnershipAppIdAndType(void *, DWORD *) override
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }
};

//
// 25227 to 29648. The other interfaces of a line did not change there, so they are the
// provider's own.
//
template <class Host, class... Device>
class WideLine : public LineBase<WideLineInterface<Device...>>
{
    using Base = LineBase<WideLineInterface<Device...>>;
    using Base::m_history;
    using Base::m_line;

public:
    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        if ((iid != __uuidof(IUnknown)) && (iid != IID_PhoneLine))
        {
            return m_line->QueryInterface(iid, object);
        }
        *object = this;
        this->AddRef();
        return S_OK;
    }

    STDMETHODIMP AcceptIncoming(const DWORD *callId, int options, Device..., OPERATION op) override
    {
        return m_line->AcceptIncoming(callId, options, op);
    }

    STDMETHODIMP SendRealTimeTextData(const DWORD *callId, LPCWSTR text, OPERATION op) override
    {
        if ((m_history != nullptr) && (callId != nullptr))
        {
            m_history->OnTextSent(*callId, text);
        }
        return m_line->SendRealTimeTextData(callId, text, op);
    }

    STDMETHODIMP AcceptUpgradingRealTimeTextCall(const DWORD *callId, OPERATION op) override
    {
        return m_line->AcceptUpgradingRealTimeTextCall(callId, op);
    }

    STDMETHODIMP UpgradeToRealTimeTextCall(const DWORD *callId, OPERATION op) override
    {
        return m_line->UpgradeToRealTimeTextCall(callId, op);
    }

    STDMETHODIMP DowngradeFromRealTimeTextCall(const DWORD *callId, OPERATION op) override
    {
        return m_line->DowngradeFromRealTimeTextCall(callId, op);
    }

    STDMETHODIMP Initialize(IUnknown *host) override
    {
        return this->InitializeWith(static_cast<Host *>(host));
    }

    STDMETHODIMP IsVideoChargesEnabled(BOOL *enabled) override
    {
        return m_line->IsVideoChargesEnabled(enabled);
    }

    STDMETHODIMP SetVideoChargesEnabled(BOOL enabled) override
    {
        return m_line->SetVideoChargesEnabled(enabled);
    }
};

//
// The two other interfaces the reduced service still asks a line for. They share the life of
// the line.
//
template <class Interface>
class LinePart : public Interface
{
protected:
    IUnknown *m_owner;

public:
    explicit LinePart(IUnknown *owner) : m_owner(owner)
    {
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        return m_owner->QueryInterface(iid, object);
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return m_owner->AddRef();
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        return m_owner->Release();
    }
};

class MultiCallPart : public LinePart<NewMultiCall>
{
public:
    OldMultiCall *Provider = nullptr;

    using LinePart::LinePart;

    ~MultiCallPart()
    {
        SafeRelease(Provider);
    }

    STDMETHODIMP Swap(const DWORD *a, const DWORD *b, OPERATION op) override
    {
        return Provider->Swap(a, b, op);
    }

    STDMETHODIMP DropActiveAcceptHeld(const DWORD *a, const DWORD *b, int reason, OPERATION op) override
    {
        return Provider->DropActiveAcceptHeld(a, b, reason, op);
    }
};

class SettingsPart : public LinePart<NewLineSettings>
{
public:
    OldLineSettings *Provider = nullptr;

    using LinePart::LinePart;

    ~SettingsPart()
    {
        SafeRelease(Provider);
    }

    STDMETHODIMP SetCallerId(DWORD setting, OPERATION op) override
    {
        return Provider->SetCallerId(setting, op);
    }
};

class ReducedLine : public LineBase<NewLine>
{
    MultiCallPart m_multiCall{this};
    SettingsPart m_settings{this};

public:
    HRESULT Attach(IUnknown *provider, const LineContext& context) override
    {
        const HRESULT hr = LineBase::Attach(provider, context);
        if (SUCCEEDED(hr))
        {
            provider->QueryInterface(IID_MultiCall, reinterpret_cast<void **>(&m_multiCall.Provider));
            provider->QueryInterface(IID_LineSettings, reinterpret_cast<void **>(&m_settings.Provider));
        }
        return hr;
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }

        *object = nullptr;
        if ((iid == __uuidof(IUnknown)) || (iid == IID_PhoneLine))
        {
            *object = this;
        }
        else if ((iid == IID_MultiCall) && (m_multiCall.Provider != nullptr))
        {
            *object = &m_multiCall;
        }
        else if ((iid == IID_LineSettings) && (m_settings.Provider != nullptr))
        {
            *object = &m_settings;
        }
        else
        {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    STDMETHODIMP AcceptIncoming(const DWORD *callId, int options, LPCWSTR, OPERATION op) override
    {
        return m_line->AcceptIncoming(callId, options, op);
    }

    STDMETHODIMP Initialize(NewLineHost *host) override
    {
        return InitializeWith(host);
    }
};

template <class Line>
HRESULT Create(IUnknown *provider, const LineContext& context, IUnknown **result)
{
    Line *line = new (std::nothrow) Line;
    if (line == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    const HRESULT hr = line->Attach(provider, context);
    if (FAILED(hr))
    {
        line->Release();
        return hr;
    }
    *result = line;
    return S_OK;
}
}

HRESULT CreateLine(ServiceShape shape, IUnknown *provider, const LineContext& context, IUnknown **line)
{
    *line = nullptr;
    if (provider == nullptr)
    {
        return E_POINTER;
    }
    switch (shape)
    {
    case ServiceNoMailbox:
        return Create<WideLine<NoMailboxLineHost>>(provider, context, line);
    case ServiceNoCodes:
        return Create<WideLine<NoCodesLineHost>>(provider, context, line);
    case ServiceEarlyMiddle:
        return Create<WideLine<EarlyMidLineHost, LPCWSTR>>(provider, context, line);
    case ServiceMiddle:
        return Create<WideLine<MidLineHost, LPCWSTR>>(provider, context, line);
    case ServiceReduced:
        return Create<ReducedLine>(provider, context, line);
    default:
        return E_UNEXPECTED;
    }
}
