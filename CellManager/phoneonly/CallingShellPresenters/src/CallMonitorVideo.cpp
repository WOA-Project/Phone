/*++

Module Name:

    CallMonitorVideo.cpp

Abstract:

    The video calls behind the calls of the monitor. A call names up to two of them: the one it has
    (VideoQuality in PhoneCallInfo, which holds the id of a video call) and the one it moves to
    (Value3804). Value3808 says which count: 0 only the first, 2 only the second, anything else both.

Environment:

    User mode, ARM64

--*/

#include "CallMonitorObject.h"

using Microsoft::WRL::ComPtr;

namespace
{
const DWORD OnlyFirstVideoCall = 0;
const DWORD OnlySecondVideoCall = 2;

bool UsesVideoCall(const PhoneCallInfo *info, DWORD videoCall)
{
    if (info->State == CallStateEnded)
    {
        return false;
    }
    return info->VideoQuality == videoCall ||
           (info->Value3804 == videoCall && info->Value3808 != OnlyFirstVideoCall);
}
}

IFACEMETHODIMP CallMonitor::GetVideoCallAgent(ICallInfoItem *call, IVideoCallAgent **agent)
{
    ScopedLock lock(m_videoLock);
    *agent = nullptr;

    PhoneCallState state = call->GetState();
    if ((state == CallStateIncoming && !call->IsVideoCall()) || state == CallStateEnded)
    {
        return S_OK;
    }

    DWORD videoCall = 0;
    if (call->GetValue3808() == OnlySecondVideoCall)
    {
        call->GetValue3804(&videoCall);
    }
    else
    {
        call->GetVideoQuality(&videoCall);
    }
    if (videoCall != 0)
    {
        AgentList::iterator found = FindVideoCall(videoCall);
        if (found != m_videoCalls.end())
        {
            found->CopyTo(agent);
        }
    }
    return S_OK;
}

//
// A video call that cannot be made does not stop the others
//
HRESULT CallMonitor::UpdateVideoCalls(const PhoneCallInfo *calls, UINT count)
{
    ScopedLock lock(m_videoLock);
    for (UINT i = 0; i < count; i++)
    {
        const PhoneCallInfo *info = &calls[i];
        if (info->State == CallStateEnded || info->VideoQuality == 0)
        {
            continue;
        }
        if (info->Value3808 != OnlySecondVideoCall)
        {
            AddVideoCall(info->Id, info->VideoQuality);
        }
        if (info->Value3808 != OnlyFirstVideoCall)
        {
            AddVideoCall(info->Id, info->Value3804);
        }
    }
    StopUnusedVideoCalls(calls, count);
    return S_OK;
}

//
// The original only wrote the id of the call to its log
//
HRESULT CallMonitor::AddVideoCall(PhoneCallId, DWORD videoCall)
{
    if (FindVideoCall(videoCall) != m_videoCalls.end())
    {
        return S_OK;
    }
    ComPtr<IVideoCallAgent> agent;
    HRESULT hr = CreateVideoCallAgent(videoCall, &agent);
    if (FAILED(hr))
    {
        return hr;
    }
    try
    {
        m_videoCalls.push_back(agent);
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

//
// Stopping takes a while, so it is done on the work queue
//
void CallMonitor::StopUnusedVideoCalls(const PhoneCallInfo *calls, UINT count)
{
    for (AgentList::iterator entry = m_videoCalls.begin(); entry != m_videoCalls.end();)
    {
        ComPtr<IVideoCallAgent> agent = *entry;
        bool isUsed = false;
        for (UINT i = 0; i < count && !isUsed; i++)
        {
            isUsed = UsesVideoCall(&calls[i], agent->GetCallId());
        }
        if (isUsed)
        {
            ++entry;
            continue;
        }
        ComPtr<CallMonitor> self = this;
        PostCall(m_workQueue.Get(), [self, agent] { agent->StopCall(); });
        entry = m_videoCalls.erase(entry);
    }
}

CallMonitor::AgentList::iterator CallMonitor::FindVideoCall(DWORD videoCall)
{
    AgentList::iterator entry = m_videoCalls.begin();
    while (entry != m_videoCalls.end() && (*entry)->GetCallId() != videoCall)
    {
        ++entry;
    }
    return entry;
}
