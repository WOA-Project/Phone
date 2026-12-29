/*++

Module Name:

    PhoneCommands.cpp

Abstract:

    See PhoneCommands.h.

    Names and results are those of PhoneController. It held its lock while it talked to a line.
    Here the lock is only for the fields.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneCommands.h"
#include "DialCodes.h"
#include "LineShim.h"
#include <strsafe.h>
#include <algorithm>
#include <set>

namespace
{
const OPERATION FirstCommandOperation = 0x7800000000000000; // RecordingControl has those from 0x7000000000000000

const DWORD CallDialing = 0;
const DWORD CallIncoming = 1;
const DWORD CallDialPending = 2;
const DWORD CallTalking = 3;
const DWORD CallHeld = 4;
const DWORD CallIdle = 5;
const DWORD CallActive = 6;
const DWORD AnyState = 7;

const DWORD TextCall = 2;
const DWORD OwnVideoOnly = 2;

const DWORD TextDelay = 300;       // milliseconds
const size_t TextAtOnce = 9;

const HRESULT NotPossible = HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);
const HRESULT IsShutdown = HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
const HRESULT NotFound = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);

//
// The states a call can be in for a command without an id, the best one first
//
struct VerbStates
{
    DWORD Verb;
    DWORD Count;
    DWORD States[4];
};
const VerbStates RelevantStates[] = {
    {VerbDisableLocalVideo, 1, {CallTalking}},
    {VerbEnableLocalVideo, 1, {CallTalking}},
    {VerbAddVideo, 1, {CallTalking}},
    {VerbDropVideo, 1, {CallTalking}},
    {VerbAcceptVideo, 1, {CallTalking}},
    {VerbRejectVideo, 1, {CallTalking}},
    {VerbSetVideoPaused, 1, {CallTalking}},
    {VerbSendText, 1, {CallTalking}},
    {VerbAcceptTextCall, 2, {CallTalking, CallIncoming}},
    {VerbUpgradeToTextCall, 4, {CallTalking, CallDialing, CallHeld, CallIncoming}},
    {VerbDowngradeFromTextCall, 2, {CallHeld, CallTalking}}};

bool IsLess(const GUID& a, const GUID& b)
{
    return memcmp(&a, &b, sizeof(a)) < 0;
}

bool IsActive(DWORD state)
{
    return (state == CallDialing) || (state == CallTalking) || (state == CallActive);
}

DWORD CommandId(const KnownCall& call)
{
    return (call.Conference != 0) ? call.Conference : call.Id;
}

//
// How a number has to be for a setting of the network
//
HRESULT PrepareNumber(PCWSTR number, std::wstring& prepared)
{
    const auto removeMetadata =
        PhoneUtilFunction<HRESULT (*)(PCWSTR, PWSTR *)>("RemoveMetadataFromNumber");
    const auto isDialable = PhoneUtilFunction<BOOL (*)(PCWSTR)>("IsNumberDialable");
    if ((removeMetadata == nullptr) || (isDialable == nullptr))
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    PWSTR text = nullptr;
    const HRESULT hr = removeMetadata(number, &text);
    if (FAILED(hr))
    {
        return hr;
    }
    const std::unique_ptr<WCHAR, decltype(&LocalFree)> owner(text, LocalFree);
    prepared = text;
    return (!prepared.empty() && !isDialable(text)) ? E_INVALIDARG : S_OK;
}

template <size_t Size>
bool HasEnd(const WCHAR (&text)[Size])
{
    return wcsnlen(text, Size) < Size;
}

bool CanEnableVideoCalling()
{
    const auto isTextPhone = PhoneUtilFunction<BOOL (*)()>("IsTTYEnabled");
    return (isTextPhone == nullptr) || !isTextPhone();
}
}

PhoneCommands::PhoneCommands() : m_lines(IsLess), m_lastRequest(FirstCommandOperation)
{
    m_queue.Attach(new WorkQueue);
    InitializeCriticalSection(&m_lock);
}

PhoneCommands::~PhoneCommands()
{
    DeleteCriticalSection(&m_lock);
}

void PhoneCommands::Shutdown()
{
    LineMap lines(IsLess);
    Events events;
    Lock lock(m_lock);
    m_stopped = true;
    lines.swap(m_lines);
    std::swap(events, m_events);
    m_calls.clear();
    m_texts.clear();
    m_requests.clear();
    m_allowed = 0;
    lock.Leave();
}

void PhoneCommands::SetEvents(const Events& events)
{
    Lock lock(m_lock);
    m_events = events;
}

void PhoneCommands::AddLine(const GUID& lineId, IUnknown *line)
try
{
    ComPtr<OldLine> phoneLine;
    if ((line == nullptr) ||
        FAILED(line->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(phoneLine.GetAddressOf()))))
    {
        return;
    }
    Lock lock(m_lock);
    if (!m_stopped)
    {
        m_lines[lineId].Swap(phoneLine);
    }
    lock.Leave();
}
catch (const std::exception&)
{
}

void PhoneCommands::RemoveLine(const GUID& lineId)
{
    ComPtr<OldLine> line; // released after the lock
    Lock lock(m_lock);
    const auto found = m_lines.find(lineId);
    if (found != m_lines.end())
    {
        line = found->second;
        m_lines.erase(found);
    }
    lock.Leave();
}

bool PhoneCommands::OnOperationComplete(HRESULT result, OPERATION op)
{
    if (op <= FirstCommandOperation)
    {
        return false;
    }
    EndRequest(op, result);
    return true;
}

void PhoneCommands::OnAlertText(PCWSTR text)
try
{
    Lock lock(m_lock);
    m_alert = (text != nullptr) ? text : L"";
}
catch (const std::exception&)
{
}

//
// Hold: what was not sent yet is dropped with it
//
void PhoneCommands::OnHold(DWORD callId)
{
    Lock lock(m_lock);
    const ActionCall *call = FindCallOrMember(callId);
    if ((call == nullptr) || (call->Type != TextCall))
    {
        return;
    }
    const auto text = m_texts.find(call->Id);
    if ((text != m_texts.end()) && !text->second.Waiting.empty())
    {
        text->second.Waiting.clear();
        text->second.Running = false;
        text->second.Round++;
    }
}

void PhoneCommands::OnCalls(const std::vector<KnownCall>& calls, bool)
{
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return;
        }
        m_calls.clear();
        for (const KnownCall& call : calls)
        {
            m_calls.emplace_back(call);
        }
        for (auto text = m_texts.begin(); text != m_texts.end();)
        {
            text = (FindCall(text->first) != nullptr) ? std::next(text) : m_texts.erase(text);
        }
        UpdateVerbs();
    }
    UpgradeWaitingCalls();
}

/*++

Routine Description:

    _UpdateVerbs, as far as it is about the actions of this class: a call can only leave a
    conference if nobody else is there to be put on hold, and calls can only be merged with one on
    the same line.

--*/

void PhoneCommands::UpdateVerbs()
{
    DWORD active = 0;
    DWORD pending = 0;
    DWORD held = 0;
    DWORD conferences = 0;
    const ActionCall *current = nullptr;
    std::set<DWORD> counted;

    m_allowed = 0;
    for (ActionCall& call : m_calls)
    {
        m_allowed |= call.Allowed;
        if ((current == nullptr) && IsActive(call.State))
        {
            current = &call;
        }

        //
        // _ComputeCallCounts: a conference counts once, with its last call
        //
        const auto last = std::find_if(m_calls.rbegin(), m_calls.rend(), [&](const ActionCall& other) {
            return other.Conference == call.Conference;
        });
        if ((call.Conference != 0) && (&*last != &call))
        {
            continue;
        }
        active += (IsActive(call.State) || (call.State == CallHeld)) ? 1 : 0;
        held += (call.State == CallHeld) ? 1 : 0;
        pending += (call.State == CallDialPending) ? 1 : 0;
        conferences += ((call.Conference != 0) && (call.State != CallIdle)) ? 1 : 0;
    }
    m_active = (active != held);
    if (current == nullptr)
    {
        current = FindByStateAndVerb(CallDialPending, 0);
    }

    if ((conferences != 0) && (active > 1))
    {
        for (ActionCall& call : m_calls)
        {
            call.Allowed &= ~VerbPrivate;
        }
        m_allowed &= ~VerbPrivate;
    }
    if (((m_allowed & VerbConference) != 0) && (pending + active > held) && (current != nullptr))
    {
        const GUID line = current->Line;
        for (ActionCall& call : m_calls)
        {
            if (call.Line != line)
            {
                call.Allowed &= ~VerbConference;
            }
        }
        if (FindByStateAndVerb(AnyState, VerbConference) == nullptr)
        {
            m_allowed &= ~VerbConference;
        }
    }
}

PhoneCommands::ActionCall *PhoneCommands::FindCall(DWORD id)
{
    for (ActionCall& call : m_calls)
    {
        if (call.Id == id)
        {
            return &call;
        }
    }
    return nullptr;
}

//
// _GetInfoForCallOrRepresentativeConferenceMember
//
PhoneCommands::ActionCall *PhoneCommands::FindCallOrMember(DWORD id)
{
    ActionCall *found = FindCall(id);
    for (ActionCall& call : m_calls)
    {
        if ((found == nullptr) && (id != 0) && (call.Conference == id))
        {
            found = &call;
        }
    }
    return found;
}

PhoneCommands::ActionCall *PhoneCommands::FindByStateAndVerb(DWORD state, DWORD verb)
{
    for (ActionCall& call : m_calls)
    {
        if (((state == AnyState) || (call.State == state)) && ((call.Allowed & verb) == verb))
        {
            return &call;
        }
    }
    return nullptr;
}

PhoneCommands::ActionCall *PhoneCommands::FindRelevantCall(DWORD verb)
{
    for (const VerbStates& known : RelevantStates)
    {
        for (DWORD i = 0; (known.Verb == verb) && (i < known.Count); i++)
        {
            ActionCall *call = FindByStateAndVerb(known.States[i], verb);
            if (call != nullptr)
            {
                return call;
            }
        }
    }
    return FindByStateAndVerb(AnyState, verb);
}

bool PhoneCommands::FindCallsForConference(DWORD *first, DWORD *second, GUID *line)
{
    const ActionCall *one = nullptr;
    for (DWORD state : {CallTalking, CallActive, CallDialing, CallHeld, AnyState})
    {
        if (one == nullptr)
        {
            one = FindByStateAndVerb(state, VerbConference);
        }
    }
    if (one == nullptr)
    {
        return false;
    }
    for (const ActionCall& other : m_calls)
    {
        if ((&other != one) && (other.Line == one->Line) &&
            ((one->Conference == 0) || (other.Conference != one->Conference)) &&
            ((other.Allowed & VerbConference) != 0))
        {
            *first = CommandId(*one);
            *second = CommandId(other);
            *line = one->Line;
            return true;
        }
    }
    return false;
}

HRESULT PhoneCommands::GetLine(const GUID& id, ComPtr<OldLine>& line)
{
    if (m_stopped)
    {
        return IsShutdown;
    }
    const auto found = m_lines.find(id);
    if (found == m_lines.end())
    {
        return NotFound;
    }
    line = found->second;
    return S_OK;
}

bool PhoneCommands::HasCall(DWORD callId)
{
    Lock lock(m_lock);
    return FindCallOrMember(callId) != nullptr;
}

bool PhoneCommands::HasActiveCall()
{
    Lock lock(m_lock);
    return m_active;
}

std::vector<DWORD> PhoneCommands::GetConferenceCalls(DWORD conference)
{
    std::vector<DWORD> found;
    Lock lock(m_lock);
    for (const ActionCall& call : m_calls)
    {
        if (call.Conference == conference) // 0: those in none, as in the original
        {
            found.push_back(call.Id);
        }
    }
    return found;
}

HRESULT PhoneCommands::IsServiceBlocked(const GUID& lineId, DWORD *reason)
{
    ComPtr<OldLine> line;
    {
        Lock lock(m_lock);
        const HRESULT hr = GetLine(lineId, line);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return line->IsServiceBlocked(reason);
}

OPERATION PhoneCommands::NewRequest(const Request& request)
{
    m_requests[m_lastRequest + 1] = request;
    return ++m_lastRequest;
}

//
// _OnOperationCompleteMessage. Returns the result.
//
HRESULT PhoneCommands::EndRequest(OPERATION op, HRESULT result)
{
    Request request;
    Events events;
    {
        Lock lock(m_lock);
        const auto found = m_requests.find(op);
        if (found == m_requests.end())
        {
            return result;
        }
        request = found->second;
        m_requests.erase(found);
        events = m_events;
    }
    if ((request.Setting != 0) && events.SettingModified)
    {
        events.SettingModified(request.Line, request.Setting, result);
    }
    if (FAILED(result) && events.Failed)
    {
        events.Failed(request.Line, request.Verb, request.Setting, result);
    }
    return result;
}

/*++

Routine Description:

    _ExecuteSimpleVerb

Arguments:

    callId - A call, a conference, or 0.

    function - Gets the line, the id to use and the number of the request.

--*/

template <class Function>
HRESULT PhoneCommands::ExecuteVerb(DWORD callId, DWORD verb, Function function)
{
    ComPtr<OldLine> line;
    OPERATION op;
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return IsShutdown;
        }
        if ((m_allowed & verb) == 0)
        {
            return NotPossible;
        }

        const ActionCall *call = (callId != 0) ? FindCallOrMember(callId) : FindRelevantCall(verb);
        if (call == nullptr)
        {
            return (callId != 0) ? E_INVALIDARG : NotPossible;
        }
        if ((call->Actions & verb) == 0)
        {
            return NotPossible;
        }
        if (callId == 0)
        {
            callId = CommandId(*call);
        }
        const HRESULT hr = GetLine(call->Line, line);
        if (FAILED(hr))
        {
            return hr;
        }
        op = NewRequest({verb, 0, call->Line});
    }
    const HRESULT hr = function(line.Get(), &callId, op);
    return FAILED(hr) ? EndRequest(op, hr) : S_OK;
}

namespace
{
template <class Interface>
HRESULT GetInterface(IUnknown *line, const GUID& iid, ComPtr<Interface>& object)
{
    line->QueryInterface(iid, reinterpret_cast<void **>(object.ReleaseAndGetAddressOf()));
    return (object != nullptr) ? S_OK : E_NOINTERFACE;
}

HRESULT CallVideoLine(OldLine *line, const DWORD *callId, OPERATION op,
                      HRESULT (STDMETHODCALLTYPE OldVideoLine::*method)(const DWORD *, OPERATION))
{
    ComPtr<OldVideoLine> video;
    const HRESULT hr = GetInterface(line, IID_VideoLine, video);
    return SUCCEEDED(hr) ? (video.Get()->*method)(callId, op) : hr;
}
}

//
// _DowngradeRealTimeTextCallForConference
//
HRESULT PhoneCommands::DowngradeForConference(DWORD callId)
{
    {
        Lock lock(m_lock);
        const ActionCall *call = FindCall(callId);
        if ((call == nullptr) || (call->Type != TextCall))
        {
            return S_OK;
        }
    }
    return DowngradeFromRealTimeTextCall(callId);
}

HRESULT PhoneCommands::Conference(DWORD first, DWORD second)
try
{
    GUID lineId;
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return IsShutdown;
        }
        if ((m_allowed & VerbConference) == 0)
        {
            return NotPossible;
        }
        if ((first == 0) != (second == 0))
        {
            return E_INVALIDARG;
        }
        if (first != 0)
        {
            const ActionCall *one = FindCallOrMember(first);
            const ActionCall *other = FindCallOrMember(second);
            if ((one == nullptr) || (other == nullptr) || (one == other))
            {
                return E_INVALIDARG;
            }
            if ((one->Line != other->Line) || ((one->Allowed & other->Allowed & VerbConference) == 0) ||
                ((one->Conference != 0) && (one->Conference == other->Conference)))
            {
                return NotPossible;
            }
            lineId = one->Line;
        }
        else if (!FindCallsForConference(&first, &second, &lineId))
        {
            return NotPossible;
        }
    }

    HRESULT hr = DowngradeForConference(first);
    if (SUCCEEDED(hr))
    {
        hr = DowngradeForConference(second);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<OldLine> line;
    OPERATION op;
    {
        Lock lock(m_lock);
        hr = GetLine(lineId, line);
        if (FAILED(hr))
        {
            return hr;
        }
        op = NewRequest({VerbConference, 0, lineId});
    }
    ComPtr<OldMultiCall> calls;
    hr = GetInterface(line.Get(), IID_MultiCall, calls);
    if (SUCCEEDED(hr))
    {
        hr = calls->Conference(&first, &second, op);
    }
    return FAILED(hr) ? EndRequest(op, hr) : S_OK;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::Private(DWORD callId)
try
{
    ComPtr<OldLine> line;
    OPERATION op;
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return IsShutdown;
        }
        const ActionCall *call = FindCall(callId);
        const bool conference = std::any_of(m_calls.begin(), m_calls.end(),
                                            [&](const ActionCall& other) { return other.Conference == callId; });
        if ((callId == 0) || conference)
        {
            return E_INVALIDARG;
        }
        if ((m_allowed & VerbPrivate) == 0)
        {
            return NotPossible;
        }
        if (call == nullptr)
        {
            return E_INVALIDARG;
        }
        if ((call->Actions & VerbPrivate) == 0)
        {
            return NotPossible;
        }
        const HRESULT hr = GetLine(call->Line, line);
        if (FAILED(hr))
        {
            return hr;
        }
        op = NewRequest({VerbPrivate, 0, call->Line});
    }
    ComPtr<OldMultiCall> calls;
    HRESULT hr = GetInterface(line.Get(), IID_MultiCall, calls);
    if (SUCCEEDED(hr))
    {
        hr = calls->Private(&callId, op);
    }
    return FAILED(hr) ? EndRequest(op, hr) : S_OK;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::ExplicitCallTransfer(const GUID& lineId)
try
{
    ComPtr<OldLine> line;
    OPERATION op;
    {
        Lock lock(m_lock);
        if ((m_allowed & VerbTransfer) == 0)
        {
            return NotPossible;
        }
        const HRESULT hr = GetLine(lineId, line);
        if (FAILED(hr))
        {
            return hr;
        }
        op = NewRequest({VerbTransfer, 0, lineId});
    }
    ComPtr<OldCellularLine> cellular;
    HRESULT hr = GetInterface(line.Get(), IID_CellularLine, cellular);
    if (SUCCEEDED(hr))
    {
        hr = cellular->ExplicitCallTransfer(op);
    }
    return FAILED(hr) ? EndRequest(op, hr) : S_OK;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// Video
//

HRESULT PhoneCommands::SetLocalVideo(DWORD callId, bool on)
try
{
    if (on)
    {
        return ExecuteVerb(callId, VerbEnableLocalVideo, [](OldLine *line, const DWORD *id, OPERATION op) {
            return CallVideoLine(line, id, op, &OldVideoLine::EnableLocalVideo);
        });
    }

    //
    // If the other side shows nothing, there is no video left
    //
    bool drop = false;
    {
        Lock lock(m_lock);
        const ActionCall *call = FindCall(callId);
        drop = (call != nullptr) && ((call->Video & OwnVideoOnly) == 0);
    }
    if (drop)
    {
        return DropVideo(callId);
    }
    return ExecuteVerb(callId, VerbDisableLocalVideo, [](OldLine *line, const DWORD *id, OPERATION op) {
        return CallVideoLine(line, id, op, &OldVideoLine::DisableLocalVideo);
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::AddVideoNow(DWORD callId)
{
    return ExecuteVerb(callId, VerbAddVideo, [](OldLine *line, const DWORD *id, OPERATION op) {
        return CallVideoLine(line, id, op, &OldVideoLine::AddVideo);
    });
}

HRESULT PhoneCommands::AddVideo(DWORD callId)
try
{
    ComPtr<OldLine> line;
    std::function<void(DWORD)> ask;
    {
        Lock lock(m_lock);
        const ActionCall *call = FindCall(callId);
        if (call != nullptr)
        {
            GetLine(call->Line, line);
        }
        ask = m_events.AskVideoCharges;
    }
    BOOL charges = FALSE;
    if ((line == nullptr) || FAILED(line->IsVideoChargesEnabled(&charges)) || !charges)
    {
        return AddVideoNow(callId);
    }
    if (ask)
    {
        ask(callId);
    }
    return S_OK;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::ChargesConfirmedForAddVideo(DWORD callId, bool dontAskAgain)
try
{
    if (dontAskAgain)
    {
        ComPtr<OldLine> line;
        {
            Lock lock(m_lock);
            const ActionCall *call = FindCall(callId);
            if (call == nullptr)
            {
                return NotFound;
            }
            const HRESULT hr = GetLine(call->Line, line);
            if (FAILED(hr))
            {
                return hr;
            }
        }
        const HRESULT hr = line->SetVideoChargesEnabled(FALSE);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return AddVideoNow(callId);
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::DropVideo(DWORD callId)
try
{
    return ExecuteVerb(callId, VerbDropVideo, [](OldLine *line, const DWORD *id, OPERATION op) {
        return CallVideoLine(line, id, op, &OldVideoLine::DropVideo);
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::AcceptVideo(DWORD callId)
try
{
    return ExecuteVerb(callId, VerbAcceptVideo, [](OldLine *line, const DWORD *id, OPERATION op) {
        return CallVideoLine(line, id, op, &OldVideoLine::AcceptVideo);
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::RejectVideo(DWORD callId)
try
{
    return ExecuteVerb(callId, VerbRejectVideo, [](OldLine *line, const DWORD *id, OPERATION op) {
        return CallVideoLine(line, id, op, &OldVideoLine::RejectVideo);
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::SetVideoPaused(DWORD callId, int paused)
try
{
    return ExecuteVerb(callId, VerbSetVideoPaused, [paused](OldLine *line, const DWORD *id, OPERATION op) {
        ComPtr<OldVideoLine> video;
        const HRESULT hr = GetInterface(line, IID_VideoLine, video);
        return SUCCEEDED(hr) ? video->SetVideoPaused(id, paused, op) : hr;
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// Text in a call. It is collected for a moment and then sent in small parts.
//

HRESULT PhoneCommands::SendRealTimeTextData(DWORD callId, PCWSTR text)
try
{
    if (text == nullptr)
    {
        return E_INVALIDARG;
    }
    Lock lock(m_lock);
    if (m_stopped)
    {
        return IsShutdown;
    }
    if (FindCall(callId) == nullptr)
    {
        return NotFound;
    }
    TextState& state = m_texts[callId];
    state.Waiting += text;
    return state.Running ? S_OK : StartTextTimer(callId, state);
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// _StartSendRealTimeTextDataTimer, under the lock
//
HRESULT PhoneCommands::StartTextTimer(DWORD callId, TextState& text)
{
    struct Context
    {
        ComPtr<PhoneCommands> Self;
        DWORD CallId;
        ULONG Round;
    };
    std::unique_ptr<Context> context(new Context{this, callId, ++text.Round});
    const PTP_TIMER timer = CreateThreadpoolTimer(
        [](PTP_CALLBACK_INSTANCE, void *parameter, PTP_TIMER self) {
            const std::unique_ptr<Context> owner(static_cast<Context *>(parameter));
            owner->Self->OnTextTimer(owner->CallId, owner->Round);
            CloseThreadpoolTimer(self);
        },
        context.get(), nullptr);
    if (timer == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    context.release();
    text.Running = true;

    ULARGE_INTEGER delay;
    delay.QuadPart = 0 - static_cast<ULONGLONG>(TextDelay) * 10000;
    FILETIME due = {delay.LowPart, delay.HighPart};
    SetThreadpoolTimer(timer, &due, 0, 0);
    return S_OK;
}

void PhoneCommands::OnTextTimer(DWORD callId, ULONG round)
{
    {
        Lock lock(m_lock);
        const auto text = m_texts.find(callId);
        if (m_stopped || (text == m_texts.end()) || (text->second.Round != round))
        {
            return;
        }
        text->second.Running = false;
        if (text->second.Waiting.empty())
        {
            return;
        }
    }
    SendWaitingText(callId);
}

//
// _SendRealTimeTextDataWithDelay
//
HRESULT PhoneCommands::SendWaitingText(DWORD callId)
try
{
    std::wstring part;
    {
        Lock lock(m_lock);
        const auto text = m_texts.find(callId);
        if (text == m_texts.end())
        {
            return S_OK;
        }
        part = text->second.Waiting.substr(0, TextAtOnce);
        text->second.Waiting.erase(0, TextAtOnce);
    }

    const HRESULT hr = ExecuteVerb(callId, VerbSendText, [&part](OldLine *line, const DWORD *id, OPERATION op) {
        return line->SendRealTimeTextData(id, part.c_str(), op);
    });
    if (FAILED(hr))
    {
        return hr;
    }

    Lock lock(m_lock);
    const auto text = m_texts.find(callId);
    return ((text != m_texts.end()) && !text->second.Waiting.empty() && !text->second.Running)
               ? StartTextTimer(callId, text->second)
               : S_OK;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::AcceptUpgradingRealTimeTextCall(DWORD callId)
try
{
    return ExecuteVerb(callId, VerbAcceptTextCall, [](OldLine *line, const DWORD *id, OPERATION op) {
        return line->AcceptUpgradingRealTimeTextCall(id, op);
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// Before the call is connected this only remembers it.
//
HRESULT PhoneCommands::UpgradeToRealTimeTextCall(DWORD callId)
try
{
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return IsShutdown;
        }
        const ActionCall *call = FindCall(callId);
        if (call == nullptr)
        {
            return S_OK;
        }
        if (call->State != CallTalking)
        {
            m_texts[callId].UpgradeLater = true;
            return S_OK;
        }
    }
    return ExecuteVerb(callId, VerbUpgradeToTextCall, [](OldLine *line, const DWORD *id, OPERATION op) {
        return line->UpgradeToRealTimeTextCall(id, op);
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// _UpgradeToRealTimeTextCallIfPending. Not at once, the line is just telling about the call.
//
void PhoneCommands::UpgradeWaitingCalls()
try
{
    std::vector<DWORD> ready;
    {
        Lock lock(m_lock);
        for (auto& text : m_texts)
        {
            const ActionCall *call = FindCall(text.first);
            if (text.second.UpgradeLater && (call != nullptr) && (call->State == CallTalking) &&
                (call->Conference == 0))
            {
                text.second.UpgradeLater = false;
                ready.push_back(text.first);
            }
        }
    }
    const ComPtr<PhoneCommands> self(this);
    for (DWORD callId : ready)
    {
        m_queue->AddFunction([self, callId] { self->UpgradeToRealTimeTextCall(callId); });
    }
}
catch (const std::exception&)
{
}

HRESULT PhoneCommands::DowngradeFromRealTimeTextCall(DWORD callId)
try
{
    return ExecuteVerb(callId, VerbDowngradeFromTextCall, [](OldLine *line, const DWORD *id, OPERATION op) {
        return line->DowngradeFromRealTimeTextCall(id, op);
    });
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// Lines
//

template <class Interface, class Function>
HRESULT PhoneCommands::CallLine(const GUID& lineId, const GUID& iid, Function function)
{
    ComPtr<OldLine> line;
    {
        Lock lock(m_lock);
        const HRESULT hr = GetLine(lineId, line);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    ComPtr<Interface> object;
    HRESULT hr = GetInterface(line.Get(), iid, object);
    if (SUCCEEDED(hr))
    {
        hr = function(object.Get());
    }
    return FAILED(hr) ? hr : S_OK;
}

/*++

Routine Description:

    ModifyLineSetting of the controller and of PhoneLine. The result of the network comes with
    Events::SettingModified, but not if this fails.

--*/

HRESULT PhoneCommands::ModifyLineSetting(const GUID& lineId, int setting, const void *data, UINT size)
try
{
    if (data == nullptr)
    {
        return E_POINTER;
    }

    std::wstring number;
    HRESULT hr = S_OK;
    switch (setting)
    {
    case SettingVoicemailAddress:
    {
        const auto address = static_cast<const VoicemailAddressSetting *>(data);
        if (size < sizeof(*address))
        {
            return E_FAIL;
        }
        if (!HasEnd(address->Address) || ((address->Kind != 0) && (address->Address[0] == 0)))
        {
            return E_INVALIDARG;
        }
        hr = PrepareNumber(address->Address, number);
        break;
    }
    case SettingCallForwarding:
    {
        const auto forwarding = static_cast<const CallForwardingSetting *>(data);
        if (size < sizeof(*forwarding))
        {
            return E_FAIL;
        }
        if (!HasEnd(forwarding->Number))
        {
            return E_INVALIDARG;
        }
        hr = PrepareNumber(forwarding->Number, number);
        break;
    }
    case SettingVideoCalling:
        if (size < sizeof(VideoCallingSetting)) // the original wanted only the first half, and used all
        {
            return E_FAIL;
        }
        if ((static_cast<const VideoCallingSetting *>(data)->On != 0) && !CanEnableVideoCalling())
        {
            return NotPossible;
        }
        break;
    default:
        return E_INVALIDARG; // the service still has the others
    }
    if (FAILED(hr))
    {
        return hr;
    }

    OPERATION op;
    {
        Lock lock(m_lock);
        ComPtr<OldLine> line;
        hr = GetLine(lineId, line);
        if (FAILED(hr))
        {
            return hr;
        }
        op = NewRequest({0, setting, lineId});
    }
    if (setting == SettingVideoCalling)
    {
        const auto video = static_cast<const VideoCallingSetting *>(data);
        hr = CallLine<OldCellularLine>(lineId, IID_CellularLine, [&](OldCellularLine *line) {
            return line->SetVideoCallingSetting(video->On, video->ByUser, op);
        });
    }
    else
    {
        hr = CallLine<OldLineSettings>(lineId, IID_LineSettings, [&](OldLineSettings *line) {
            if (setting == SettingVoicemailAddress)
            {
                return line->SetVoicemailAddress(static_cast<const VoicemailAddressSetting *>(data)->Kind,
                                                 number.c_str(), op);
            }
            const auto forwarding = static_cast<const CallForwardingSetting *>(data);
            return line->SetCallForwarding(forwarding->On, number.c_str(), forwarding->Kind, op);
        });
    }
    if (FAILED(hr))
    {
        Lock lock(m_lock);
        m_requests.erase(op);
    }
    return hr;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::GetCellularApiComponentInfo(const GUID& lineId, void *info)
{
    return CallLine<OldCellularLine>(lineId, IID_CellularLine, [info](OldCellularLine *line) {
        return line->GetCellularApiComponentInfo(info);
    });
}

HRESULT PhoneCommands::InitiateRetrievalOfCIDRestrictionSupport(const GUID& lineId)
{
    return CallLine<OldCellularLine>(lineId, IID_CellularLine, [](OldCellularLine *line) {
        return line->InitiateRetrievalOfCIDRestrictionSupport();
    });
}

HRESULT PhoneCommands::RefreshCallForwardingState(const GUID& lineId)
{
    return CallLine<OldCellularLine>(lineId, IID_CellularLine, [](OldCellularLine *line) {
        return line->RefreshCallForwardingState();
    });
}

HRESULT PhoneCommands::ExitEmergencyCallbackMode(const GUID& lineId)
try
{
    OPERATION op;
    {
        Lock lock(m_lock);
        op = NewRequest({0, 0, lineId});
    }
    const HRESULT hr = CallLine<OldCellularLine>(lineId, IID_CellularLine, [op](OldCellularLine *line) {
        return line->ExitEmergencyCallbackMode(op);
    });
    return FAILED(hr) ? EndRequest(op, hr) : S_OK;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT PhoneCommands::IsVoiceRoamingRestrictionActive(const GUID& lineId, int *active)
{
    return CallLine<OldCellularLine>(lineId, IID_CellularLine, [active](OldCellularLine *line) {
        return line->IsVoiceRoamingRestrictionActive(active);
    });
}

HRESULT PhoneCommands::RefreshVideoCallingSetting(const GUID& lineId)
{
    return CallLine<OldCellularLine>(lineId, IID_CellularLine, [](OldCellularLine *line) {
        return line->RefreshVideoCallingSetting();
    });
}

HRESULT PhoneCommands::GetVideoCapabilitySharingSettings(const GUID& lineId, int *on, UINT *second)
{
    *on = 0;
    *second = 0;
    return (ReadPhoneNumber(SettingsKey, L"EnableIR94Feature", 0) == 1)
               ? CallLine<OldCellularLine>(lineId, IID_CellularLine,
                                           [on, second](OldCellularLine *line) {
                                               return line->GetVideoCapabilitySharingSettings(on, second);
                                           })
               : S_OK;
}

HRESULT PhoneCommands::SetVideoCapabilitySharingSettings(const GUID& lineId, UINT on)
{
    return CallLine<OldCellularLine>(lineId, IID_CellularLine, [on](OldCellularLine *line) {
        return line->SetVideoCapabilitySharingSettings(on);
    });
}

HRESULT PhoneCommands::GetNetworkAlertText(PWSTR text, UINT size)
{
    Lock lock(m_lock);
    return m_stopped ? IsShutdown : StringCchCopyW(text, size, m_alert.c_str());
}

//
// Visual voicemail
//

HRESULT PhoneCommands::ActivateVisualVoicemail(const GUID& lineId)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [](OldVoicemailLine *line) { return line->ActivateVisualVoicemail(); });
}

HRESULT PhoneCommands::DeactivateVisualVoicemail(const GUID& lineId)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [](OldVoicemailLine *line) { return line->DeactivateVisualVoicemail(); });
}

HRESULT PhoneCommands::GetVoicemailAccessorCreationParams(const GUID& lineId, GUID *classId, PWSTR text, UINT size)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine, [=](OldVoicemailLine *line) {
        return line->GetVoicemailAccessorCreationParams(classId, text, size);
    });
}

HRESULT PhoneCommands::StartVoicemailSync(const GUID& lineId, DWORD reason)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [=](OldVoicemailLine *line) { return line->StartVoicemailSync(reason); });
}

HRESULT PhoneCommands::SaveVvmPassword(const GUID& lineId, PCWSTR password)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [=](OldVoicemailLine *line) { return line->SaveVvmPassword(password); });
}

HRESULT PhoneCommands::IsVvmSetupComplete(const GUID& lineId, int *complete)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [=](OldVoicemailLine *line) { return line->IsVvmSetupComplete(complete); });
}

HRESULT PhoneCommands::MarkVvmSetupComplete(const GUID& lineId, int complete)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [=](OldVoicemailLine *line) { return line->MarkVvmSetupComplete(complete); });
}

HRESULT PhoneCommands::GetSupportsLocalVvmConfig(const GUID& lineId, int *supported)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [=](OldVoicemailLine *line) { return line->GetSupportsLocalVvmConfig(supported); });
}

HRESULT PhoneCommands::GetVisualVoicemailBranding(const GUID& lineId, PWSTR text, UINT size)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [=](OldVoicemailLine *line) { return line->GetVisualVoicemailBranding(text, size); });
}

HRESULT PhoneCommands::MarkDataAffinityNotificationSeen(const GUID& lineId)
{
    return CallLine<OldVoicemailLine>(lineId, IID_VoicemailLine,
                                      [](OldVoicemailLine *line) { return line->MarkDataAffinityNotificationSeen(); });
}
