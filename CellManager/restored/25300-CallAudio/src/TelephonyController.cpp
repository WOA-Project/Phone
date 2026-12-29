/*++

Module Name:

    TelephonyController.cpp

Abstract:

    Talks to the telephony part of the audio driver. Recovered from TelephonyController and
    TelephonyControllerCallInstance of audiosrv.dll 23595.

    One thing is missing: the original also told the resource manager of the audio service
    that a call uses the audio hardware (AcquirePhoneCallResource, EnforceEndpointExclusivity).
    That is inside the audio service, 25300 dropped it there, and nothing outside reaches it.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneCallAudio.h"

namespace
{
HRESULT Property(IKsControl *control, REFGUID set, ULONG id, ULONG flags, void *data, ULONG size)
{
    KSPROPERTY property = {};
    property.Set = set;
    property.Id = id;
    property.Flags = flags;

    ULONG returned;
    return control->KsProperty(&property, sizeof(property), data, size, &returned);
}

//
// The filter behind a part of the device topology
//
HRESULT GetFilter(IMMDeviceEnumerator *enumerator, IPart *part, IKsControl **control)
{
    ComPtr<IDeviceTopology> topology;
    HRESULT hr = part->GetTopologyObject(&topology);
    if (FAILED(hr))
    {
        return hr;
    }

    LPWSTR id;
    hr = topology->GetDeviceId(&id);
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IMMDevice> device;
    hr = enumerator->GetDevice(id, &device);
    CoTaskMemFree(id);
    if (SUCCEEDED(hr))
    {
        hr = device->Activate(__uuidof(IKsControl), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(control));
    }
    return hr;
}
}

//
// The part of the audio adapter an endpoint is connected to
//
HRESULT GetConnectedPart(IMMDevice *device, IPart **part)
{
    ComPtr<IDeviceTopology> topology;
    HRESULT hr = device->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr,
                                  reinterpret_cast<void **>(topology.GetAddressOf()));
    ComPtr<IConnector> connector;
    if (SUCCEEDED(hr))
    {
        hr = topology->GetConnector(0, &connector);
    }
    ComPtr<IConnector> connected;
    if (SUCCEEDED(hr))
    {
        hr = connector->GetConnectedTo(&connected);
    }
    return SUCCEEDED(hr) ? connected.CopyTo(__uuidof(IPart), reinterpret_cast<void **>(part)) : hr;
}

//
// TelephonyControllerCallInstance
//

HRESULT TelephonyControllerCallInstance::CreateInstance(IKsControl *control, const TelephonyInstanceData& data,
                                                        TelephonyControllerCallInstance **instance)
{
    *instance = nullptr;
    ComPtr<TelephonyControllerCallInstance> call;
    call.Attach(new (std::nothrow) TelephonyControllerCallInstance);
    if (call == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    call->m_instance = data.Instance;
    HRESULT hr = call->VerifyAndSetCallType(data);
    if (FAILED(hr))
    {
        return hr;
    }
    call->m_previousType = call->m_type;
    call->m_control = control;

    hr = call->ResetState();
    if (SUCCEEDED(hr))
    {
        *instance = call.Detach();
    }
    return hr;
}

HRESULT TelephonyControllerCallInstance::VerifyAndSetCallType(const TelephonyInstanceData& data)
{
    if (data.Type >= TelephonyTypeCount)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    m_type = static_cast<TELEPHONY_CALLTYPE>(data.Type);
    return S_OK;
}

HRESULT TelephonyControllerCallInstance::HandleCallControl(TELEPHONY_CALLCONTROLOP operation)
{
    KSTELEPHONY_CALLCONTROL control = {m_type, operation};
    return Property(m_control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLCONTROL,
                    KSPROPERTY_TYPE_SET, &control, sizeof(control));
}

//
// Ends a call the driver still has from before.
//
HRESULT TelephonyControllerCallInstance::ResetState()
{
    KSTELEPHONY_CALLINFO info = {};
    const HRESULT hr = Property(m_control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLINFO,
                                KSPROPERTY_TYPE_GET, &info, sizeof(info));
    if (FAILED(hr) || (info.CallState == TELEPHONY_CALLSTATE_DISABLED))
    {
        return hr;
    }

    const TelephonyInstanceData data = {static_cast<ULONG>(info.CallType), m_instance};
    return EndCall(data);
}

HRESULT TelephonyControllerCallInstance::BeginCall(const TelephonyInstanceData& data)
{
    const HRESULT hr = VerifyAndSetCallType(data);
    return SUCCEEDED(hr) ? HandleCallControl(TELEPHONY_CALLCONTROLOP_ENABLE) : hr;
}

HRESULT TelephonyControllerCallInstance::EndCall(const TelephonyInstanceData& data)
{
    const HRESULT hr = VerifyAndSetCallType(data);
    return SUCCEEDED(hr) ? HandleCallControl(TELEPHONY_CALLCONTROLOP_DISABLE) : hr;
}

HRESULT TelephonyControllerCallInstance::ProviderChange(const TelephonyInstanceData& data, ULONG operation)
{
    const TELEPHONY_CALLTYPE type = m_type;
    if ((data.Type >= TelephonyTypeCount) || (operation > TELEPHONY_PROVIDERCHANGEOP_CANCEL))
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }

    KSTELEPHONY_PROVIDERCHANGE change = {static_cast<TELEPHONY_CALLTYPE>(data.Type),
                                         static_cast<TELEPHONY_PROVIDERCHANGEOP>(operation)};
    if (operation == TELEPHONY_PROVIDERCHANGEOP_BEGIN)
    {
        m_previousType = type;
        m_type = change.CallType;
    }
    else if (operation == TELEPHONY_PROVIDERCHANGEOP_CANCEL)
    {
        m_type = m_previousType;
    }

    const HRESULT hr = Property(m_control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_PROVIDERCHANGE,
                                KSPROPERTY_TYPE_SET, &change, sizeof(change));
    if (FAILED(hr))
    {
        m_type = type;
    }
    return hr;
}

//
// To the driver, muting what the other side says is holding the call.
//
HRESULT TelephonyControllerCallInstance::SetRxMute(BOOL mute)
{
    return Property(m_control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLHOLD,
                    KSPROPERTY_TYPE_SET, &mute, sizeof(mute));
}

HRESULT TelephonyControllerCallInstance::GetRxMute(BOOL *mute)
{
    BOOL value = FALSE;
    const HRESULT hr = Property(m_control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLHOLD,
                                KSPROPERTY_TYPE_GET, &value, sizeof(value));
    if (SUCCEEDED(hr))
    {
        *mute = value;
    }
    return hr;
}

HRESULT TelephonyControllerCallInstance::SetTxMute(BOOL mute)
{
    return Property(m_control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_MUTE_TX, KSPROPERTY_TYPE_SET,
                    &mute, sizeof(mute));
}

HRESULT TelephonyControllerCallInstance::GetTxMute(BOOL *mute)
{
    BOOL value = FALSE;
    const HRESULT hr = Property(m_control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_MUTE_TX,
                                KSPROPERTY_TYPE_GET, &value, sizeof(value));
    if (SUCCEEDED(hr))
    {
        *mute = value;
    }
    return hr;
}

//
// TelephonyController
//

TelephonyController::~TelephonyController()
{
    while (m_providers != nullptr)
    {
        Provider *provider = m_providers;
        m_providers = provider->Next;
        delete provider;
    }
    delete[] m_pairs;
}

HRESULT TelephonyController::CreateInstance(IMMDeviceEnumerator *enumerator, TelephonyController **controller)
{
    *controller = nullptr;
    ComPtr<TelephonyController> object;
    object.Attach(new (std::nothrow) TelephonyController);
    if (object == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = object->Initialize(enumerator);
    if (SUCCEEDED(hr))
    {
        hr = object->GetSupportedCellularRoutingPairs();
    }
    if (SUCCEEDED(hr))
    {
        hr = object->GetSupportedVolumeStepping();
    }
    if (SUCCEEDED(hr))
    {
        hr = object->ResetCallState();
    }
    if (SUCCEEDED(hr))
    {
        *controller = object.Detach();
    }
    return hr;
}

//
// Each modem connection is an endpoint of its own. All share one topology filter, and behind
// it each has a filter that controls its calls.
//
HRESULT TelephonyController::Initialize(IMMDeviceEnumerator *enumerator)
{
    ComPtr<IMMDeviceCollection> devices;
    HRESULT hr = enumerator->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, &devices);
    UINT count = 0;
    if (SUCCEEDED(hr))
    {
        hr = devices->GetCount(&count);
    }
    for (UINT i = 0; SUCCEEDED(hr) && (i < count); i++)
    {
        ComPtr<IMMDevice> device;
        hr = devices->Item(i, &device);
        if (SUCCEEDED(hr))
        {
            hr = AddProvider(enumerator, device.Get());
        }
    }
    return (SUCCEEDED(hr) && (m_providers == nullptr)) ? HRESULT_FROM_WIN32(ERROR_NOT_FOUND) : hr;
}

HRESULT TelephonyController::AddProvider(IMMDeviceEnumerator *enumerator, IMMDevice *device)
{
    ComPtr<IDeviceTopology> endpoint;
    if (FAILED(device->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void **>(endpoint.GetAddressOf()))))
    {
        return S_OK;
    }

    ComPtr<IPart> part;
    HRESULT hr = GetConnectedPart(device, &part);
    GUID type;
    if (SUCCEEDED(hr))
    {
        hr = part->GetSubType(&type);
    }
    if (FAILED(hr) || (type != KSNODETYPE_TELEPHONY_BIDI))
    {
        return hr;
    }

    if (m_topology == nullptr)
    {
        hr = GetFilter(enumerator, part.Get(), &m_topology);
    }

    ComPtr<IPartsList> outgoing;
    if (SUCCEEDED(hr))
    {
        hr = part->EnumPartsOutgoing(&outgoing);
    }
    ComPtr<IPart> next;
    if (SUCCEEDED(hr))
    {
        hr = outgoing->GetPart(0, &next);
    }
    ComPtr<IConnector> connector;
    if (SUCCEEDED(hr))
    {
        hr = next.As(&connector);
    }
    ComPtr<IConnector> connected;
    if (SUCCEEDED(hr))
    {
        hr = connector->GetConnectedTo(&connected);
    }
    ComPtr<IPart> providerPart;
    if (SUCCEEDED(hr))
    {
        hr = connected.As(&providerPart);
    }
    ComPtr<IKsControl> control;
    if (SUCCEEDED(hr))
    {
        hr = GetFilter(enumerator, providerPart.Get(), &control);
    }
    ULONG id = 0;
    if (SUCCEEDED(hr))
    {
        hr = Property(control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_PROVIDERID,
                      KSPROPERTY_TYPE_GET, &id, sizeof(id));
    }
    if (FAILED(hr))
    {
        return hr;
    }

    Provider **last = &m_providers;
    for (; *last != nullptr; last = &(*last)->Next)
    {
        if ((*last)->Id == id)
        {
            (*last)->Control = control;
            return S_OK;
        }
    }
    *last = new (std::nothrow) Provider{nullptr, id, control};
    return (*last != nullptr) ? S_OK : E_OUTOFMEMORY;
}

//
// The pairs of loudspeaker and microphone the driver can use for a call
//
HRESULT TelephonyController::GetSupportedCellularRoutingPairs()
{
    struct Members
    {
        KSPROPERTY_DESCRIPTION Description;
        KSPROPERTY_MEMBERSHEADER Header;
        KSTOPOLOGY_ENDPOINTIDPAIR Pairs[1];
    };
    const ULONG headerSize = FIELD_OFFSET(Members, Pairs);

    KSPROPERTY_DESCRIPTION description = {};
    HRESULT hr = Property(m_topology.Get(), KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR,
                          KSPROPERTY_TYPE_BASICSUPPORT, &description, sizeof(description));
    if (FAILED(hr))
    {
        return hr;
    }
    if (description.DescriptionSize < headerSize)
    {
        return E_INVALIDARG;
    }

    auto buffer = new (std::nothrow) BYTE[description.DescriptionSize]();
    if (buffer == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = Property(m_topology.Get(), KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR,
                  KSPROPERTY_TYPE_BASICSUPPORT, buffer, description.DescriptionSize);
    if (SUCCEEDED(hr))
    {
        const auto members = reinterpret_cast<const Members *>(buffer);
        const KSPROPERTY_MEMBERSHEADER& header = members->Header;
        const ULONG count = header.MembersCount;
        if ((members->Description.PropTypeSet.Set != KSPROPSETID_TelephonyTopology) ||
            (members->Description.PropTypeSet.Id != KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR) ||
            (members->Description.PropTypeSet.Flags != 0) || (members->Description.MembersListCount != 1) ||
            (members->Description.Reserved != 0) || (header.MembersFlags != KSPROPERTY_MEMBER_VALUES) ||
            (header.MembersSize != sizeof(KSTOPOLOGY_ENDPOINTIDPAIR)) || (count == 0) || (header.Flags != 0) ||
            (count > (description.DescriptionSize - headerSize) / sizeof(KSTOPOLOGY_ENDPOINTIDPAIR)))
        {
            hr = E_INVALIDARG;
        }
        else
        {
            auto pairs = new (std::nothrow) KSTOPOLOGY_ENDPOINTIDPAIR[count];
            if (pairs == nullptr)
            {
                hr = E_OUTOFMEMORY;
            }
            else
            {
                CopyMemory(pairs, members->Pairs, count * sizeof(*pairs));
                delete[] m_pairs;
                m_pairs = pairs;
                m_pairCount = count;
            }
        }
    }
    delete[] buffer;
    return hr;
}

HRESULT TelephonyController::GetSupportedVolumeStepping()
{
    struct Range
    {
        KSPROPERTY_DESCRIPTION Description;
        KSPROPERTY_MEMBERSHEADER Header;
        KSPROPERTY_STEPPING_LONG Stepping;
    };

    KSPROPERTY_DESCRIPTION description = {};
    HRESULT hr = Property(m_topology.Get(), KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_VOLUME,
                          KSPROPERTY_TYPE_BASICSUPPORT, &description, sizeof(description));
    if (FAILED(hr) || (description.DescriptionSize <= sizeof(description)))
    {
        return hr;
    }

    const ULONG size = max(description.DescriptionSize, static_cast<ULONG>(sizeof(Range)));
    auto buffer = new (std::nothrow) BYTE[size]();
    if (buffer == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = Property(m_topology.Get(), KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_VOLUME,
                  KSPROPERTY_TYPE_BASICSUPPORT, buffer, description.DescriptionSize);
    if (SUCCEEDED(hr))
    {
        const auto range = reinterpret_cast<const Range *>(buffer);
        const ULONG channels =
            range->Header.Flags & (KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_MULTICHANNEL | KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_UNIFORM);
        if ((range->Description.PropTypeSet.Set != KSPROPTYPESETID_General) ||
            (range->Description.PropTypeSet.Id != VT_I4) || (range->Description.PropTypeSet.Flags != 0) ||
            (range->Description.MembersListCount == 0) || (range->Description.Reserved != 0) ||
            (range->Description.DescriptionSize < sizeof(Range)) ||
            (range->Header.MembersFlags != KSPROPERTY_MEMBER_STEPPEDRANGES) ||
            (range->Header.MembersSize < sizeof(KSPROPERTY_STEPPING_LONG)) || (range->Header.MembersCount == 0) ||
            ((channels != 0) && (channels != (KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_MULTICHANNEL |
                                              KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_UNIFORM))))
        {
            hr = E_INVALIDARG;
        }
        else
        {
            m_volumeStepping = range->Stepping;
        }
    }
    delete[] buffer;
    return hr;
}

HRESULT TelephonyController::ResetCallState()
{
    HRESULT hr = S_OK;
    for (Provider *provider = m_providers; provider != nullptr; provider = provider->Next)
    {
        KSTELEPHONY_CALLINFO info = {};
        hr = Property(provider->Control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLINFO,
                      KSPROPERTY_TYPE_GET, &info, sizeof(info));
        if (SUCCEEDED(hr) && (info.CallState != TELEPHONY_CALLSTATE_DISABLED))
        {
            KSTELEPHONY_CALLCONTROL control = {info.CallType, TELEPHONY_CALLCONTROLOP_DISABLE};
            hr = Property(provider->Control.Get(), KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLCONTROL,
                          KSPROPERTY_TYPE_SET, &control, sizeof(control));
        }
    }
    return hr;
}

HRESULT TelephonyController::ObtainKsControl(ULONG instance, IKsControl **control)
{
    for (Provider *provider = m_providers; provider != nullptr; provider = provider->Next)
    {
        if (provider->Id == instance)
        {
            return provider->Control.CopyTo(control);
        }
    }
    *control = nullptr;
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT TelephonyController::CreateCallInstance(const TelephonyInstanceData& data,
                                                TelephonyControllerCallInstance **instance)
{
    *instance = nullptr;
    KSTOPOLOGY_ENDPOINTIDPAIR routing;
    HRESULT hr = GetCellularRouting(&routing);
    ComPtr<IKsControl> control;
    if (SUCCEEDED(hr))
    {
        hr = ObtainKsControl(data.Instance, &control);
    }
    return SUCCEEDED(hr) ? TelephonyControllerCallInstance::CreateInstance(control.Get(), data, instance) : hr;
}

bool TelephonyController::IsValidTelephonyInstance(const TelephonyInstanceData& data)
{
    const Provider *provider = m_providers;
    while ((provider != nullptr) && (provider->Id != data.Instance))
    {
        provider = provider->Next;
    }
    return provider != nullptr;
}

HRESULT TelephonyController::GetCellularRouting(KSTOPOLOGY_ENDPOINTIDPAIR *pair)
{
    ZeroMemory(pair, sizeof(*pair));
    return Property(m_topology.Get(), KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR,
                    KSPROPERTY_TYPE_GET, pair, sizeof(*pair));
}

bool TelephonyController::IsValidEndpointPair(const KSTOPOLOGY_ENDPOINTIDPAIR& pair)
{
    auto same = [](const KSTOPOLOGY_ENDPOINTID& a, const KSTOPOLOGY_ENDPOINTID& b)
    {
        return (a.PinId == b.PinId) && (_wcsnicmp(a.TopologyName, b.TopologyName, ARRAYSIZE(a.TopologyName)) == 0);
    };
    for (ULONG i = 0; i < m_pairCount; i++)
    {
        if (same(m_pairs[i].RenderEndpoint, pair.RenderEndpoint) &&
            same(m_pairs[i].CaptureEndpoint, pair.CaptureEndpoint))
        {
            return true;
        }
    }
    return false;
}

//
// A pair the driver does not offer changes nothing.
//
HRESULT TelephonyController::SetCellularRouting(const KSTOPOLOGY_ENDPOINTIDPAIR& pair)
{
    if (!IsValidEndpointPair(pair))
    {
        const HRESULT hr = GetSupportedCellularRoutingPairs();
        if (FAILED(hr) || !IsValidEndpointPair(pair))
        {
            return hr;
        }
    }
    KSTOPOLOGY_ENDPOINTIDPAIR value = pair;
    return Property(m_topology.Get(), KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR,
                    KSPROPERTY_TYPE_SET, &value, sizeof(value));
}

HRESULT TelephonyController::SetCellularVolume(float volume)
{
    const double minimum = m_volumeStepping.Bounds.SignedMinimum;
    const double step = m_volumeStepping.SteppingDelta;
    LONG value = m_volumeStepping.Bounds.SignedMinimum;
    if (m_volumeStepping.SteppingDelta != 0)
    {
        const ULONG steps = static_cast<ULONG>((m_volumeStepping.Bounds.SignedMaximum - minimum) / step);
        value = static_cast<LONG>(static_cast<ULONG>(steps * static_cast<double>(volume) + 0.5) * step + minimum);
    }
    return Property(m_topology.Get(), KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_VOLUME, KSPROPERTY_TYPE_SET,
                    &value, sizeof(value));
}

//
// Each modem connection counts once for each kind of call.
//
HRESULT TelephonyController::GetMaxCallInstanceCount(ULONG *count)
{
    *count = 0;
    for (const Provider *provider = m_providers; provider != nullptr; provider = provider->Next)
    {
        *count += TelephonyTypeCount;
    }
    return S_OK;
}

HRESULT TelephonyController::GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data)
{
    const Provider *provider = m_providers;
    for (ULONG i = index / TelephonyTypeCount; (provider != nullptr) && (i != 0); i--)
    {
        provider = provider->Next;
    }
    if (provider == nullptr)
    {
        return E_INVALIDARG;
    }
    data->Type = index % TelephonyTypeCount;
    data->Instance = provider->Id;
    return S_OK;
}
