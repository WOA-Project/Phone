/*++

Module Name:

    PhoneWnfPublisher.cpp

Abstract:

    See PhoneWnfPublisher.h. The original got every call from the controller. From here the
    calls of apps are only visible through PhoneOm.dll, so this listens for changes there.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneWnfPublisher.h"
#include "CallProgress.h"

namespace
{
const int EventCallsChanged = 1;

const DWORD ConfigHasForwarding = 0x4;
const size_t ConfigForwarding = 1176;
const DWORD ForwardingMask = 0xF; // always, busy, no answer, not reachable
}

PhoneWnfPublisher::PhoneWnfPublisher()
    : m_stop(CreateEventW(nullptr, TRUE, FALSE, nullptr)), m_queue(new WorkQueue),
      m_publishCalls(!ServicePublishesCallStatus())
{
    InitializeCriticalSection(&m_lock);
}

PhoneWnfPublisher::~PhoneWnfPublisher()
{
    m_queue->Release();
    if (m_stop != nullptr)
    {
        CloseHandle(m_stop);
    }
    DeleteCriticalSection(&m_lock);
}

HRESULT PhoneWnfPublisher::Start()
{
    PublishWnfState(WNF_PHN_CALLFORWARDING_STATUS_LINE1, 0);
    if (!m_publishCalls)
    {
        return S_OK;
    }
    if (m_stop == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    PublishWnfState(WNF_PHN_CALL_STATUS, CallStatusNone);
    AddRef();
    const HANDLE thread = CreateThread(nullptr, 0, ListenThread, this, 0, nullptr);
    if (thread == nullptr)
    {
        const DWORD error = GetLastError();
        Release();
        return HRESULT_FROM_WIN32(error);
    }
    CloseHandle(thread);
    return S_OK;
}

void PhoneWnfPublisher::Shutdown()
{
    if (m_stop != nullptr)
    {
        SetEvent(m_stop);
    }
}

DWORD WINAPI PhoneWnfPublisher::ListenThread(void *context)
{
    PhoneWnfPublisher *self = static_cast<PhoneWnfPublisher *>(context);
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    self->Listen();
    self->Release();
    if (SUCCEEDED(hr))
    {
        CoUninitialize();
    }
    return 0;
}

void PhoneWnfPublisher::Listen()
{
    AddRef(); // for the listener
    if (ListenForPhoneEvents(m_stop, OnPhoneEvent, &EventCallsChanged, 1, reinterpret_cast<ULONG_PTR>(this)))
    {
        Release();
    }
}

int CALLBACK PhoneWnfPublisher::OnPhoneEvent(void *, ULONG_PTR context, const PhoneNotifyData *)
{
    PhoneWnfPublisher *self = reinterpret_cast<PhoneWnfPublisher *>(context);
    self->AddRef();
    const HRESULT hr = self->m_queue->AddFunction([self] {
        self->Update();
        self->Release();
    });
    if (FAILED(hr))
    {
        self->Release();
    }
    return 0;
}

void PhoneWnfPublisher::Update()
{
    CallCounts counts = {};
    if ((WaitForSingleObject(m_stop, 0) != WAIT_TIMEOUT) || FAILED(ReadCallCounts(counts)))
    {
        return;
    }

    DWORD status = CallStatusNone;
    if (counts.Incoming != 0)
    {
        status |= CallStatusIncoming;
    }
    if ((counts.Talking != 0) || (counts.Held != 0) || (counts.Dialing != 0) || (counts.Unknown != 0))
    {
        status |= CallStatusActive;
    }

    Lock lock(m_lock);
    if (status != m_callStatus)
    {
        m_callStatus = status;
        PublishWnfState(WNF_PHN_CALL_STATUS, status);
    }
}

void PhoneWnfPublisher::OnLineConfiguration(const GUID& line, const OldLineConfig& config)
{
    GUID first;
    if (((*reinterpret_cast<const DWORD *>(config.Data) & ConfigHasForwarding) == 0) ||
        !GetFirstCellularLine(first) || (line != first))
    {
        return;
    }

    const DWORD forwarding = *reinterpret_cast<const DWORD *>(config.Data + ConfigForwarding) & ForwardingMask;
    Lock lock(m_lock);
    if (forwarding != m_forwarding)
    {
        m_forwarding = forwarding;
        PublishWnfState(WNF_PHN_CALLFORWARDING_STATUS_LINE1, forwarding);
    }
}
