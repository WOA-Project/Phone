/*++

Module Name:

    Recording.cpp

Abstract:

    Call recording, as CallAudioRouting of the 19564 service did it: the audio driver offers
    both sides of the call as a capture endpoint, and Windows.Media.Capture writes it to an .m4a
    file in the folder for recorded calls. Without such an endpoint calls can not be recorded.

    CallRecorder holds the states and their rules. What touches the system is in SystemRecorder,
    which the test replaces.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <mmdeviceapi.h>
#include <devicetopology.h>
#include <propvarutil.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <roapi.h>
#include <map>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <windows.media.capture.h>
#include <windows.media.mediaproperties.h>
#include <windows.storage.h>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;
namespace Capture = ABI::Windows::Media::Capture;
namespace Media = ABI::Windows::Media::MediaProperties;
namespace Storage = ABI::Windows::Storage;
namespace Foundation = ABI::Windows::Foundation;

namespace
{
const GUID folderRecordedCalls = {
    0x2f8b40c2, 0x83ed, 0x48ee, {0xb3, 0x83, 0xa1, 0xf1, 0x57, 0xec, 0x6f, 0x9a}};
//
// The pin of the driver with both sides of a call, and the property of its endpoint with the number
// of the call audio path (executor).
//
const GUID nodeBothSides = {
    0x686d7cc0, 0xd903, 0x4258, {0xb4, 0x43, 0x3a, 0x3d, 0x35, 0x80, 0x74, 0x1c}};
const PROPERTYKEY keyExecutor = {
    {0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}}, 30};

/*++

Routine Description:

    Writing the end of a long recording takes its time, so there is no limit.

--*/

HRESULT
Wait(IInspectable *operation)
{
    ComPtr<IAsyncInfo> info;
    Foundation::AsyncStatus status = Foundation::AsyncStatus::Started;
    HRESULT hr = operation->QueryInterface(IID_PPV_ARGS(&info));
    while (SUCCEEDED(hr) && SUCCEEDED(hr = info->get_Status(&status)) &&
           status == Foundation::AsyncStatus::Started)
    {
        Sleep(10);
    }
    if (SUCCEEDED(hr) && status != Foundation::AsyncStatus::Completed)
    {
        HRESULT error = E_FAIL;
        info->get_ErrorCode(&error);
        hr = FAILED(error) ? error : E_FAIL;
    }
    return hr;
}

template <class T>
HRESULT
Activate(LPCWSTR name,
         ComPtr<T> &object)
{
    ComPtr<IInspectable> instance;
    HRESULT hr = RoActivateInstance(HStringReference(name).Get(), &instance);
    return FAILED(hr) ? hr : instance.As(&object);
}

/*++

Routine Description:

    As _IsEqualNodeType of the old service

--*/

bool
HasBothSides(IMMDevice *device)
{
    ComPtr<IDeviceTopology> topology;
    ComPtr<IConnector> own, other;
    ComPtr<IPart> part;
    GUID type = {};
    HRESULT hr = device->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr,
                                  reinterpret_cast<void **>(topology.GetAddressOf()));
    if (SUCCEEDED(hr))
    {
        hr = topology->GetConnector(0, &own);
    }
    if (SUCCEEDED(hr))
    {
        hr = own->GetConnectedTo(&other);
    }
    if (SUCCEEDED(hr))
    {
        hr = other.As(&part);
    }
    if (SUCCEEDED(hr))
    {
        hr = part->GetSubType(&type);
    }
    return SUCCEEDED(hr) && type == nodeBothSides;
}

/*++

Routine Description:

    As _CallDeviceEnumeratorToFindBidiEndpoint

--*/

HRESULT
FindDevice(UINT executor,
           std::wstring &id)
{
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> list;
    UINT count = 0;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&devices));
    if (SUCCEEDED(hr))
    {
        hr = devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED,
                                         &list);
    }
    if (SUCCEEDED(hr))
    {
        hr = list->GetCount(&count);
    }
    for (UINT i = 0; SUCCEEDED(hr) && i < count; i++)
    {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> properties;
        PROPVARIANT number = {};
        LPWSTR name = nullptr;
        hr = list->Item(i, &device);
        if (FAILED(hr) || !HasBothSides(device.Get()))
        {
            continue;
        }
        hr = device->OpenPropertyStore(STGM_READ, &properties);
        if (SUCCEEDED(hr))
        {
            hr = properties->GetValue(keyExecutor, &number);
        }
        const bool found = SUCCEEDED(hr) && number.vt == VT_UI4 && number.ulVal == executor;
        PropVariantClear(&number);
        if (!found)
        {
            continue;
        }
        hr = device->GetId(&name);
        if (SUCCEEDED(hr))
        {
            id = std::wstring(L"\\\\?\\SWD#MMDEVAPI#") + name +
                 L"#{2eef81be-33fa-4800-9670-1cd474972c3f}";
        }
        CoTaskMemFree(name);
        return hr;
    }
    return FAILED(hr) ? hr : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT
OpenFolder(LPCWSTR path,
           ComPtr<Storage::IStorageFolder> &folder)
{
    typedef HRESULT(WINAPI * Create)(LPCWSTR, DWORD, REFIID, void **);
    static const HMODULE storage =
        LoadLibraryExW(L"windows.storage.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const Create create =
        storage ? reinterpret_cast<Create>(
                      GetProcAddress(storage, "CreateStorageItemFromPath_FullTrustCaller"))
                : nullptr;
    return create ? create(path, 0, IID_PPV_ARGS(&folder))
                  : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

HRESULT
SetProperty(IPropertyStore *store,
            LPCWSTR name,
            const PROPVARIANT &value)
{
    PROPERTYKEY key;
    HRESULT hr = PSGetPropertyKeyFromName(name, &key);
    return FAILED(hr) ? hr : store->SetValue(key, value);
}

HRESULT
SetList(IPropertyStore *store,
        LPCWSTR name,
        const std::vector<std::wstring> &values)
{
    std::vector<LPCWSTR> list;
    for (const std::wstring &value : values)
    {
        list.push_back(value.c_str());
    }
    PROPVARIANT variant = {};
    HRESULT hr =
        InitPropVariantFromStringVector(list.data(), static_cast<ULONG>(list.size()), &variant);
    if (SUCCEEDED(hr))
    {
        hr = SetProperty(store, name, variant);
    }
    PropVariantClear(&variant);
    return hr;
}

HRESULT
SetTime(IPropertyStore *store,
        LPCWSTR name,
        const FILETIME &time)
{
    PROPVARIANT value = {};
    HRESULT hr = InitPropVariantFromFileTime(&time, &value);
    return FAILED(hr) ? hr : SetProperty(store, name, value);
}

class SystemRecorder : public RecorderDevice
{
    struct Session
    {
        ComPtr<Capture::IMediaCapture> Capture;
        ComPtr<Capture::ILowLagMediaRecording> Recording;
        std::wstring Name;
    };

    std::map<UINT, Session> m_sessions; // by executor

    HRESULT
    Begin(UINT executor,
          const RecordingInfo &info,
          Session &session)
    {
        std::wstring device;
        ComPtr<Capture::IMediaCaptureInitializationSettings> settings;
        ComPtr<Media::IMediaEncodingProfileStatics> profiles;
        ComPtr<Media::IMediaEncodingProfile> profile;
        ComPtr<Capture::IMediaCapture2> capture2;
        ComPtr<Storage::IStorageFolder> folder;
        ComPtr<Storage::IStorageFile> file;
        ComPtr<Foundation::IAsyncAction> action;
        ComPtr<Foundation::IAsyncOperation<Storage::StorageFile *>> create;
        ComPtr<Foundation::IAsyncOperation<Capture::LowLagMediaRecording *>> prepare;
        HRESULT hr = FindDevice(executor, device);
        if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
        {
            hr = E_UNEXPECTED;
        }
        if (SUCCEEDED(hr))
        {
            hr = Activate(RuntimeClass_Windows_Media_Capture_MediaCaptureInitializationSettings,
                          settings);
        }
        if (SUCCEEDED(hr))
        {
            hr = settings->put_StreamingCaptureMode(Capture::StreamingCaptureMode_Audio);
        }
        if (SUCCEEDED(hr))
        {
            hr = settings->put_AudioDeviceId(
                HStringReference(device.c_str(), static_cast<UINT>(device.size())).Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = Activate(RuntimeClass_Windows_Media_Capture_MediaCapture, session.Capture);
        }
        if (SUCCEEDED(hr))
        {
            hr = session.Capture->InitializeWithSettingsAsync(settings.Get(), &action);
        }
        if (SUCCEEDED(hr))
        {
            hr = Wait(action.Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = OpenFolder(info.Folder.c_str(), folder);
        }
        if (SUCCEEDED(hr))
        {
            hr = RecordingFileName(info.Folder.c_str(), info, session.Name);
        }
        if (SUCCEEDED(hr))
        {
            hr = folder->CreateFileAsync(
                HStringReference(session.Name.c_str(), static_cast<UINT>(session.Name.size()))
                    .Get(),
                Storage::CreationCollisionOption_ReplaceExisting, &create);
        }
        if (SUCCEEDED(hr))
        {
            hr = Wait(create.Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = create->GetResults(&file);
        }
        if (SUCCEEDED(hr))
        {
            hr = RoGetActivationFactory(
                HStringReference(RuntimeClass_Windows_Media_MediaProperties_MediaEncodingProfile)
                    .Get(),
                IID_PPV_ARGS(&profiles));
        }
        if (SUCCEEDED(hr))
        {
            hr = profiles->CreateM4a(Media::AudioEncodingQuality_High, &profile);
        }
        if (SUCCEEDED(hr))
        {
            hr = session.Capture.As(&capture2);
        }
        if (SUCCEEDED(hr))
        {
            hr = capture2->PrepareLowLagRecordToStorageFileAsync(profile.Get(), file.Get(),
                                                                 &prepare);
        }
        if (SUCCEEDED(hr))
        {
            hr = Wait(prepare.Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = prepare->GetResults(&session.Recording);
        }
        if (SUCCEEDED(hr))
        {
            hr = session.Recording->StartAsync(action.ReleaseAndGetAddressOf());
        }
        return FAILED(hr) ? hr : Wait(action.Get());
    }

  public:
    bool
    Supports(UINT executor) override
    {
        std::wstring id;
        return SUCCEEDED(FindDevice(executor, id));
    }

    HRESULT
    FindFolder(std::wstring &path) override
    {
        LPWSTR found = nullptr;
        ComPtr<Storage::IStorageFolder> folder;
        HRESULT hr = SHGetKnownFolderPath(folderRecordedCalls, KF_FLAG_CREATE, nullptr, &found);
        if (SUCCEEDED(hr))
        {
            hr = OpenFolder(found, folder);
        }
        if (SUCCEEDED(hr))
        {
            path = found;
        }
        CoTaskMemFree(found);
        return hr;
    }

    HRESULT
    Start(UINT executor,
          const RecordingInfo &info) override
    {
        HRESULT hr = Begin(executor, info, m_sessions[executor] = Session());
        if (FAILED(hr))
        {
            Drop(executor);
        }
        return hr;
    }

    HRESULT
    Pause(UINT executor,
          bool pause) override
    {
        ComPtr<Capture::ILowLagMediaRecording2> recording;
        ComPtr<Foundation::IAsyncAction> action;
        auto session = m_sessions.find(executor);
        HRESULT hr = session != m_sessions.end() ? session->second.Recording.As(&recording)
                                                 : E_NOT_VALID_STATE;
        if (SUCCEEDED(hr))
        {
            hr = pause
                     ? recording->PauseAsync(ABI::Windows::Media::Devices::
                                                 MediaCapturePauseBehavior_RetainHardwareResources,
                                             &action)
                     : recording->ResumeAsync(&action);
        }
        return FAILED(hr) ? hr : Wait(action.Get());
    }

    HRESULT
    Finish(UINT executor,
           const RecordingInfo &info) override
    {
        ComPtr<Foundation::IAsyncAction> action;
        auto found = m_sessions.find(executor);
        if (found == m_sessions.end())
        {
            return E_NOT_VALID_STATE;
        }
        const Session session = found->second;
        m_sessions.erase(found);
        HRESULT hr = session.Recording->StopAsync(&action);
        if (SUCCEEDED(hr))
        {
            hr = Wait(action.Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = session.Recording->FinishAsync(action.ReleaseAndGetAddressOf());
        }
        if (SUCCEEDED(hr))
        {
            hr = Wait(action.Get());
        }
        return FAILED(hr)
                   ? hr
                   : WriteRecordingProperties((info.Folder + L"\\" + session.Name).c_str(), info);
    }

    void
    Drop(UINT executor) override
    {
        m_sessions.erase(executor);
    }
};

bool
CanFollow(RecordingState from,
          RecordingState to)
{
    switch (from)
    {
    case RecordingIdle:
        return to == RecordingUnavailable || to == RecordingReady;
    case RecordingReady:
        return to == RecordingStarting;
    case RecordingStarting:
        return to == RecordingReady || to == RecordingActive;
    case RecordingActive:
        return to == RecordingPausing || to == RecordingFinishing;
    case RecordingPausing:
    case RecordingResuming:
        return to == RecordingActive || to == RecordingPaused;
    case RecordingPaused:
        return to == RecordingResuming || to == RecordingFinishing;
    case RecordingFinishing:
        return to == RecordingReady;
    }
    return false;
}
} // namespace

RecorderDevice *
CreateSystemRecorder()
{
    return new SystemRecorder;
}

/*++

Routine Description:

    The first property that can not be written ends it, and then none is saved.

--*/

HRESULT
WriteRecordingProperties(LPCWSTR path,
                         const RecordingInfo &info)
{
    ComPtr<IPropertyStore> store;
    FILETIME now;
    PROPVARIANT direction = {};
    direction.vt = VT_I2;
    direction.iVal = static_cast<SHORT>(info.Direction);
    GetSystemTimeAsFileTime(&now);
    HRESULT hr =
        SHGetPropertyStoreFromParsingName(path, nullptr, GPS_READWRITE, IID_PPV_ARGS(&store));
    if (SUCCEEDED(hr))
    {
        hr = SetList(store.Get(), L"System.Message.Participants", info.Names);
    }
    if (SUCCEEDED(hr))
    {
        hr = SetList(store.Get(), L"System.Contact.DisplayOtherPhoneNumbers", info.Numbers);
    }
    if (SUCCEEDED(hr))
    {
        hr = SetProperty(store.Get(), L"System.Communication.Direction", direction);
    }
    if (SUCCEEDED(hr))
    {
        hr = SetTime(store.Get(), L"System.StartDate", info.Started);
    }
    if (SUCCEEDED(hr))
    {
        hr = SetTime(store.Get(), L"System.EndDate", now);
    }
    return FAILED(hr) ? hr : store->Commit();
}

/*++

Routine Description:

    "<caller> <number>.m4a", with the number after the highest one in the folder. As
    _GetRecordingFileName and FindNextUniqueRecordingFileNumber: "-" stands for a missing name,
    and also for a missing number.

--*/

HRESULT
RecordingFileName(LPCWSTR folder,
                  const RecordingInfo &info,
                  std::wstring &name)
{
    const size_t nameLimit = 49;
    const UINT numberLimit = 999;
    const UINT format = info.Names.size() > 1 ? TextRecordingConference : TextRecording;
    std::wstring from = info.Names[0], who;
    if (from.empty() || from == L"-")
    {
        from = info.Numbers[0].empty() ? PhoneText(TextUnknown) : info.Numbers[0];
    }
    for (WCHAR c : from)
    {
        if (who.size() < nameLimit && c != L'%' && (PathGetCharTypeW(c) & GCT_LFNCHAR))
        {
            who += c;
        }
    }

    UINT last = 0;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(
        (std::wstring(folder) + L"\\" + PhoneText(format, {who.c_str(), L"*"}) + L".m4a").c_str(),
        &data);
    if (find != INVALID_HANDLE_VALUE)
    {
        const std::wstring pattern = PhoneText(format, {who.c_str(), L"%u"}) + L"%4s";
        do
        {
            UINT number = 0;
            WCHAR end[5] = {};
            if (swscanf_s(data.cFileName, pattern.c_str(), &number, end,
                          static_cast<unsigned>(ARRAYSIZE(end))) == 2 &&
                !wcscmp(end, L".m4a"))
            {
                last = max(last, number);
            }
        } while (FindNextFileW(find, &data));
        const DWORD error = GetLastError();
        FindClose(find);
        if (error != ERROR_NO_MORE_FILES)
        {
            return HRESULT_FROM_WIN32(error);
        }
    }
    else if (GetLastError() != ERROR_FILE_NOT_FOUND)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    name = PhoneText(format,
                     {who.c_str(), std::to_wstring(last >= numberLimit ? 1 : last + 1).c_str()}) +
           L".m4a";
    return S_OK;
}

CallRecorder::CallRecorder(RecorderDevice *device) : m_device(device)
{
    InitializeCriticalSection(&m_lock);
}

CallRecorder::~CallRecorder()
{
    SafeRelease(m_listener);
    delete m_device;
    DeleteCriticalSection(&m_lock);
}

void
CallRecorder::Release()
{
    if (!InterlockedDecrement(&m_references))
    {
        delete this;
    }
}

void
CallRecorder::AddExecutor(UINT executor)
{
    Lock lock(m_lock);
    if (!Find(executor))
    {
        m_executors.push_back({executor, RecordingIdle, RecordingInfo()});
    }
}

/*++

Routine Description:

    Once, when the executor starts. An endpoint that comes later is for the next start, as
    before.

--*/

void
CallRecorder::CheckExecutor(UINT executor)
{
    Change(executor, HasEndpoint(executor) ? RecordingReady : RecordingUnavailable);
}

/*++

Routine Description:

    A recording that still runs is given up.

--*/

void
CallRecorder::RemoveExecutor(UINT executor)
{
    {
        Lock lock(m_lock);
        for (size_t i = 0; i < m_executors.size(); i++)
        {
            if (m_executors[i].Id == executor)
            {
                m_executors.erase(m_executors.begin() + i);
                break;
            }
        }
    }
    Queue(executor, StepDrop);
}

CallRecorder::Executor *
CallRecorder::Find(UINT executor) // with the lock held
{
    for (Executor &e : m_executors)
    {
        if (e.Id == executor)
        {
            return &e;
        }
    }
    return nullptr;
}

HRESULT
CallRecorder::Change(UINT executor,
                     RecordingState state)
{
    RecordingStateListener *listener;
    {
        Lock lock(m_lock);
        Executor *e = Find(executor);
        if (!e)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        if (!CanFollow(e->State, state))
        {
            return E_UNEXPECTED;
        }
        e->State = state;
        listener = m_listener;
        if (listener)
        {
            listener->AddRef();
        }
    }
    if (listener)
    {
        listener->OnRecordingStateChanged();
        listener->Release();
    }
    //
    // The call can have ended meanwhile, and clients want to know. The old service was the listener
    // for that.
    //
    FollowRecordings(true);
    return S_OK;
}

/*++

Routine Description:

    One step after the other on a pool thread. Every step was already checked by the change of
    the state.

--*/

HRESULT
CallRecorder::Queue(UINT executor,
                    Step step)
{
    Lock lock(m_lock);
    m_work.push_back({executor, step});
    if (m_running)
    {
        return S_OK;
    }
    AddRef();
    m_running = true;
    if (TrySubmitThreadpoolCallback(Run, this, nullptr))
    {
        return S_OK;
    }
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    m_running = false;
    m_work.pop_back();
    InterlockedDecrement(&m_references); // the caller has one
    return hr;
}

void CALLBACK
CallRecorder::Run(PTP_CALLBACK_INSTANCE instance,
                  void *parameter)
{
    CallbackMayRunLong(instance);
    CallRecorder *self = static_cast<CallRecorder *>(parameter);
    HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    for (;;)
    {
        Work work;
        RecordingInfo info;
        bool known = false;
        {
            Lock lock(self->m_lock);
            if (self->m_work.empty())
            {
                self->m_running = false;
                break;
            }
            work = self->m_work.front();
            self->m_work.erase(self->m_work.begin());
            if (Executor *e = self->Find(work.Id))
            {
                info = e->Info;
                known = true;
            }
        }
        if (work.What == StepDrop)
        {
            self->m_device->Drop(work.Id);
            continue;
        }
        if (!known)
        {
            continue;
        }
        HRESULT hr = S_OK;
        RecordingState good = RecordingReady, bad = RecordingReady;
        switch (work.What)
        {
        case StepStart:
            hr = self->m_device->Start(work.Id, info);
            good = RecordingActive;
            break;
        case StepPause:
            hr = self->m_device->Pause(work.Id, true);
            good = RecordingPaused;
            bad = RecordingActive;
            break;
        case StepResume:
            hr = self->m_device->Pause(work.Id, false);
            good = RecordingActive;
            bad = RecordingPaused;
            break;
        case StepFinish:
            hr = self->m_device->Finish(work.Id, info);
            break;
        }
        if (FAILED(hr))
        {
            Log("call recording step %d: %08lx", work.What, hr);
        }
        self->Change(work.Id, SUCCEEDED(hr) ? good : bad);
    }
    if (SUCCEEDED(apartment))
    {
        RoUninitialize();
    }
    self->Release();
}

HRESULT
CallRecorder::Begin(UINT executor,
                    RecordingState state,
                    RecordingState back,
                    Step step)
{
    HRESULT hr = Change(executor, state);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = Queue(executor, step);
    if (FAILED(hr))
    {
        Change(executor, back);
    }
    return hr;
}

/*++

Routine Description:

    Also continues a paused recording. What is known about the call is replaced then too.

--*/

HRESULT
CallRecorder::Start(UINT executor,
                    int direction,
                    const FILETIME *started,
                    const RecordingNames *names)
{
    RecordingInfo info;
    RecordingState state;
    HRESULT hr = GetState(executor, &state);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!started || !names || !names->Count || !names->Numbers || !names->Names)
    {
        return E_INVALIDARG;
    }
    info.Direction = direction;
    info.Started = *started;
    for (DWORD i = 0; i < names->Count; i++)
    {
        if (!names->Names[i] || wcsnlen(names->Names[i], 80) == 80 || !names->Numbers[i] ||
            wcsnlen(names->Numbers[i], 64) == 64)
        {
            return E_INVALIDARG;
        }
        info.Names.push_back(names->Names[i]);
        info.Numbers.push_back(names->Numbers[i]);
    }
    const HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    hr = m_device->FindFolder(info.Folder);
    if (SUCCEEDED(apartment))
    {
        RoUninitialize();
    }
    if (FAILED(hr))
    {
        return hr;
    }
    {
        Lock lock(m_lock);
        Executor *e = Find(executor);
        if (!e)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        state = e->State;
        e->Info = info;
    }
    return state == RecordingPaused
               ? Begin(executor, RecordingResuming, RecordingPaused, StepResume)
               : Begin(executor, RecordingStarting, RecordingReady, StepStart);
}

HRESULT
CallRecorder::Pause(UINT executor)
{
    return Begin(executor, RecordingPausing, RecordingActive, StepPause);
}

HRESULT
CallRecorder::Finish(UINT executor)
{
    return Begin(executor, RecordingFinishing, RecordingReady, StepFinish);
}

HRESULT
CallRecorder::GetState(UINT executor,
                       RecordingState *state)
{
    if (!state)
    {
        return E_POINTER;
    }
    *state = RecordingUnavailable;
    Lock lock(m_lock);
    Executor *e = Find(executor);
    if (!e)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    *state = e->State;
    return S_OK;
}

bool
CallRecorder::HasEndpoint(UINT executor)
{
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool found = m_device->Supports(executor);
    if (SUCCEEDED(apartment))
    {
        CoUninitialize();
    }
    return found;
}

bool
CallRecorder::Supported()
{
    Lock lock(m_lock);
    for (Executor &e : m_executors)
    {
        if (e.State != RecordingUnavailable)
        {
            return true;
        }
    }
    return false;
}

void
CallRecorder::SetListener(RecordingStateListener *listener)
{
    if (listener)
    {
        listener->AddRef();
    }
    RecordingStateListener *old;
    {
        Lock lock(m_lock);
        old = m_listener;
        m_listener = listener;
    }
    SafeRelease(old);
}
