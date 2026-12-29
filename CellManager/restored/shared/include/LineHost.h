/*++

Module Name:

    LineHost.h

Abstract:

    The phone service as a line of an old provider sees it. What the line reports goes on to
    the real service, in the order and the structures of that build.

    Some reports have no place there any more. The results of service codes go to CodeDialer,
    tones to CallProgress. CallHistory only listens. Voicemail, and in the reduced service also
    upgrades of calls, stop here until those are back.

    The services of 25227 and 25300 still take most of them, and then get them.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "CallHistory.h"
#include "CallNames.h"
#include "CallProgress.h"
#include "PhoneWnfPublisher.h"
#include "PhoneCommands.h"
#include "EmergencyMode.h"
#include "LineFacts.h"
#include "RecordingControl.h"
#include "SystemEventTriggers.h"
#include <memory>
#include <type_traits>

//
// Host is NoMailboxLineHost, NoCodesLineHost, EarlyMidLineHost, MidLineHost or NewLineHost.
//
template <class Host>
class LineHost : public Object<OldLineHost>, private CallReceiver
{
    static constexpr bool TakesServiceCodes = std::is_same<Host, NoMailboxLineHost>::value;
    static constexpr bool TakesVoicemail = std::is_base_of<LateLineHostStart, Host>::value;
    static constexpr bool Reduced = std::is_same<Host, NewLineHost>::value;
    using CallUpdate =
        std::conditional_t<TakesVoicemail, OldCallUpdate, std::conditional_t<Reduced, NewCallUpdate, MidCallUpdate>>;
    using LineConfig =
        std::conditional_t<TakesVoicemail, OldLineConfig, std::conditional_t<Reduced, NewLineConfig, MidLineConfig>>;
    using CallsMethod = HRESULT (STDMETHODCALLTYPE Host::*)(const CallUpdate *, UINT);

    static constexpr size_t ConfigCountry = 2740;

    Host *m_host;
    CodeDialer *m_dialer;     // null: a line of an IMS client, or the service does it
    CallProgress *m_progress; // null: this PC has no lines of a SIM, or the service does it
    CallHistory *m_history;   // null: this PC has no lines of a SIM
    PhoneWnfPublisher *m_publisher; // null: not the line of a SIM
    SystemEventTriggers *m_triggers; // null: the service does service codes
    ComPtr<RecordingControl> m_recording; // null: the service has its own
    ComPtr<PhoneCommands> m_commands;     // as m_history
    ComPtr<LineFacts> m_facts;            // as m_commands
    ComPtr<EmergencyMode> m_emergency;    // as m_commands. Also null: the service does it
    CallNames *m_names = nullptr;    // null: without a history
    const GUID m_lineId;

    ~LineHost()
    {
        if (m_names != nullptr)
        {
            m_names->Detach();
        }
        SafeRelease(m_names);
        SafeRelease(m_triggers);
        SafeRelease(m_publisher);
        SafeRelease(m_history);
        SafeRelease(m_progress);
        SafeRelease(m_dialer);
        m_host->Release();
    }

    HRESULT SendCalls(CallsMethod method, const OldCallUpdate *updates, UINT count)
    {
        if ((updates == nullptr) || (count == 0))
        {
            return (m_host->*method)(nullptr, 0);
        }
        if constexpr (TakesVoicemail)
        {
            return (m_host->*method)(updates, count);
        }
        else
        {
            return SendConverted(method, updates, count);
        }
    }

    HRESULT SendConverted(CallsMethod method, const OldCallUpdate *updates, UINT count)
    {
        std::unique_ptr<CallUpdate[]> converted(new (std::nothrow) CallUpdate[count]);
        if (converted == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        for (UINT i = 0; i < count; i++)
        {
            ConvertCallUpdate(updates[i], converted[i]);
        }
        return (m_host->*method)(converted.get(), count);
    }

    HRESULT SendCallsToService(const OldCallUpdate *updates, UINT count) override
    {
        return SendCalls(&Host::OnCallsChanged, updates, count);
    }

public:
    LineHost(Host *host, CodeDialer *dialer, CallProgress *progress, CallHistory *history,
             PhoneWnfPublisher *publisher, SystemEventTriggers *triggers, RecordingControl *recording,
             PhoneCommands *commands, LineFacts *facts, EmergencyMode *emergency, const GUID& lineId)
        : m_host(host), m_dialer(dialer), m_progress(progress), m_history(history), m_publisher(publisher),
          m_triggers(triggers), m_recording(recording), m_commands(commands), m_facts(facts), m_emergency(emergency),
          m_lineId(lineId)
    {
        host->AddRef();
        if (triggers != nullptr)
        {
            triggers->AddRef();
        }
        if (publisher != nullptr)
        {
            publisher->AddRef();
        }
        if (history != nullptr)
        {
            history->AddRef();
            m_names = new (std::nothrow) CallNames(this, history);
            if (m_names != nullptr)
            {
                history->SetCallerSink(lineId, m_names);
            }
        }
        if (progress != nullptr)
        {
            progress->AddRef();
        }
        if (dialer != nullptr)
        {
            dialer->AddRef();
        }
    }

    CallNames *GetNames() const
    {
        return m_names;
    }

    STDMETHODIMP CreatePhoneCall(DWORD *callId) override
    {
        return m_host->CreatePhoneCall(callId);
    }

    STDMETHODIMP OnAlertText(LPCWSTR text) override
    {
        if (m_commands != nullptr)
        {
            m_commands->OnAlertText(text);
        }
        return m_host->OnAlertText(text);
    }

    STDMETHODIMP OperationComplete(HRESULT result, OPERATION op) override
    {
        if ((m_commands != nullptr) && m_commands->OnOperationComplete(result, op))
        {
            return S_OK;
        }
        if ((m_recording != nullptr) && m_recording->OnOperationComplete(result, op))
        {
            return S_OK;
        }
        if ((m_names != nullptr) && m_names->OnOperationComplete(op))
        {
            return S_OK;
        }
        if ((m_dialer != nullptr) && m_dialer->OnOperationComplete(op))
        {
            return S_OK;
        }
        return m_host->OperationComplete(result, op);
    }

    STDMETHODIMP OnCallsChanged(const OldCallUpdate *updates, UINT count) override
    {
        if (m_names != nullptr)
        {
            m_names->Screen(updates, count);
        }
        if (m_dialer != nullptr)
        {
            m_dialer->OnCallsChanged(updates, count);
        }
        if (m_progress != nullptr)
        {
            m_progress->OnCallsChanged(m_lineId, updates, count);
        }
        if (m_history != nullptr)
        {
            m_history->OnCallsChanged(m_lineId, updates, count, m_names);
        }
        return (m_names != nullptr) ? m_names->Send(updates, count) : SendCallsToService(updates, count);
    }

    STDMETHODIMP OnVoipAppCallStateChanged(const OldCallUpdate *updates, UINT count) override
    {
        return SendCalls(&Host::OnVoipAppCallStateChanged, updates, count);
    }

    //
    // The service refuses every call on a line without service, emergency calls included. A
    // line that can make those is therefore always reported in service, and CodeDialer holds
    // back the others.
    //
    // The service of 25300 still shows its notice about emergency mode, but crashes when the user
    // ends the mode there. So it does not get to know of it, and EmergencyMode asks instead.
    //
    STDMETHODIMP OnLineStateChanged(int serviceOn, int p2, int emergencyCallback, int p4, int p5, int p6,
                                    int p7, int p8, int p9) override
    {
        if (m_facts != nullptr)
        {
            m_facts->OnLineState(m_lineId, serviceOn, p2, emergencyCallback, p6, p7, p8, p9);
        }
        if (m_emergency != nullptr)
        {
            m_emergency->OnLineState(m_lineId, p2, emergencyCallback != 0, p9);
        }
        if (m_progress != nullptr)
        {
            m_progress->OnLineState(m_lineId, serviceOn != 0);
        }
        if (m_history != nullptr)
        {
            m_history->OnLineState(m_lineId, p9);
        }
        if (m_triggers != nullptr)
        {
            m_triggers->OnLineState(m_lineId, serviceOn != 0, p9);
        }
        if (m_dialer != nullptr)
        {
            m_dialer->OnLineStateChanged(serviceOn != 0, p2);
            serviceOn = TRUE;
        }
        if (m_names != nullptr)
        {
            m_names->SetCapabilities(p9);
        }
        if ((m_names != nullptr) && !serviceOn)
        {
            m_names->OnServiceLost();
        }
        if constexpr (!Reduced)
        {
            if constexpr (std::is_same<Host, NoCodesLineHost>::value)
            {
                if (m_emergency != nullptr)
                {
                    emergencyCallback = FALSE;
                }
            }
            return m_host->OnLineStateChanged(serviceOn, p2, emergencyCallback, p4, p5, p6, p7, p8, p9);
        }
        else
        {
            return m_host->OnLineStateChanged(serviceOn, p2, p4, p5, p6, p7, p8, p9);
        }
    }

    STDMETHODIMP OnRegistrationInfoChanged(LPCWSTR a, LPCWSTR b, LPCWSTR c, LPCWSTR d, int e, int f, int g,
                                           int *h) override
    {
        if (m_dialer != nullptr)
        {
            m_dialer->OnRegistrationInfoChanged(a, e);
        }
        if (m_history != nullptr)
        {
            m_history->OnLineOperator(m_lineId, b);
        }
        if (m_facts != nullptr)
        {
            m_facts->OnRegistration(m_lineId, a, c, d, e, f, g, h);
        }
        return m_host->OnRegistrationInfoChanged(a, b, c, d, e, f, g, h);
    }

    STDMETHODIMP OnLockInfoChanged(const void *info) override
    {
        return m_host->OnLockInfoChanged(info);
    }

    STDMETHODIMP OnSignalStrengthChanged(int strength) override
    {
        if (m_facts != nullptr)
        {
            m_facts->OnSignalStrength(m_lineId, strength);
        }
        return m_host->OnSignalStrengthChanged(strength);
    }

    STDMETHODIMP OnConfigurationChanged(const OldLineConfig *config) override
    {
        if (config == nullptr)
        {
            return E_POINTER;
        }
        if (m_dialer != nullptr)
        {
            m_dialer->OnConfigurationChanged(*config);
        }
        if (m_facts != nullptr)
        {
            m_facts->OnConfiguration(m_lineId, *config);
        }

        if ((m_progress != nullptr) && (config->Fields() & OldLineConfig::Country))
        {
            DWORD country;
            CopyMemory(&country, config->Data + ConfigCountry, sizeof(country));

            OldCellularLine *cellular = (m_dialer != nullptr) ? m_dialer->GetCellularLine() : nullptr;
            m_progress->OnLineCountry(m_lineId, cellular, country);
        }

        if (m_history != nullptr)
        {
            m_history->OnLineConfiguration(m_lineId, *config);
        }
        if (m_publisher != nullptr)
        {
            m_publisher->OnLineConfiguration(m_lineId, *config);
        }

        if constexpr (TakesVoicemail)
        {
            return m_host->OnConfigurationChanged(config);
        }
        else
        {
            std::unique_ptr<LineConfig> converted(new (std::nothrow) LineConfig);
            if (converted == nullptr)
            {
                return E_OUTOFMEMORY;
            }
            ConvertLineConfig(*config, *converted);
            return m_host->OnConfigurationChanged(converted.get());
        }
    }

    STDMETHODIMP OnVoicemailProvisioningChanged(int state) override
    {
        if (m_facts != nullptr)
        {
            m_facts->OnVoicemailSetUp(m_lineId, state);
        }
        if constexpr (TakesVoicemail)
        {
            return m_host->OnVoicemailProvisioningChanged(state);
        }
        else
        {
            return S_OK;
        }
    }

    STDMETHODIMP OnVoicemailConnectivityChanged(int state) override
    {
        if (m_facts != nullptr)
        {
            m_facts->OnVoicemailConnection(m_lineId, state);
        }
        return S_OK;
    }

    STDMETHODIMP OnVoicemailCountChanged(int count, int newMessage, LPCWSTR text) override
    {
        if (m_facts != nullptr)
        {
            m_facts->OnVoicemailCount(m_lineId, count);
        }
        if constexpr (TakesVoicemail)
        {
            return m_host->OnVoicemailCountChanged(count, newMessage, text);
        }
        else
        {
            if (m_triggers != nullptr)
            {
                m_triggers->OnVoicemailCount(m_lineId, count, newMessage != 0, text);
            }
            return S_OK;
        }
    }

    STDMETHODIMP OnServiceCodeExecutionComplete(IUnknown *result, int show) override
    {
        if constexpr (TakesServiceCodes)
        {
            return m_host->OnServiceCodeExecutionComplete(result, show);
        }
        else
        {
            if (m_dialer != nullptr)
            {
                m_dialer->OnServiceCodeExecutionComplete(result, show);
            }
            return S_OK;
        }
    }

    STDMETHODIMP OnToneNotification(int type, LPCWSTR digits, int on, int off) override
    {
        if constexpr (TakesVoicemail)
        {
            return m_host->OnToneNotification(type, digits, on, off);
        }
        else
        {
            return (m_progress != nullptr) ? m_progress->OnToneNotification(m_lineId, type, digits, on, off) : S_OK;
        }
    }

    STDMETHODIMP OnComponentsChanged() override
    {
        return m_host->OnComponentsChanged();
    }

    STDMETHODIMP OnAsyncApiCompleted(int a, int b) override
    {
        return m_host->OnAsyncApiCompleted(a, b);
    }

    STDMETHODIMP OnDetermineContactRemoteInfoComplete([[maybe_unused]] LPCWSTR a,
                                                      [[maybe_unused]] UINT64 b) override
    {
        if constexpr (!Reduced)
        {
            return m_host->OnDetermineContactRemoteInfoComplete(a, b);
        }
        else
        {
            return S_OK;
        }
    }

    STDMETHODIMP OnDetermineCallUpgradeSupportLevelComplete([[maybe_unused]] int a,
                                                            [[maybe_unused]] UINT64 b) override
    {
        if constexpr (!Reduced)
        {
            return m_host->OnDetermineCallUpgradeSupportLevelComplete(a, b);
        }
        else
        {
            return S_OK;
        }
    }

    STDMETHODIMP EndUpgradeOriginationCall([[maybe_unused]] const GUID *id) override
    {
        if constexpr (!Reduced)
        {
            return m_host->EndUpgradeOriginationCall(id);
        }
        else
        {
            return S_OK;
        }
    }

    STDMETHODIMP CancelUpgrade([[maybe_unused]] const GUID *id) override
    {
        if constexpr (!Reduced)
        {
            return m_host->CancelUpgrade(id);
        }
        else
        {
            return S_OK;
        }
    }

    STDMETHODIMP OnCallMovedToLine(const DWORD *callId) override
    {
        return m_host->OnCallMovedToLine(callId);
    }

    STDMETHODIMP OnWiFiCallingDisabled() override
    {
        if constexpr (!Reduced)
        {
            return m_host->OnWiFiCallingDisabled();
        }
        else
        {
            return S_OK;
        }
    }

    STDMETHODIMP OnWifiCallDropWarning() override
    {
        return m_host->OnWifiCallDropWarning();
    }

    STDMETHODIMP UpdateLineSecurityPolicy(int policy) override
    {
        return m_host->UpdateLineSecurityPolicy(policy);
    }

    STDMETHODIMP OnBluetoothHandsFreeDeviceStateChanged(int a, int b, int c) override
    {
        return m_host->OnBluetoothHandsFreeDeviceStateChanged(a, b, c);
    }
};
