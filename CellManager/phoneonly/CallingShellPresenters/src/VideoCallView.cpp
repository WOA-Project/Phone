/*++

Module Name:

    VideoCallView.cpp

Abstract:

    What the page of a video call asks for and sets

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "VideoCallPresenterObject.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD VideoCapability1 = 0x1;
const DWORD VideoCapability2 = 0x2;
const DWORD VideoCapability4 = 0x4;

//
// How the phone is held, numbers of DisplayOrientations
//
const DWORD OrientationPortrait = 2;
const DWORD OrientationPortraitFlipped = 8;

const LONG DefaultVideoWidth = 320;
const LONG DefaultVideoHeight = 240;
}

BOOL VideoCallPresenter::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

BOOL VideoCallPresenter::IsVideoVisible()
{
    ScopedLock lock(m_lock);
    return IsAgentStarted() ? m_agent->IsVisible() : FALSE;
}

BOOL VideoCallPresenter::IsVideoOff(VideoSource source)
{
    ScopedLock lock(m_lock);
    if (!IsAgentStarted())
    {
        return FALSE;
    }
    if (source == VideoSourceLocal)
    {
        return m_isLocalVideoOff;
    }
    return !m_isIncoming && !m_call->IsVideoRequested() ? m_isRemoteVideoOff : FALSE;
}

VideoCamera VideoCallPresenter::GetCamera()
{
    ScopedLock lock(m_lock);
    return IsAgentStarted() ? m_agent->GetCamera() : VideoCamera0;
}

DWORD VideoCallPresenter::GetStreamState(VideoSource source)
{
    ScopedLock lock(m_lock);
    return IsVideoVisible() ? m_agent->GetStreamState(source) : 0;
}

DWORD VideoCallPresenter::GetOrientation()
{
    ScopedLock lock(m_lock);
    return m_orientation;
}

int VideoCallPresenter::GetRotation(VideoSource source)
{
    ScopedLock lock(m_lock);
    if (source != VideoSourceLocal)
    {
        return IsAgentStarted() ? m_agent->GetRotation(VideoSourceRemote) : 0;
    }
    if (m_orientation == OrientationPortrait)
    {
        return 0;
    }
    return m_orientation == OrientationPortraitFlipped ? 180 : 90;
}

HRESULT VideoCallPresenter::GetSize(VideoSource source, SIZE *size)
{
    ScopedLock lock(m_lock);
    if (!IsAgentStarted())
    {
        size->cx = DefaultVideoWidth;
        size->cy = DefaultVideoHeight;
        return S_OK;
    }
    HRESULT hr = m_agent->GetSize(source, size);
    return FAILED(hr) ? hr : S_OK;
}

//
// name is left as it is if there is no video
//
HRESULT VideoCallPresenter::GetSurfaceName(VideoSource source, HSTRING *name)
{
    ScopedLock lock(m_lock);
    if (IsAgentStarted())
    {
        Text text;
        HRESULT hr;
        if (FAILED(hr = m_agent->GetSurfaceName(source, &text)) || FAILED(hr = text.CopyTo(name)))
        {
            return hr;
        }
    }
    return S_OK;
}

BOOL VideoCallPresenter::IsOnHold()
{
    ScopedLock lock(m_lock);
    return m_isOnHold;
}

BOOL VideoCallPresenter::IsMuted()
{
    ScopedLock lock(m_lock);
    return m_isMuted;
}

BOOL VideoCallPresenter::IsIncoming()
{
    ScopedLock lock(m_lock);
    return m_isIncoming;
}

BOOL VideoCallPresenter::IsConnecting()
{
    ScopedLock lock(m_lock);
    return IsVisible() && (m_call->IsVideoRequested() ||
                           (m_call->IsUnblockedVideoCall() && m_call->GetState() == CallStateDialing));
}

BOOL VideoCallPresenter::HasVideoCapability4()
{
    ScopedLock lock(m_lock);
    return IsVisible() && (m_call->GetVideoCapabilities() & VideoCapability4) != 0;
}

BOOL VideoCallPresenter::HasVideoCapability2()
{
    ScopedLock lock(m_lock);
    return IsVisible() && (m_call->GetVideoCapabilities() & VideoCapability2) != 0;
}

BOOL VideoCallPresenter::CanUseLocalVideo()
{
    ScopedLock lock(m_lock);
    if (!IsVisible())
    {
        return FALSE;
    }
    if (m_isIncoming)
    {
        return TRUE;
    }
    return !IsOnHold() && (m_call->CanTurnLocalVideoOff() ||
                           (m_call->GetVideoCapabilities() & VideoCapability1) != 0 || IsConnecting());
}

BOOL VideoCallPresenter::AreButtonsVisible()
{
    ScopedLock lock(m_lock);
    return IsVisible() && (CanUseLocalVideo() || IsMuted() || IsOnHold());
}

BOOL VideoCallPresenter::CanTurnLocalVideoOn()
{
    ScopedLock lock(m_lock);
    return IsVisible() && IsMuted() && AreButtonsVisible() && m_call->CanTurnLocalVideoOn();
}

//
// The picture of the contact, instead of the video while the call is on hold
//
BOOL VideoCallPresenter::IsPictureVisible()
{
    ScopedLock lock(m_lock);
    if (!IsOnHold())
    {
        return FALSE;
    }
    Text path;
    return m_call->GetPicturePath(&path) == S_OK && !path.IsEmpty();
}

HRESULT VideoCallPresenter::GetPictureUri(HSTRING *uri)
{
    ScopedLock lock(m_lock);
    Text path;
    m_call->GetPicturePath(&path);
    if (path.IsEmpty())
    {
        *uri = nullptr;
        return S_OK;
    }

    Text text;
    if (!text.Assign(L"file://") || !text.Append(path.Get(), path.Length()))
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = text.CopyTo(uri);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT VideoCallPresenter::SetVisible(BOOL visible)
{
    ScopedLock lock(m_lock);
    if (!IsVisible())
    {
        return S_OK;
    }
    if (!visible)
    {
        ResetVideoOff();
    }
    if (IsAgentStarted())
    {
        HRESULT hr = m_agent->SetVisible(visible);
        if (FAILED(hr))
        {
            return hr;
        }
        if (visible)
        {
            m_agent->SwitchCamera(m_agent->GetCamera());
        }
    }
    return S_OK;
}

HRESULT VideoCallPresenter::SetCamera(VideoCamera camera)
{
    ScopedLock lock(m_lock);
    if (IsAgentStarted())
    {
        HRESULT hr = m_agent->SwitchCamera(camera);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT VideoCallPresenter::SetOrientation(DWORD orientation)
{
    ScopedLock lock(m_lock);
    m_orientation = orientation;
    if (IsAgentStarted())
    {
        HRESULT hr = m_agent->SetDeviceOrientation(orientation);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    Notify(VideoCallProperty::Orientation);
    Notify(VideoCallProperty::LocalRotation);
    Notify(VideoCallProperty::LocalSize);
    return S_OK;
}

HRESULT VideoCallPresenter::ResetVideoOff()
{
    ScopedLock lock(m_lock);
    if (m_isLocalVideoOff)
    {
        m_isLocalVideoOff = FALSE;
        Notify(VideoCallProperty::LocalVideoOff);
    }
    if (m_isRemoteVideoOff)
    {
        m_isRemoteVideoOff = FALSE;
        Notify(VideoCallProperty::RemoteVideoOff);
    }
    return S_OK;
}

HRESULT VideoCallPresenter::SetPaused(BOOL pause, BOOL alsoVisibility)
{
    ScopedLock lock(m_lock);
    PauseCall(pause);
    if (alsoVisibility)
    {
        HRESULT hr = SetVisible(!pause);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}
