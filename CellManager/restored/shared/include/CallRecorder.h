/*++

Module Name:

    CallRecorder.h

Abstract:

    Recording of cellular calls into files. The names are those of the originals in 23595.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "CallAudio.h"
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <windows.media.capture.h>
#include <windows.storage.h>

enum CallRecordingState
{
    CallRecordingNone = 0, // the audio device has not been looked for yet
    CallRecordingNotAvailable = CallRecordingUnavailable,
    CallRecordingReady = 2,
    CallRecordingStarting = 3,
    CallRecordingActive = 4,
    CallRecordingPausing = 5,
    CallRecordingPaused = 6,
    CallRecordingResuming = 7,
    CallRecordingFinishing = 8
};

struct RecordingStateChangeListener : IUnknown
{
    virtual void STDMETHODCALLTYPE OnRecordingStateChanged() = 0; // 3
};

struct RecordedCallParticipants
{
    ULONG Count;
    const PCWSTR *Numbers;
    const PCWSTR *Names;
};

struct RecordingApplication
{
    PWSTR PackageFamilyName;
    PWSTR DisplayName;
};

//
// Everything in it is from LocalAlloc.
//
struct RecordingApplicationList
{
    UINT Count;
    RecordingApplication *Applications;
};

void PhoneFreeRecordingApplicationList(RecordingApplicationList *list);

//
// What the recorder needs from Windows. The original had the same calls behind pointers.
//
struct RecorderSystem
{
    virtual ~RecorderSystem() = default;

    //
    // The audio device that has both sides of the calls of a modem. The path may be null.
    //
    virtual HRESULT FindBidiEndpoint(ULONG executor, bool *found, std::wstring *path) = 0;
    virtual HRESULT ActivateInstance(PCWSTR name, REFIID iid, void **object) = 0;
    virtual HRESULT GetActivationFactory(PCWSTR name, REFIID iid, void **factory) = 0;
    virtual HRESULT GetRecordingFolder(std::wstring& path, ABI::Windows::Storage::IStorageFolder **folder) = 0;
};

// RecorderSystem.cpp
HRESULT GetCaptureInterfacePath(PCWSTR endpointId, std::wstring& path);
std::unique_ptr<RecorderSystem> CreateRecorderSystem();

class CallRecorder : public Object<IUnknown>
{
public:
    using DisableAudio = std::function<void(ULONG executor, ULONG type)>;

private:
    enum StartRecordingAction
    {
        StartRecordingInitialize,
        StartRecordingCreateAudioFile,
        StartRecordingPrepare,
        StartRecordingStart,
        StartRecordingResume
    };

    enum FinishRecordingAction
    {
        FinishRecordingStop,
        FinishRecordingFinish,
        FinishRecordingSaveMetadata
    };

    struct CallRecordingMetadata
    {
        int Direction = 0;
        FILETIME StartTime = {};
        std::vector<std::wstring> Numbers;
        std::vector<std::wstring> Names;
    };

    struct RecordingObjects
    {
        ComPtr<ABI::Windows::Media::Capture::IMediaCapture> Capture;
        ComPtr<ABI::Windows::Storage::IStorageFolder> Folder;
        ComPtr<ABI::Windows::Storage::IStorageFile> File;
        ComPtr<ABI::Windows::Media::Capture::ILowLagMediaRecording> Recording;
    };

    struct RecordingData
    {
        CallRecordingState State = CallRecordingNone;
        RecordingObjects Objects;
        CallRecordingMetadata Metadata;
        std::wstring FolderPath;
        std::wstring FileName;
        ULONG DeferredDisableType = CellularAudioNone;
    };

    struct CallRecordingApplication
    {
        std::wstring PackageFamilyName;
        std::wstring DisplayName;
    };

    CRITICAL_SECTION m_lock;
    ComPtr<WorkQueue> m_queue;
    std::unique_ptr<RecorderSystem> m_system;
    DisableAudio m_disableAudio;
    ComPtr<RecordingStateChangeListener> m_listener;
    std::map<ULONG, RecordingData> m_recordings; // by executor
    std::vector<CallRecordingApplication> m_applications;
    bool m_shutDown = false;

    ~CallRecorder();
    HRESULT CheckShutdown() const;
    RecordingData *Find(ULONG executor);

    template <class Function>
    HRESULT Queue(Function function);

    HRESULT UpdateRecordingState(ULONG executor, CallRecordingState next);
    HRESULT SaveCallMetadataForRecording(RecordingData *recording, int direction, const FILETIME *started,
                                         const RecordedCallParticipants *participants);
    HRESULT ContinueStart(ULONG executor, StartRecordingAction action,
                          const std::function<void(RecordingObjects&)>& keep);
    HRESULT ContinueFinish(ULONG executor, FinishRecordingAction action);

    void DoStartRecording(ULONG executor, StartRecordingAction action);
    HRESULT DoStartRecordingWithHresult(ULONG executor, StartRecordingAction action);
    HRESULT DoStartRecordingInitialize(ULONG executor);
    HRESULT DoStartRecordingCreateAudioFile(ULONG executor, const RecordingData& recording);
    HRESULT DoStartRecordingPrepare(ULONG executor, const RecordingObjects& objects);
    HRESULT DoStartRecordingStart(ULONG executor, const RecordingObjects& objects);
    HRESULT DoStartRecordingResume(ULONG executor, const RecordingObjects& objects);
    HRESULT DoPauseRecording(ULONG executor);
    void DoFinishRecording(ULONG executor, FinishRecordingAction action);
    HRESULT DoFinishRecordingWithHresult(ULONG executor, FinishRecordingAction action);
    HRESULT DoFinishRecordingSaveMetadata(ULONG executor, const std::wstring& path);

public:
    CallRecorder(WorkQueue *queue, std::unique_ptr<RecorderSystem> system, DisableAudio disableAudio);
    void ShutDown();

    void AddExecutor(ULONG executor);
    void RemoveExecutor(ULONG executor);
    void InitializeForExecutor(ULONG executor); // on the queue
    bool IsSupported(ULONG executor);

    //
    // The sound of a call stays on until its recording has been written.
    //
    bool DeferDisable(ULONG executor, ULONG type);
    void CancelDeferredDisable(ULONG executor);
    bool HasDeferredDisable();

    HRESULT StartRecording(ULONG executor, int direction, const FILETIME *started,
                           const RecordedCallParticipants *participants);
    HRESULT PauseRecording(ULONG executor);
    HRESULT FinishRecording(ULONG executor);
    HRESULT GetRecordingState(ULONG executor, int *state);
    HRESULT RegisterForRecordingStateChanges(RecordingStateChangeListener *listener);
    HRESULT UnregisterForRecordingStateChanges();
    HRESULT OnRecordingApplicationChange(const RecordingApplicationList *list);
    HRESULT GetRecordingApplications(int *supported, int *chosen, PWSTR preferred, UINT size,
                                     RecordingApplicationList *list);
    HRESULT SetRecordingApplication(PCWSTR family);
};

//
// "<caller> <number>.m4a", with the number after the highest one in the folder
//
HRESULT GetRecordingFileName(PCWSTR name, PCWSTR number, bool conference, PCWSTR folder, std::wstring& fileName);
