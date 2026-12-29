/*++

Module Name:

    CallNames.h

Abstract:

    The name, picture and ring tone of a contact on a call, and calls that quiet hours hold back.

    Up to 23595 the phone service looked for the caller in the contacts of the user and wrote the
    result into its call. 25346 no longer does. What a line reports still gets there, so the line
    reports the contact:

        bit 0x4     name
        bit 0x400   picture
        bit 0x800   ring tone

    Three differences to the original, because the service has no other way in:

    - The text of bit 0x4 is also the name the network gave. Both are the contact then.
    - Company, job title, kind of number and the id of the contact have no bit.
    - The service makes a new call for an id it does not know. So a contact is only reported for
      a call that the line reports as running.

    While quiet hours are on, the original gave a new call the flag 0x8000 until it knew who is
    calling, and hid it from everyone. The service has no such flag any more, so it does not get to
    know of the call until then. A call that does not get through is rejected here, and the
    service never hears of it. A caller who hides the number is not rejected and stays silent, as
    in the original.

--*/

#pragma once
#include "Object.h"
#include "PhoneLine.h"
#include <map>
#include <string>
#include <vector>

struct CallerInfo
{
    std::wstring Name;
    std::wstring Picture;
    std::wstring RingTone;
    bool ClearRingTone = false; // a repeated search found nobody, the rest stays
};

//
// Who wants to know the contacts of the calls of a line.
//
struct CallerSink : IUnknown
{
    virtual void OnCallerFound(DWORD callId, const CallerInfo& caller) = 0;
    virtual bool IsCallHeld(DWORD callId) = 0;
    virtual void OnCallScreened(DWORD callId, bool allowed) = 0;
    virtual void OnCallGone(DWORD callId) = 0;
};

//
// Where the changes go: the host of the line in the service.
//
struct CallReceiver
{
    virtual HRESULT SendCallsToService(const OldCallUpdate *updates, UINT count) = 0;
};

//
// Who knows whether a new call has to wait.
//
struct CallScreener
{
    virtual bool HoldsCall(const OldCallUpdate& update, DWORD lineCapabilities) = 0;
};

class CallNames : public Object<CallerSink>
{
    struct Call
    {
        bool Running = false; // the line has reported it, and not its end
        bool HasCaller = false;
        CallerInfo Caller;
        bool Held = false;
        std::vector<OldCallUpdate> Waiting; // what the service has not seen
    };

    CRITICAL_SECTION m_lock; // also held while sending, so that the end of a call stays the last
    CallReceiver *m_receiver;
    CallScreener *const m_screener;
    OldLine *m_line = nullptr;
    DWORD m_capabilities = 0;
    OPERATION m_operation;
    std::map<DWORD, Call> m_calls;

    ~CallNames();

    HRESULT Forward(const OldCallUpdate *updates, UINT count);
    static void AddCaller(OldCallUpdate& update, const CallerInfo& caller);

public:
    CallNames(CallReceiver *receiver, CallScreener *screener);
    void Detach(); // the receiver ends
    void SetLine(OldLine *line); // null: it ends
    void SetCapabilities(DWORD capabilities);

    void Screen(const OldCallUpdate *updates, UINT count); // before anyone else sees them
    bool OnOperationComplete(OPERATION op);                // true: the service does not know it
    HRESULT Send(const OldCallUpdate *updates, UINT count);
    void OnServiceLost();

    void OnCallerFound(DWORD callId, const CallerInfo& caller) override;
    bool IsCallHeld(DWORD callId) override;
    void OnCallScreened(DWORD callId, bool allowed) override;
    void OnCallGone(DWORD callId) override;
};
