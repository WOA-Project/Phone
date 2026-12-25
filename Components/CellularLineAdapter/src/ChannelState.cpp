/*++

Module Name:

    ChannelState.cpp

Abstract:

    What the channel knows: the lines, the running operations, and the changes that clients wait
    for.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "ChannelInternal.h"
#include <sddl.h>
#include <wtsapi32.h>

namespace
{
DWORD g_nextOperation;

} // namespace

SRWLOCK g_lock = SRWLOCK_INIT;

LineEntry g_lines[8];

Operation g_operations[32];

HANDLE g_stop, g_thread;

Change g_changes[64]; // by number

DWORD g_lastChange;

HANDLE g_changeEvents[2];

std::wstring g_alert, g_serviceText;

HRESULT g_serviceHr = S_OK;

DWORD g_serviceResult;

bool g_serviceAnswer;

volatile LONG g_recording; // a recording was started, so the calls are followed

GUID g_foreground; // the line the phone app shows

bool g_foregroundKnown;

HRESULT
FindLine(const GUID &id,
         IUnknown **line,
         LineState **state)
{
    Guard guard;
    for (LineEntry &e : g_lines)
    {
        if (e.Line && e.Id == id)
        {
            (*line = e.Line)->AddRef();
            (*state = e.State)->AddRef();
            return S_OK;
        }
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

/*++

Routine Description:

    The line with a call, and what is known about the call. The id of a conference gives its
    first call.

--*/

HRESULT
FindCall(DWORD id,
         IUnknown **line,
         LineState **state,
         CallRecord &call,
         bool conference)
{
    Guard guard;
    for (LineEntry &e : g_lines)
    {
        if (!e.Line)
        {
            continue;
        }
        Lock lock(e.State->Section);
        for (const CallRecord &c : e.State->Calls)
        {
            if ((conference ? c.Conference : c.Id) != id)
            {
                continue;
            }
            call = c;
            (*line = e.Line)->AddRef();
            (*state = e.State)->AddRef();
            return S_OK;
        }
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

void
KeepContactName(DWORD call,
                const std::wstring &name)
{
    Guard guard;
    for (LineEntry &e : g_lines)
    {
        if (!e.Line)
        {
            continue;
        }
        Lock lock(e.State->Section);
        for (CallRecord &c : e.State->Calls)
        {
            if (c.Id == call)
            {
                c.Contact = name;
            }
        }
    }
}

std::vector<CallRecord>
ConferenceOf(LineState *state,
             const CallRecord &call)
{
    if (!call.Conference)
    {
        return {call};
    }
    std::vector<CallRecord> calls;
    Lock lock(state->Section);
    for (const CallRecord &c : state->Calls)
    {
        if (c.Conference == call.Conference)
        {
            calls.push_back(c);
        }
    }
    return calls;
}

/*++

Routine Description:

    event: the change to report when it is done, or 0

--*/

DWORD
NewOperation(DWORD event,
             const GUID &line)
{
    Guard guard;
    if (!++g_nextOperation)
    {
        ++g_nextOperation;
    }
    g_operations[g_nextOperation % ARRAYSIZE(g_operations)] = {g_nextOperation, E_PENDING, event,
                                                               line, 0};
    return g_nextOperation;
}

HRESULT
OperationResult(DWORD id,
                DWORD &value)
{
    Guard guard;
    const Operation &o = g_operations[id % ARRAYSIZE(g_operations)];
    if (!id || o.Id != id)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    value = o.Value;
    return o.Result;
}

void
AddChannelLine(const GUID &id,
               IUnknown *line,
               LineState *state)
{
    RemoveChannelLine(id);
    Guard guard;
    for (LineEntry &e : g_lines)
    {
        if (!e.Line)
        {
            e = {id, line, state};
            line->AddRef();
            state->AddRef();
            return;
        }
    }
}

void
RemoveChannelLine(const GUID &id)
{
    LineEntry old = {};
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (e.Line && e.Id == id)
            {
                old = e;
                e = {};
            }
        }
    }
    if (old.Line)
    {
        old.Line->Release();
        old.State->Release();
    }
}

/*++

Routine Description:

    True for an operation that the service did not start and must not hear of.

--*/

bool
CompleteChannelOperation(HRESULT result,
                         OPERATION operation)
{
    if ((operation & 0xFFFFFFFF00000000) != operationMark)
    {
        return false;
    }
    DWORD id = static_cast<DWORD>(operation);
    DWORD event = 0;
    GUID line = {};
    {
        Guard guard;
        Operation &o = g_operations[id % ARRAYSIZE(g_operations)];
        if (o.Id == id && o.Result == E_PENDING)
        {
            o.Result = result;
            event = o.Event;
            line = o.Line;
        }
    }
    if (event)
    {
        ReportChange(event, line, FAILED(result) ? changeFailed : 0);
    }
    return true;
}

/*++

Routine Description:

    The change is there before its event, and the event of the change before is taken back only
    then.

--*/

void
ReportChange(DWORD event,
             const GUID &line,
             DWORD value)
{
    Guard guard;
    const DWORD id = ++g_lastChange;
    g_changes[id % ARRAYSIZE(g_changes)] = {id, event, value, line};
    if (g_changeEvents[(id + 1) & 1])
    {
        ResetEvent(g_changeEvents[(id + 1) & 1]);
    }
    if (g_changeEvents[id & 1])
    {
        SetEvent(g_changeEvents[id & 1]);
    }
}

void
ReportServiceResult(HRESULT result,
                    const std::wstring &text,
                    bool answer)
{
    {
        Guard guard;
        g_serviceText = text;
        g_serviceHr = result;
        g_serviceAnswer = answer;
        g_serviceResult++;
    }
    ReportChange(ChangeServiceResult, GUID(), result);
}

void
ReportNetworkAlert(LPCWSTR text)
{
    Guard guard;
    g_alert = text ? text : L"";
}

void
StopOtherVoicemail(const GUID &line)
{
    GUID *active = new GUID(line);
    if (!TrySubmitThreadpoolCallback(StopOthers, active, nullptr))
    {
        delete active;
    }
}

void
FollowRecordings(bool changed)
{
    static int yes;
    if (g_recording || changed)
    {
        TrySubmitThreadpoolCallback(Follow, changed ? &yes : nullptr, nullptr);
    }
}

/*++

Routine Description:

    The app line has the call, or gave up. The id is the one the app got when it was started.

--*/

void
EndUpgrade(const GUID &id,
           bool end)
{
    IUnknown *line = nullptr;
    LineState *state = nullptr;
    DWORD call = 0;
    if (id == GUID())
    {
        return;
    }
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (!e.Line || line)
            {
                continue;
            }
            Lock lock(e.State->Section);
            for (const CallRecord &c : e.State->Calls)
            {
                if (!line && c.UpgradeId == id && c.Details.Upgrade == UpgradeRunning)
                {
                    call = c.Id;
                    (line = e.Line)->AddRef();
                    (state = e.State)->AddRef();
                }
            }
        }
    }
    if (!line)
    {
        return;
    }
    HRESULT hr = end ? EndCall(line, state, call) : S_OK;
    if (FAILED(hr))
    {
        Log("the moved call does not end: %08lx", hr);
    }
    else
    {
        SetUpgrade(state, call, end ? UpgradeEnded : 0, GUID());
    }
    line->Release();
    state->Release();
}
