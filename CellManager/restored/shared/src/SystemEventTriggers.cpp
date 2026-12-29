/*++

Module Name:

    SystemEventTriggers.cpp

Abstract:

    See SystemEventTriggers.h.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "SystemEventTriggers.h"

namespace
{
const GUID FormatNewVoicemailMessage = {
    0x4456c5c3, 0xdc01, 0x4ff3, {0xaf, 0x4e, 0x06, 0xf4, 0xeb, 0xcc, 0x3b, 0x09}};
const GUID FormatLineChanged = {
    0x5c90cd39, 0x2b89, 0x4c1c, {0xaa, 0x3b, 0x19, 0x95, 0x09, 0x58, 0xcb, 0xda}};

const DWORD KindPropertiesChanged = 2;
const DWORD PropertyVoicemailCount = 0x2;

const DWORD CapabilityVoice = 0x40;
}

SystemEventTriggers::SystemEventTriggers()
{
    InitializeCriticalSection(&m_lock);
}

SystemEventTriggers::~SystemEventTriggers()
{
    DeleteCriticalSection(&m_lock);
}

HRESULT SystemEventTriggers::Start()
{
    return WatchShell(OnShellEvent, this, &m_watch);
}

void SystemEventTriggers::Shutdown()
{
    if (m_watch != nullptr)
    {
        UnwatchShell(m_watch);
        m_watch = nullptr;
    }
}

//
// Under the lock
//
SystemEventTriggers::Line& SystemEventTriggers::FindLine(const GUID& id)
{
    for (Line& line : m_lines)
    {
        if (line.Id == id)
        {
            return line;
        }
    }
    m_lines.push_back({id});
    return m_lines.back();
}

//
// Waits until there is a shell and the screen is on. Under the lock.
//
void SystemEventTriggers::TellLineChanged(Line& line)
{
    if (!m_shellReady || m_screenOff || (line.Voicemails == line.ToldVoicemails))
    {
        return;
    }
    const LineChangedData data = {FormatLineChanged, line.Id, KindPropertiesChanged, PropertyVoicemailCount};
    PublishSystemEvent(WNF_SEB_LINE_CHANGED, &data, sizeof(data));
    line.ToldVoicemails = line.Voicemails;
}

void SystemEventTriggers::OnShellEvent(void *context, ShellEvent event)
{
    SystemEventTriggers *self = static_cast<SystemEventTriggers *>(context);
    Lock lock(self->m_lock);
    if (event == ShellReady)
    {
        self->m_shellReady = true;
    }
    else
    {
        self->m_screenOff = (event == ShellScreenOff);
    }
    for (Line& line : self->m_lines)
    {
        self->TellLineChanged(line);
    }
}

void SystemEventTriggers::OnLineState(const GUID& id, bool serviceOn, DWORD capabilities)
try
{
    Lock lock(m_lock);
    Line& line = FindLine(id);
    line.ServiceOn = serviceOn;
    line.Capabilities = capabilities;
}
catch (const std::exception&)
{
}

void SystemEventTriggers::OnLineGone(const GUID& id)
{
    Lock lock(m_lock);
    for (auto line = m_lines.begin(); line != m_lines.end(); ++line)
    {
        if (line->Id == id)
        {
            m_lines.erase(line);
            return;
        }
    }
}

//
// A new message does not wait for the screen.
//
void SystemEventTriggers::OnVoicemailCount(const GUID& id, DWORD count, bool newMessage, PCWSTR text)
try
{
    Lock lock(m_lock);
    Line& line = FindLine(id);
    line.Voicemails = count;
    if (!newMessage)
    {
        TellLineChanged(line);
        return;
    }

    NewVoicemailMessageData data = {FormatNewVoicemailMessage, id, count};
    if (text != nullptr)
    {
        wcsncpy_s(data.Text, text, _TRUNCATE);
    }
    PublishSystemEvent(WNF_SEB_NEW_VOICEMAIL_MESSAGE, &data, sizeof(data));
    line.ToldVoicemails = count;
}
catch (const std::exception&)
{
}

//
// The modem leaves airplane mode for an emergency call.
//
void SystemEventTriggers::OnEmergencyCall()
{
    Lock lock(m_lock);
    for (const Line& line : m_lines)
    {
        if (((line.Capabilities & CapabilityVoice) != 0) && !line.ServiceOn)
        {
            PublishSystemEvent(WNF_SEB_AIRPLANE_MODE_DISABLED_FOR_EMERGENCY_CALL, nullptr, 0);
            return;
        }
    }
}
