/*++

Module Name:

    EmergencyMode.cpp

Abstract:

    See EmergencyMode.h. The conditions are those of _OnLineStateChanged, _OnCallsChangedMessage
    and RefreshEcbmState of PhoneController.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "EmergencyMode.h"
#include "LineFacts.h"

namespace
{
//
// The technologies for which the end of the mode takes the question away
//
const int TechnologyCdma = 1;
const int TechnologyIms = 4;
}

EmergencyMode::EmergencyMode(PhoneCommands *commands, CallProgress *progress)
    : m_commands(commands), m_progress(progress)
{
    InitializeCriticalSection(&m_lock);
    m_progress->AddRef();
}

EmergencyMode::~EmergencyMode()
{
    m_progress->Release();
    DeleteCriticalSection(&m_lock);
}

void EmergencyMode::Shutdown()
{
    WantsToCall old; // released after the lock
    Lock lock(m_lock);
    m_stopped = true;
    old.swap(m_wantsToCall);
    lock.Leave();
}

void EmergencyMode::SetWantsToCall(const WantsToCall& wantsToCall)
{
    Lock lock(m_lock);
    m_wantsToCall = wantsToCall;
}

void EmergencyMode::OnLineState(const GUID& line, int technology, bool on, int capabilities)
{
    if ((capabilities & CapabilityEmergencyMode) != 0)
    {
        Lock lock(m_lock);
        if (m_on && !on)
        {
            m_asked = false;
        }
        m_on = on;
        m_line = line;
    }
    if (!on && ((technology == TechnologyCdma) || (technology == TechnologyIms)))
    {
        m_progress->OnEmergencyModeEnd();
    }
}

void EmergencyMode::OnCalls(const std::vector<KnownCall>&, bool)
{
    //
    // PhoneCommands is told of the calls first.
    //
    GUID line;
    {
        Lock lock(m_lock);
        if (!m_on || m_asked || m_stopped || m_commands->HasActiveCall())
        {
            return;
        }
        m_asked = true;
        line = m_line;
    }
    Ask(line);
}

void EmergencyMode::Refresh(const GUID& line)
{
    GUID known;
    {
        Lock lock(m_lock);
        if (!m_on || m_stopped || m_commands->HasActiveCall())
        {
            return;
        }
        known = (line != GUID_NULL) ? line : m_line; // the client does not say which
    }
    Ask(known);
}

void EmergencyMode::Ask(const GUID& line)
try
{
    const ComPtr<EmergencyMode> self(this);
    m_progress->AskEmergencyMode([self, line] { self->m_commands->ExitEmergencyCallbackMode(line); },
                                 [self, line] {
                                     WantsToCall call;
                                     {
                                         Lock lock(self->m_lock);
                                         call = self->m_wantsToCall;
                                     }
                                     if (call)
                                     {
                                         call(line);
                                     }
                                 });
}
catch (const std::exception&)
{
}
