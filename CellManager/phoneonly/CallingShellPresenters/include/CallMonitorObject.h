/*++

Module Name:

    CallMonitorObject.h

Abstract:

    The class behind ICallMonitor

Environment:

    User mode, ARM64

--*/

#pragma once
#include <list>
#include <wrl/client.h>
#include "CallMonitor.h"
#include "EventSinks.h"
#include "PhoneApi.h"
#include "PresenterObject.h"
#include "VideoCallAgent.h"

//
// Keeps the phone functions ready for as long as the object lives
//
class PhoneApiUse
{
public:
    PhoneApiUse() = default;
    PhoneApiUse(const PhoneApiUse&) = delete;
    PhoneApiUse& operator=(const PhoneApiUse&) = delete;

    ~PhoneApiUse()
    {
        if (m_isInitialized)
        {
            PhoneAPIUninitialize();
        }
    }

    HRESULT Initialize()
    {
        if (!m_isInitialized)
        {
            HRESULT hr = PhoneAPIInitialize();
            if (FAILED(hr))
            {
                return hr;
            }
            m_isInitialized = true;
        }
        return S_OK;
    }

private:
    bool m_isInitialized = false;
};

class CallMonitor : public PresenterObject<ICallMonitor, IPhoneNotificationSink>
{
public:
    CallMonitor() = default;
    HRESULT Initialize(IPresenterDispatcher *dispatcher);                       // 18005a300

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override;

    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP Advise(ICallMonitorEvents *events) override;
    IFACEMETHODIMP Unadvise(ICallMonitorEvents *events) override;
    IFACEMETHODIMP GetCalls(ICallInfoItem **firstIncoming, ICallInfoItem **secondIncoming, ICallInfoItem **current,
                            ICallInfoItem **other, DWORD *count) override;
    IFACEMETHODIMP GetVideoCallAgent(ICallInfoItem *call, IVideoCallAgent **agent) override;
    IFACEMETHODIMP AppendLocalText(const Text *text) override;
    IFACEMETHODIMP AppendReceivedText() override;

    IFACEMETHODIMP OnPhoneChange(const PhoneNotifyData *data) override;

private:
    //
    // What the phone reported: how many calls ring, and if there is one in front and one behind it
    //
    struct Found
    {
        DWORD Incoming;
        bool Current;
        bool Other;
    };

    ~CallMonitor();

    void HandlePhoneChange(DWORD event);                                        // 18005d050
    HRESULT NotifyListeners();                                                  // slot 11  18005a900

    HRESULT OnStateChanged();                                                   // slot 12  18005b5d0
    HRESULT UpdateCalls(const PhoneCallInfo *calls, UINT count);                // 18005b970
    HRESULT PlaceCalls(const PhoneCallInfo *calls, UINT count, Found *found);   // the same
    HRESULT UpdateIncoming(DWORD number, const PhoneCallInfo *info);            // slot 13  18005ad90
    HRESULT UpdateCurrent(const PhoneCallInfo *info, BOOL *isGoingOn);          // slot 14  18005b000
    HRESULT UpdateOther(const PhoneCallInfo *info, BOOL *isGoingOn);            // slot 15  18005b2b0
    void KeepRealTimeTextCall();
    void ReleaseUnused(const Found &found);                                     // 18005bb90
    ICallInfoItem *FindCall(const PhoneCallInfo *info) const;                   // 18005b550
    HRESULT CreateCall(const PhoneCallInfo *info, ICallInfoItem **call);        // slot 23  18005cd90

    HRESULT OnLineInfoChanged();                                                // slot 16  18005bdc0
    HRESULT UpdateLineInfo(ICallInfoItem *call);                                // slot 17  18005bf30
    HRESULT OnServiceInfoChanged();                                             // slot 18  18005c010
    HRESULT UpdateServiceInfo(ICallInfoItem *call);                             // slot 19  18005c180
    HRESULT OnActionsChanged();                                                 // slot 20  18005c260
    HRESULT UpdateActions(ICallInfoItem *call);                                 // slot 22  18005c3d0
    HRESULT OnWifiCallDropped();                                                // 18005c468

    typedef std::list<Microsoft::WRL::ComPtr<IVideoCallAgent>> AgentList;

    HRESULT UpdateVideoCalls(const PhoneCallInfo *calls, UINT count);           // 18005d128
    HRESULT AddVideoCall(PhoneCallId call, DWORD videoCall);                    // 18005d258
    void StopUnusedVideoCalls(const PhoneCallInfo *calls, UINT count);          // 18005d890
    AgentList::iterator FindVideoCall(DWORD videoCall);                         // 18005db40

    Microsoft::WRL::ComPtr<ICallInfoItem> m_current;                            // 0x20
    Microsoft::WRL::ComPtr<ICallInfoItem> m_other;                              // 0x28

    //
    // A real-time text call that is not in front any more. It comes back with its text as the other
    // call if it is one.
    //
    Microsoft::WRL::ComPtr<ICallInfoItem> m_previousCurrent;                    // 0x30
    Microsoft::WRL::ComPtr<ICallInfoItem> m_firstIncoming;                      // 0x38
    Microsoft::WRL::ComPtr<ICallInfoItem> m_secondIncoming;                     // 0x40
    DWORD m_count = 0;                                                          // 0x48
    CriticalSection m_lock;                                                     // 0x50
    CriticalSection m_videoLock;                                                // 0x78
    Microsoft::WRL::ComPtr<IPresenterDispatcher> m_dispatcher;                  // 0xa0
    Microsoft::WRL::ComPtr<IWorkQueue> m_workQueue;                             // 0xa8
    AgentList m_videoCalls;                                                     // 0xb0
    BOOL m_isShutDown = TRUE;                                                   // 0xc8
    PhoneApiUse m_phoneApi;                                                     // 0xcc
    Microsoft::WRL::ComPtr<IPhoneNotificationHelper> m_notifications;           // 0xd0
    EventSinks<ICallMonitorEvents> m_sinks;                                     // 0xd8
};
