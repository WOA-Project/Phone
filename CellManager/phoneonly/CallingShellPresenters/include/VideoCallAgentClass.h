/*++

Module Name:

    VideoCallAgentClass.h

Abstract:

    The class behind IVideoCallAgent.

Environment:

    User mode, ARM64

--*/

#pragma once
#include "VideoCallAgent.h"
#include "VideoTelephony.h"
#include "EventSinks.h"
#include <list>
#include <wrl/client.h>
#include <wrl/implements.h>

class VideoCallAgent
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IVideoCallAgent>
{
public:
    VideoCallAgent();
    HRESULT Initialize(DWORD call);                                 // slot 26

    IFACEMETHODIMP StartCall(DWORD call) override;
    IFACEMETHODIMP StopCall() override;
    IFACEMETHODIMP_(BOOL) IsStarted() override;
    IFACEMETHODIMP AddListener(IVideoCallAgentListener *listener) override;
    IFACEMETHODIMP RemoveListener(IVideoCallAgentListener *listener) override;
    IFACEMETHODIMP_(DWORD) GetCallId() override;
    IFACEMETHODIMP SetVisible(BOOL visible) override;
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP SetStreamState(VideoSource source, DWORD state) override;
    IFACEMETHODIMP_(DWORD) GetStreamState(VideoSource source) override;
    IFACEMETHODIMP SetSize(VideoSource source, SIZE size) override;
    IFACEMETHODIMP GetSize(VideoSource source, SIZE *size) override;
    IFACEMETHODIMP SetRemoteQuality(DWORD quality) override;
    IFACEMETHODIMP_(DWORD) GetQuality(VideoSource source) override;
    IFACEMETHODIMP SetDeviceOrientation(DWORD orientation) override;
    IFACEMETHODIMP SetRemoteRotation(int degrees) override;
    IFACEMETHODIMP_(int) GetRotation(VideoSource source) override;
    IFACEMETHODIMP SwitchCamera(VideoCamera camera) override;
    IFACEMETHODIMP_(VideoCamera) GetCamera() override;
    IFACEMETHODIMP GetSurfaceName(VideoSource source, Text *name) override;
    IFACEMETHODIMP_(BOOL) GetSpeakerMark() override;
    IFACEMETHODIMP SetSpeakerMark(BOOL marked) override;

    //
    // Called by the handlers of the events of the system
    //
    HRESULT OnStateChanged(IVideoStream *sender, IVideoStreamStateArgs *args);
    HRESULT OnSizeChanged(IVideoStream *sender, IVideoStreamSizeArgs *args);
    HRESULT OnRotationChanged(IInspectable *sender, IRemoteVideoRotationArgs *args);
    HRESULT OnQualityChanged(IInspectable *sender, IRemoteVideoQualityArgs *args);

private:
    struct Stream
    {
        SIZE Size;
        int Rotation;
        DWORD State;
        DWORD Quality;
    };

    //
    // An event the agent listens to
    //
    struct Registration
    {
        EventRegistrationToken Token;
        BOOL Active;
    };

    HRESULT CreateCall(DWORD call);
    HRESULT ListenToStreams();
    void StopListening();
    HRESULT Notify(VideoCallChange change);
    HRESULT OnVisibleDone(BOOL visible, ABI::Windows::Foundation::IAsyncAction *action, AsyncStatus status);
    HRESULT OnCameraDone(VideoCamera camera, ABI::Windows::Foundation::IAsyncAction *action, AsyncStatus status);

    CriticalSection m_lock;
    DWORD m_callId = 0;
    BOOL m_visible = FALSE;
    BOOL m_visibleRequested = FALSE;
    Text m_surfaceNames[2];
    Registration m_localState = {};
    Registration m_remoteState = {};
    Registration m_localSize = {};
    Registration m_remoteSize = {};
    Registration m_rotation = {};
    Registration m_quality = {};
    BOOL m_started = FALSE;
    Microsoft::WRL::ComPtr<IVideoCall> m_call;
    Microsoft::WRL::ComPtr<ILocalVideoStream> m_local;
    Microsoft::WRL::ComPtr<IVideoStream> m_localStream;
    Microsoft::WRL::ComPtr<IRemoteVideoStream> m_remote;
    Microsoft::WRL::ComPtr<IVideoStream> m_remoteStream;
    Stream m_streams[2] = {};
    VideoCamera m_camera = VideoCamera0;
    BOOL m_speakerMark = FALSE;
    std::list<Microsoft::WRL::ComPtr<IVideoCallAgentListener>> m_listeners;
};
