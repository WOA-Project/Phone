/*++

Module Name:

    EmergencyMode.h

Abstract:

    After an emergency call the network can keep the phone in the emergency callback mode, where
    it takes no other calls. The phone service told the user when the call was over and offered to
    end the mode. PhoneController lost that together with the commands of PhoneCommands.h.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "CallProgress.h"
#include "PhoneCommands.h"

class EmergencyMode : public Object<CallWatcher>
{
public:
    using WantsToCall = std::function<void(const GUID& line)>;

private:
    CRITICAL_SECTION m_lock;
    ComPtr<PhoneCommands> m_commands;
    CallProgress *const m_progress;
    WantsToCall m_wantsToCall;
    GUID m_line = {};    // that can have the mode
    bool m_on = false;
    bool m_asked = false;
    bool m_stopped = false;

    ~EmergencyMode();
    void Ask(const GUID& line);

public:
    EmergencyMode(PhoneCommands *commands, CallProgress *progress);
    void Shutdown();
    void SetWantsToCall(const WantsToCall& wantsToCall);
    void OnLineState(const GUID& line, int technology, bool on, int capabilities);
    void Refresh(const GUID& line);
    void STDMETHODCALLTYPE OnCalls(const std::vector<KnownCall>& calls, bool changed) override;
};
