/*++

Module Name:

    VideoCallPresenterObject.h

Abstract:

    The object behind VideoCallPresenter.h

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "EventSinks.h"
#include "PresenterObject.h"
#include "VideoCallPresenter.h"

class VideoCallPresenter
    : public PresenterObject<IVideoCallPresenter, IVideoCallView, ICallInfoItemListener, IVideoCallAgentListener>
{
public:
    VideoCallPresenter() = default;
    ~VideoCallPresenter();

    HRESULT Initialize(IPresenterDispatcher *dispatcher);

    //
    // IVideoCallPresenter
    //
    IFACEMETHODIMP Show(IVideoCallAgent *agent, ICallInfoItem *call, BOOL isIncoming) override;
    IFACEMETHODIMP Hide(BOOL pause) override;

    //
    // IVideoCallView
    //
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP_(BOOL) IsVideoVisible() override;
    IFACEMETHODIMP_(BOOL) IsVideoOff(VideoSource source) override;
    IFACEMETHODIMP_(VideoCamera) GetCamera() override;
    IFACEMETHODIMP_(DWORD) GetStreamState(VideoSource source) override;
    IFACEMETHODIMP_(DWORD) GetOrientation() override;
    IFACEMETHODIMP_(int) GetRotation(VideoSource source) override;
    IFACEMETHODIMP GetSize(VideoSource source, SIZE *size) override;
    IFACEMETHODIMP GetSurfaceName(VideoSource source, HSTRING *name) override;
    IFACEMETHODIMP_(BOOL) IsOnHold() override;
    IFACEMETHODIMP_(BOOL) IsMuted() override;
    IFACEMETHODIMP_(BOOL) IsIncoming() override;
    IFACEMETHODIMP_(BOOL) IsConnecting() override;
    IFACEMETHODIMP_(BOOL) HasVideoCapability4() override;
    IFACEMETHODIMP_(BOOL) HasVideoCapability2() override;
    IFACEMETHODIMP_(BOOL) CanUseLocalVideo() override;
    IFACEMETHODIMP_(BOOL) AreButtonsVisible() override;
    IFACEMETHODIMP_(BOOL) CanTurnLocalVideoOn() override;
    IFACEMETHODIMP_(BOOL) IsPictureVisible() override;
    IFACEMETHODIMP GetPictureUri(HSTRING *uri) override;
    IFACEMETHODIMP SetVisible(BOOL visible) override;
    IFACEMETHODIMP SetCamera(VideoCamera camera) override;
    IFACEMETHODIMP SetOrientation(DWORD orientation) override;
    IFACEMETHODIMP ResetVideoOff() override;
    IFACEMETHODIMP SetPaused(BOOL pause, BOOL alsoVisibility) override;
    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP AddEvents(IVideoCallViewEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IVideoCallViewEvents *events) override;

    //
    // ICallInfoItemListener and IVideoCallAgentListener
    //
    IFACEMETHODIMP OnCallInfoChanged(ICallInfoItem *item, CallInfoChange change) override;
    IFACEMETHODIMP OnVideoCallChanged(VideoCallChange change) override;

private:
    //
    // The agent and the call
    //
    void SetAgent(IVideoCallAgent *agent);                          // 18004e380
    void SetCall(ICallInfoItem *call);                              // 18004f1c8
    BOOL IsAgentStarted();                                          // 18004e520
    BOOL IsCallAlive();                                             // 18004f170
    HRESULT StartVideo(ICallInfoItem *call);                        // 18004e570
    HRESULT PauseCall(BOOL pause);                                  // 18004e850, slot 7

    //
    // The speaker
    //
    BOOL ShouldTurnSpeakerOn();                                     // 18004ea98
    void MarkSpeaker(BOOL turnOn);                                  // 18004e928
    void ClearSpeakerMark();                                        // 18004ea18

    HRESULT HandleCallChange(CallInfoChange change);                // 18004ed10
    void HandleVideoCallChange(VideoCallChange change);             // 18004f780
    void UpdateStream(VideoSource source);                          // 18004ef90
    void Notify(VideoCallProperty property);                        // 18004f410
    void NotifyAll();                                               // 18004f580

    CriticalSection m_lock;                                         // 0x30
    Microsoft::WRL::ComPtr<IPresenterDispatcher> m_dispatcher;      // 0x58
    BOOL m_isVisible = FALSE;                                       // 0x60
    BOOL m_isShutDown = TRUE;                                       // 0x64
    BOOL m_isLocalVideoOff = FALSE;                                 // 0x68
    BOOL m_isRemoteVideoOff = FALSE;                                // 0x6c
    DWORD m_orientation = 1;                                        // 0x70, see SetDeviceOrientation of the agent
    EventSinks<IVideoCallViewEvents> m_events;                      // 0x78
    Microsoft::WRL::ComPtr<ICallInfoItem> m_call;                   // 0x90
    BOOL m_isOnHold = FALSE;                                        // 0x98
    BOOL m_isMuted = FALSE;                                         // 0x9c
    BOOL m_isIncoming = FALSE;                                      // 0xa0
    Microsoft::WRL::ComPtr<IVideoCallAgent> m_agent;                // 0xa8
};
