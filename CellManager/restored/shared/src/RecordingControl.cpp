/*++

Module Name:

    RecordingControl.cpp

Abstract:

    See RecordingControl.h.

    The service did this on the thread that handles its messages. Here a queue does it, with a
    copy of the calls that CallHistory knows.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "RecordingControl.h"

namespace
{
const OPERATION FirstRecordingOperation = 0x7000000000000000; // CallNames has those from 0x6000000000000000

const DWORD CallTalking = 3;
const DWORD CallHeld = 4;
const DWORD CallIdle = 5;
const int ConferenceDirection = 2;

const WCHAR NoText[] = L"-";

bool IsLess(const GUID& a, const GUID& b)
{
    return memcmp(&a, &b, sizeof(a)) < 0;
}

const KnownCall *FindCall(const std::vector<KnownCall>& calls, DWORD id)
{
    for (const KnownCall& call : calls)
    {
        if (call.Id == id)
        {
            return &call;
        }
    }
    return nullptr;
}

const KnownCall *FindCallInConference(const std::vector<KnownCall>& calls, DWORD conference)
{
    for (const KnownCall& call : calls)
    {
        if ((conference != 0) && (call.Conference == conference))
        {
            return &call;
        }
    }
    return nullptr;
}

PCWSTR TextOrDash(const std::wstring& text)
{
    return text.empty() ? NoText : text.c_str();
}

/*++

Routine Description:

    What has to happen with a recording, because of the calls of its line.

Arguments:

    recordedCall - The call or conference that is recorded.

    recording - The state of the recording, active or paused.

--*/

void ReviewCallStates(const std::vector<KnownCall>& calls, const GUID& lineId, DWORD recordedCall, int recording,
                      bool *exists, bool *finish, bool *pause)
{
    for (const KnownCall& call : calls)
    {
        if (call.Line != lineId)
        {
            continue;
        }
        if ((call.Id != recordedCall) && (call.Conference != recordedCall))
        {
            if (call.State == CallTalking)
            {
                *finish = true;
                return;
            }
            continue;
        }

        *exists = true;
        if (call.State == CallIdle)
        {
            *finish = true;
            return;
        }
        if ((call.State == CallHeld) && (recording != CallRecordingPaused))
        {
            *pause = true;
        }
    }
}
}

//
// The recorder keeps this, so it must not keep the control for longer than Shutdown.
//
class RecordingControl::Listener : public Object<RecordingStateChangeListener>
{
    SRWLOCK m_lock = SRWLOCK_INIT;
    RecordingControl *m_control;

public:
    explicit Listener(RecordingControl *control) : m_control(control)
    {
    }

    void Stop()
    {
        AcquireSRWLockExclusive(&m_lock);
        m_control = nullptr;
        ReleaseSRWLockExclusive(&m_lock);
    }

    STDMETHODIMP_(void) OnRecordingStateChanged() override
    {
        AcquireSRWLockShared(&m_lock);
        if (m_control != nullptr)
        {
            m_control->ReviewLater(true);
        }
        ReleaseSRWLockShared(&m_lock);
    }
};

RecordingControl::RecordingControl() : m_lines(IsLess), m_lastRequest(FirstRecordingOperation)
{
    m_queue.Attach(new WorkQueue);
    m_listener.Attach(new Listener(this));
    InitializeCriticalSection(&m_lock);
}

RecordingControl::~RecordingControl()
{
    m_listener->Stop();
    DeleteCriticalSection(&m_lock);
}

HRESULT RecordingControl::Start(CellularAudioRouting *routing)
{
    const HRESULT hr = routing->RegisterForRecordingStateChanges(m_listener.Get());
    if (SUCCEEDED(hr))
    {
        Lock lock(m_lock);
        m_routing = routing;
    }
    return hr;
}

void RecordingControl::Shutdown()
{
    m_listener->Stop();

    ComPtr<CellularAudioRouting> routing;
    decltype(m_lines) lines(IsLess);
    Events events;
    {
        Lock lock(m_lock);
        m_stopped = true;
        routing.Swap(m_routing);
        lines.swap(m_lines);
        std::swap(events, m_events);
        m_calls.clear();
        m_requests.clear();
    }
    if (routing != nullptr)
    {
        routing->UnregisterForRecordingStateChanges();
    }
}

void RecordingControl::SetEvents(const Events& events)
{
    Lock lock(m_lock);
    m_events = events;
}

void RecordingControl::AddLine(const GUID& lineId, OldCellularLine *line)
try
{
    Lock lock(m_lock);
    if (!m_stopped)
    {
        m_lines[lineId] = line;
    }
}
catch (const std::exception&)
{
}

void RecordingControl::RemoveLine(const GUID& lineId)
{
    ComPtr<OldCellularLine> line; // released after the lock
    Lock lock(m_lock);
    const auto found = m_lines.find(lineId);
    if (found != m_lines.end())
    {
        line = found->second;
        m_lines.erase(found);
    }
    lock.Leave();
}

void RecordingControl::OnCalls(const std::vector<KnownCall>& calls, bool changed)
{
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return;
        }
        m_calls = calls;
    }
    if (changed)
    {
        ReviewLater(false);
    }
}

bool RecordingControl::OnOperationComplete(HRESULT result, OPERATION op)
{
    if (op <= FirstRecordingOperation)
    {
        return false;
    }
    EndRequest(op, result);
    return true;
}

//
// _OnRecordingStateChanged, and the end of _OnCallsChanged
//
void RecordingControl::ReviewLater(bool changed)
{
    const ComPtr<RecordingControl> self(this);
    m_queue->AddFunction(
        [self, changed]
        {
            try
            {
                self->UpdateRecordingState();
                if (changed)
                {
                    std::function<void()> stateChanged;
                    {
                        Lock lock(self->m_lock);
                        stateChanged = self->m_events.StateChanged;
                    }
                    if (stateChanged)
                    {
                        stateChanged();
                    }
                }
            }
            catch (const std::exception&)
            {
            }
        });
}

//
// _UpdateRecordingStateIfNeeded
//
void RecordingControl::UpdateRecordingState()
{
    std::vector<std::pair<GUID, ComPtr<OldCellularLine>>> lines;
    std::vector<KnownCall> calls;
    {
        Lock lock(m_lock);
        lines.assign(m_lines.begin(), m_lines.end());
        calls = m_calls;
    }

    for (const auto& line : lines)
    {
        int state = CallRecordingNone;
        DWORD recordedCall = 0;
        if (FAILED(line.second->GetRecordingState(&state, &recordedCall)) ||
            ((state != CallRecordingActive) && (state != CallRecordingPaused)))
        {
            continue;
        }

        bool exists = false;
        bool finish = false;
        bool pause = false;
        ReviewCallStates(calls, line.first, recordedCall, state, &exists, &finish, &pause);
        ChangeRecordingState(line.first, recordedCall, exists, finish, pause);
    }
}

//
// _ChangeRecordingStateAsNeeded
//
void RecordingControl::ChangeRecordingState(const GUID& lineId, DWORD recordedCall, bool exists, bool finish,
                                            bool pause)
{
    if (!exists)
    {
        FinishLine(lineId);
    }
    else if (finish)
    {
        FinishRecording(recordedCall);
    }
    else if (pause)
    {
        PauseRecording(recordedCall);
    }
}

/*++

Routine Description:

    _PrepareForRecordingOperation: finds the line of a call or conference, and gives the request a
    number.

--*/

HRESULT RecordingControl::Prepare(DWORD callId, DWORD request, ComPtr<OldCellularLine>& line, OPERATION *op)
{
    Lock lock(m_lock);
    if (m_stopped)
    {
        return E_UNEXPECTED;
    }
    const KnownCall *call = FindCall(m_calls, callId);
    if (call == nullptr)
    {
        call = FindCallInConference(m_calls, callId);
    }
    if (call == nullptr)
    {
        return E_OUTOFMEMORY; // that of the original
    }
    const auto found = m_lines.find(call->Line);
    if (found == m_lines.end())
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    m_requests[m_lastRequest + 1] = {request, call->Line};
    *op = ++m_lastRequest;
    line = found->second;
    return S_OK;
}

//
// _OnOperationCompleteMessage. Returns the result.
//
HRESULT RecordingControl::EndRequest(OPERATION op, HRESULT result)
{
    std::function<void(const GUID&, DWORD, HRESULT)> failed;
    Request request = {};
    {
        Lock lock(m_lock);
        const auto found = m_requests.find(op);
        if (found == m_requests.end())
        {
            return result;
        }
        request = found->second;
        m_requests.erase(found);
        if (FAILED(result))
        {
            failed = m_events.Failed;
        }
    }
    if (failed)
    {
        failed(request.Line, request.Kind, result);
    }
    return result;
}

//
// The recorded call is not known any more, so the line ends whatever it records.
//
HRESULT RecordingControl::FinishLine(const GUID& lineId)
{
    ComPtr<OldCellularLine> line;
    OPERATION op;
    {
        Lock lock(m_lock);
        const auto found = m_lines.find(lineId);
        if (found == m_lines.end())
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        line = found->second;
        op = ++m_lastRequest;
        m_requests[op] = {RecordingRequestFinish, lineId};
    }
    const DWORD noCall = 0;
    const HRESULT hr = line->FinishRecording(&noCall, op);
    return FAILED(hr) ? EndRequest(op, hr) : S_OK;
}

/*++

Routine Description:

    StartRecording and _StartRecordingConference. The recording gets the names of everyone in the
    call, and a conference counts from the call that was connected last.

--*/

HRESULT RecordingControl::StartRecording(DWORD callId)
try
{
    ComPtr<OldCellularLine> line;
    OPERATION op;
    HRESULT hr = Prepare(callId, RecordingRequestStart, line, &op);
    if (FAILED(hr))
    {
        return hr;
    }

    std::vector<KnownCall> calls;
    {
        Lock lock(m_lock);
        for (const KnownCall& call : m_calls)
        {
            if (call.Id == callId)
            {
                calls.assign(1, call);
                break;
            }
            if (call.Conference == callId)
            {
                calls.push_back(call);
            }
        }
    }
    if (calls.empty())
    {
        return EndRequest(op, HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
    }

    const int direction = (calls[0].Id == callId) ? static_cast<int>(calls[0].Direction) : ConferenceDirection;
    FILETIME started = {};
    std::vector<PCWSTR> numbers;
    std::vector<PCWSTR> names;
    for (const KnownCall& call : calls)
    {
        if (CompareFileTime(&call.Connected, &started) > 0)
        {
            started = call.Connected;
        }
        names.push_back(TextOrDash(call.Name));
        numbers.push_back(TextOrDash(call.Number));
    }
    if ((started.dwLowDateTime | started.dwHighDateTime) == 0)
    {
        GetSystemTimeAsFileTime(&started);
    }

    const RecordedCallParticipants participants = {static_cast<ULONG>(calls.size()), numbers.data(), names.data()};
    hr = line->StartRecording(&callId, direction, &started, &participants, op);
    return FAILED(hr) ? EndRequest(op, hr) : S_OK;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT RecordingControl::PauseRecording(DWORD callId)
try
{
    ComPtr<OldCellularLine> line;
    OPERATION op;
    HRESULT hr = Prepare(callId, RecordingRequestPause, line, &op);
    if (SUCCEEDED(hr))
    {
        hr = line->PauseRecording(&callId, op);
        hr = FAILED(hr) ? EndRequest(op, hr) : S_OK;
    }
    return hr;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT RecordingControl::FinishRecording(DWORD callId)
try
{
    ComPtr<OldCellularLine> line;
    OPERATION op;
    HRESULT hr = Prepare(callId, RecordingRequestFinish, line, &op);
    if (SUCCEEDED(hr))
    {
        hr = line->FinishRecording(&callId, op);
        hr = FAILED(hr) ? EndRequest(op, hr) : S_OK;
    }
    return hr;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT RecordingControl::GetRecordingState(const GUID& lineId, CallRecordingState *state)
{
    *state = CallRecordingNotAvailable;
    if (lineId == GUID_NULL)
    {
        return E_INVALIDARG;
    }

    ComPtr<OldCellularLine> line;
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return E_UNEXPECTED;
        }
        const auto found = m_lines.find(lineId);
        if (found == m_lines.end())
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        line = found->second;
    }
    int value = CallRecordingNotAvailable;
    const HRESULT hr = line->GetRecordingState(&value, nullptr);
    *state = static_cast<CallRecordingState>(value);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT RecordingControl::GetRecordingApplications(int *supported, int *chosen, PWSTR preferred, UINT size,
                                                   RecordingApplicationList *list)
{
    ComPtr<CellularAudioRouting> routing;
    {
        Lock lock(m_lock);
        routing = m_routing;
    }
    return (routing != nullptr) ? routing->GetRecordingApplications(supported, chosen, preferred, size, list)
                                : E_NOINTERFACE;
}

HRESULT RecordingControl::SetRecordingApplication(PCWSTR family)
{
    ComPtr<CellularAudioRouting> routing;
    {
        Lock lock(m_lock);
        routing = m_routing;
    }
    return (routing != nullptr) ? routing->SetRecordingApplication(family) : E_NOINTERFACE;
}
