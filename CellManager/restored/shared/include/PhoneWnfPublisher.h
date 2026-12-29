/*++

Module Name:

    PhoneWnfPublisher.h

Abstract:

    PhoneWnfPublisher of PhoneService.dll 23595: tells the rest of Windows whether there is a
    call, and which calls the first SIM forwards. Build 25300 dropped it. It was back by build
    26080, but only for calls.

    The state of calls is what PhoneCallManager.IsCallActive and IsCallIncoming return, and
    what the WWAN service and Windows Update look at.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "PhoneLine.h"
#include "WorkQueue.h"

const UINT64 WNF_PHN_CALL_STATUS = 0x4188063DA3BC2875;
const UINT64 WNF_PHN_CALLFORWARDING_STATUS_LINE1 = 0x4188063DA3BC3075;

enum PhoneWnfCallStatus : DWORD
{
    CallStatusNone = 0,
    CallStatusActive = 1,
    CallStatusIncoming = 2
};

//
// Start of the call counts of PhoneOm.dll, the same from 23595 to 29712
//
struct CallCounts
{
    DWORD Talking;
    DWORD Held;
    DWORD Busy;
    DWORD Incoming;
    DWORD Dialing;
    DWORD Unknown; // state 0
    DWORD Transferring;
    DWORD Others[57];
};

// PhoneEvents.cpp
HRESULT ReadCallCounts(CallCounts& counts);
void PublishWnfState(UINT64 state, DWORD value);
bool GetFirstCellularLine(GUID& line);

// ServiceShape.cpp
bool ServicePublishesCallStatus();

class PhoneWnfPublisher : public Object<IUnknown>
{
    CRITICAL_SECTION m_lock;
    const HANDLE m_stop;
    WorkQueue *const m_queue;
    const bool m_publishCalls;
    DWORD m_callStatus = CallStatusNone;
    DWORD m_forwarding = 0;

    ~PhoneWnfPublisher();
    void Update();
    void Listen();

    static int CALLBACK OnPhoneEvent(void *listener, ULONG_PTR context, const struct PhoneNotifyData *data);
    static DWORD WINAPI ListenThread(void *context);

public:
    PhoneWnfPublisher();
    HRESULT Start();
    void Shutdown();
    void OnLineConfiguration(const GUID& line, const OldLineConfig& config);
};
