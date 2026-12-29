/*++

Module Name:

    RecordingControl.h

Abstract:

    The part of PhoneController that records calls. The phone service had it until 29639, and the
    monthly updates of 26100 and 28000 removed it as well. It starts, pauses and ends a recording
    for a call, and does the last two by itself when the call is held or over.

    Only the reduced service gets one, all others still have their own.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "PhoneFrontTypes.h"
#include "CallAudio.h"
#include "CallHistory.h"
#include "CallRecorder.h"
#include <functional>
#include <map>

class RecordingControl : public Object<CallWatcher>
{
public:
    //
    // For those who want to know. Both are called without a lock.
    //
    struct Events
    {
        std::function<void()> StateChanged;
        std::function<void(const GUID& lineId, DWORD request, HRESULT result)> Failed;
    };

private:
    class Listener;

    CRITICAL_SECTION m_lock;
    ComPtr<WorkQueue> m_queue;
    ComPtr<CellularAudioRouting> m_routing;
    ComPtr<Listener> m_listener;
    std::map<GUID, ComPtr<OldCellularLine>, bool (*)(const GUID&, const GUID&)> m_lines;
    std::vector<KnownCall> m_calls;
    struct Request
    {
        DWORD Kind; // a RecordingRequest
        GUID Line;
    };
    std::map<OPERATION, Request> m_requests;
    OPERATION m_lastRequest;
    Events m_events;
    bool m_stopped = false;

    ~RecordingControl();

    HRESULT Prepare(DWORD callId, DWORD request, ComPtr<OldCellularLine>& line, OPERATION *op);
    HRESULT EndRequest(OPERATION op, HRESULT result);
    HRESULT FinishLine(const GUID& lineId);
    void ReviewLater(bool changed);
    void UpdateRecordingState();
    void ChangeRecordingState(const GUID& lineId, DWORD recordedCall, bool exists, bool finish, bool pause);

public:
    RecordingControl();
    HRESULT Start(CellularAudioRouting *routing);
    void Shutdown();
    void SetEvents(const Events& events);

    //
    // What the lines and the calls do
    //
    void AddLine(const GUID& lineId, OldCellularLine *line);
    void RemoveLine(const GUID& lineId);
    bool OnOperationComplete(HRESULT result, OPERATION op); // true: the service does not know it
    void STDMETHODCALLTYPE OnCalls(const std::vector<KnownCall>& calls, bool changed) override;

    //
    // The commands. A call can also be a conference.
    //
    HRESULT StartRecording(DWORD callId);
    HRESULT PauseRecording(DWORD callId);
    HRESULT FinishRecording(DWORD callId);
    HRESULT GetRecordingState(const GUID& lineId, CallRecordingState *state);
    HRESULT GetRecordingApplications(int *supported, int *chosen, PWSTR preferred, UINT size,
                                     RecordingApplicationList *list);
    HRESULT SetRecordingApplication(PCWSTR family);
};
