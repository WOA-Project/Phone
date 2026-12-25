/*++

Module Name:

    ChannelInternal.h

Abstract:

    What the sources of the channel share.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once

#include "Adapter.h"
#include "LineAdapterChannel.h"

//
// App containers have to have the capability phoneCallSystem, which the voicemail wizard of
// Andromeda asks for. This is its SID, as DeriveCapabilitySidsFromName gives it.
//
#define PHONE_CALL_SYSTEM                                                                          \
    L"S-1-15-3-1024-2035927579-283314533-3422103930-3587774809-765962649-3034203285-3544878962-607181067"

//
// The capability phoneCall, which every phone app can have. CheckContainer only lets it use the
// commands for a caller ID app.
//
#define PHONE_CALL                                                                                 \
    L"S-1-15-3-1024-383293015-3350740429-1839969850-1819881064-1569454686-4198502490-78857879-1413643331"

//
// System, administrators, the service account and people signed in at the device. Nobody else and
// not over the network. 0x12019b is read and write without the right to add pipe instances. The
// label lets app containers write; CheckContainer turns away other programs of low integrity.
//
const WCHAR pipeAccess[] =
    L"D:P(D;;GA;;;NU)(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;LS)(A;;0x12019b;;;IU)(A;;0x12019b;;;" PHONE_CALL_SYSTEM L")(A;;0x12019b;;;" PHONE_CALL L")S:(ML;;NW;;;LW)";

//
// To wait for a change, but not to set or reset the events.
//
const WCHAR eventAccess[] =
    L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;LS)(A;;0x100000;;;IU)(A;;0x100000;;;" PHONE_CALL_SYSTEM L")";

//
// Marks the operations of the channel among those of the service.
//
const OPERATION operationMark = 0x43484E4C00000000; // "CHNL"

const DWORD timeout = 3000;

struct LineEntry
{
    GUID Id;
    IUnknown *Line;
    LineState *State;
};

struct Operation
{
    DWORD Id;
    HRESULT Result;
    DWORD Event;
    GUID Line;
    DWORD Value;
};

struct Change
{
    DWORD Id, Event, Value;
    GUID Line;
};

extern SRWLOCK g_lock;

extern LineEntry g_lines[8];

extern Operation g_operations[32];

extern HANDLE g_stop, g_thread;

extern Change g_changes[64];

extern DWORD g_lastChange;

extern HANDLE g_changeEvents[2];

extern std::wstring g_alert, g_serviceText;

extern HRESULT g_serviceHr;

extern DWORD g_serviceResult;

extern bool g_serviceAnswer;

extern volatile LONG g_recording;

extern GUID g_foreground;

extern bool g_foregroundKnown;

HRESULT
FindLine(const GUID &id,
         IUnknown **line,
         LineState **state);

HRESULT
FindCall(DWORD id,
         IUnknown **line,
         LineState **state,
         CallRecord &call,
         bool conference = false);

void
KeepContactName(DWORD call,
                const std::wstring &name);

HRESULT
SetCallOrigin(HANDLE pipe,
              const ChannelRequest &request);

HRESULT
CallerIdApp(HANDLE pipe,
            const ChannelRequest &request,
            ChannelReply &reply);

HRESULT
TextReplied(LPCWSTR number);

std::vector<CallRecord>
ConferenceOf(LineState *state,
             const CallRecord &call);

DWORD
NewOperation(DWORD event,
             const GUID &line);

HRESULT
OperationResult(DWORD id,
                DWORD &value);

HRESULT
QueryCapabilities(const WCHAR *text,
                  ChannelReply &reply);

HRESULT
ReadVoicemailNumbers(const WCHAR *line,
                     ChannelReply &reply);

void
Copy(WCHAR (&target)[channelText],
     const std::wstring &text);

void
SetUpgrade(LineState *state,
           DWORD call,
           DWORD upgrade,
           const GUID &id);

HRESULT
EndCall(IUnknown *line,
        LineState *state,
        DWORD call);

HRESULT
Upgrade(const ChannelRequest &request,
        ChannelReply &reply,
        IUnknown *line,
        LineState *state,
        const CallRecord &call);

HRESULT
RunOnLine(const ChannelRequest &request,
          ChannelReply &reply,
          IUnknown *line,
          LineState *state,
          const CallRecord *call);

HRESULT
CheckAccess(HANDLE pipe,
            DWORD command);

void CALLBACK
StopOthers(PTP_CALLBACK_INSTANCE,
           void *parameter);

void CALLBACK
Follow(PTP_CALLBACK_INSTANCE,
       void *changed);

struct Guard
{
    Guard()
    {
        AcquireSRWLockExclusive(&g_lock);
    }

    ~Guard()
    {
        ReleaseSRWLockExclusive(&g_lock);
    }
};
