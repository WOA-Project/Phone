/*++

Module Name:

    VolumeHost.cpp

Abstract:

    One worker per policy manager owns MMDevice, mutable groups, the render list
    and the call route. Callbacks enqueue copies. Synchronous queries read a
    verified, immutable snapshot. The worker releases the queue lock before any
    COM call, including Release.

--*/

#include "VolumeHost.h"
#include "VolumePolicy.h"
#include "VolumeReader.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace PhoneAudio
{
namespace
{
enum class Operation
{
    Rescan,
    Hardware,
    Gain,
    Mute,
    Call,
    Stream,
    Destroy,
    Disconnect,
    Barrier
};

struct Fence
{
    bool Done = false;
    HRESULT Result = S_OK;
};

struct Work
{
    Operation Kind;
    WCHAR Id[56] = {};
    WCHAR Group[64] = {};
    float Gain = 0;
    bool Flag = false;
    GUID Context = {};
    int Old = 0;
    int Next = 0;
    Microsoft::WRL::ComPtr<IAudioSessionInfo> Session;
    Microsoft::WRL::ComPtr<IAudioStreamInfo> Stream;
    Fence *Completion = nullptr;

    explicit Work(Operation kind) :
        Kind(kind)
    {
    }
};

bool ValidId(PCWSTR id)
{
    return id && *id && wcsnlen(id, 56) < 56;
}

HRESULT RequireSuccess(HRESULT hr)
{
    return hr == S_OK || FAILED(hr) ? hr : E_UNEXPECTED;
}

HRESULT Save(VolumeBackend& backend, const CEndpointVolumeContext& endpoint)
{
    BYTE bytes[256];
    size_t size;
    const HRESULT hr = endpoint.SerializeVolumeGroups(bytes, sizeof(bytes), size);
    if (FAILED(hr))
    {
        return hr;
    }

    return RequireSuccess(backend.Persist(endpoint.Id(), bytes, size));
}
}

struct VolumeHost::State
{
    State(CategoryTable categories, Clock clock) :
        Manager(categories),
        Sessions(Manager),
        Time(clock)
    {
    }

    std::mutex Lock;
    std::condition_variable Wake;
    std::list<Work> Queue;
    std::thread Worker;
    bool Started = false;
    bool Accepting = false;
    HRESULT Error = S_OK;
    std::shared_ptr<const CVolumeManager> Current;
    VolumeReader Visible;

    //
    // Once Start returns, only the worker accesses the following state.
    //
    CVolumeManager Manager;
    VolumeSessions Sessions;
    Clock Time;
    VolumeBackend *Backend = nullptr;
    std::wstring Default;
    WCHAR Route[56] = {};
    WCHAR Repair[56] = {};
    VolumeChange Incomplete;
    bool HardwareOrigin = false;
    bool Connected = false;
    bool Ready = false;

    ULONGLONG Now() const
    {
        return Time ? Time() : GetTickCount64();
    }

    void Record(HRESULT hr)
    {
        std::lock_guard<std::mutex> guard(Lock);
        if (FAILED(hr) && SUCCEEDED(Error))
        {
            Error = hr;
        }
    }

    void Hide()
    {
        std::lock_guard<std::mutex> guard(Lock);
        Current.reset();
    }

    HRESULT Enqueue(Work&& work)
    {
        //
        // Allocate before taking the lock. A refused entry may release both interfaces.
        //
        std::list<Work> add;
        try
        {
            add.push_back(std::move(work));
        }
        catch (const std::bad_alloc&)
        {
            return E_OUTOFMEMORY;
        }

        auto& next = add.front();
        {
            std::lock_guard<std::mutex> guard(Lock);
            const bool request = next.Kind == Operation::Gain || next.Kind == Operation::Mute;
            if (!Accepting || ((request || next.Kind == Operation::Call) && !Current))
            {
                return request || next.Kind == Operation::Call ? E_NOTIMPL : E_UNEXPECTED;
            }

            if (request)
            {
                if (!Visible.FindGroup(next.Id, next.Group))
                {
                    return E_INVALIDARG;
                }

                //
                // The last adjacent request wins. Never coalesce across another operation
                // (especially a removal, mute, hardware change or flush).
                //
                if (next.Kind == Operation::Gain && !Queue.empty())
                {
                    auto& tail = Queue.back();
                    if (tail.Kind == Operation::Gain &&
                        !wcscmp(next.Id, tail.Id) && !wcscmp(next.Group, tail.Group))
                    {
                        tail.Gain = next.Gain;
                        return S_OK;
                    }
                }
            }

            if (next.Kind == Operation::Rescan)
            {
                Current.reset();
                if (!Queue.empty() && Queue.back().Kind == Operation::Rescan)
                {
                    return S_OK;
                }
            }

            Queue.splice(Queue.end(), add);
        }

        Wake.notify_all();
        return S_OK;
    }

    //
    // Expose the new policy only after the backend returns the same packet and the reader
    // accepts it. A pending rescan supersedes this snapshot.
    //
    HRESULT Verify()
    {
        BYTE packet[ContextBytes], readback[ContextBytes] = {};
        HRESULT hr = Manager.SerializeEVC(Default.c_str(), packet);
        if (hr != S_OK)
        {
            Hide();
            return hr;
        }

        auto snapshot = std::make_shared<const CVolumeManager>(Manager);
        hr = RequireSuccess(Backend->Publish(packet));
        if (SUCCEEDED(hr))
        {
            hr = RequireSuccess(Backend->Read(readback));
        }

        VolumeReader reader;
        if (SUCCEEDED(hr))
        {
            if (memcmp(packet, readback, sizeof(packet)) != 0)
            {
                return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            }

            hr = RequireSuccess(reader.UpdateCtxVolumeState(readback, sizeof(readback)));
        }

        if (SUCCEEDED(hr))
        {
            std::lock_guard<std::mutex> guard(Lock);
            if (Accepting && std::none_of(Queue.begin(), Queue.end(), [](const Work& item)
            {
                return item.Kind == Operation::Rescan;
            }))
            {
                Current = std::move(snapshot);
                Visible = std::move(reader);
            }
        }

        return hr;
    }

    HRESULT Apply(const CEndpointVolumeContext& endpoint, const VolumeChange& change)
    {
        HRESULT hr = S_OK;
        if (change.SetEndpoint)
        {
            hr = RequireSuccess(Backend->SetMaster(endpoint.Id(), change.Master));
        }

        if (SUCCEEDED(hr) && change.SetTelephony)
        {
            hr = RequireSuccess(Backend->SetTelephony(endpoint.Id(), change.Master));
        }

        if (SUCCEEDED(hr) && change.Persist)
        {
            hr = Save(*Backend, endpoint);
        }

        return hr;
    }

    HRESULT Scan()
    {
        Ready = false;
        Hide();

        std::vector<VolumeDevice> devices;
        std::wstring preferred;
        HRESULT hr = RequireSuccess(Backend->Snapshot(devices, preferred));
        if (FAILED(hr))
        {
            return hr;
        }

        //
        // Preflight all device properties and the combined packet before the first write.
        //
        CVolumeManager next(Manager.m_categories);
        std::vector<VolumeChange> changes(devices.size());
        for (size_t i = 0; i < devices.size(); ++i)
        {
            const auto& d = devices[i];
            if (d.Id.size() >= 56 || d.Id.find(L'\0') != std::wstring::npos || !ValidGain(d.Gain))
            {
                return E_INVALIDARG;
            }

            hr = next.AddEndpoint(d.Id.c_str(), d.Name.c_str(), &d.ContainerId);
            if (FAILED(hr))
            {
                return hr;
            }

            auto& target = next.m_endpoints.back();
            auto old = Manager.FindEndpoint(target.Id());
            if (old && old->m_count == target.m_count)
            {
                //
                // Keep the existing groups across a change of default device
                // or friendly name.
                //
                for (size_t g = 0; g < target.m_count; ++g)
                {
                    target.m_groups[g] = old->m_groups[g];
                }

                target.m_master = old->m_master;
                target.m_calls = old->m_calls;

                if (!wcscmp(target.Id(), Repair))
                {
                    //
                    // SetMaster, telephony and property storage are separate operations.
                    // Reconcile a partial write before advertising support again. Preserve
                    // any intervening hardware adjustment on a single-group endpoint.
                    //
                    auto& fix = changes[i];
                    if (target.m_count == 1 && (HardwareOrigin || d.Gain != Incomplete.Master))
                    {
                        target.OnEndpointVolumeChanged(GUID_NULL, d.Gain, d.Muted, fix);
                    }
                    else
                    {
                        fix.Master = target.Master();
                        fix.SetEndpoint = Incomplete.SetEndpoint &&
                                          d.Gain == Incomplete.Master && d.Gain != fix.Master;
                        fix.SetTelephony = Incomplete.SetTelephony && target.m_calls;
                        fix.Persist = Incomplete.Persist;
                    }
                }

                continue;
            }

            hr = target.LoadPersistedVolumeContextForEndpoint(d.Saved.empty() ? nullptr : d.Saved.data(),
                                                             d.Saved.size(), d.Gain, d.Muted, changes[i]);
            if (FAILED(hr))
            {
                return hr;
            }
        }

        BYTE check[ContextBytes];
        hr = next.SerializeEVC(preferred.c_str(), check);
        if (FAILED(hr))
        {
            return hr;
        }

        for (auto it = Manager.m_endpoints.begin(); it != Manager.m_endpoints.end(); )
        {
            const auto& old = *it++;
            const auto replacement = next.FindEndpoint(old.Id());
            if (!replacement || replacement->m_count != old.m_count)
            {
                if (!wcscmp(Route, old.Id()))
                {
                    Route[0] = 0;
                }

                Sessions.RemoveEndpoint(old.Id());
            }
        }

        size_t index = 0;
        for (const auto& ep : next.m_endpoints)
        {
            hr = Apply(ep, changes[index++]);
            if (FAILED(hr))
            {
                return hr;
            }
        }

        Manager.m_endpoints.swap(next.m_endpoints);
        Default.swap(preferred);
        Repair[0] = 0;

        hr = Sessions.AttachWaiting(Now());
        if (FAILED(hr))
        {
            return hr;
        }

        Ready = true;
        hr = Verify();
        if (hr == S_OK)
        {
            VolumeChange change;
            change.RecalculateRender = true;
            Record(Sessions.Refresh(change, Now()));
        }

        return hr;
    }

    HRESULT RouteCall(const Work& item, ULONGLONG now)
    {
        const bool same = wcscmp(Route, item.Id) == 0;
        if (same == item.Flag)
        {
            //
            // Ignore a duplicate start or a stale stop after a route change.
            //
            return S_FALSE;
        }

        auto next = item.Flag ? Manager.FindEndpoint(item.Id) : nullptr;
        if (item.Flag && !next)
        {
            return S_FALSE;
        }

        if (auto old = Manager.FindEndpoint(Route))
        {
            old->OnCellularCallStateChanged(false);
            old->HandleStreamStateChanged(3, 0, false, now);
        }

        Route[0] = 0;
        if (next)
        {
            next->OnCellularCallStateChanged(true);
            next->HandleStreamStateChanged(3, 0, true, now);
            wcscpy_s(Route, item.Id);
        }

        return S_OK;
    }

    //
    // Apply changes to a private copy. If the device accepts only part of the change, save
    // enough state to reconcile the endpoint on the next scan.
    //
    HRESULT Edit(const Work& item, VolumeChange& change)
    {
        auto ep = Manager.FindEndpoint(item.Id);
        if (!ep || !Ready)
        {
            return S_FALSE;
        }

        auto updated = *ep;
        HRESULT hr;
        if (item.Kind == Operation::Hardware)
        {
            hr = updated.OnEndpointVolumeChanged(item.Context, item.Gain, item.Flag, change);
        }
        else if (item.Kind == Operation::Mute)
        {
            hr = updated.VolumeGroupMuteChanged(item.Group, item.Flag, change);
        }
        else
        {
            hr = updated.UpdateLastRequestedVolumeGroupVolume(item.Group, item.Gain);
            if (SUCCEEDED(hr))
            {
                hr = updated.VolumeGroupVolumeChanged(item.Group, change);
            }
        }

        if (hr != S_OK || (!change.Persist && !change.RecalculateRender))
        {
            return hr == S_OK ? S_FALSE : hr;
        }

        hr = Apply(updated, change);
        if (SUCCEEDED(hr))
        {
            *ep = updated;
        }
        else
        {
            wcscpy_s(Repair, ep->Id());
            Incomplete = change;
            HardwareOrigin = item.Kind == Operation::Hardware;
        }

        return hr;
    }

    HRESULT Dispatch(const Work& item)
    {
        const ULONGLONG now = Now();
        VolumeChange change;
        HRESULT hr = S_FALSE;

        switch (item.Kind)
        {
        case Operation::Rescan:
            return Connected ? Scan() : E_UNEXPECTED;

        case Operation::Call:
            hr = RouteCall(item, now);
            break;

        case Operation::Stream:
            hr = Sessions.OnStreamStateChanged(item.Session.Get(), item.Old, item.Next,
                                               item.Stream.Get(), now, Connected);
            break;

        case Operation::Destroy:
            hr = Sessions.OnStreamDestroy(item.Session.Get(), item.Stream.Get(), now);
            break;

        case Operation::Disconnect:
            Sessions.OnSessionDisconnected(item.Session.Get(), now);
            hr = S_OK;
            break;

        case Operation::Hardware:
        case Operation::Gain:
        case Operation::Mute:
            hr = Edit(item, change);
            break;

        default:
            return E_UNEXPECTED;
        }

        if (hr == S_OK && Ready)
        {
            hr = Verify();
            if (hr == S_OK && change.RecalculateRender)
            {
                //
                // A failed refresh does not invalidate the verified packet. Re-entry must
                // see the new group shares even during the first RecalculateSessionVolume.
                //
                Record(Sessions.Refresh(change, now));
            }
        }

        return hr;
    }

    ULONGLONG Deadline() const
    {
        ULONGLONG due = 0;
        for (const auto& ep : Manager.m_endpoints)
        {
            for (const auto& group : ep.m_groups)
            {
                if (group.Expires && (!due || group.Expires < due))
                {
                    due = group.Expires;
                }
            }
        }

        return due;
    }

    template <typename Action>
    void Run(Action action)
    {
        HRESULT hr;
        try
        {
            hr = action();
        }
        catch (const std::bad_alloc&)
        {
            hr = E_OUTOFMEMORY;
        }
        catch (...)
        {
            hr = E_UNEXPECTED;
        }

        if (FAILED(hr))
        {
            Ready = false;
            Hide();
            Record(hr);
        }
    }

    //
    // Process stream deadlines and queued notifications on the same thread. Drain pending
    // work before releasing the session and device interfaces.
    //
    void Pump(VolumeHost& owner)
    {
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(initialized))
        {
            Run([&]
            {
                const HRESULT hr = RequireSuccess(Backend->Start(owner));
                Connected = SUCCEEDED(hr);
                return Connected ? Scan() : hr;
            });
        }
        else
        {
            Record(initialized);
        }

        for (;;)
        {
            const ULONGLONG due = Deadline();
            const ULONGLONG now = Now();
            if (due && now >= due)
            {
                for (auto& endpoint : Manager.m_endpoints)
                {
                    endpoint.OnEPCtxVolumeReevalGracePeriodExpired(now);
                }

                if (Ready)
                {
                    Run([&]
                    {
                        return Verify();
                    });
                }

                continue;
            }

            std::list<Work> pending;
            {
                std::unique_lock<std::mutex> guard(Lock);
                if (Queue.empty())
                {
                    if (!Accepting)
                    {
                        break;
                    }

                    if (due)
                    {
                        Wake.wait_for(guard, std::chrono::milliseconds(due - now));
                    }
                    else
                    {
                        Wake.wait(guard);
                    }

                    continue;
                }

                if (auto fence = Queue.front().Completion)
                {
                    if (due)
                    {
                        //
                        // The injected clock may have advanced since the top of the loop.
                        // The worker is the sole consumer. Never call the clock under Lock.
                        //
                        guard.unlock();
                        const ULONGLONG atFence = Now();
                        if (atFence >= due)
                        {
                            continue;
                        }

                        guard.lock();
                    }

                    fence->Result = Error;
                    Error = S_OK;
                    fence->Done = true;
                    Queue.pop_front();
                    Wake.notify_all();
                    continue;
                }

                pending.splice(pending.end(), Queue, Queue.begin());
            }

            Run([&]
            {
                return Dispatch(pending.front());
            });
        }

        if (Connected)
        {
            Backend->Stop();
        }

        Sessions.Clear();
        Manager.m_endpoints.clear();

        if (SUCCEEDED(initialized))
        {
            CoUninitialize();
        }
    }
};

VolumeHost::VolumeHost(CategoryTable categories, Clock clock) :
    m_state(new State(categories, clock))
{
}

VolumeHost::~VolumeHost()
{
    Stop();
}

HRESULT VolumeHost::Start(VolumeBackend& backend)
{
    auto& state = *m_state;
    std::lock_guard<std::mutex> guard(state.Lock);
    if (state.Started)
    {
        return E_UNEXPECTED;
    }

    state.Backend = &backend;
    try
    {
        state.Worker = std::thread([&state, this]
        {
            state.Pump(*this);
        });
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    catch (const std::system_error&)
    {
        return HRESULT_FROM_WIN32(ERROR_NO_SYSTEM_RESOURCES);
    }

    state.Started = state.Accepting = true;
    return S_OK;
}

void VolumeHost::Stop()
{
    auto& state = *m_state;
    {
        std::lock_guard<std::mutex> guard(state.Lock);
        state.Accepting = false;
        state.Current.reset();
    }

    state.Wake.notify_all();
    if (state.Worker.joinable())
    {
        state.Worker.join();
    }
}

//
// Wait for the worker to finish all earlier requests and report the first error it recorded.
//
HRESULT VolumeHost::Flush()
{
    auto& state = *m_state;
    if (std::this_thread::get_id() == state.Worker.get_id())
    {
        return E_UNEXPECTED;
    }

    Fence fence;
    Work item(Operation::Barrier);
    item.Completion = &fence;
    const HRESULT hr = state.Enqueue(std::move(item));
    if (FAILED(hr))
    {
        return hr;
    }

    std::unique_lock<std::mutex> guard(state.Lock);
    state.Wake.wait(guard, [&]
    {
        return fence.Done;
    });
    return fence.Result;
}

HRESULT VolumeHost::CompleteSupport(HRESULT desktop, BOOL& supported) const
{
    if (desktop == S_OK && !supported)
    {
        std::lock_guard<std::mutex> guard(m_state->Lock);
        if (m_state->Current)
        {
            supported = TRUE;
        }
    }

    return desktop;
}

//
// Hold a reference to the current snapshot while the client supplies the stream properties.
// The client can reenter the host.
//
HRESULT VolumeHost::CompletePolicy(HRESULT desktop, IAudioStreamPolicyVolumeClient *client,
                                   StreamCategoryPolicyVolumes& volumes) const
{
    std::shared_ptr<const CVolumeManager> snapshot;
    {
        std::lock_guard<std::mutex> guard(m_state->Lock);
        snapshot = m_state->Current;
    }

    return snapshot ? CompleteStreamPolicy(desktop, *snapshot, client, volumes) : desktop;
}

HRESULT VolumeHost::NotifyVolumeGroupVolumeChange(HRESULT desktop, PCWSTR id, PCWSTR group, float gain)
{
    if (desktop != E_NOTIMPL)
    {
        return desktop;
    }

    if (!ValidId(id) || !group || !*group || wcsnlen(group, 64) >= 64 || !ValidGain(gain))
    {
        return E_INVALIDARG;
    }

    Work item(Operation::Gain);
    wcscpy_s(item.Id, id);
    wcscpy_s(item.Group, group);
    item.Gain = gain;
    return m_state->Enqueue(std::move(item));
}

HRESULT VolumeHost::NotifyVolumeGroupMuteChange(HRESULT desktop, PCWSTR id, PCWSTR group, bool mute)
{
    if (desktop != E_NOTIMPL)
    {
        return desktop;
    }

    if (!ValidId(id) || !group || !*group || wcsnlen(group, 64) >= 64)
    {
        return E_INVALIDARG;
    }

    Work item(Operation::Mute);
    wcscpy_s(item.Id, id);
    wcscpy_s(item.Group, group);
    item.Flag = mute;
    return m_state->Enqueue(std::move(item));
}

HRESULT VolumeHost::OnCellularCallStateChanged(HRESULT desktop, unsigned flow, PCWSTR id, int state)
{
    if (desktop != E_NOTIMPL || flow || (state != 0 && state != 1))
    {
        return desktop;
    }

    if (!ValidId(id))
    {
        return E_INVALIDARG;
    }

    Work item(Operation::Call);
    wcscpy_s(item.Id, id);
    item.Flag = state == 1;
    return m_state->Enqueue(std::move(item));
}

HRESULT VolumeHost::OnStreamStateChanged(IAudioSessionInfo *session, int oldState, int newState,
                                         IAudioStreamInfo *stream)
{
    if (!session || !stream || oldState == newState)
    {
        return S_FALSE;
    }

    Work item(Operation::Stream);
    item.Session = session;
    item.Stream = stream;
    item.Old = oldState;
    item.Next = newState;
    return m_state->Enqueue(std::move(item));
}

HRESULT VolumeHost::OnStreamDestroy(IAudioSessionInfo *session, IAudioStreamInfo *stream)
{
    if (!session || !stream)
    {
        return S_FALSE;
    }

    Work item(Operation::Destroy);
    item.Session = session;
    item.Stream = stream;
    return m_state->Enqueue(std::move(item));
}

HRESULT VolumeHost::OnSessionDisconnected(IAudioSessionInfo *session)
{
    if (!session)
    {
        return S_FALSE;
    }

    Work item(Operation::Disconnect);
    item.Session = session;
    return m_state->Enqueue(std::move(item));
}

void VolumeHost::DevicesChanged() noexcept
{
    m_state->Record(m_state->Enqueue(Work(Operation::Rescan)));
}

void VolumeHost::VolumeChanged(PCWSTR id, REFGUID context, float gain, bool mute) noexcept
{
    if (ValidId(id) && ValidGain(gain))
    {
        Work item(Operation::Hardware);
        wcscpy_s(item.Id, id);
        item.Context = context;
        item.Gain = gain;
        item.Flag = mute;
        m_state->Record(m_state->Enqueue(std::move(item)));
    }
}
}
