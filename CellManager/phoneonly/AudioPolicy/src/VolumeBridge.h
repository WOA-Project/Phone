/*++

Module Name:

    VolumeBridge.h

Abstract:

    Audio service interfaces used by volume groups. The declarations cover the
    required slots only. The caller must supply the service interfaces
    themselves. IAudioSessionControl and IUnknown have different method tables.

--*/

#pragma once

#include "VolumeManager.h"
#include <unknwn.h>
#include <wrl/client.h>

namespace PhoneAudio
{
struct IAudioStreamPolicyVolumeClient : IUnknown
{
    virtual void Reserved3() = 0;
    virtual void Reserved4() = 0;
    virtual PCWSTR STDMETHODCALLTYPE GetEndpointId() = 0; // 5
    virtual void Reserved6() = 0;
    virtual ULONG STDMETHODCALLTYPE GetCategory() = 0;    // 7
    virtual void Reserved8() = 0;
    virtual int STDMETHODCALLTYPE GetDataFlow() = 0;      // 9
};

struct IAudioSessionInfo : IUnknown
{
    virtual void Reserved3() = 0;
    virtual int STDMETHODCALLTYPE GetState() = 0;         // 4
    virtual void Reserved5() = 0;
    virtual void Reserved6() = 0;
    virtual BOOL STDMETHODCALLTYPE IsCaptureSession() = 0; // 7
    virtual void Reserved8() = 0;
    virtual PCWSTR STDMETHODCALLTYPE GetEndpointId() = 0; // 9
};

struct IAudioStreamInfo : IUnknown
{
    virtual void Reserved3() = 0;
    virtual void Reserved4() = 0;
    virtual void Reserved5() = 0;
    virtual ULONG STDMETHODCALLTYPE GetCategory() = 0;     // 6, unlike IAudioStreamPolicyVolumeClient
    virtual void Reserved7() = 0;
    virtual bool STDMETHODCALLTYPE IsCaptureStream() = 0; // 8
    virtual void Reserved9() = 0;
    virtual LONGLONG STDMETHODCALLTYPE GetUniqueStreamIdentifier() = 0; // 10
};

struct __declspec(uuid("d8f0a3ea-c16c-4c58-97bc-5ec84ae597f4")) SessionControl : IUnknown
{
    virtual void STDMETHODCALLTYPE RecalculateSessionVolume(int type, const GUID *context, DWORD channel,
                                                            bool flag, LONGLONG *time) = 0; // 3
};

struct __declspec(uuid("fe394136-900b-469c-bdfc-4321bcd92f34")) ExtendedSessionControl : IAudioSessionInfo
{
    virtual void Reserved10() = 0;
    virtual void Reserved11() = 0;
    virtual void Reserved12() = 0;
    virtual void Reserved13() = 0;
    virtual void Reserved14() = 0;
    virtual void Reserved15() = 0;
    virtual void Reserved16() = 0;
    virtual void Reserved17() = 0;
    virtual void Reserved18() = 0;
    virtual void STDMETHODCALLTYPE RecalculateSessionVolume(int type, const GUID *context, DWORD channel,
                                                            bool flag, LONGLONG *time) = 0; // 19
};

//
// Finish a successful desktop policy query. Never change its return value.
//
HRESULT CompleteStreamPolicy(HRESULT desktop, const CVolumeManager& manager,
                             IAudioStreamPolicyVolumeClient *client, StreamCategoryPolicyVolumes& volumes);

//
// Call on a referenced snapshot, outside the policy lock. Recalculation
// can synchronously request policy again.
//
HRESULT RecalculateRenderSession(IAudioSessionInfo *session);

//
// One owner of stream activity per manager. Keep the callback arguments
// referenced until the queued work runs. Drain the queue before destroying
// the owner.
//
class VolumeSessions
{
public:
    explicit VolumeSessions(CVolumeManager& manager) :
        m_manager(manager)
    {
    }

    ~VolumeSessions()
    {
        m_manager.ClearStreamActivity();
    }

    VolumeSessions(const VolumeSessions&) = delete;
    VolumeSessions& operator=(const VolumeSessions&) = delete;

    HRESULT OnStreamStateChanged(IAudioSessionInfo *session, int oldState, int newState, IAudioStreamInfo *stream,
                                 ULONGLONG nowMs, bool awaitEndpoint = false);
    HRESULT AttachWaiting(ULONGLONG nowMs);
    void Clear();
    HRESULT OnStreamDestroy(IAudioSessionInfo *session, IAudioStreamInfo *stream, ULONGLONG nowMs);
    void OnSessionDisconnected(IAudioSessionInfo *session, ULONGLONG nowMs);
    HRESULT RemoveEndpoint(PCWSTR id);
    HRESULT Refresh(const VolumeChange& change, ULONGLONG nowMs);

private:
    struct Playing
    {
        Microsoft::WRL::ComPtr<IAudioSessionInfo> Session;
        LONGLONG Stream;
        ULONG Category;
        WCHAR Endpoint[56];
        bool Waiting;
    };

    void Stop(const Playing& playing, ULONGLONG nowMs);

    CVolumeManager& m_manager;
    std::list<Playing> m_playing;
};
}
