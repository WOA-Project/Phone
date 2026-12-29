/*++

Module Name:

    PhoneTopology.cpp

Abstract:

    Commands for the telephony part of the audio driver. Recovered from PhoneTopology of
    audiosrv.dll 23595.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneCallAudio.h"

struct PhoneTopology::Work : WorkItem
{
    ComPtr<PhoneTopology> Topology;
    WorkType Type = WorkEnable;
    TelephonyInstanceData Data = {};
    BOOL Value = FALSE;
    ULONG Operation = 0;
    KSTOPOLOGY_ENDPOINTIDPAIR Routing = {};

    void Process() override
    {
        switch (Type)
        {
        case WorkEnable:
            Topology->DoSetCellularEnable(Data, Value);
            break;
        case WorkProviderChange:
            Topology->DoSetProviderChange(Data, Operation);
            break;
        case WorkHold:
            Topology->DoSetCellularRxMute(Data, Value);
            break;
        case WorkTxMute:
            Topology->DoSetCellularTxMute(Data, Value);
            break;
        case WorkRouting:
            Topology->m_controller->SetCellularRouting(Routing);
            break;
        }
    }
};

PhoneTopology::PhoneTopology()
{
    InitializeCriticalSection(&m_lock);
}

PhoneTopology::~PhoneTopology()
{
    while (m_instances != nullptr)
    {
        Instance *instance = m_instances;
        m_instances = instance->Next;
        delete instance;
    }
    DeleteCriticalSection(&m_lock);
}

HRESULT PhoneTopology::CreateInstance(IMMDeviceEnumerator *enumerator, PhoneTopology **topology)
{
    *topology = nullptr;
    ComPtr<PhoneTopology> object;
    object.Attach(new (std::nothrow) PhoneTopology);
    if (object == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    object->m_queue.Attach(new (std::nothrow) WorkQueue);
    if (object->m_queue == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = TelephonyController::CreateInstance(enumerator, &object->m_controller);
    if (SUCCEEDED(hr))
    {
        hr = object->m_controller->GetCellularRouting(&object->m_routing);
    }
    if (SUCCEEDED(hr))
    {
        *topology = object.Detach();
    }
    return hr;
}

//
// The caller has the lock.
//
ComPtr<TelephonyControllerCallInstance> PhoneTopology::Lookup(ULONG id)
{
    for (Instance *instance = m_instances; instance != nullptr; instance = instance->Next)
    {
        if (instance->Id == id)
        {
            return instance->Call;
        }
    }
    return nullptr;
}

HRESULT PhoneTopology::AddWorkItemToQueue(WorkType type, const TelephonyInstanceData& data, BOOL value, ULONG operation)
{
    auto work = new (std::nothrow) Work;
    if (work != nullptr)
    {
        work->Topology = this;
        work->Type = type;
        work->Data = data;
        work->Value = value;
        work->Operation = operation;
    }
    return m_queue->Add(work);
}

bool PhoneTopology::GetNewestWorkItem(WorkType type, const TelephonyInstanceData& data, BOOL *value)
{
    return m_queue->FindNewest(
        [&](const WorkItem *item)
        {
            const auto work = static_cast<const Work *>(item);
            const bool found = (work->Type == type) && (work->Data.Instance == data.Instance);
            if (found)
            {
                *value = work->Value;
            }
            return found;
        });
}

HRESULT PhoneTopology::DoSetCellularEnable(const TelephonyInstanceData& data, BOOL enable)
{
    if (!enable)
    {
        Lock lock(m_lock);
        for (Instance **link = &m_instances; *link != nullptr; link = &(*link)->Next)
        {
            Instance *instance = *link;
            if (instance->Id == data.Instance)
            {
                *link = instance->Next;
                const HRESULT hr = instance->Call->EndCall(data);
                delete instance;
                return hr;
            }
        }
        return S_OK;
    }

    {
        Lock lock(m_lock);
        if (Lookup(data.Instance) != nullptr)
        {
            return S_OK;
        }
    }

    ComPtr<TelephonyControllerCallInstance> call;
    HRESULT hr = m_controller->CreateCallInstance(data, &call);
    if (FAILED(hr))
    {
        return hr;
    }

    Lock lock(m_lock);
    hr = call->BeginCall(data);
    if (FAILED(hr))
    {
        return hr;
    }
    auto instance = new (std::nothrow) Instance{m_instances, data.Instance, call};
    if (instance == nullptr)
    {
        call->EndCall(data);
        return E_OUTOFMEMORY;
    }
    m_instances = instance;
    return SetCellularRxVolume(m_volume);
}

HRESULT PhoneTopology::DoSetCellularRxMute(const TelephonyInstanceData& data, BOOL mute)
{
    ComPtr<TelephonyControllerCallInstance> call;
    {
        Lock lock(m_lock);
        call = Lookup(data.Instance);
    }
    return (call != nullptr) ? call->SetRxMute(mute) : E_INVALIDARG;
}

HRESULT PhoneTopology::DoSetCellularTxMute(const TelephonyInstanceData& data, BOOL mute)
{
    Lock lock(m_lock);
    const ComPtr<TelephonyControllerCallInstance> call = Lookup(data.Instance);
    return (call != nullptr) ? call->SetTxMute(mute) : E_INVALIDARG;
}

HRESULT PhoneTopology::DoSetProviderChange(const TelephonyInstanceData& data, ULONG operation)
{
    Lock lock(m_lock);
    const ComPtr<TelephonyControllerCallInstance> call = Lookup(data.Instance);
    return (call != nullptr) ? call->ProviderChange(data, operation) : E_INVALIDARG;
}

//
// The driver names an endpoint by the reference string of its topology filter and the pin.
//
HRESULT PhoneTopology::SetActiveEndpoint(EDataFlow flow, IMMDevice *device)
{
    ComPtr<IPart> part;
    HRESULT hr = GetConnectedPart(device, &part);
    UINT pin = 0;
    if (SUCCEEDED(hr))
    {
        hr = part->GetLocalId(&pin);
    }
    ComPtr<IDeviceTopology> topology;
    if (SUCCEEDED(hr))
    {
        hr = part->GetTopologyObject(&topology);
    }
    LPWSTR id = nullptr;
    if (SUCCEEDED(hr))
    {
        hr = topology->GetDeviceId(&id);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    KSTOPOLOGY_ENDPOINTID endpoint = {};
    const WCHAR *name = wcsrchr(id, L'\\');
    name = (name != nullptr) ? name + 1 : id;
    if (wcslen(name) < ARRAYSIZE(endpoint.TopologyName))
    {
        wcscpy_s(endpoint.TopologyName, name);
    }
    else
    {
        hr = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }
    endpoint.PinId = LOWORD(pin);
    CoTaskMemFree(id);
    if (FAILED(hr))
    {
        return hr;
    }

    Lock lock(m_lock);
    KSTOPOLOGY_ENDPOINTID& current = (flow == eRender) ? m_routing.RenderEndpoint : m_routing.CaptureEndpoint;
    if ((current.PinId == endpoint.PinId) &&
        (_wcsnicmp(current.TopologyName, endpoint.TopologyName, ARRAYSIZE(current.TopologyName)) == 0))
    {
        return S_OK;
    }
    current = endpoint;

    auto work = new (std::nothrow) Work;
    if (work != nullptr)
    {
        work->Topology = this;
        work->Type = WorkRouting;
        work->Value = TRUE;
        work->Routing = m_routing;
    }
    return m_queue->Add(work);
}

HRESULT PhoneTopology::SetCellularRxVolume(float volume)
{
    Lock lock(m_lock);
    m_volume = volume;
    m_controller->SetCellularVolume(volume); // a driver without volume still has calls
    return S_OK;
}

//
// A call always starts with sound in both directions.
//
HRESULT PhoneTopology::SetCellularEnable(const TelephonyInstanceData& data, BOOL enable)
{
    if (data.Type >= TelephonyTypeCount)
    {
        return E_INVALIDARG;
    }
    HRESULT hr = AddWorkItemToQueue(WorkEnable, data, enable);
    if (SUCCEEDED(hr) && enable)
    {
        hr = AddWorkItemToQueue(WorkTxMute, data, FALSE);
        if (SUCCEEDED(hr))
        {
            hr = AddWorkItemToQueue(WorkHold, data, FALSE);
        }
    }
    return hr;
}

HRESULT PhoneTopology::GetCellularEnable(const TelephonyInstanceData& data, BOOL *enabled)
{
    if (data.Type >= TelephonyTypeCount)
    {
        return E_INVALIDARG;
    }
    Lock lock(m_lock);
    if (!GetNewestWorkItem(WorkEnable, data, enabled))
    {
        *enabled = (Lookup(data.Instance) != nullptr);
    }
    return S_OK;
}

HRESULT PhoneTopology::SetCellularProviderChange(const TelephonyInstanceData& data, ULONG operation)
{
    BOOL enabled = FALSE;
    HRESULT hr = GetCellularEnable(data, &enabled);
    if (SUCCEEDED(hr))
    {
        hr = enabled ? AddWorkItemToQueue(WorkProviderChange, data, TRUE, operation) : E_INVALIDARG;
    }
    return hr;
}

HRESULT PhoneTopology::GetMute(WorkType type, const TelephonyInstanceData& data, BOOL *mute)
{
    Lock lock(m_lock);
    BOOL enabled = FALSE;
    const HRESULT hr = GetCellularEnable(data, &enabled);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!enabled)
    {
        return E_INVALIDARG;
    }
    if (GetNewestWorkItem(type, data, mute))
    {
        return S_OK;
    }
    const ComPtr<TelephonyControllerCallInstance> call = Lookup(data.Instance);
    if (call == nullptr)
    {
        return E_INVALIDARG;
    }
    return (type == WorkHold) ? call->GetRxMute(mute) : call->GetTxMute(mute);
}

HRESULT PhoneTopology::GetCellularRxMute(const TelephonyInstanceData& data, BOOL *mute)
{
    return GetMute(WorkHold, data, mute);
}

HRESULT PhoneTopology::GetCellularTxMute(const TelephonyInstanceData& data, BOOL *mute)
{
    return GetMute(WorkTxMute, data, mute);
}

HRESULT PhoneTopology::SetCellularRxMute(const TelephonyInstanceData& data, BOOL mute)
{
    BOOL current;
    const HRESULT hr = GetCellularRxMute(data, &current);
    return SUCCEEDED(hr) ? AddWorkItemToQueue(WorkHold, data, mute) : hr;
}

HRESULT PhoneTopology::SetCellularTxMute(const TelephonyInstanceData& data, BOOL mute)
{
    BOOL current;
    const HRESULT hr = GetCellularTxMute(data, &current);
    return SUCCEEDED(hr) ? AddWorkItemToQueue(WorkTxMute, data, mute) : hr;
}

bool PhoneTopology::IsValidTelephonyInstance(const TelephonyInstanceData& data)
{
    return (data.Type < TelephonyTypeCount) && m_controller->IsValidTelephonyInstance(data);
}

HRESULT PhoneTopology::GetCellularEnableSync(const TelephonyInstanceData& data, BOOL *enabled)
{
    Lock lock(m_lock);
    *enabled = (Lookup(data.Instance) != nullptr);
    return S_OK;
}

HRESULT PhoneTopology::GetMuteSync(const TelephonyInstanceData& data, ULONG flow, BOOL *mute)
{
    Lock lock(m_lock);
    BOOL enabled = FALSE;
    const HRESULT hr = GetCellularEnable(data, &enabled);
    if (FAILED(hr))
    {
        return hr;
    }
    const ComPtr<TelephonyControllerCallInstance> call = Lookup(data.Instance);
    if (!enabled || (call == nullptr))
    {
        return E_INVALIDARG;
    }
    return (flow == TelephonyDataFlowRx) ? call->GetRxMute(mute) : call->GetTxMute(mute);
}

HRESULT PhoneTopology::GetMaxCallInstanceCount(ULONG *count)
{
    return m_controller->GetMaxCallInstanceCount(count);
}

HRESULT PhoneTopology::GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data)
{
    return m_controller->GetValidTelephonyInstance(index, data);
}
