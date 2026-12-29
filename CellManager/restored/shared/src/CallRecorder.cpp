/*++

Module Name:

    CallRecorder.cpp

Abstract:

    Records calls into .m4a files. Recovered from the recording half of CallAudioRouting of the
    23595 phone service. The services of 25300 to 29648 still have it, the reduced ones do not.

    Each step starts something in Windows.Media.Capture, and its completion puts the next step
    into the queue: open the audio device, make the file, get ready, start.

    A recording program has to be registered and chosen, otherwise clients are told that calls
    cannot be recorded. On desktop nothing ever registered one: the function of
    PhonePlatformAbstraction.dll that should watch for them is empty in 19564 and in 23595.
    A start is not refused for that, the original did not check it there either.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallRecorder.h"
#include "DialCodes.h"
#include <initguid.h>
#include <propkey.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <strsafe.h>
#include <windows.media.devices.h>
#include <windows.media.mediaproperties.h>
#include <wrl/event.h>
#include <wrl/wrappers/corewrappers.h>

using Microsoft::WRL::Callback;
using Microsoft::WRL::Wrappers::HStringReference;
using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::Media::Capture;
using namespace ABI::Windows::Media::MediaProperties;
using namespace ABI::Windows::Storage;

namespace
{
const WCHAR RecordingFeatureDisabled[] = L"RecordingFeatureDisabled";
const WCHAR RecordingOff[] = L"RecordingOff";
const WCHAR PreferredRecordingApplication[] = L"PreferredRecordingApplication";
const WCHAR SoundRecorder[] = L"Microsoft.WindowsSoundRecorder_8wekyb3d8bbwe";

const UINT TextRecordingFile = 50100;
const UINT TextRecordingFileConference = 50101;
const UINT TextRecordingUnknownCaller = 50102;

const size_t MaximumNumberLength = 64; // with the zero
const size_t MaximumNameLength = 80;
const size_t MaximumFileCallerLength = 49;
const UINT RecordingFileNumberLimit = 999;
const WCHAR RecordingExtension[] = L".m4a";

//
// No exception may leave the module.
//
template <class Function>
HRESULT Guard(Function function)
{
    try
    {
        return function();
    }
    catch (const std::exception&)
    {
        return E_OUTOFMEMORY;
    }
}

//
// The handler of an operation. The function gets the operation, or null if it did not complete.
//
template <class Operation, class Function>
auto MakeHandler(Function function)
{
    return [function](Operation *operation, AsyncStatus status) -> HRESULT
    { return function((status == AsyncStatus::Completed) ? operation : nullptr); };
}

bool CanFollow(CallRecordingState state, CallRecordingState next)
{
    switch (state)
    {
    case CallRecordingNone:
        return (next == CallRecordingNotAvailable) || (next == CallRecordingReady);
    case CallRecordingReady:
        return next == CallRecordingStarting;
    case CallRecordingStarting:
        return (next == CallRecordingReady) || (next == CallRecordingActive);
    case CallRecordingActive:
        return (next == CallRecordingPausing) || (next == CallRecordingFinishing);
    case CallRecordingPausing:
    case CallRecordingResuming:
        return (next == CallRecordingActive) || (next == CallRecordingPaused);
    case CallRecordingPaused:
        return (next == CallRecordingResuming) || (next == CallRecordingFinishing);
    case CallRecordingFinishing:
        return next == CallRecordingReady;
    }
    return false;
}

HRESULT WritePhoneSettings(DWORD off, PCWSTR family)
{
    const std::wstring key = std::wstring(L"Software\\Microsoft\\Phone\\") + SettingsKey;
    LSTATUS status = RegSetKeyValueW(HKEY_LOCAL_MACHINE, key.c_str(), RecordingOff, REG_DWORD, &off, sizeof(off));
    if (status == ERROR_SUCCESS)
    {
        status = RegSetKeyValueW(HKEY_LOCAL_MACHINE, key.c_str(), PreferredRecordingApplication, REG_SZ, family,
                                 static_cast<DWORD>((wcslen(family) + 1) * sizeof(WCHAR)));
    }
    return HRESULT_FROM_WIN32(status);
}

PWSTR LocalCopy(const std::wstring& text)
{
    const size_t size = (text.size() + 1) * sizeof(WCHAR);
    const auto copy = static_cast<PWSTR>(LocalAlloc(LMEM_FIXED, size));
    if (copy != nullptr)
    {
        memcpy(copy, text.c_str(), size);
    }
    return copy;
}

HRESULT SetTexts(IPropertyStore *store, const PROPERTYKEY& key, const std::vector<std::wstring>& texts)
{
    std::vector<PWSTR> pointers;
    for (const std::wstring& text : texts)
    {
        pointers.push_back(const_cast<PWSTR>(text.c_str()));
    }
    PROPVARIANT value;
    PropVariantInit(&value);
    value.vt = VT_VECTOR | VT_LPWSTR;
    value.calpwstr.cElems = static_cast<ULONG>(pointers.size());
    value.calpwstr.pElems = pointers.data();
    return store->SetValue(key, value); // copies it
}

HRESULT SetTime(IPropertyStore *store, const PROPERTYKEY& key, const FILETIME& time)
{
    PROPVARIANT value;
    PropVariantInit(&value);
    value.vt = VT_FILETIME;
    value.filetime = time;
    return store->SetValue(key, value);
}

HRESULT FindNextUniqueRecordingFileNumber(PCWSTR folder, UINT text, PCWSTR caller, UINT& number)
{
    const std::wstring files =
        std::wstring(folder) + L"\\" + PhoneText(text, {caller, L"*"}) + RecordingExtension;
    const std::wstring pattern = PhoneText(text, {caller, L"%u"}) + L"%4s";
    number = 0;

    WIN32_FIND_DATAW data;
    const HANDLE find = FindFirstFileExW(files.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0);
    if (find == INVALID_HANDLE_VALUE)
    {
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND)
        {
            return HRESULT_FROM_WIN32(error);
        }
    }
    else
    {
        do
        {
            UINT found = 0;
            WCHAR extension[5];
            if ((swscanf_s(data.cFileName, pattern.c_str(), &found, extension,
                           static_cast<unsigned>(ARRAYSIZE(extension))) == 2) &&
                (wcscmp(extension, RecordingExtension) == 0) && (found > number))
            {
                number = found;
            }
        } while (FindNextFileW(find, &data));

        const DWORD error = GetLastError();
        FindClose(find);
        if (error != ERROR_NO_MORE_FILES)
        {
            return HRESULT_FROM_WIN32(error);
        }
    }

    number++;
    if (number > RecordingFileNumberLimit)
    {
        number = 1;
    }
    return S_OK;
}
}

HRESULT GetRecordingFileName(PCWSTR name, PCWSTR number, bool conference, PCWSTR folder, std::wstring& fileName)
{
    std::wstring from;
    if ((*name != 0) && (wcscmp(name, L"-") != 0))
    {
        from = name;
    }
    else if (*number != 0)
    {
        from = number;
    }
    else
    {
        from = PhoneText(TextRecordingUnknownCaller, {});
    }

    std::wstring caller;
    for (const WCHAR character : from)
    {
        if (caller.size() >= MaximumFileCallerLength)
        {
            break;
        }
        if ((PathGetCharTypeW(character) & GCT_LFNCHAR) && (character != L'%'))
        {
            caller += character;
        }
    }

    const UINT text = conference ? TextRecordingFileConference : TextRecordingFile;
    UINT next;
    const HRESULT hr = FindNextUniqueRecordingFileNumber(folder, text, caller.c_str(), next);
    if (FAILED(hr))
    {
        return hr;
    }
    fileName = PhoneText(text, {caller.c_str(), std::to_wstring(next).c_str()}) + RecordingExtension;
    return (fileName.size() < MAX_PATH) ? S_OK : STRSAFE_E_INSUFFICIENT_BUFFER;
}

void PhoneFreeRecordingApplicationList(RecordingApplicationList *list)
{
    if (list == nullptr)
    {
        return;
    }
    for (UINT i = 0; i < list->Count; i++)
    {
        LocalFree(list->Applications[i].PackageFamilyName);
        LocalFree(list->Applications[i].DisplayName);
    }
    LocalFree(list->Applications);
    *list = {};
}

CallRecorder::CallRecorder(WorkQueue *queue, std::unique_ptr<RecorderSystem> system, DisableAudio disableAudio)
    : m_queue(queue), m_system(std::move(system)), m_disableAudio(std::move(disableAudio))
{
    InitializeCriticalSection(&m_lock);
}

CallRecorder::~CallRecorder()
{
    DeleteCriticalSection(&m_lock);
}

//
// After this no step is queued any more. A recording that runs is dropped.
//
void CallRecorder::ShutDown()
{
    std::map<ULONG, RecordingData> recordings;
    ComPtr<RecordingStateChangeListener> listener;
    Lock lock(m_lock);
    m_shutDown = true;
    recordings.swap(m_recordings);
    listener.Swap(m_listener);
    m_disableAudio = nullptr;
    lock.Leave();
}

HRESULT CallRecorder::CheckShutdown() const
{
    return m_shutDown ? HRESULT_FROM_WIN32(ERROR_SHUTDOWN_IN_PROGRESS) : S_OK;
}

//
// The caller has the lock.
//
CallRecorder::RecordingData *CallRecorder::Find(ULONG executor)
{
    const auto found = m_recordings.find(executor);
    return (found != m_recordings.end()) ? &found->second : nullptr;
}

template <class Function>
HRESULT CallRecorder::Queue(Function function)
{
    const ComPtr<CallRecorder> self(this);
    return m_queue->AddFunction([self, function] {
        Guard(
            [&]
            {
                function();
                return S_OK;
            });
    });
}

void CallRecorder::AddExecutor(ULONG executor)
{
    Lock lock(m_lock);
    if (!m_shutDown)
    {
        Guard(
            [&]
            {
                m_recordings[executor];
                return S_OK;
            });
    }
}

void CallRecorder::RemoveExecutor(ULONG executor)
{
    RecordingObjects objects; // let go outside the lock
    Lock lock(m_lock);
    RecordingData *recording = Find(executor);
    if (recording != nullptr)
    {
        std::swap(objects, recording->Objects);
        m_recordings.erase(executor);
    }
    lock.Leave();
}

bool CallRecorder::IsSupported(ULONG executor)
{
    bool found = false;
    return SUCCEEDED(Guard([&] { return m_system->FindBidiEndpoint(executor, &found, nullptr); })) && found;
}

void CallRecorder::InitializeForExecutor(ULONG executor)
{
    bool found = false;
    Guard([&] { return m_system->FindBidiEndpoint(executor, &found, nullptr); });
    UpdateRecordingState(executor, found ? CallRecordingReady : CallRecordingNotAvailable);
}

HRESULT CallRecorder::UpdateRecordingState(ULONG executor, CallRecordingState next)
{
    ComPtr<RecordingStateChangeListener> listener;
    RecordingObjects objects; // let go outside the lock
    {
        Lock lock(m_lock);
        RecordingData *recording = Find(executor);
        if (recording == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        if (!CanFollow(recording->State, next))
        {
            return E_UNEXPECTED;
        }
        recording->State = next;
        listener = m_listener;

        if (next == CallRecordingReady)
        {
            std::swap(objects, recording->Objects);
            if (recording->DeferredDisableType != CellularAudioNone)
            {
                const HRESULT hr = Queue(
                    [this, executor]
                    {
                        ULONG type = CellularAudioNone;
                        DisableAudio disableAudio;
                        {
                            Lock lock(m_lock);
                            RecordingData *recording = Find(executor);
                            if (recording != nullptr)
                            {
                                type = recording->DeferredDisableType;
                                recording->DeferredDisableType = CellularAudioNone;
                                disableAudio = m_disableAudio;
                            }
                        }
                        if ((type != CellularAudioNone) && disableAudio)
                        {
                            disableAudio(executor, type);
                        }
                    });
                if (FAILED(hr))
                {
                    return hr;
                }
            }
        }
    }
    if (listener != nullptr)
    {
        listener->OnRecordingStateChanged();
    }
    return S_OK;
}

bool CallRecorder::DeferDisable(ULONG executor, ULONG type)
{
    Lock lock(m_lock);
    RecordingData *recording = Find(executor);
    if ((recording == nullptr) ||
        ((recording->State != CallRecordingActive) && (recording->State != CallRecordingPausing) &&
         (recording->State != CallRecordingFinishing)))
    {
        return false;
    }
    recording->DeferredDisableType = type;
    return true;
}

void CallRecorder::CancelDeferredDisable(ULONG executor)
{
    Lock lock(m_lock);
    RecordingData *recording = Find(executor);
    if (recording != nullptr)
    {
        recording->DeferredDisableType = CellularAudioNone;
    }
}

bool CallRecorder::HasDeferredDisable()
{
    Lock lock(m_lock);
    for (const auto& recording : m_recordings)
    {
        if (recording.second.DeferredDisableType != CellularAudioNone)
        {
            return true;
        }
    }
    return false;
}

//
// The caller has the lock.
//
HRESULT CallRecorder::SaveCallMetadataForRecording(RecordingData *recording, int direction, const FILETIME *started,
                                                   const RecordedCallParticipants *participants)
{
    CallRecordingMetadata& metadata = recording->Metadata;
    metadata = {};
    metadata.Direction = direction;
    metadata.StartTime = *started;
    for (ULONG i = 0; i < participants->Count; i++)
    {
        const PCWSTR name = participants->Names[i];
        const PCWSTR number = participants->Numbers[i];
        if ((name == nullptr) || (wcsnlen(name, MaximumNameLength) == MaximumNameLength) || (number == nullptr) ||
            (wcsnlen(number, MaximumNumberLength) == MaximumNumberLength))
        {
            metadata.Names.clear();
            metadata.Numbers.clear();
            return E_INVALIDARG;
        }
        metadata.Names.emplace_back(name);
        metadata.Numbers.emplace_back(number);
    }
    return S_OK;
}

HRESULT CallRecorder::StartRecording(ULONG executor, int direction, const FILETIME *started,
                                     const RecordedCallParticipants *participants)
{
    if ((started == nullptr) || (participants == nullptr) || (participants->Count == 0))
    {
        return E_INVALIDARG;
    }
    return Guard(
        [&]
        {
            StartRecordingAction action = StartRecordingInitialize;
            CallRecordingState next = CallRecordingStarting;
            CallRecordingState old;
            std::wstring path;
            ComPtr<IStorageFolder> folder;
            {
                Lock lock(m_lock);
                HRESULT hr = CheckShutdown();
                if (FAILED(hr))
                {
                    return hr;
                }
                RecordingData *recording = Find(executor);
                if (recording == nullptr)
                {
                    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
                }
                old = recording->State;
                if (old == CallRecordingPaused)
                {
                    action = StartRecordingResume;
                    next = CallRecordingResuming;
                }
                hr = SaveCallMetadataForRecording(recording, direction, started, participants);
                if (SUCCEEDED(hr))
                {
                    hr = m_system->GetRecordingFolder(path, &folder);
                }
                if (FAILED(hr))
                {
                    return hr;
                }
                recording->Objects.Folder.Swap(folder);
                recording->FolderPath = path;
            }

            HRESULT hr = UpdateRecordingState(executor, next);
            if (SUCCEEDED(hr))
            {
                hr = Queue([this, executor, action] { DoStartRecording(executor, action); });
                if (FAILED(hr))
                {
                    UpdateRecordingState(executor, old);
                }
            }
            return hr;
        });
}

//
// What a step has made is kept, and the next step follows.
//
HRESULT CallRecorder::ContinueStart(ULONG executor, StartRecordingAction action,
                                    const std::function<void(RecordingObjects&)>& keep)
{
    Lock lock(m_lock);
    const HRESULT hr = CheckShutdown();
    if (FAILED(hr))
    {
        return hr;
    }
    RecordingData *recording = Find(executor);
    if (recording == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    keep(recording->Objects);
    return Queue([this, executor, action] { DoStartRecording(executor, action); });
}

HRESULT CallRecorder::ContinueFinish(ULONG executor, FinishRecordingAction action)
{
    Lock lock(m_lock);
    const HRESULT hr = CheckShutdown();
    if (FAILED(hr))
    {
        return hr;
    }
    if (Find(executor) == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    return Queue([this, executor, action] { DoFinishRecording(executor, action); });
}

//
// Resuming goes back to paused, everything else to the start.
//
void CallRecorder::DoStartRecording(ULONG executor, StartRecordingAction action)
{
    if (FAILED(Guard([&] { return DoStartRecordingWithHresult(executor, action); })))
    {
        UpdateRecordingState(executor, (action == StartRecordingResume) ? CallRecordingPaused : CallRecordingReady);
    }
}

HRESULT CallRecorder::DoStartRecordingWithHresult(ULONG executor, StartRecordingAction action)
{
    RecordingData recording;
    {
        Lock lock(m_lock);
        const RecordingData *found = Find(executor);
        if (found == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        recording = *found;
    }

    switch (action)
    {
    case StartRecordingInitialize:
        return DoStartRecordingInitialize(executor);
    case StartRecordingCreateAudioFile:
        return DoStartRecordingCreateAudioFile(executor, recording);
    case StartRecordingPrepare:
        return DoStartRecordingPrepare(executor, recording.Objects);
    case StartRecordingStart:
        return DoStartRecordingStart(executor, recording.Objects);
    case StartRecordingResume:
        return DoStartRecordingResume(executor, recording.Objects);
    }
    return E_INVALIDARG;
}

HRESULT CallRecorder::DoStartRecordingInitialize(ULONG executor)
{
    bool found = false;
    std::wstring path;
    ComPtr<IMediaCaptureInitializationSettings> settings;
    ComPtr<IMediaCapture> capture;
    ComPtr<IAsyncAction> action;

    HRESULT hr = m_system->FindBidiEndpoint(executor, &found, &path);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!found || path.empty())
    {
        return E_UNEXPECTED;
    }

    hr = m_system->ActivateInstance(RuntimeClass_Windows_Media_Capture_MediaCaptureInitializationSettings,
                                    IID_PPV_ARGS(&settings));
    if (SUCCEEDED(hr))
    {
        hr = settings->put_StreamingCaptureMode(StreamingCaptureMode_Audio);
    }
    if (SUCCEEDED(hr))
    {
        hr = settings->put_AudioDeviceId(HStringReference(path.c_str(), static_cast<unsigned>(path.size())).Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = m_system->ActivateInstance(RuntimeClass_Windows_Media_Capture_MediaCapture, IID_PPV_ARGS(&capture));
    }
    if (SUCCEEDED(hr))
    {
        hr = capture->InitializeWithSettingsAsync(settings.Get(), &action);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    const ComPtr<CallRecorder> self(this);
    const auto handler = Callback<IAsyncActionCompletedHandler>(MakeHandler<IAsyncAction>(
        [self, executor, capture](IAsyncAction *operation)
        {
            HRESULT hr = (operation != nullptr) ? operation->GetResults() : E_FAIL;
            if (SUCCEEDED(hr))
            {
                hr = Guard([&] { return self->ContinueStart(executor, StartRecordingCreateAudioFile,
                                                           [&](RecordingObjects& objects) { objects.Capture = capture; }); });
            }
            if (FAILED(hr))
            {
                self->UpdateRecordingState(executor, CallRecordingReady);
            }
            return hr;
        }));
    return (handler != nullptr) ? action->put_Completed(handler.Get()) : E_OUTOFMEMORY;
}

HRESULT CallRecorder::DoStartRecordingCreateAudioFile(ULONG executor, const RecordingData& recording)
{
    std::wstring name;
    HRESULT hr = GetRecordingFileName(recording.Metadata.Names[0].c_str(), recording.Metadata.Numbers[0].c_str(),
                                      recording.Metadata.Names.size() > 1, recording.FolderPath.c_str(), name);
    if (FAILED(hr))
    {
        return hr;
    }
    {
        Lock lock(m_lock);
        hr = CheckShutdown();
        if (FAILED(hr))
        {
            return hr;
        }
        RecordingData *found = Find(executor);
        if (found == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        found->FileName = name;
    }

    ComPtr<IAsyncOperation<StorageFile *>> operation;
    hr = recording.Objects.Folder->CreateFileAsync(
        HStringReference(name.c_str(), static_cast<unsigned>(name.size())).Get(),
        CreationCollisionOption_ReplaceExisting, &operation);
    if (FAILED(hr))
    {
        return hr;
    }

    const ComPtr<CallRecorder> self(this);
    const auto handler = Callback<IAsyncOperationCompletedHandler<StorageFile *>>(
        MakeHandler<IAsyncOperation<StorageFile *>>(
            [self, executor](IAsyncOperation<StorageFile *> *operation)
            {
                ComPtr<IStorageFile> file;
                HRESULT hr = (operation != nullptr) ? operation->GetResults(&file) : E_FAIL;
                if (SUCCEEDED(hr))
                {
                    hr = Guard([&] { return self->ContinueStart(executor, StartRecordingPrepare,
                                                               [&](RecordingObjects& objects) { objects.File = file; }); });
                }
                if (FAILED(hr))
                {
                    self->UpdateRecordingState(executor, CallRecordingReady);
                }
                return hr;
            }));
    return (handler != nullptr) ? operation->put_Completed(handler.Get()) : E_OUTOFMEMORY;
}

HRESULT CallRecorder::DoStartRecordingPrepare(ULONG executor, const RecordingObjects& objects)
{
    ComPtr<IMediaCapture2> capture;
    ComPtr<IMediaEncodingProfileStatics> profiles;
    ComPtr<IMediaEncodingProfile> profile;
    ComPtr<IAsyncOperation<LowLagMediaRecording *>> operation;

    HRESULT hr = (objects.Capture != nullptr) ? objects.Capture.As(&capture) : E_UNEXPECTED;
    if (SUCCEEDED(hr))
    {
        hr = m_system->GetActivationFactory(RuntimeClass_Windows_Media_MediaProperties_MediaEncodingProfile,
                                            IID_PPV_ARGS(&profiles));
    }
    if (SUCCEEDED(hr))
    {
        hr = profiles->CreateM4a(AudioEncodingQuality_High, &profile);
    }
    if (SUCCEEDED(hr))
    {
        hr = capture->PrepareLowLagRecordToStorageFileAsync(profile.Get(), objects.File.Get(), &operation);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    const ComPtr<CallRecorder> self(this);
    const auto handler = Callback<IAsyncOperationCompletedHandler<LowLagMediaRecording *>>(
        MakeHandler<IAsyncOperation<LowLagMediaRecording *>>(
            [self, executor](IAsyncOperation<LowLagMediaRecording *> *operation)
            {
                ComPtr<ILowLagMediaRecording> recording;
                HRESULT hr = (operation != nullptr) ? operation->GetResults(&recording) : E_FAIL;
                if (SUCCEEDED(hr))
                {
                    hr = Guard(
                        [&]
                        {
                            return self->ContinueStart(executor, StartRecordingStart, [&](RecordingObjects& objects)
                                                       { objects.Recording = recording; });
                        });
                }
                if (FAILED(hr))
                {
                    self->UpdateRecordingState(executor, CallRecordingReady);
                }
                return hr;
            }));
    return (handler != nullptr) ? operation->put_Completed(handler.Get()) : E_OUTOFMEMORY;
}

HRESULT CallRecorder::DoStartRecordingStart(ULONG executor, const RecordingObjects& objects)
{
    ComPtr<IAsyncAction> action;
    const HRESULT hr = (objects.Recording != nullptr) ? objects.Recording->StartAsync(&action) : E_UNEXPECTED;
    if (FAILED(hr))
    {
        return hr;
    }

    const ComPtr<CallRecorder> self(this);
    const auto handler = Callback<IAsyncActionCompletedHandler>(MakeHandler<IAsyncAction>(
        [self, executor](IAsyncAction *operation)
        {
            HRESULT hr = (operation != nullptr) ? operation->GetResults() : E_FAIL;
            if (SUCCEEDED(hr))
            {
                hr = self->UpdateRecordingState(executor, CallRecordingActive);
            }
            if (FAILED(hr))
            {
                self->UpdateRecordingState(executor, CallRecordingReady);
            }
            return hr;
        }));
    return (handler != nullptr) ? action->put_Completed(handler.Get()) : E_OUTOFMEMORY;
}

HRESULT CallRecorder::DoStartRecordingResume(ULONG executor, const RecordingObjects& objects)
{
    ComPtr<ILowLagMediaRecording2> recording;
    ComPtr<IAsyncAction> action;
    HRESULT hr = (objects.Recording != nullptr) ? objects.Recording.As(&recording) : E_UNEXPECTED;
    if (SUCCEEDED(hr))
    {
        hr = recording->ResumeAsync(&action);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    const ComPtr<CallRecorder> self(this);
    const auto handler = Callback<IAsyncActionCompletedHandler>(MakeHandler<IAsyncAction>(
        [self, executor](IAsyncAction *operation)
        {
            HRESULT hr = (operation != nullptr) ? operation->GetResults() : E_FAIL;
            if (SUCCEEDED(hr))
            {
                hr = self->UpdateRecordingState(executor, CallRecordingActive);
            }
            if (FAILED(hr))
            {
                self->UpdateRecordingState(executor, CallRecordingPaused);
            }
            return hr;
        }));
    return (handler != nullptr) ? action->put_Completed(handler.Get()) : E_OUTOFMEMORY;
}

HRESULT CallRecorder::PauseRecording(ULONG executor)
{
    {
        Lock lock(m_lock);
        const HRESULT hr = CheckShutdown();
        if (FAILED(hr))
        {
            return hr;
        }
    }

    HRESULT hr = UpdateRecordingState(executor, CallRecordingPausing);
    if (SUCCEEDED(hr))
    {
        hr = Guard([&] { return Queue(
                                    [this, executor]
                                    {
                                        if (FAILED(DoPauseRecording(executor)))
                                        {
                                            UpdateRecordingState(executor, CallRecordingActive);
                                        }
                                    }); });
        if (FAILED(hr))
        {
            UpdateRecordingState(executor, CallRecordingActive);
        }
    }
    return hr;
}

HRESULT CallRecorder::DoPauseRecording(ULONG executor)
{
    ComPtr<ILowLagMediaRecording> current;
    {
        Lock lock(m_lock);
        const RecordingData *found = Find(executor);
        if (found == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        current = found->Objects.Recording;
    }

    ComPtr<ILowLagMediaRecording2> recording;
    ComPtr<IAsyncAction> action;
    HRESULT hr = (current != nullptr) ? current.As(&recording) : E_UNEXPECTED;
    if (SUCCEEDED(hr))
    {
        hr = recording->PauseAsync(
            ABI::Windows::Media::Devices::MediaCapturePauseBehavior_RetainHardwareResources, &action);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    const ComPtr<CallRecorder> self(this);
    const auto handler = Callback<IAsyncActionCompletedHandler>(MakeHandler<IAsyncAction>(
        [self, executor](IAsyncAction *operation)
        {
            HRESULT hr = (operation != nullptr) ? operation->GetResults() : E_FAIL;
            if (SUCCEEDED(hr))
            {
                hr = self->UpdateRecordingState(executor, CallRecordingPaused);
            }
            if (FAILED(hr))
            {
                self->UpdateRecordingState(executor, CallRecordingActive);
            }
            return hr;
        }));
    return (handler != nullptr) ? action->put_Completed(handler.Get()) : E_OUTOFMEMORY;
}

HRESULT CallRecorder::FinishRecording(ULONG executor)
{
    {
        Lock lock(m_lock);
        const HRESULT hr = CheckShutdown();
        if (FAILED(hr))
        {
            return hr;
        }
    }

    HRESULT hr = UpdateRecordingState(executor, CallRecordingFinishing);
    if (SUCCEEDED(hr))
    {
        hr = Guard([&] { return Queue([this, executor] { DoFinishRecording(executor, FinishRecordingStop); }); });
        if (FAILED(hr))
        {
            UpdateRecordingState(executor, CallRecordingReady);
        }
    }
    return hr;
}

void CallRecorder::DoFinishRecording(ULONG executor, FinishRecordingAction action)
{
    //
    // Writing the properties is the last step, whether it works or not.
    //
    if (FAILED(Guard([&] { return DoFinishRecordingWithHresult(executor, action); })) ||
        (action == FinishRecordingSaveMetadata))
    {
        UpdateRecordingState(executor, CallRecordingReady);
    }
}

HRESULT CallRecorder::DoFinishRecordingWithHresult(ULONG executor, FinishRecordingAction action)
{
    ComPtr<ILowLagMediaRecording> recording;
    std::wstring path;
    {
        Lock lock(m_lock);
        const RecordingData *found = Find(executor);
        if (found == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        recording = found->Objects.Recording;
        path = found->FolderPath + L"\\" + found->FileName;
    }

    if (action == FinishRecordingSaveMetadata)
    {
        return DoFinishRecordingSaveMetadata(executor, path);
    }
    if (recording == nullptr)
    {
        return E_UNEXPECTED;
    }

    ComPtr<IAsyncAction> operation;
    const HRESULT hr =
        (action == FinishRecordingStop) ? recording->StopAsync(&operation) : recording->FinishAsync(&operation);
    if (FAILED(hr))
    {
        return hr;
    }

    const ComPtr<CallRecorder> self(this);
    const FinishRecordingAction next =
        (action == FinishRecordingStop) ? FinishRecordingFinish : FinishRecordingSaveMetadata;
    const auto handler = Callback<IAsyncActionCompletedHandler>(MakeHandler<IAsyncAction>(
        [self, executor, next](IAsyncAction *operation)
        {
            HRESULT hr = (operation != nullptr) ? operation->GetResults() : E_FAIL;
            if (SUCCEEDED(hr))
            {
                hr = Guard([&] { return self->ContinueFinish(executor, next); });
            }
            if (FAILED(hr))
            {
                self->UpdateRecordingState(executor, CallRecordingReady);
            }
            return hr;
        }));
    return (handler != nullptr) ? operation->put_Completed(handler.Get()) : E_OUTOFMEMORY;
}

//
// The first property that cannot be written ends it, and then none is saved.
//
HRESULT CallRecorder::DoFinishRecordingSaveMetadata(ULONG executor, const std::wstring& path)
{
    ComPtr<IShellItem2> item;
    ComPtr<IPropertyStore> store;
    HRESULT hr = SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
    if (SUCCEEDED(hr))
    {
        hr = item->GetPropertyStore(GPS_READWRITE, IID_PPV_ARGS(&store));
    }
    if (FAILED(hr))
    {
        return hr;
    }

    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    CallRecordingMetadata metadata;
    {
        Lock lock(m_lock);
        hr = CheckShutdown();
        if (FAILED(hr))
        {
            return hr;
        }
        RecordingData *found = Find(executor);
        if (found == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        std::swap(metadata, found->Metadata);
    }

    PROPVARIANT direction;
    PropVariantInit(&direction);
    direction.vt = VT_I2;
    direction.iVal = static_cast<SHORT>(metadata.Direction);
    hr = SetTexts(store.Get(), PKEY_Message_Participants, metadata.Names);
    if (SUCCEEDED(hr))
    {
        hr = SetTexts(store.Get(), PKEY_Contact_DisplayOtherPhoneNumbers, metadata.Numbers);
    }
    if (SUCCEEDED(hr))
    {
        hr = store->SetValue(PKEY_Communication_Direction, direction);
    }
    if (SUCCEEDED(hr))
    {
        hr = SetTime(store.Get(), PKEY_StartDate, metadata.StartTime);
    }
    if (SUCCEEDED(hr))
    {
        hr = SetTime(store.Get(), PKEY_EndDate, now);
    }
    return SUCCEEDED(hr) ? store->Commit() : hr;
}

HRESULT CallRecorder::GetRecordingState(ULONG executor, int *state)
{
    *state = CallRecordingNotAvailable;
    {
        Lock lock(m_lock);
        const HRESULT hr = CheckShutdown();
        if (FAILED(hr))
        {
            return hr;
        }
        const RecordingData *recording = Find(executor);
        if (recording == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        *state = recording->State;
    }
    if (*state != CallRecordingReady)
    {
        return S_OK;
    }

    int supported = 0;
    int chosen = 0;
    WCHAR preferred[64];
    RecordingApplicationList list = {};
    const HRESULT hr = GetRecordingApplications(&supported, &chosen, preferred, ARRAYSIZE(preferred), &list);
    PhoneFreeRecordingApplicationList(&list);
    if (SUCCEEDED(hr) && (!supported || !chosen))
    {
        *state = CallRecordingNotAvailable;
    }
    return hr;
}

HRESULT CallRecorder::RegisterForRecordingStateChanges(RecordingStateChangeListener *listener)
{
    Lock lock(m_lock);
    const HRESULT hr = CheckShutdown();
    if (FAILED(hr))
    {
        return hr;
    }
    if (m_listener != nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);
    }
    m_listener = listener;
    return S_OK;
}

HRESULT CallRecorder::UnregisterForRecordingStateChanges()
{
    ComPtr<RecordingStateChangeListener> listener;
    Lock lock(m_lock);
    const HRESULT hr = CheckShutdown();
    if (SUCCEEDED(hr))
    {
        listener.Swap(m_listener);
    }
    lock.Leave();
    return hr;
}

//
// Without a choice of the user it is Sound Recorder.
//
HRESULT CallRecorder::OnRecordingApplicationChange(const RecordingApplicationList *list)
{
    return Guard(
        [&]
        {
            Lock lock(m_lock);
            const HRESULT hr = CheckShutdown();
            if (FAILED(hr))
            {
                return hr;
            }
            const DWORD off = ReadPhoneNumber(SettingsKey, RecordingOff, 0);
            const std::wstring preferred = ReadPhoneText(SettingsKey, PreferredRecordingApplication);
            m_applications.clear();
            for (UINT i = 0; i < list->Count; i++)
            {
                const RecordingApplication& application = list->Applications[i];
                m_applications.push_back(
                    {application.PackageFamilyName, (application.DisplayName != nullptr) ? application.DisplayName : L""});
                if ((off == 0) && preferred.empty() && (wcscmp(SoundRecorder, application.PackageFamilyName) == 0))
                {
                    SetRecordingApplication(SoundRecorder);
                }
            }
            return S_OK;
        });
}

HRESULT CallRecorder::GetRecordingApplications(int *supported, int *chosen, PWSTR preferred, UINT size,
                                               RecordingApplicationList *list)
{
    *supported = FALSE;
    *chosen = FALSE;
    *list = {};
    if (size == 0)
    {
        return STRSAFE_E_INVALID_PARAMETER;
    }
    *preferred = 0;

    return Guard(
        [&]
        {
            Lock lock(m_lock);
            HRESULT hr = CheckShutdown();
            if (FAILED(hr))
            {
                return hr;
            }
            if (ReadPhoneNumber(SettingsKey, RecordingFeatureDisabled, 0) == 0)
            {
                for (const auto& recording : m_recordings)
                {
                    *supported = *supported || (recording.second.State != CallRecordingNotAvailable);
                }
            }
            if (!*supported || m_applications.empty())
            {
                return S_OK;
            }

            const std::wstring wanted = ReadPhoneText(SettingsKey, PreferredRecordingApplication);
            RecordingApplicationList copy = {};
            copy.Applications = static_cast<RecordingApplication *>(
                LocalAlloc(LMEM_FIXED | LMEM_ZEROINIT, m_applications.size() * sizeof(RecordingApplication)));
            if (copy.Applications == nullptr)
            {
                return E_OUTOFMEMORY;
            }
            for (const CallRecordingApplication& application : m_applications)
            {
                if (!*chosen && !wanted.empty() && (wanted == application.PackageFamilyName))
                {
                    *chosen = TRUE;
                    hr = StringCchCopyW(preferred, size, wanted.c_str());
                }
                RecordingApplication& next = copy.Applications[copy.Count++];
                next.PackageFamilyName = LocalCopy(application.PackageFamilyName);
                next.DisplayName = LocalCopy(application.DisplayName);
                if (SUCCEEDED(hr) && ((next.PackageFamilyName == nullptr) || (next.DisplayName == nullptr)))
                {
                    hr = E_OUTOFMEMORY;
                }
                if (FAILED(hr))
                {
                    PhoneFreeRecordingApplicationList(&copy);
                    return hr;
                }
            }
            *list = copy;
            return S_OK;
        });
}

//
// Null turns recording off.
//
HRESULT CallRecorder::SetRecordingApplication(PCWSTR family)
{
    return Guard([&] { return WritePhoneSettings((family == nullptr) ? 1 : 0, (family != nullptr) ? family : L""); });
}
