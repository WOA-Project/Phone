/*++

Module Name:

    CallProgressPresenterOrientation.cpp

Abstract:

    The window of a call in progress: which way the phone is held. The sensor is started and stopped on a
    queue of its own, because that takes time.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "CallProgressPresenterObject.h"

using namespace Microsoft::WRL;

namespace
{
//
// The other one, upside down, is ignored
//
const DWORD OrientationUpright = 1;
const DWORD OrientationSide1 = 2;
const DWORD OrientationSide2 = 8;
}

void OneThreadAtATime::Enter()
{
    LONG thread = static_cast<LONG>(GetCurrentThreadId());
    LONG owner = InterlockedExchange(&m_thread, thread);
    if (owner != 0 && owner != thread)
    {
        ULONG_PTR arguments[] = { static_cast<DWORD>(owner) };
        RaiseException(static_cast<DWORD>(HRESULT_FROM_WIN32(ERROR_INVALID_STATE)), EXCEPTION_NONCONTINUABLE,
                       ARRAYSIZE(arguments), arguments);
    }
    m_count++;
}

//
// If another thread came in, this one stops, so that a dump shows both
//
void OneThreadAtATime::Leave()
{
    if (--m_count == 0)
    {
        LONG thread = static_cast<LONG>(GetCurrentThreadId());
        if (InterlockedExchange(&m_thread, 0) != thread)
        {
            FailFastUnless(SuspendThread(GetCurrentThread()) != MAXDWORD);
        }
    }
}

HRESULT CallProgressPresenter::StartOrientation()
{
    OneThreadAtATime::Scope scope(m_orientationGuard);
    if (m_orientation == nullptr)
    {
        HRESULT hr = DeviceOrientationInit(OnOrientation, this, &m_orientation);
        if (FAILED(hr))
        {
            return hr;
        }
        AddRef();
    }
    if (!m_isOrientationStarted)
    {
        HRESULT hr = DeviceOrientationStart(m_orientation);
        if (FAILED(hr))
        {
            return hr;
        }
        m_isOrientationStarted = TRUE;
    }
    return S_OK;
}

HRESULT CallProgressPresenter::StopOrientation()
{
    OneThreadAtATime::Scope scope(m_orientationGuard);
    if (m_orientation != nullptr && m_isOrientationStarted)
    {
        HRESULT hr = DeviceOrientationStop(m_orientation);
        if (FAILED(hr))
        {
            return hr;
        }
        m_isOrientationStarted = FALSE;
    }
    return S_OK;
}

void CallProgressPresenter::EndOrientation()
{
    OneThreadAtATime::Scope scope(m_orientationGuard);
    if (m_orientation != nullptr)
    {
        StopOrientation();
        DeviceOrientationDeinit(m_orientation);
        m_orientation = nullptr;
        Release();
    }
}

void CallProgressPresenter::OnOrientation(void *context, DWORD orientation)
{
    CallProgressPresenter *presenter = static_cast<CallProgressPresenter *>(context);
    if (presenter != nullptr)
    {
        PostCall(presenter->m_dispatcher.Get(), [self = ComPtr<CallProgressPresenter>(presenter), orientation]
        {
            self->HandleOrientation(orientation);
        });
    }
}

HRESULT CallProgressPresenter::HandleOrientation(DWORD orientation)
{
    ScopedLock lock(m_lock);
    if ((orientation != OrientationUpright && orientation != OrientationSide1 &&
         orientation != OrientationSide2) ||
        m_deviceOrientation == orientation)
    {
        return S_OK;
    }

    m_deviceOrientation = orientation;
    SetVideoCallOrientation(m_videoCall.Get(), orientation);
    Notify(CallProgressProperty::VideoLayout);
    HRESULT hr = NotifyOrientation();
    if (FAILED(hr))
    {
        return hr;
    }
    if (IsVideoCall())
    {
        UpdateVideoButtons(IsLandscape() ? VideoButtonAction::Hide : VideoButtonAction::Show);
    }
    return S_OK;
}

BOOL CallProgressPresenter::IsLandscape() const
{
    return m_deviceOrientation == OrientationSide1 || m_deviceOrientation == OrientationSide2;
}
