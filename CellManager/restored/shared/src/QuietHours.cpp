/*++

Module Name:

    QuietHours.cpp

Abstract:

    CallsAssistantMode and AssistantModeBase of the phone service of 23595. See QuietHours.h.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "QuietHours.h"
#include "CallHistory.h"
#include "WorkQueue.h"

QuietHours::QuietHours() : m_queue(new WorkQueue)
{
}

QuietHours::~QuietHours()
{
    m_queue->Release();
}

HRESULT QuietHours::Start()
{
    return WatchQuietHours(OnSettingsChanged, this, &m_watch);
}

void QuietHours::Shutdown()
{
    m_stopped = true;
    if (m_watch != nullptr)
    {
        UnwatchQuietHours(m_watch);
        m_watch = nullptr;
    }
}

void QuietHours::OnSettingsChanged(void *context)
{
    const auto self = static_cast<QuietHours *>(context);
    self->m_queue->AddFunction([owner = Reference<QuietHours>(self)] { owner.Object->ReadSettings(); });
}

//
// CallsAssistantMode::_FetchQuietHoursSettings. An error leaves the last answer.
//
void QuietHours::ReadSettings()
{
    BOOL allowed = FALSE;
    if (!m_stopped &&
        SUCCEEDED(AskQuietHours([&allowed](TelephonyQuietHours *object) { return object->ShouldAllowAllCalls(&allowed); })))
    {
        m_allowsAll = allowed != FALSE;
    }
}

//
// CallsAssistantMode::IsOn
//
bool QuietHours::IsOn() const
{
    DWORD value;
    return GetQuietHoursOverride(value) ? (value == 1) : !m_allowsAll;
}

//
// CallsAssistantMode::IsCallsAllowedForContact. An error does not let the call through.
//
bool QuietHours::AllowsCall(const ContactId *contact, PCWSTR number)
{
    std::wstring text;
    if ((contact != nullptr) && FAILED(GetContactText(*contact, text)))
    {
        return false;
    }
    BOOL allowed = FALSE;
    const HRESULT hr = AskQuietHours([&](TelephonyQuietHours *object) {
        return object->ShouldAllowCall(text.c_str(), number, &allowed);
    });
    return SUCCEEDED(hr) && allowed;
}

void QuietHours::EnterEmergencyMode()
{
    m_queue->AddFunction(
        [] { AskQuietHours([](TelephonyQuietHours *object) { return object->EnterEmergencyMode(); }); });
}
