/*++

Module Name:

    SystemEventTriggers.h

Abstract:

    The part of SystemEventTriggerControllerSink of PhoneService.dll 23595 that build 25346
    dropped. It starts background tasks of apps:

    - PhoneTriggerType.NewVoicemailMessage, for a new message.
    - PhoneTriggerType.LineChanged, when only the number of messages changes.
    - PhoneTriggerType.AirplaneModeDisabledForEmergencyCall. The trigger itself stayed until
      29639, but the service no longer dials emergency calls itself and so never fires it.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "WorkQueue.h"
#include <vector>

const UINT64 WNF_SEB_NEW_VOICEMAIL_MESSAGE = 0x41840B3EA3BD5875;
const UINT64 WNF_SEB_LINE_CHANGED = 0x41840B3EA3BD6875;
const UINT64 WNF_SEB_AIRPLANE_MODE_DISABLED_FOR_EMERGENCY_CALL = 0x41840B3EA3BD7075;

//
// The data of the triggers. The first GUID says what it is.
//
struct NewVoicemailMessageData
{
    GUID Format;
    GUID Line;
    DWORD Count;
    WCHAR Text[256]; // of the operator
};
static_assert(sizeof(NewVoicemailMessageData) == 548, "NewVoicemailMessageData");

struct LineChangedData
{
    GUID Format;
    GUID Line;
    DWORD Kind;
    DWORD Properties;
};
static_assert(sizeof(LineChangedData) == 40, "LineChangedData");

enum ShellEvent
{
    ShellReady,
    ShellScreenOff,
    ShellScreenOn
};
using ShellCallback = void (*)(void *context, ShellEvent event);

// ShellEvents.cpp
void PublishSystemEvent(UINT64 state, const void *data, ULONG size);
HRESULT WatchShell(ShellCallback callback, void *context, void **watch);
void UnwatchShell(void *watch); // waits for the callback

class SystemEventTriggers : public Object<IUnknown>
{
    struct Line
    {
        GUID Id;
        bool ServiceOn;
        DWORD Capabilities;
        DWORD Voicemails;
        DWORD ToldVoicemails; // what apps know
    };

    CRITICAL_SECTION m_lock;
    std::vector<Line> m_lines;
    void *m_watch = nullptr;
    bool m_shellReady = false;
    bool m_screenOff = false;

    ~SystemEventTriggers();
    Line& FindLine(const GUID& id);
    void TellLineChanged(Line& line);

    static void OnShellEvent(void *context, ShellEvent event);

public:
    SystemEventTriggers();
    HRESULT Start();
    void Shutdown();

    void OnLineState(const GUID& line, bool serviceOn, DWORD capabilities);
    void OnLineGone(const GUID& line);
    void OnVoicemailCount(const GUID& line, DWORD count, bool newMessage, PCWSTR text);
    void OnEmergencyCall();
};
