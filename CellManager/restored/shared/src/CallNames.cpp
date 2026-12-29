/*++

Module Name:

    CallNames.cpp

Abstract:

    The contact on a call. See CallNames.h.

--*/

#include "CallNames.h"
#include "WorkQueue.h"
#include <memory>

namespace
{
const UINT64 CallHasName = 0x4;
const UINT64 CallHasState = 0x20;
const UINT64 CallHasPicture = 0x400;
const UINT64 CallHasRingTone = 0x800;

const size_t OffsetFields = 8;
const size_t OffsetName = 24;
const size_t OffsetState = 760;
const size_t OffsetPicture = 788;
const size_t OffsetRingTone = 1308;

const size_t NameSize = 80;
const size_t PathSize = 260;

const DWORD CallIdle = 5;

const OPERATION FirstRejectOperation = 0x6000000000000000; // CodeDialer has those from 0x4000000000000000

UINT64& FieldsOf(OldCallUpdate& update)
{
    return *reinterpret_cast<UINT64 *>(update.Data + OffsetFields);
}

DWORD ReadNumber(const OldCallUpdate& update, size_t offset)
{
    return *reinterpret_cast<const DWORD *>(update.Data + offset);
}

void WriteText(OldCallUpdate& update, size_t offset, size_t size, const std::wstring& text)
{
    const size_t length = (text.size() < size) ? text.size() : size - 1;
    WCHAR *const target = reinterpret_cast<WCHAR *>(update.Data + offset);
    CopyMemory(target, text.c_str(), length * sizeof(WCHAR));
    target[length] = 0;
}

} // namespace

CallNames::CallNames(CallReceiver *receiver, CallScreener *screener)
    : m_receiver(receiver), m_screener(screener), m_operation(FirstRejectOperation)
{
    InitializeCriticalSection(&m_lock);
}

CallNames::~CallNames()
{
    DeleteCriticalSection(&m_lock);
}

void CallNames::Detach()
{
    Lock lock(m_lock);
    m_receiver = nullptr;
    m_line = nullptr;
    m_calls.clear();
}

void CallNames::SetLine(OldLine *line)
{
    Lock lock(m_lock);
    m_line = line;
}

void CallNames::SetCapabilities(DWORD capabilities)
{
    Lock lock(m_lock);
    m_capabilities = capabilities;
}

//
// CallInfo::SetCallerLookupInfo. A path that is too long is left out, a name is cut.
//
void CallNames::AddCaller(OldCallUpdate& update, const CallerInfo& caller)
{
    if (!caller.Name.empty())
    {
        WriteText(update, OffsetName, NameSize, caller.Name);
        FieldsOf(update) |= CallHasName;
    }
    if (!caller.Picture.empty() && (caller.Picture.size() < PathSize))
    {
        WriteText(update, OffsetPicture, PathSize, caller.Picture);
        FieldsOf(update) |= CallHasPicture;
    }
    if (!caller.RingTone.empty() && (caller.RingTone.size() < PathSize))
    {
        WriteText(update, OffsetRingTone, PathSize, caller.RingTone);
        FieldsOf(update) |= CallHasRingTone;
    }
    else if (caller.ClearRingTone)
    {
        WriteText(update, OffsetRingTone, PathSize, std::wstring());
        FieldsOf(update) |= CallHasRingTone;
    }
}

//
// PhoneController::OnCallsChanged: only a call that is new can be held back.
//
void CallNames::Screen(const OldCallUpdate *updates, UINT count)
try
{
    Lock lock(m_lock);
    for (UINT i = 0; (updates != nullptr) && (i < count); i++)
    {
        const DWORD id = ReadNumber(updates[i], 0);
        const UINT64 fields = *reinterpret_cast<const UINT64 *>(updates[i].Data + OffsetFields);
        if (((fields & CallHasState) == 0) || (ReadNumber(updates[i], OffsetState) == CallIdle) ||
            (m_calls.find(id) != m_calls.end()))
        {
            continue;
        }
        const bool held = (m_receiver != nullptr) && m_screener->HoldsCall(updates[i], m_capabilities);
        m_calls[id].Held = held;
    }
}
catch (const std::exception&)
{
}

bool CallNames::OnOperationComplete(OPERATION op)
{
    return op > FirstRejectOperation;
}

/*++

Routine Description:

    Passes on what the line reports. A contact that was found before the first report of its call
    goes with that. Later names of the network do not replace the contact, CallInfo::
    ApplyCallUpdateInfo did the same once the search was over.

--*/

HRESULT CallNames::Send(const OldCallUpdate *updates, UINT count)
try
{
    Lock lock(m_lock);
    if (m_receiver == nullptr)
    {
        return E_UNEXPECTED;
    }
    if ((updates == nullptr) || (count == 0))
    {
        return m_receiver->SendCallsToService(updates, count);
    }

    std::vector<OldCallUpdate> others;
    bool held = false;
    for (UINT i = 0; i < count; i++)
    {
        const auto found = m_calls.find(ReadNumber(updates[i], 0));
        if ((found == m_calls.end()) || !found->second.Held)
        {
            others.push_back(updates[i]);
            continue;
        }
        held = true;
        const UINT64 fields = *reinterpret_cast<const UINT64 *>(updates[i].Data + OffsetFields);
        if (((fields & CallHasState) != 0) && (ReadNumber(updates[i], OffsetState) == CallIdle))
        {
            m_calls.erase(found);
        }
        else
        {
            found->second.Waiting.push_back(updates[i]);
        }
    }
    if (!held)
    {
        return Forward(updates, count);
    }
    return others.empty() ? S_OK : Forward(others.data(), static_cast<UINT>(others.size()));
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

HRESULT CallNames::Forward(const OldCallUpdate *updates, UINT count)
{
    std::unique_ptr<OldCallUpdate[]> copies;
    for (UINT i = 0; i < count; i++)
    {
        const DWORD id = ReadNumber(updates[i], 0);
        const UINT64 fields = *reinterpret_cast<const UINT64 *>(updates[i].Data + OffsetFields);
        const bool hasState = (fields & CallHasState) != 0;
        const DWORD state = ReadNumber(updates[i], OffsetState);

        auto found = m_calls.find(id);
        if (hasState && (state != CallIdle) && (found == m_calls.end()))
        {
            found = m_calls.emplace(id, Call()).first;
        }
        if (found == m_calls.end())
        {
            continue;
        }

        Call& call = found->second;
        const bool starts = hasState && (state != CallIdle) && !call.Running;
        if (call.HasCaller && (starts || ((fields & CallHasName) != 0)))
        {
            if (copies == nullptr)
            {
                copies.reset(new OldCallUpdate[count]);
                CopyMemory(copies.get(), updates, count * sizeof(*updates));
            }
            FieldsOf(copies[i]) &= ~CallHasName; // hidden numbers keep having no name
            AddCaller(copies[i], call.Caller);
        }
        if (hasState)
        {
            call.Running = state != CallIdle;
            if (!call.Running)
            {
                m_calls.erase(found);
            }
        }
    }
    return m_receiver->SendCallsToService((copies != nullptr) ? copies.get() : updates, count);
}

bool CallNames::IsCallHeld(DWORD callId)
{
    Lock lock(m_lock);
    const auto found = m_calls.find(callId);
    return (found != m_calls.end()) && found->second.Held;
}

/*++

Routine Description:

    The end of PhoneController::_SetCallerLookupInfo. The service gets everything it has missed,
    in the same order. A line that cannot reject the call leaves it silent.

--*/

void CallNames::OnCallScreened(DWORD callId, bool allowed)
try
{
    Reference<OldLine> line(nullptr);
    OPERATION op = 0;
    {
        Lock lock(m_lock);
        const auto found = m_calls.find(callId);
        if ((m_receiver == nullptr) || (found == m_calls.end()) || !found->second.Held)
        {
            return;
        }
        if (allowed)
        {
            std::vector<OldCallUpdate> waiting;
            waiting.swap(found->second.Waiting);
            found->second.Held = false;
            for (const OldCallUpdate& update : waiting)
            {
                Forward(&update, 1);
            }
            return;
        }
        if (m_line == nullptr)
        {
            return;
        }
        m_line->AddRef();
        line.Object = m_line;
        op = ++m_operation;
    }
    line.Object->RejectIncoming(&callId, 0, op); // the answer can come before this returns
}
catch (const std::exception&)
{
}

//
// The service ends the calls of a line that loses its service without waiting for the line.
//
void CallNames::OnServiceLost()
{
    Lock lock(m_lock);
    for (auto& call : m_calls)
    {
        call.second.Running = false;
    }
}

void CallNames::OnCallerFound(DWORD callId, const CallerInfo& caller)
{
    Lock lock(m_lock);
    if (m_receiver == nullptr)
    {
        return;
    }
    Call& call = m_calls[callId];
    call.HasCaller = true;
    if (caller.ClearRingTone)
    {
        call.Caller.RingTone.clear();
    }
    else
    {
        call.Caller = caller;
    }
    if (!call.Running)
    {
        return;
    }

    const auto update = std::make_unique<OldCallUpdate>();
    ZeroMemory(update.get(), sizeof(*update));
    CopyMemory(update->Data, &callId, sizeof(callId));
    AddCaller(*update, caller);
    if (FieldsOf(*update) != 0)
    {
        m_receiver->SendCallsToService(update.get(), 1);
    }
}

void CallNames::OnCallGone(DWORD callId)
{
    Lock lock(m_lock);
    m_calls.erase(callId);
}
