/*++

Module Name:

    VideoCallAgent.cpp

Abstract:

    Creates the video call object of the system for a call, keeps what it says about the pictures and
    passes on what the presenters want from it.

Environment:

    User mode, ARM64

--*/

#include "VideoCallAgentClass.h"
#include <strsafe.h>
#include <roapi.h>
#include <securityappcontainer.h>
#include <wrl/event.h>
#include <wrl/ftm.h>
#include <wrl/wrappers/corewrappers.h>

using namespace ABI::Windows::Foundation;
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::FtmBase;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::WinRtClassicComMix;
using Microsoft::WRL::Wrappers::HString;
using Microsoft::WRL::Wrappers::HStringReference;

namespace
{
//
// Passes an event to a method of the agent. It keeps the agent alive until the event is removed.
//
template <typename Handler, typename Sender, typename Args, HRESULT (VideoCallAgent::*Method)(Sender*, Args*)>
class VideoEventHandler : public RuntimeClass<RuntimeClassFlags<WinRtClassicComMix>, IInspectable, Handler, FtmBase>
{
    InspectableClass(nullptr, BaseTrust);

public:
    explicit VideoEventHandler(VideoCallAgent *agent) : m_agent(agent)
    {
    }

    IFACEMETHODIMP Invoke(Sender *sender, Args *args) override
    {
        return (m_agent.Get()->*Method)(sender, args);
    }

private:
    ComPtr<VideoCallAgent> m_agent;
};

typedef VideoEventHandler<IVideoStreamStateHandler, IVideoStream, IVideoStreamStateArgs,
                          &VideoCallAgent::OnStateChanged> StateHandler;
typedef VideoEventHandler<IVideoStreamSizeHandler, IVideoStream, IVideoStreamSizeArgs,
                          &VideoCallAgent::OnSizeChanged> SizeHandler;
typedef VideoEventHandler<IRemoteVideoRotationHandler, IInspectable, IRemoteVideoRotationArgs,
                          &VideoCallAgent::OnRotationChanged> RotationHandler;
typedef VideoEventHandler<IRemoteVideoQualityHandler, IInspectable, IRemoteVideoQualityArgs,
                          &VideoCallAgent::OnQualityChanged> QualityHandler;

HRESULT CloseCall(IVideoCall *call)
{
    ComPtr<IClosable> closable;
    HRESULT hr = call->QueryInterface(IID_PPV_ARGS(&closable));
    return FAILED(hr) ? hr : closable->Close();
}
}

HRESULT CreateVideoCallAgent(DWORD call, IVideoCallAgent **agent)
{
    *agent = nullptr;
    ComPtr<VideoCallAgent> made = Make<VideoCallAgent>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(call);
    if (FAILED(hr))
    {
        return hr;
    }
    *agent = made.Detach();
    return S_OK;
}

VideoCallAgent::VideoCallAgent()
{
}

HRESULT VideoCallAgent::Initialize(DWORD call)
{
    m_callId = call;
    if (call != 0)
    {
        HRESULT hr = StartCall(call);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP VideoCallAgent::StartCall(DWORD call)
{
    ScopedLock lock(m_lock);

    HRESULT hr = CreateCall(call);
    if (FAILED(hr))
    {
        return hr;
    }

    hr = ListenToStreams();
    if (FAILED(hr))
    {
        StopListening();
        CloseCall(m_call.Get());
        m_call = nullptr;
        return hr;
    }

    m_started = TRUE;
    m_streams[VideoSourceLocal].Size = { 320, 240 };
    m_streams[VideoSourceLocal].Rotation = 90;
    m_streams[VideoSourceLocal].Quality = 3;
    m_streams[VideoSourceRemote].Size = { 320, 240 };
    m_streams[VideoSourceRemote].Quality = 0;
    m_callId = call;
    return S_OK;
}

//
// The original reports an error if there is a call already, and goes on. The system and the window
// with the pictures share them under the two names
//
HRESULT VideoCallAgent::CreateCall(DWORD call)
{
    Text localName;
    HRESULT hr = GetSurfaceName(VideoSourceLocal, &localName);
    if (FAILED(hr))
    {
        return hr;
    }
    HString localSurface;
    hr = localSurface.Set(localName.Get());
    if (FAILED(hr))
    {
        return hr;
    }

    Text remoteName;
    hr = GetSurfaceName(VideoSourceRemote, &remoteName);
    if (FAILED(hr))
    {
        return hr;
    }
    HString remoteSurface;
    hr = remoteSurface.Set(remoteName.Get());
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IInspectable> instance;
    hr = RoActivateInstance(HStringReference(VideoCallParametersClassName).Get(), &instance);
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<IVideoCallParameters> parameters;
    hr = instance.As(&parameters);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = parameters->put_CallId(call);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = parameters->put_Value8(2);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = parameters->put_Value10(0);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = parameters->put_LocalSurfaceName(localSurface.Get());
    if (FAILED(hr))
    {
        return hr;
    }
    hr = parameters->put_RemoteSurfaceName(remoteSurface.Get());
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IVideoCallFactory> factory;
    hr = RoGetActivationFactory(HStringReference(VideoCallClassName).Get(), IID_PPV_ARGS(&factory));
    if (FAILED(hr))
    {
        return hr;
    }
    return factory->CreateVideoCall(parameters.Get(), m_call.ReleaseAndGetAddressOf());
}

HRESULT VideoCallAgent::ListenToStreams()
{
    HRESULT hr = m_call->get_LocalStream(m_local.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_local->QueryInterface(IID_PPV_ARGS(m_localStream.ReleaseAndGetAddressOf()));
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_call->get_RemoteStream(m_remote.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_remote->QueryInterface(IID_PPV_ARGS(m_remoteStream.ReleaseAndGetAddressOf()));
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<StateHandler> stateHandler = Make<StateHandler>(this);
    if (stateHandler == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = m_localStream->add_StateChanged(stateHandler.Get(), &m_localState.Token);
    if (FAILED(hr))
    {
        return hr;
    }
    m_localState.Active = TRUE;
    hr = m_remoteStream->add_StateChanged(stateHandler.Get(), &m_remoteState.Token);
    if (FAILED(hr))
    {
        return hr;
    }
    m_remoteState.Active = TRUE;

    ComPtr<SizeHandler> sizeHandler = Make<SizeHandler>(this);
    if (sizeHandler == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = m_localStream->add_SizeChanged(sizeHandler.Get(), &m_localSize.Token);
    if (FAILED(hr))
    {
        return hr;
    }
    m_localSize.Active = TRUE;
    hr = m_remoteStream->add_SizeChanged(sizeHandler.Get(), &m_remoteSize.Token);
    if (FAILED(hr))
    {
        return hr;
    }
    m_remoteSize.Active = TRUE;

    ComPtr<RotationHandler> rotationHandler = Make<RotationHandler>(this);
    if (rotationHandler == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = m_remote->add_RotationChanged(rotationHandler.Get(), &m_rotation.Token);
    if (FAILED(hr))
    {
        return hr;
    }
    m_rotation.Active = TRUE;

    ComPtr<QualityHandler> qualityHandler = Make<QualityHandler>(this);
    if (qualityHandler == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = m_remote->add_QualityChanged(qualityHandler.Get(), &m_quality.Token);
    if (FAILED(hr))
    {
        return hr;
    }
    m_quality.Active = TRUE;
    return S_OK;
}

void VideoCallAgent::StopListening()
{
    if (m_localState.Active && m_localStream != nullptr)
    {
        m_localStream->remove_StateChanged(m_localState.Token);
        m_localState.Active = FALSE;
    }
    if (m_remoteState.Active && m_remoteStream != nullptr)
    {
        m_remoteStream->remove_StateChanged(m_remoteState.Token);
        m_remoteState.Active = FALSE;
    }
    if (m_localSize.Active && m_localStream != nullptr)
    {
        m_localStream->remove_SizeChanged(m_localSize.Token);
        m_localSize.Active = FALSE;
    }
    if (m_remoteSize.Active && m_remoteStream != nullptr)
    {
        m_remoteStream->remove_SizeChanged(m_remoteSize.Token);
        m_remoteSize.Active = FALSE;
    }
    if (m_rotation.Active && m_remote != nullptr)
    {
        m_remote->remove_RotationChanged(m_rotation.Token);
        m_rotation.Active = FALSE;
    }
    if (m_quality.Active && m_remote != nullptr)
    {
        m_remote->remove_QualityChanged(m_quality.Token);
        m_quality.Active = FALSE;
    }
}

IFACEMETHODIMP VideoCallAgent::StopCall()
{
    StopListening();

    ComPtr<IVideoCall> call;
    {
        ScopedLock lock(m_lock);
        if (m_started)
        {
            m_started = FALSE;
            call = m_call;
            m_call = nullptr;
        }
    }
    if (call != nullptr)
    {
        CloseCall(call.Get());
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) VideoCallAgent::IsStarted()
{
    ScopedLock lock(m_lock);
    return m_started;
}

IFACEMETHODIMP VideoCallAgent::AddListener(IVideoCallAgentListener *listener)
{
    ScopedLock lock(m_lock);
    try
    {
        m_listeners.emplace_back(listener);
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

IFACEMETHODIMP VideoCallAgent::RemoveListener(IVideoCallAgentListener *listener)
{
    ScopedLock lock(m_lock);
    for (auto entry = m_listeners.begin(); entry != m_listeners.end(); ++entry)
    {
        if (entry->Get() == listener)
        {
            m_listeners.erase(entry);
            return S_OK;
        }
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

//
// The original walks the list itself and not a copy, so a listener must not leave it from here
//
HRESULT VideoCallAgent::Notify(VideoCallChange change)
{
    ScopedLock lock(m_lock);
    for (const ComPtr<IVideoCallAgentListener> &listener : m_listeners)
    {
        listener->OnVideoCallChanged(change);
    }
    return S_OK;
}

IFACEMETHODIMP_(DWORD) VideoCallAgent::GetCallId()
{
    return m_callId;
}

//
// If the call fails at once the request stays noted, and the same request again does nothing
//
IFACEMETHODIMP VideoCallAgent::SetVisible(BOOL visible)
{
    if (!m_started)
    {
        return S_OK;
    }

    ComPtr<IAsyncAction> action;
    {
        ScopedLock lock(m_lock);
        if (m_visibleRequested == visible)
        {
            return S_OK;
        }
        m_visibleRequested = visible;
        HRESULT hr = m_call->SetVisibleAsync(visible != FALSE, &action);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    ComPtr<VideoCallAgent> agent(this);
    auto done = Callback<IAsyncActionCompletedHandler>(
        [agent, visible](IAsyncAction *finished, AsyncStatus status) -> HRESULT
        {
            return agent->OnVisibleDone(visible, finished, status);
        });
    if (done == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    action->put_Completed(done.Get());
    return S_OK;
}

HRESULT VideoCallAgent::OnVisibleDone(BOOL visible, IAsyncAction *action, AsyncStatus status)
{
    ScopedLock lock(m_lock);
    if (status == AsyncStatus::Canceled || FAILED(action->GetResults()))
    {
        m_visibleRequested = !visible;
        return S_OK;
    }
    m_visible = visible;
    m_visibleRequested = m_visible;
    return Notify(VideoCallChangedVisibility);
}

IFACEMETHODIMP_(BOOL) VideoCallAgent::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_visible;
}

IFACEMETHODIMP VideoCallAgent::SetStreamState(VideoSource source, DWORD state)
{
    ScopedLock lock(m_lock);
    m_streams[source].State = state;
    return Notify(source == VideoSourceLocal ? VideoCallChangedLocalState : VideoCallChangedRemoteState);
}

IFACEMETHODIMP_(DWORD) VideoCallAgent::GetStreamState(VideoSource source)
{
    ScopedLock lock(m_lock);
    return m_streams[source].State;
}

IFACEMETHODIMP VideoCallAgent::SetSize(VideoSource source, SIZE size)
{
    ScopedLock lock(m_lock);
    m_streams[source].Size = size;
    return Notify(source == VideoSourceLocal ? VideoCallChangedLocalSize : VideoCallChangedRemoteSize);
}

IFACEMETHODIMP VideoCallAgent::GetSize(VideoSource source, SIZE *size)
{
    ScopedLock lock(m_lock);
    *size = m_streams[source].Size;
    return S_OK;
}

IFACEMETHODIMP VideoCallAgent::SetRemoteQuality(DWORD quality)
{
    ScopedLock lock(m_lock);
    m_streams[VideoSourceRemote].Quality = quality;
    return Notify(VideoCallChangedRemoteQuality);
}

IFACEMETHODIMP_(DWORD) VideoCallAgent::GetQuality(VideoSource source)
{
    ScopedLock lock(m_lock);
    return m_streams[source].Quality;
}

IFACEMETHODIMP VideoCallAgent::SetDeviceOrientation(DWORD orientation)
{
    ScopedLock lock(m_lock);

    int rotation;
    switch (orientation)
    {
    case 1:
        rotation = 2;
        break;
    case 2:
        rotation = 1;
        break;
    case 8:
        rotation = 4;
        break;
    default:
        return S_OK;
    }
    HRESULT hr = m_local->put_DeviceOrientation(rotation);
    return FAILED(hr) ? hr : S_OK;
}

//
// Anything but a multiple of 90 counts as 0
//
IFACEMETHODIMP VideoCallAgent::SetRemoteRotation(int degrees)
{
    ScopedLock lock(m_lock);
    m_streams[VideoSourceRemote].Rotation = degrees % 90 == 0 ? degrees % 360 : 0;
    return Notify(VideoCallChangedRemoteRotation);
}

IFACEMETHODIMP_(int) VideoCallAgent::GetRotation(VideoSource source)
{
    ScopedLock lock(m_lock);
    return m_streams[source].Rotation;
}

//
// Unlike SetVisible the original does not look whether there is a video call, and calls it a
// success if the system refuses.
//
IFACEMETHODIMP VideoCallAgent::SwitchCamera(VideoCamera camera)
{
    ComPtr<IAsyncAction> action;
    HRESULT hr;
    {
        ScopedLock lock(m_lock);
        hr = m_call->SwitchCameraAsync(camera == VideoCamera1 ? 1 : 0, &action);
    }
    if (FAILED(hr))
    {
        return S_OK;
    }

    ComPtr<VideoCallAgent> agent(this);
    auto done = Callback<IAsyncActionCompletedHandler>(
        [agent, camera](IAsyncAction *finished, AsyncStatus status) -> HRESULT
        {
            return agent->OnCameraDone(camera, finished, status);
        });
    if (done == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    action->put_Completed(done.Get());
    return S_OK;
}

HRESULT VideoCallAgent::OnCameraDone(VideoCamera camera, IAsyncAction *action, AsyncStatus status)
{
    ScopedLock lock(m_lock);
    if (status == AsyncStatus::Canceled || FAILED(action->GetResults()))
    {
        return S_OK;
    }
    m_camera = camera;
    return Notify(VideoCallChangedCamera);
}

IFACEMETHODIMP_(VideoCamera) VideoCallAgent::GetCamera()
{
    return m_camera;
}

IFACEMETHODIMP VideoCallAgent::GetSurfaceName(VideoSource source, Text *name)
{
    Text &surfaceName = m_surfaceNames[source == VideoSourceLocal ? 0 : 1];
    if (surfaceName.IsEmpty())
    {
        GUID id = GUID_NULL;
        HRESULT hr = CoCreateGuid(&id);
        if (FAILED(hr))
        {
            return hr;
        }
        WCHAR idText[39] = {};
        if (StringFromGUID2(id, idText, ARRAYSIZE(idText)) == 0)
        {
            return E_OUTOFMEMORY;
        }

        //
        // The names lie in the folder for objects of the app container
        //
        WCHAR folder[MAX_PATH + 1] = {};
        ULONG length = 0;
        if (!GetAppContainerNamedObjectPath(nullptr, nullptr, ARRAYSIZE(folder), folder, &length))
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        WCHAR path[MAX_PATH + 1] = {};
        hr = StringCchPrintfW(path, ARRAYSIZE(path), L"\\Sessions\\0\\%s\\%s", folder, idText);
        if (FAILED(hr))
        {
            return hr;
        }
        if (!surfaceName.Assign(path))
        {
            return E_OUTOFMEMORY;
        }
    }
    return name->Assign(surfaceName) ? S_OK : E_OUTOFMEMORY;
}

IFACEMETHODIMP_(BOOL) VideoCallAgent::GetSpeakerMark()
{
    return m_speakerMark;
}

IFACEMETHODIMP VideoCallAgent::SetSpeakerMark(BOOL marked)
{
    m_speakerMark = marked;
    return S_OK;
}

HRESULT VideoCallAgent::OnStateChanged(IVideoStream *sender, IVideoStreamStateArgs *args)
{
    VideoStreamDirection direction = VideoStreamLocal;
    HRESULT hr = sender->get_Direction(&direction);
    if (FAILED(hr))
    {
        return hr;
    }
    int state = 4;
    hr = args->get_State(&state);
    if (FAILED(hr))
    {
        return hr;
    }
    return SetStreamState(direction == VideoStreamLocal ? VideoSourceLocal : VideoSourceRemote,
                          state >= 0 && state <= 4 ? state : 0);
}

HRESULT VideoCallAgent::OnSizeChanged(IVideoStream *sender, IVideoStreamSizeArgs *args)
{
    VideoStreamDirection direction = VideoStreamLocal;
    HRESULT hr = sender->get_Direction(&direction);
    if (FAILED(hr))
    {
        return hr;
    }
    VideoStreamSize size;
    hr = args->get_Size(&size);
    if (FAILED(hr))
    {
        return hr;
    }
    SIZE pixels = { static_cast<LONG>(size.Width), static_cast<LONG>(size.Height) };
    return SetSize(direction == VideoStreamLocal ? VideoSourceLocal : VideoSourceRemote, pixels);
}

HRESULT VideoCallAgent::OnRotationChanged(IInspectable *, IRemoteVideoRotationArgs *args)
{
    int degrees;
    HRESULT hr = args->get_Degrees(&degrees);
    return FAILED(hr) ? hr : SetRemoteRotation(degrees);
}

HRESULT VideoCallAgent::OnQualityChanged(IInspectable *, IRemoteVideoQualityArgs *args)
{
    int quality;
    HRESULT hr = args->get_Quality(&quality);
    if (FAILED(hr))
    {
        return hr;
    }
    return SetRemoteQuality(quality >= 0 && quality <= 2 ? quality + 1 : 0);
}
