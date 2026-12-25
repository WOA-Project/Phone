/*++

Module Name:

    Audio.cpp

Abstract:

    Cellular call audio for the 19564 provider.

    Up to 22621 the audio service had a telephony part (TelephonyController, PhoneCallAudio,
    PhoneTopology), reached through {27f71832-6815-48cb-902a-7a1d891ba962} in AudioSes.dll.
    Later builds dropped it, but kept what it was built on: the documented telephony properties
    of the audio driver and the dynamic routing rules. This is the same logic on top of those
    two:

    - The call follows the default communications device of Windows. Headsets, Bluetooth and the
      choice made in the sound settings need no code of their own.
    - During a call the sounds of other programs go to that device as well (the routing rules).
    - Only endpoint pairs listed by the driver are sent to it.

    The hold, mute and provider change rules follow CallAudioRouting of the 19564 service.

    Any driver with the properties will do: filters are found by asking them, never by name.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <initguid.h>
#include "AudioInternal.h"
#include <stdio.h>

namespace
{
struct Executor
{
    bool Used;
    UINT Id, References, Type, NextType;
    BOOL Held, Muted;
    MuteStateListener *Listener;
};

enum Command
{
    CommandCapabilities,
    CommandEnable,
    CommandDisableAndEnable,
    CommandChange,
    CommandMute,
    CommandEndpoint,
    CommandReset,
    CommandEnded
};

struct Work
{
    Work *Next;
    Command Kind;
    UINT A, B, C, D;
    AudioCapabilitiesCallback *Callback;
};

//
// Requests are carried out one after the other on a pool thread: the driver can block for a while
// and the provider calls with its own locks held.
//
class Routing : public Object<CellularAudioRouting>
{
    CRITICAL_SECTION m_lock;
    Executor m_executors[maxExecutors] = {};
    Work *m_first = nullptr;
    Work *m_last = nullptr;
    bool m_running = false;
    CallEndpoint m_policy = CallEndpointAutomatic; // with the lock held
    bool m_session = false;                        // the rest: worker only
    INT64 m_rule = 0;
    PTP_TIMER m_endTimer = nullptr;
    volatile LONG m_endPending = 0; // the timer runs and owns a reference
    CallRecorder *m_recorder = new CallRecorder(CreateSystemRecorder());
    std::vector<RecordingApplications::Entry> m_applications; // with the lock held

    Executor *
    Find(UINT id) // with the lock held
    {
        for (Executor &e : m_executors)
        {
            if (e.Used && e.Id == id)
            {
                return &e;
            }
        }
        return nullptr;
    }

    bool
    Get(UINT id,
        Executor &copy)
    {
        Lock lock(m_lock);
        Executor *e = Find(id);
        if (e)
        {
            copy = *e;
            if (copy.Listener)
            {
                copy.Listener->AddRef();
            }
        }
        return e != nullptr;
    }

    template <class F>
    void
    Update(UINT id,
           F change)
    {
        Lock lock(m_lock);
        if (Executor *e = Find(id))
        {
            change(*e);
        }
    }

    HRESULT
    Queue(Command kind,
          UINT a = 0,
          UINT b = 0,
          UINT c = 0,
          UINT d = 0,
          AudioCapabilitiesCallback *callback = nullptr)
    {
        Work *work = new Work{nullptr, kind, a, b, c, d, callback};
        if (callback)
        {
            callback->AddRef();
        }
        Lock lock(m_lock);
        if (m_last)
        {
            m_last->Next = work;
        }
        else
        {
            m_first = work;
        }
        m_last = work;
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
        m_first = m_last = nullptr;
        if (callback)
        {
            callback->Release();
        }
        delete work;
        Release();
        return hr;
    }

    static void CALLBACK
    Run(PTP_CALLBACK_INSTANCE instance,
        void *parameter)
    {
        CallbackMayRunLong(instance);
        Routing *self = static_cast<Routing *>(parameter);
        HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (;;)
        {
            Work *work;
            {
                Lock lock(self->m_lock);
                work = self->m_first;
                if (!work)
                {
                    self->m_running = false;
                    break;
                }
                self->m_first = work->Next;
                if (!self->m_first)
                {
                    self->m_last = nullptr;
                }
            }
            self->Execute(*work);
            if (work->Callback)
            {
                work->Callback->Release();
            }
            delete work;
        }
        if (SUCCEEDED(com))
        {
            CoUninitialize();
        }
        self->Release();
    }

    void
    Execute(const Work &work)
    {
        switch (work.Kind)
        {
        case CommandCapabilities:
            //
            // 1: calls can be held, 2: they can be recorded.
            //
            work.Callback->OnCellularAudioCapabilitiesRetrieved(
                (FindTelephonyFilters(true).Control.empty() ? 0 : 1) |
                (m_recorder->HasEndpoint(0) ? 2 : 0));
            break;
        case CommandEnable:
            Enable(work.A, work.B, !!work.C, false);
            break;
        case CommandDisableAndEnable:
        {
            UINT count = 0;
            {
                Lock lock(m_lock);
                for (Executor &e : m_executors)
                {
                    count += e.Used;
                }
            }
            if (count > 1)
            {
                Enable(work.A, 0, false, false);
            }
            Enable(work.B, work.C, !!work.D, count > 1);
            break;
        }
        case CommandChange:
            Change(work.A, work.B, work.C);
            break;
        case CommandMute:
            Mute(work.A, !!work.B);
            break;
        case CommandEndpoint:
            ApplyPolicy();
            break;
        case CommandReset:
            ResetExecutor(work.A);
            m_recorder->CheckExecutor(work.A);
            break;
        case CommandEnded:
            if (!AnyActive())
            {
                EndSession();
            }
            break;
        }
    }

    bool
    AnyActive()
    {
        Lock lock(m_lock);
        for (Executor &e : m_executors)
        {
            if (e.Used && e.Type)
            {
                return true;
            }
        }
        return false;
    }

    //
    // An endpoint chosen by the user can disappear during the call. It is automatic again then.
    //
    void
    ApplyPolicy()
    {
        if (!m_session)
        {
            return;
        }
        CallEndpoint policy = GetPolicy();
        if (SelectEndpoint(policy) || policy == CallEndpointAutomatic)
        {
            return;
        }
        Log("the chosen call endpoint is not available");
        {
            Lock lock(m_lock);
            m_policy = CallEndpointAutomatic;
        }
        SelectEndpoint(CallEndpointAutomatic);
    }

    //
    // Before the first call is enabled.
    //
    void
    StartSession()
    {
        CancelEnd();
        if (m_session)
        {
            return;
        }
        m_session = true;
        DynamicRoutingRule rule = CallSoundRule();
        HRESULT hr = g_audioSystem.AddRule(&rule, &m_rule);
        if (FAILED(hr))
        {
            m_rule = 0;
            Log("other sounds are not moved to the call device: %08lx", hr);
        }
        ApplyPolicy();
    }

    //
    // The devices stay for three seconds after a call, so that the end tone and a waiting call do
    // not jump.
    //
    void
    EndSessionLater()
    {
        if (!m_session || AnyActive())
        {
            return;
        }
        if (!m_endTimer)
        {
            EndSession();
            return;
        }
        FILETIME due;
        *reinterpret_cast<INT64 *>(&due) = -3000 * 10000ll;
        if (!InterlockedExchange(&m_endPending, 1))
        {
            AddRef();
        }
        SetThreadpoolTimer(m_endTimer, &due, 0, 0);
    }

    void
    CancelEnd()
    {
        if (m_endTimer)
        {
            SetThreadpoolTimer(m_endTimer, nullptr, 0, 0);
        }
        if (InterlockedExchange(&m_endPending, 0))
        {
            Release();
        }
    }

    static void CALLBACK
    EndTimer(PTP_CALLBACK_INSTANCE instance,
             void *parameter,
             PTP_TIMER)
    {
        Routing *self = static_cast<Routing *>(parameter);
        if (!InterlockedExchange(&self->m_endPending, 0))
        {
            return; // cancelled
        }
        self->Queue(CommandEnded);
        DisassociateCurrentThreadFromCallback(instance); // the release can be the last
        self->Release();
    }

    void
    EndSession()
    {
        if (!m_session)
        {
            return;
        }
        m_session = false;
        {
            Lock lock(m_lock);
            m_policy = CallEndpointAutomatic;
        }
        if (!m_rule)
        {
            return;
        }
        HRESULT hr = g_audioSystem.RemoveRule(m_rule);
        if (FAILED(hr))
        {
            Log("the routing rule stays until the service ends: %08lx", hr);
        }
        m_rule = 0;
    }

    void
    Enable(UINT id,
           UINT type,
           bool active,
           bool force)
    {
        Executor e;
        if (!Get(id, e))
        {
            return;
        }
        SafeRelease(e.Listener);
        BOOL held = !active;
        bool typeChange = e.Type != type;
        bool holdChange = e.Held != held;
        if (typeChange || force)
        {
            if (e.NextType && type)
            {
                Log("audio executor %u: a provider change is running, type %u refused", id, type);
                typeChange = false;
            }
            else
            {
                if (e.Type && typeChange)
                {
                    CallControl(id, e.Type, false);
                }
                if (type)
                {
                    StartSession();
                    if (CallControl(id, type, true))
                    {
                        EndSessionLater();
                        return;
                    }
                    SetFlag(id, KSPROPERTY_TELEPHONY_MUTE_TX, FALSE);
                    SetFlag(id, KSPROPERTY_TELEPHONY_CALLHOLD, FALSE);
                    if (!e.Type)
                    {
                        SetVolume(1.0f);
                    }
                }
                Update(id, [&](Executor &x) { x.Type = type; });
                if (!type)
                {
                    EndSessionLater();
                }
            }
        }
        if (!typeChange && !holdChange)
        {
            return;
        }
        if (type && !SetFlag(id, KSPROPERTY_TELEPHONY_CALLHOLD, held))
        {
            SetFlag(id, KSPROPERTY_TELEPHONY_MUTE_TX, held);
            Update(id, [&](Executor &x) { x.Held = held; });
        }
        Mute(id, e.Muted);
    }

    void
    Mute(UINT id,
         BOOL mute)
    {
        Executor e;
        if (!Get(id, e))
        {
            return;
        }
        if (!e.Type || e.Held || !SetFlag(id, KSPROPERTY_TELEPHONY_MUTE_TX, mute))
        {
            Update(id, [&](Executor &x) { x.Muted = mute; });
            if (e.Listener)
            {
                e.Listener->OnMuteStateChanged(id, mute);
            }
        }
        SafeRelease(e.Listener);
    }

    //
    // Hand over between circuit switched, LTE and Wi-Fi audio. 1 begins, 0 ends, 2 cancels.
    //
    void
    Change(UINT id,
           UINT type,
           UINT operation)
    {
        Executor e;
        if (!Get(id, e))
        {
            return;
        }
        SafeRelease(e.Listener);
        bool valid = e.Type && type &&
                     ((operation == 1 && !e.NextType && e.Type != type) ||
                      (operation == 0 && e.NextType && e.Type == type) ||
                      (operation == 2 && e.NextType && e.Type != type));
        KSTELEPHONY_PROVIDERCHANGE change = {};
        if (!valid || !CallType(type, change.CallType))
        {
            Log("audio executor %u: provider change %u to type %u refused", id, operation, type);
            return;
        }
        change.ProviderChangeOp = static_cast<TELEPHONY_PROVIDERCHANGEOP>(operation);
        if (SetExecutor(id, KSPROPERTY_TELEPHONY_PROVIDERCHANGE, &change, sizeof(change)))
        {
            return;
        }
        Update(id,
               [&](Executor &x)
               {
                   if (operation == 0)
                   {
                       x.Type = x.NextType;
                   }
                   x.NextType = operation == 1 ? type : 0;
               });
    }

  public:
    Routing()
    {
        InitializeCriticalSection(&m_lock);
        m_endTimer = CreateThreadpoolTimer(EndTimer, this, nullptr);
    }

    ~Routing()
    {
        if (m_endTimer)
        {
            WaitForThreadpoolTimerCallbacks(m_endTimer, TRUE);
            CloseThreadpoolTimer(m_endTimer);
        }
        for (Executor &e : m_executors)
        {
            SafeRelease(e.Listener);
        }
        m_recorder->Release();
        DeleteCriticalSection(&m_lock);
    }

    //
    // The provider goes away: do not wait for the timer.
    //
    void
    Stop()
    {
        CancelEnd();
        Queue(CommandEnded);
    }

    //
    // For the call that is running. The next one starts with the automatic choice.
    //
    HRESULT
    SetPolicy(CallEndpoint policy)
    {
        if (!AnyActive())
        {
            return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
        }
        {
            Lock lock(m_lock);
            m_policy = policy;
        }
        return Queue(CommandEndpoint);
    }

    CallEndpoint
    GetPolicy()
    {
        Lock lock(m_lock);
        return m_policy;
    }

    //
    // The default communications device changed, or something was plugged in or removed.
    //
    void
    EndpointsChanged()
    {
        if (AnyActive())
        {
            Queue(CommandEndpoint);
        }
    }

    STDMETHODIMP
    InitializeAudioDeviceAndEndpointChangeWatchers() override
    {
        return S_OK;
    }

    STDMETHODIMP
    UninitializeAudioDeviceAndEndpointChangeWatchers() override
    {
        return S_OK;
    }

    STDMETHODIMP
    InitializeForExecutor(UINT id,
                          MuteStateListener *listener) override
    {
        MuteStateListener *old = nullptr;
        bool first;
        {
            Lock lock(m_lock);
            Executor *e = Find(id);
            for (Executor &candidate : m_executors)
            {
                if (e)
                {
                    break;
                }
                if (candidate.Used)
                {
                    continue;
                }
                ZeroMemory(&candidate, sizeof(candidate));
                candidate.Used = true;
                candidate.Id = id;
                e = &candidate;
            }
            if (!e)
            {
                return E_OUTOFMEMORY;
            }
            old = e->Listener;
            e->Listener = listener;
            if (listener)
            {
                listener->AddRef();
            }
            first = !e->References++;
        }
        SafeRelease(old);
        if (!first)
        {
            return S_OK;
        }
        m_recorder->AddExecutor(id);
        return Queue(CommandReset, id);
    }

    STDMETHODIMP_(void) UninitializeForExecutor(UINT id) override
    {
        Executor e = {};
        {
            Lock lock(m_lock);
            Executor *found = Find(id);
            if (!found || --found->References)
            {
                return;
            }
            e = *found;
            ZeroMemory(found, sizeof(*found));
        }
        m_recorder->RemoveExecutor(id);
        if (e.Type)
        {
            CallControl(id, e.Type, false);
            Queue(CommandEnded);
        }
        SafeRelease(e.Listener);
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (object && iid == IID_CellularAudioRouting)
        {
            *object = static_cast<CellularAudioRouting *>(this);
            AddRef();
            return S_OK;
        }
        return Object<CellularAudioRouting>::QueryInterface(iid, object);
    }

    STDMETHODIMP
    GetCellularAudioCapabilities(AudioCapabilitiesCallback *callback) override
    {
        return callback ? Queue(CommandCapabilities, 0, 0, 0, 0, callback) : E_POINTER;
    }

    STDMETHODIMP
    EnableCellularAudio(UINT id,
                        UINT type,
                        BOOL active) override
    {
        return Queue(CommandEnable, id, type, active);
    }

    STDMETHODIMP
    DisableAndEnableCellularAudio(UINT disable,
                                  UINT enable,
                                  UINT type,
                                  BOOL active) override
    {
        return Queue(CommandDisableAndEnable, disable, enable, type, active);
    }

    STDMETHODIMP
    EnableCellularProviderChange(UINT id,
                                 UINT type,
                                 UINT operation) override
    {
        return Queue(CommandChange, id, type, operation);
    }

    STDMETHODIMP
    SwitchCellularAudioProvider(UINT id,
                                UINT from,
                                UINT to) override
    {
        HRESULT hr = Queue(CommandChange, id, to, 1);
        return FAILED(hr) ? hr : Queue(CommandChange, id, from, 0);
    }

    STDMETHODIMP
    MuteCellularAudio(UINT id,
                      BOOL mute) override
    {
        return Queue(CommandMute, id, mute);
    }

    STDMETHODIMP
    StartRecording(UINT id,
                   int direction,
                   const FILETIME *started,
                   const RecordingNames *names) override
    {
        return m_recorder->Start(id, direction, started, names);
    }

    STDMETHODIMP
    PauseRecording(UINT id) override
    {
        return m_recorder->Pause(id);
    }

    STDMETHODIMP
    FinishRecording(UINT id) override
    {
        return m_recorder->Finish(id);
    }

    STDMETHODIMP
    GetRecordingState(UINT id,
                      RecordingState *state) override
    {
        HRESULT hr = m_recorder->GetState(id, state);
        if (SUCCEEDED(hr) && *state == RecordingReady && !Applications().Chosen)
        {
            *state = RecordingUnavailable;
        }
        return hr;
    }

    STDMETHODIMP
    RegisterForRecordingStateChanges(RecordingStateListener *listener) override
    {
        m_recorder->SetListener(listener);
        return S_OK;
    }

    STDMETHODIMP
    UnregisterForRecordingStateChanges() override
    {
        m_recorder->SetListener(nullptr);
        return S_OK;
    }

    STDMETHODIMP
    OnRecordingApplicationChange(const RecordingApplicationList *list) override
    {
        if (!list || (list->Count && !list->Entries) || list->Count > 1000)
        {
            return E_INVALIDARG;
        }
        std::vector<RecordingApplications::Entry> entries;
        for (DWORD i = 0; i < list->Count; i++)
        {
            if (list->Entries[i].Family)
            {
                entries.push_back(
                    {list->Entries[i].Family, list->Entries[i].Name ? list->Entries[i].Name : L""});
            }
        }
        const bool choose = !ReadPhoneSetting(L"RecordingOff", 0) &&
                            ReadPhoneText(L"PreferredRecordingApplication").empty();
        {
            Lock lock(m_lock);
            m_applications = entries;
        }
        //
        // Sound Recorder is chosen by itself as soon as it is registered, until the user chooses
        // something else.
        //
        const WCHAR soundRecorder[] = L"Microsoft.WindowsSoundRecorder_8wekyb3d8bbwe";
        for (const RecordingApplications::Entry &e : entries)
        {
            if (!choose || e.Family != soundRecorder)
            {
                continue;
            }
            HRESULT hr = SetRecordingApplication(soundRecorder);
            if (FAILED(hr))
            {
                Log("recording program: %08lx", hr);
            }
        }
        return S_OK;
    }

    //
    // The caller frees the list with LocalFree, as with the old service.
    //
    STDMETHODIMP
    GetRecordingApplications(int *supported,
                             int *chosen,
                             LPWSTR preferred,
                             UINT size,
                             RecordingApplicationList *list) override
    {
        const RecordingApplications info = Applications();
        if (supported)
        {
            *supported = info.Supported;
        }
        if (chosen)
        {
            *chosen = info.Chosen;
        }
        if (preferred && size)
        {
            wcsncpy_s(preferred, size, info.Preferred.c_str(), _TRUNCATE);
        }
        if (!list)
        {
            return S_OK;
        }
        ZeroMemory(list, sizeof(*list));
        if (info.Entries.empty())
        {
            return S_OK;
        }
        list->Entries = static_cast<decltype(list->Entries)>(
            LocalAlloc(LPTR, info.Entries.size() * sizeof(*list->Entries)));
        if (!list->Entries)
        {
            return E_OUTOFMEMORY;
        }
        auto copy = [](const std::wstring &text)
        {
            LPWSTR result =
                static_cast<LPWSTR>(LocalAlloc(LPTR, (text.size() + 1) * sizeof(WCHAR)));
            if (result)
            {
                CopyMemory(result, text.c_str(), text.size() * sizeof(WCHAR));
            }
            return result;
        };
        for (const RecordingApplications::Entry &e : info.Entries)
        {
            list->Entries[list->Count].Family = copy(e.Family);
            list->Entries[list->Count++].Name = copy(e.Name);
        }
        return S_OK;
    }

    //
    // Null for none.
    //
    STDMETHODIMP
    SetRecordingApplication(LPCWSTR family) override
    {
        HRESULT hr = WritePhoneSetting(L"RecordingOff", !family);
        return FAILED(hr) ? hr
                          : WritePhoneText(L"PreferredRecordingApplication", family ? family : L"");
    }

    //
    // The programs that registered with the provider. One is chosen if it is the preferred one and
    // still there.
    //
    RecordingApplications
    Applications()
    {
        RecordingApplications info;
        info.Supported =
            !ReadPhoneSetting(L"RecordingFeatureDisabled", 0) && m_recorder->Supported();
        if (!info.Supported)
        {
            return info;
        }
        const std::wstring preferred = ReadPhoneText(L"PreferredRecordingApplication");
        {
            Lock lock(m_lock);
            info.Entries = m_applications;
        }
        for (const RecordingApplications::Entry &e : info.Entries)
        {
            info.Chosen = info.Chosen || (!preferred.empty() && e.Family == preferred);
        }
        if (info.Chosen)
        {
            info.Preferred = preferred;
        }
        return info;
    }
};

//
// Counts the internet calls when the service gives no routing for them. There is nothing to switch
// in that case.
//
class VoipRouting : public Object<VoipAudioRouting>
{
    LONG m_calls = 0;

  public:
    STDMETHODIMP
    EnableVoipAudio(BOOL on) override
    {
        if (on)
        {
            InterlockedIncrement(&m_calls);
        }
        else if (InterlockedDecrement(&m_calls) < 0)
        {
            InterlockedIncrement(&m_calls);
            return E_UNEXPECTED;
        }
        return S_OK;
    }
};

//
// Tells the routing when the call has to move.
//
class Watcher : public Object<IMMNotificationClient>
{
    Routing *m_routing;

  public:
    explicit Watcher(Routing *routing) : m_routing(routing)
    {
        routing->AddRef();
    }

    ~Watcher()
    {
        m_routing->Release();
    }

    STDMETHODIMP
    OnDeviceStateChanged(LPCWSTR,
                         DWORD) override
    {
        m_routing->EndpointsChanged();
        return S_OK;
    }

    STDMETHODIMP
    OnDeviceAdded(LPCWSTR) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnDeviceRemoved(LPCWSTR) override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnDefaultDeviceChanged(EDataFlow,
                           ERole role,
                           LPCWSTR) override
    {
        if (role == eCommunications)
        {
            m_routing->EndpointsChanged();
        }
        return S_OK;
    }

    STDMETHODIMP
    OnPropertyValueChanged(LPCWSTR,
                           const PROPERTYKEY) override
    {
        return S_OK;
    }
};

SRWLOCK g_currentLock = SRWLOCK_INIT;

Routing *g_current; // the routing of the running provider, for SetCallEndpoint

class AudioFactory : public Object<OldAudioFactory>
{
    Routing *m_routing = new Routing;
    IMMDeviceEnumerator *m_devices = nullptr;
    Watcher *m_watcher = nullptr;
    LaterAudioFactory *m_service;

  public:
    explicit AudioFactory(IUnknown *service) : m_service(static_cast<LaterAudioFactory *>(service))
    {
        if (m_service)
        {
            m_service->AddRef();
        }
        HRESULT hr =
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                             __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&m_devices));
        if (SUCCEEDED(hr))
        {
            m_watcher = new Watcher(m_routing);
            hr = m_devices->RegisterEndpointNotificationCallback(m_watcher);
        }
        if (FAILED(hr))
        {
            Log("device changes are not followed: %08lx", hr);
        }
        AcquireSRWLockExclusive(&g_currentLock);
        g_current = m_routing;
        ReleaseSRWLockExclusive(&g_currentLock);
    }

    ~AudioFactory()
    {
        AcquireSRWLockExclusive(&g_currentLock);
        if (g_current == m_routing)
        {
            g_current = nullptr;
        }
        ReleaseSRWLockExclusive(&g_currentLock);
        if (m_watcher)
        {
            m_devices->UnregisterEndpointNotificationCallback(m_watcher);
        }
        SafeRelease(m_watcher);
        SafeRelease(m_devices);
        m_routing->Stop();
        m_routing->Release();
        SafeRelease(m_service);
    }

    STDMETHODIMP
    GetCellularAudioRoutingInstance(CellularAudioRouting **routing) override
    {
        if (!routing)
        {
            return E_POINTER;
        }
        *routing = m_routing;
        m_routing->AddRef();
        return S_OK;
    }

    //
    // Later services still route the audio of internet calls, only in another place of their
    // factory.
    //
    STDMETHODIMP
    GetVoipAudioRoutingInstance(VoipAudioRouting **routing) override
    {
        if (!routing)
        {
            return E_POINTER;
        }
        *routing = nullptr;
        if (m_service)
        {
            return m_service->GetVoipAudioRoutingInstance(routing);
        }
        *routing = new VoipRouting;
        return S_OK;
    }
};

} // namespace

AudioSystem g_audioSystem = {SystemListFilters, SystemOpenFilter, SystemProperty, SystemAddRule,
                             SystemRemoveRule};

OldAudioFactory *
CreateAudioFactory(IUnknown *serviceAudio)
{
    return new AudioFactory(serviceAudio);
}

RecordingApplications
GetRecordingApplications()
{
    AcquireSRWLockShared(&g_currentLock);
    RecordingApplications info = g_current ? g_current->Applications() : RecordingApplications();
    ReleaseSRWLockShared(&g_currentLock);
    return info;
}

HRESULT
SetRecordingApplication(LPCWSTR family)
{
    AcquireSRWLockShared(&g_currentLock);
    HRESULT hr = g_current ? g_current->SetRecordingApplication(family) : E_NOT_VALID_STATE;
    ReleaseSRWLockShared(&g_currentLock);
    return hr;
}

HRESULT
SetCallEndpoint(CallEndpoint endpoint)
{
    AcquireSRWLockShared(&g_currentLock);
    HRESULT hr = g_current ? g_current->SetPolicy(endpoint) : E_NOT_VALID_STATE;
    ReleaseSRWLockShared(&g_currentLock);
    return hr;
}

CallEndpoint
GetCallEndpoint()
{
    AcquireSRWLockShared(&g_currentLock);
    CallEndpoint endpoint = g_current ? g_current->GetPolicy() : CallEndpointAutomatic;
    ReleaseSRWLockShared(&g_currentLock);
    return endpoint;
}

/*++

Routine Description:

    Console sounds follow the communications device. The old service had a second rule that
    mapped the communications role to a role for earpiece, speaker or Bluetooth. Later builds
    no longer rank devices for those roles (6 is missing, 4 excludes the earpiece), so
    ChooseEndpointPair does it, and the choice goes straight to the driver.

--*/

DynamicRoutingRule
CallSoundRule()
{
    DynamicRoutingRule rule = {};
    rule.Role = eConsole;
    rule.Flow = eAll;
    rule.Type = 3; // communications remap
    rule.TargetRole = eCommunications;
    rule.Flags = 1;
    return rule;
}
