/*++

Module Name:

    VideoCallPresenter.cpp

Abstract:

    The video call presenter: showing and hiding, the speaker, and what follows when the call or the video
    changes. What the page asks for is in VideoCallView.cpp.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "PresenterSupport.h"
#include "VideoCallPresenterObject.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD VideoCapability4 = 0x4;
const DWORD StreamStateOff = 2;
}

VideoCallPresenter::~VideoCallPresenter()
{
    ScopedLock lock(m_lock);
    Expect(m_events.IsEmpty());
    Expect(m_isShutDown);
}

//
// The item is there so that m_call is never null. The original takes its listener off again at once,
// SetCall puts it on for the real call.
//
HRESULT VideoCallPresenter::Initialize(IPresenterDispatcher *dispatcher)
{
    m_dispatcher = dispatcher;
    m_isShutDown = FALSE;

    HRESULT hr;
    if (FAILED(hr = CreateCallInfoItem(&m_call)) || FAILED(hr = m_call->AddListener(this)))
    {
        return hr;
    }
    m_call->RemoveListener(this);
    return S_OK;
}

HRESULT VideoCallPresenter::Show(IVideoCallAgent *agent, ICallInfoItem *call, BOOL isIncoming)
{
    ScopedLock lock(m_lock);
    m_isIncoming = isIncoming;
    m_isVisible = TRUE;
    SetAgent(agent);

    if (!m_isIncoming)
    {
        if (m_call.Get() == call)
        {
            m_call->AddListener(this);
        }
        else
        {
            SetCall(call);
        }

        if (m_call->GetState() != CallStateEnded)
        {
            if (m_call->GetVideoCapabilities() & VideoCapability4)
            {
                PauseCall(FALSE);
            }
            if (!m_call->IsUpgradePreparing() && !m_call->IsVideoRequested())
            {
                MarkSpeaker(ShouldTurnSpeakerOn());
            }
        }
    }

    if (IsAgentStarted())
    {
        if (!m_isIncoming)
        {
            HRESULT hr = SetVisible(TRUE);
            if (FAILED(hr))
            {
                return hr;
            }
        }
        m_isLocalVideoOff = m_agent->GetStreamState(VideoSourceLocal) == StreamStateOff;
        m_isRemoteVideoOff = m_agent->GetStreamState(VideoSourceRemote) == StreamStateOff;
    }

    NotifyAll();
    Notify(VideoCallProperty::PictureVisible);
    Notify(VideoCallProperty::PictureUri);
    return S_OK;
}

HRESULT VideoCallPresenter::Hide(BOOL pause)
{
    ScopedLock lock(m_lock);

    //
    // The call goes on without video: the speaker goes off again
    //
    if (!m_isIncoming && !m_call->IsUnblockedVideoCall() && IsCallAlive())
    {
        if (m_call->CanTurnSpeakerOff())
        {
            PhoneSetSpeaker(FALSE);
        }
        ClearSpeakerMark();
    }

    ResetVideoOff();
    if (pause)
    {
        PauseCall(TRUE);
    }
    if (!m_isIncoming)
    {
        SetVisible(FALSE);
    }
    SetAgent(nullptr);
    if (!m_isIncoming)
    {
        m_call->RemoveListener(this);
    }
    m_isVisible = FALSE;
    NotifyAll();
    return S_OK;
}

//
// Without a lock, as in the original
//
HRESULT VideoCallPresenter::Shutdown()
{
    Expect(m_events.IsEmpty());
    if (m_agent != nullptr)
    {
        m_agent->RemoveListener(this);
        m_agent.Reset();
    }
    m_call->RemoveListener(this);
    m_isShutDown = TRUE;
    return S_OK;
}

HRESULT VideoCallPresenter::AddEvents(IVideoCallViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

HRESULT VideoCallPresenter::RemoveEvents(IVideoCallViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

//
// The changes come on other threads and are handled on the one of the window
//
HRESULT VideoCallPresenter::OnCallInfoChanged(ICallInfoItem *item, CallInfoChange change)
{
    PostCall(m_dispatcher.Get(), [self = ComPtr<VideoCallPresenter>(this), item = ComPtr<ICallInfoItem>(item), change] {
        self->HandleCallChange(change);
    });
    return S_OK;
}

HRESULT VideoCallPresenter::OnVideoCallChanged(VideoCallChange change)
{
    PostCall(m_dispatcher.Get(),
             [self = ComPtr<VideoCallPresenter>(this), change] { self->HandleVideoCallChange(change); });
    return S_OK;
}

void VideoCallPresenter::SetAgent(IVideoCallAgent *agent)
{
    ScopedLock lock(m_lock);
    if (m_agent.Get() == agent)
    {
        return;
    }
    if (m_agent != nullptr)
    {
        if (m_agent->IsStarted() && agent != nullptr)
        {
            ResetVideoOff();
            SetVisible(FALSE);
        }
        m_agent->RemoveListener(this);
    }
    m_agent = agent;
    if (m_agent != nullptr)
    {
        m_agent->AddListener(this);
    }
}

void VideoCallPresenter::SetCall(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    m_call->RemoveListener(this);
    m_call = call;
    m_call->AddListener(this);
    m_isOnHold = m_call->CanResume();
    m_isMuted = m_call->CanUnmute();
    StartVideo(m_call.Get());

    Notify(VideoCallProperty::OnHold);
    Notify(VideoCallProperty::Muted);
    Notify(VideoCallProperty::Connecting);
}

BOOL VideoCallPresenter::IsAgentStarted()
{
    return m_agent != nullptr && m_agent->IsStarted();
}

BOOL VideoCallPresenter::IsCallAlive()
{
    return m_isIncoming || m_call->GetState() != CallStateEnded;
}

//
// "Quality" is the id of the video call, 0 while there is none
//
HRESULT VideoCallPresenter::StartVideo(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    DWORD videoCall = 0;
    HRESULT hr = call->GetVideoQuality(&videoCall);
    if (FAILED(hr))
    {
        return hr;
    }
    if (m_agent != nullptr && !m_agent->IsStarted() && videoCall != 0 && call->GetState() != CallStateEnded)
    {
        if (FAILED(hr = m_agent->StartCall(videoCall)) || FAILED(hr = m_agent->SetVisible(TRUE)))
        {
            return hr;
        }
        NotifyAll();
    }
    return S_OK;
}

HRESULT VideoCallPresenter::PauseCall(BOOL pause)
{
    ScopedLock lock(m_lock);
    if (!pause || m_call->CanPauseVideo())
    {
        HRESULT hr = m_call->SetVideoPaused(pause);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

//
// Not if the user hears the call with a headset
//
BOOL VideoCallPresenter::ShouldTurnSpeakerOn()
{
    ScopedLock lock(m_lock);
    return !m_isIncoming && m_call->CanTurnSpeakerOn() && m_call->GetWiredHeadsetState() == 0 &&
           !m_call->CanTurnBluetoothOff();
}

//
// Once for each call, even if the speaker stays off. The user can turn it off afterwards.
//
void VideoCallPresenter::MarkSpeaker(BOOL turnOn)
{
    ScopedLock lock(m_lock);
    if (m_agent != nullptr && !m_agent->GetSpeakerMark() && m_call->CanTurnSpeakerOn())
    {
        if (turnOn)
        {
            PhoneSetSpeaker(TRUE);
        }
        m_agent->SetSpeakerMark(TRUE);
    }
}

void VideoCallPresenter::ClearSpeakerMark()
{
    ScopedLock lock(m_lock);
    if (m_agent != nullptr)
    {
        m_agent->SetSpeakerMark(FALSE);
    }
}

HRESULT VideoCallPresenter::HandleCallChange(CallInfoChange change)
{
    ScopedLock lock(m_lock);
    if (!IsVisible())
    {
        return S_OK;
    }

    switch (change)
    {
    case CallChangedState:
        Notify(VideoCallProperty::Connecting);
        break;

    //
    // As in the original: the ringtone, although the picture is meant
    //
    case CallChangedRingtone:
        Notify(VideoCallProperty::PictureVisible);
        Notify(VideoCallProperty::PictureUri);
        break;

    case CallChangedSpeaker:
        if (m_call->CanTurnSpeakerOn())
        {
            MarkSpeaker(ShouldTurnSpeakerOn());
        }
        break;

    case CallChangedMute:
        m_isMuted = m_call->CanUnmute();
        Notify(VideoCallProperty::Muted);
        Notify(VideoCallProperty::CanTurnLocalVideoOn);
        Notify(VideoCallProperty::ButtonsVisible);
        break;

    case CallChangedHold:
        m_isOnHold = m_call->CanResume();
        Notify(VideoCallProperty::OnHold);
        Notify(VideoCallProperty::PictureUri);
        break;

    case CallChangedVideoQuality:
        return StartVideo(m_call.Get());

    case CallChangedLocalVideo:
    case CallChangedVideoCapability1:
        Notify(VideoCallProperty::CanUseLocalVideo);
        Notify(VideoCallProperty::ButtonsVisible);
        Notify(VideoCallProperty::CanTurnLocalVideoOn);
        break;

    case CallChangedVideoCapability2:
        Notify(VideoCallProperty::VideoCapability2);
        break;

    case CallChangedVideoCapability4:
        Notify(VideoCallProperty::VideoCapability4);
        break;

    default:
        break;
    }
    return S_OK;
}

void VideoCallPresenter::HandleVideoCallChange(VideoCallChange change)
{
    ScopedLock lock(m_lock);
    if (m_agent == nullptr)
    {
        return;
    }

    switch (change)
    {
    case VideoCallChangedVisibility:
        UpdateStream(VideoSourceLocal);
        UpdateStream(VideoSourceRemote);
        break;

    case VideoCallChangedLocalSize:
        Notify(VideoCallProperty::LocalSize);
        break;

    case VideoCallChangedRemoteSize:
        Notify(VideoCallProperty::RemoteSize);
        break;

    case VideoCallChangedRemoteRotation:
        Notify(VideoCallProperty::RemoteRotation);
        Notify(VideoCallProperty::RemoteSize);
        break;

    case VideoCallChangedLocalState:
        UpdateStream(VideoSourceLocal);
        break;

    case VideoCallChangedRemoteState:
        UpdateStream(VideoSourceRemote);
        break;

    case VideoCallChangedCamera:
        Notify(VideoCallProperty::Camera);
        break;

    case VideoCallChangedRemoteQuality:
        break;

    default:
        Expect(false);
        break;
    }
}

void VideoCallPresenter::UpdateStream(VideoSource source)
{
    ScopedLock lock(m_lock);
    BOOL *isOff = source == VideoSourceLocal ? &m_isLocalVideoOff : &m_isRemoteVideoOff;
    VideoCallProperty property =
        source == VideoSourceLocal ? VideoCallProperty::LocalVideoOff : VideoCallProperty::RemoteVideoOff;

    switch (GetStreamState(source))
    {
    case 0:
    case 3:
    case 4:
        if (*isOff)
        {
            *isOff = FALSE;
            Notify(property);
        }
        break;

    case StreamStateOff:
        if (!*isOff && (source == VideoSourceLocal || !m_isIncoming))
        {
            *isOff = TRUE;
            Notify(property);
        }
        break;

    default:
        break;
    }
}

//
// Without memory for the copy of the listeners the original raised an assertion, which ends the process
//
void VideoCallPresenter::Notify(VideoCallProperty property)
{
    if (FAILED(SendToAll(m_lock, m_events,
                         [property](IVideoCallViewEvents *events) { events->OnPropertyChanged(property); })))
    {
        DbgRaiseAssertionFailure();
    }
}

void VideoCallPresenter::NotifyAll()
{
    ScopedLock lock(m_lock);
    Notify(VideoCallProperty::Visible);
    Notify(VideoCallProperty::LocalVideoOff);
    Notify(VideoCallProperty::RemoteVideoOff);
    Notify(VideoCallProperty::LocalRotation);
    Notify(VideoCallProperty::RemoteRotation);
    Notify(VideoCallProperty::LocalSize);
    Notify(VideoCallProperty::RemoteSize);
    Notify(VideoCallProperty::CanUseLocalVideo);
    Notify(VideoCallProperty::ButtonsVisible);
}

HRESULT CreateVideoCallPresenter(IPresenterDispatcher *dispatcher, IVideoCallPresenter **presenter)
{
    *presenter = nullptr;
    ComPtr<VideoCallPresenter> made = MakePresenter<VideoCallPresenter>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    //
    // After a failure the destructor finds that it was not shut down, which the original only reports
    //
    HRESULT hr = made->Initialize(dispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    *presenter = made.Detach();
    return S_OK;
}

HRESULT GetVideoCallView(IVideoCallPresenter *presenter, IVideoCallView **view)
{
    ComPtr<IVideoCallView> found = static_cast<VideoCallPresenter*>(presenter);
    *view = found.Detach();
    return S_OK;
}

HRESULT ShowVideoCall(IVideoCallPresenter *presenter, IVideoCallAgent *agent, ICallInfoItem *call)
{
    return presenter->Show(agent, call, FALSE);
}

BOOL IsVideoCallVisible(IVideoCallPresenter *presenter)
{
    return static_cast<VideoCallPresenter*>(presenter)->IsVisible();
}

VideoCamera GetVideoCallCamera(IVideoCallPresenter *presenter)
{
    return static_cast<VideoCallPresenter*>(presenter)->GetCamera();
}

HRESULT SetVideoCallActive(IVideoCallPresenter *presenter, BOOL active)
{
    return static_cast<VideoCallPresenter*>(presenter)->SetVisible(active);
}

HRESULT SetVideoCallCamera(IVideoCallPresenter *presenter, VideoCamera camera)
{
    return static_cast<VideoCallPresenter*>(presenter)->SetCamera(camera);
}

HRESULT SetVideoCallOrientation(IVideoCallPresenter *presenter, DWORD orientation)
{
    return static_cast<VideoCallPresenter*>(presenter)->SetOrientation(orientation);
}

HRESULT PauseVideoCall(IVideoCallPresenter *presenter, BOOL pause, BOOL deactivate)
{
    return static_cast<VideoCallPresenter*>(presenter)->SetPaused(pause, deactivate);
}

HRESULT ShutdownVideoCallPresenter(IVideoCallPresenter *presenter)
{
    return static_cast<VideoCallPresenter*>(presenter)->Shutdown();
}
