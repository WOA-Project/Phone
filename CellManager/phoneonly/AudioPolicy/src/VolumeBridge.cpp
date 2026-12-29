/*++

Module Name:

    VolumeBridge.cpp

Abstract:

    Applies group gain to render streams and refreshes the affected sessions.
    The ARM64 method tables are checked by research/tools/volumeabi.py. Policy
    manager creation and service registration belong to the caller.

--*/

#include "VolumeBridge.h"
#include <algorithm>
#include <vector>

namespace PhoneAudio
{
HRESULT CompleteStreamPolicy(HRESULT desktop, const CVolumeManager& manager,
                             IAudioStreamPolicyVolumeClient *client, StreamCategoryPolicyVolumes& volumes)
{
    if (desktop == S_OK && client && !volumes.GroupMute && volumes.GroupGain == 1.0f && client->GetDataFlow() == 0)
    {
        const ULONG category = client->GetCategory();
        manager.ApplyPolicyVolume(client->GetEndpointId(), category, 0, volumes);
    }

    return desktop;
}

namespace
{
template <typename Control>
HRESULT Refresh(IAudioSessionInfo *session)
{
    Control *control = nullptr;
    const HRESULT hr = session->QueryInterface(__uuidof(Control), reinterpret_cast<void **>(&control));
    if (FAILED(hr))
    {
        return hr;
    }

    if (!control)
    {
        return E_UNEXPECTED;
    }

    //
    // CAudioProcess::RecalculateVolume(eRender), after a group gain or mute change.
    //
    control->RecalculateSessionVolume(2, nullptr, MAXDWORD, false, nullptr);
    control->Release();
    return S_OK;
}
}

HRESULT RecalculateRenderSession(IAudioSessionInfo *session)
{
    if (!session)
    {
        return E_POINTER;
    }

    if (session->GetState() == 2 || session->IsCaptureSession())
    {
        return S_FALSE;
    }

    const HRESULT hr = Refresh<ExtendedSessionControl>(session);
    return hr == E_NOINTERFACE ? Refresh<SessionControl>(session) : hr;
}

//
// Record each render stream once. A device notification may follow the first render start,
// so an entry can wait for its endpoint.
//
HRESULT VolumeSessions::OnStreamStateChanged(IAudioSessionInfo *session, int oldState, int newState,
                                             IAudioStreamInfo *stream, ULONGLONG nowMs, bool awaitEndpoint)
{
    if (!session || !stream || oldState == newState)
    {
        return S_FALSE;
    }

    if (newState != 1)
    {
        return oldState == 1 ? OnStreamDestroy(session, stream, nowMs) : S_FALSE;
    }

    if (stream->IsCaptureStream() || session->GetState() == 2 || session->IsCaptureSession())
    {
        return S_FALSE;
    }

    const LONGLONG key = stream->GetUniqueStreamIdentifier();
    for (const auto& playing : m_playing)
    {
        if (playing.Session.Get() == session && playing.Stream == key)
        {
            return S_FALSE;
        }
    }

    const ULONG category = stream->GetCategory();
    const PCWSTR id = session->GetEndpointId();
    auto endpoint = m_manager.FindEndpoint(id);
    if (!endpoint && (!awaitEndpoint || !id || !*id || wcsnlen(id, 56) == 56))
    {
        return S_FALSE;
    }

    try
    {
        m_playing.emplace_back();
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }

    auto& playing = m_playing.back();
    playing.Session = session;
    playing.Stream = key;
    playing.Category = category;
    wcscpy_s(playing.Endpoint, id);
    playing.Waiting = !endpoint;

    if (!endpoint)
    {
        return S_FALSE;
    }

    const HRESULT hr = endpoint->HandleStreamStateChanged(category, 0, true, nowMs);
    if (hr != S_OK)
    {
        m_playing.pop_back();
    }

    return hr;
}

HRESULT VolumeSessions::AttachWaiting(ULONGLONG nowMs)
{
    for (auto it = m_playing.begin(); it != m_playing.end(); )
    {
        if (!it->Waiting)
        {
            ++it;
            continue;
        }

        if (it->Session->GetState() == 2)
        {
            it = m_playing.erase(it);
            continue;
        }

        if (auto endpoint = m_manager.FindEndpoint(it->Endpoint))
        {
            const HRESULT hr = endpoint->HandleStreamStateChanged(it->Category, 0, true, nowMs);
            if (FAILED(hr))
            {
                return hr;
            }

            if (hr == S_FALSE)
            {
                it = m_playing.erase(it);
                continue;
            }

            it->Waiting = false;
        }

        ++it;
    }

    return S_OK;
}

void VolumeSessions::Clear()
{
    m_playing.clear();
    m_manager.ClearStreamActivity();
}

void VolumeSessions::Stop(const Playing& playing, ULONGLONG nowMs)
{
    auto endpoint = m_manager.FindEndpoint(playing.Endpoint);
    if (endpoint && !playing.Waiting)
    {
        endpoint->HandleStreamStateChanged(playing.Category, 0, false, nowMs);
    }
}

HRESULT VolumeSessions::OnStreamDestroy(IAudioSessionInfo *session, IAudioStreamInfo *stream, ULONGLONG nowMs)
{
    if (!session || !stream)
    {
        return S_FALSE;
    }

    const LONGLONG key = stream->GetUniqueStreamIdentifier();
    for (auto it = m_playing.begin(); it != m_playing.end(); ++it)
    {
        if (it->Session.Get() == session && it->Stream == key)
        {
            Stop(*it, nowMs);
            m_playing.erase(it);
            return S_OK;
        }
    }

    return S_FALSE;
}

void VolumeSessions::OnSessionDisconnected(IAudioSessionInfo *session, ULONGLONG nowMs)
{

    m_playing.remove_if([&](const Playing& playing)
    {
        if (playing.Session.Get() != session)
        {
            return false;
        }

        Stop(playing, nowMs);
        return true;
    });
}

HRESULT VolumeSessions::RemoveEndpoint(PCWSTR id)
{
    if (!id)
    {
        return E_INVALIDARG;
    }

    m_playing.remove_if([&](const Playing& playing)
    {
        return wcscmp(playing.Endpoint, id) == 0;
    });

    return m_manager.RemoveEndpoint(id);
}

HRESULT VolumeSessions::Refresh(const VolumeChange& change, ULONGLONG nowMs)
{
    if (!change.RecalculateRender)
    {
        return S_FALSE;
    }

    //
    // One session may own several streams. Take a reference once, then let recalculation re-enter the manager.
    //
    std::vector<Microsoft::WRL::ComPtr<IAudioSessionInfo>> sessions;
    try
    {
        for (const auto& playing : m_playing)
        {
            if (!playing.Waiting &&
                std::none_of(sessions.begin(), sessions.end(), [&](const auto& item)
                {
                    return item.Get() == playing.Session.Get();
                }))
            {
                sessions.push_back(playing.Session);
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }

    HRESULT result = S_OK;
    for (const auto& session : sessions)
    {
        //
        // The session manager may have detached its listeners before reporting the expired state.
        //
        if (session->GetState() == 2)
        {
            OnSessionDisconnected(session.Get(), nowMs);
            continue;
        }

        const HRESULT hr = RecalculateRenderSession(session.Get());
        if (FAILED(hr) && SUCCEEDED(result))
        {
            result = hr;
        }
    }

    return result;
}
}
