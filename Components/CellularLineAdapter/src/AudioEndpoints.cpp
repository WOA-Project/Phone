/*++

Module Name:

    AudioEndpoints.cpp

Abstract:

    Which endpoint of the driver belongs to the default communications device, and which pair of
    endpoints a call uses.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <initguid.h>
#include "AudioInternal.h"
#include <stdio.h>

namespace
{
/*++

Routine Description:

    The topology filter and pin behind a device, as the driver names them in its pair list.

--*/

HRESULT
ReadEndpointId(IMMDevice *device,
               KSTOPOLOGY_ENDPOINTID &id)
{
    IDeviceTopology *endpoint = nullptr;
    IDeviceTopology *adapter = nullptr;
    IConnector *own = nullptr;
    IConnector *other = nullptr;
    IPart *part = nullptr;
    LPWSTR path = nullptr;
    UINT local = 0;
    HRESULT hr = device->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr,
                                  reinterpret_cast<void **>(&endpoint));
    if (SUCCEEDED(hr))
    {
        hr = endpoint->GetConnector(0, &own);
    }
    if (SUCCEEDED(hr))
    {
        hr = own->GetConnectedTo(&other);
    }
    if (SUCCEEDED(hr))
    {
        hr = other->QueryInterface(__uuidof(IPart), reinterpret_cast<void **>(&part));
    }
    if (SUCCEEDED(hr))
    {
        hr = part->GetLocalId(&local);
    }
    if (SUCCEEDED(hr))
    {
        hr = part->GetTopologyObject(&adapter);
    }
    if (SUCCEEDED(hr))
    {
        hr = adapter->GetDeviceId(&path);
    }
    if (SUCCEEDED(hr))
    {
        const WCHAR *name = wcsrchr(path, L'\\');
        ZeroMemory(&id, sizeof(id));
        wcsncpy_s(id.TopologyName, name ? name + 1 : path, _TRUNCATE);
        id.PinId = LOWORD(local);
    }
    CoTaskMemFree(path);
    SafeRelease(adapter);
    SafeRelease(part);
    SafeRelease(other);
    SafeRelease(own);
    SafeRelease(endpoint);
    return hr;
}

} // namespace

/*++

Routine Description:

    The list of render and capture pairs the driver accepts.

--*/

std::vector<KSTOPOLOGY_ENDPOINTIDPAIR>
ReadPairs(HANDLE filter)
{
    std::vector<KSTOPOLOGY_ENDPOINTIDPAIR> pairs;
    const DWORD start = sizeof(KSPROPERTY_DESCRIPTION) + sizeof(KSPROPERTY_MEMBERSHEADER);
    DWORD size = 0;
    KSPROPERTY_DESCRIPTION description = {};
    if (Property(filter, KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR,
                 KSPROPERTY_TYPE_BASICSUPPORT, &description, sizeof(description)) ||
        description.DescriptionSize <= start || description.DescriptionSize > 0x100000)
    {
        return pairs;
    }
    std::vector<BYTE> buffer(description.DescriptionSize);
    if (Property(filter, KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR,
                 KSPROPERTY_TYPE_BASICSUPPORT, buffer.data(), description.DescriptionSize, &size) ||
        size <= start)
    {
        return pairs;
    }
    const KSPROPERTY_MEMBERSHEADER *header = reinterpret_cast<const KSPROPERTY_MEMBERSHEADER *>(
        buffer.data() + sizeof(KSPROPERTY_DESCRIPTION));
    size_t count = min(static_cast<size_t>(header->MembersCount),
                       (size - start) / sizeof(KSTOPOLOGY_ENDPOINTIDPAIR));
    const KSTOPOLOGY_ENDPOINTIDPAIR *first =
        reinterpret_cast<const KSTOPOLOGY_ENDPOINTIDPAIR *>(header + 1);
    pairs.assign(first, first + count);
    return pairs;
}

/*++

Routine Description:

    The default communications devices as a pair.

--*/

HRESULT
ReadDefaultPair(KSTOPOLOGY_ENDPOINTIDPAIR &pair)
{
    IMMDeviceEnumerator *devices = nullptr;
    HRESULT hr =
        CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                         __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&devices));
    for (EDataFlow flow : {eRender, eCapture})
    {
        IMMDevice *device = nullptr;
        if (SUCCEEDED(hr))
        {
            hr = devices->GetDefaultAudioEndpoint(flow, eCommunications, &device);
        }
        if (SUCCEEDED(hr))
        {
            hr = ReadEndpointId(device,
                                flow == eRender ? pair.RenderEndpoint : pair.CaptureEndpoint);
        }
        SafeRelease(device);
    }
    SafeRelease(devices);
    return hr;
}

/*++

Routine Description:

    Sends the pair for the policy to the driver. Returns false if there is none, which is normal
    while Windows changes the render and the capture device one after the other: the call then
    stays where it is. It also stays if the default devices do not belong to the telephony
    driver.

--*/

bool
SelectEndpoint(CallEndpoint policy)
{
    bool done = false;
    std::vector<std::wstring> all;
    KSTOPOLOGY_ENDPOINTIDPAIR wanted = {};
    HRESULT hr = policy == CallEndpointAutomatic ? ReadDefaultPair(wanted) : S_FALSE;
    for (const std::wstring &path : FindTelephonyFilters(false).Topology)
    {
        HANDLE filter = OpenFilter(path);
        if (filter == INVALID_HANDLE_VALUE)
        {
            Log("audio endpoints: %lu", GetLastError());
            continue;
        }
        std::vector<KSTOPOLOGY_ENDPOINTIDPAIR> pairs = ReadPairs(filter);
        int chosen = hr == S_OK
                         ? FindEndpointPair(pairs.data(), static_cast<int>(pairs.size()), wanted)
                         : -1;
        if (policy != CallEndpointAutomatic)
        {
            if (all.empty())
            {
                all = ListFilters();
            }
            std::vector<EndpointPair> choices;
            for (const KSTOPOLOGY_ENDPOINTIDPAIR &pair : pairs)
            {
                choices.push_back({DescribeEndpoint(DeviceOf(path), pair.RenderEndpoint, all),
                                   DescribeEndpoint(DeviceOf(path), pair.CaptureEndpoint, all)});
            }
            chosen = ChooseEndpointPair(choices.data(), static_cast<int>(choices.size()), policy);
        }
        if (chosen >= 0)
        {
            DWORD error =
                Property(filter, KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR,
                         KSPROPERTY_TYPE_SET, &pairs[chosen], sizeof(pairs[chosen]));
            if (error)
            {
                Log("audio endpoints: %lu", error);
            }
            else
            {
                Log("call audio on %.260ls", pairs[chosen].RenderEndpoint.TopologyName);
                done = true;
            }
        }
        CloseHandle(filter);
    }
    return done;
}

void
SetVolume(float level)
{
    for (const std::wstring &path : FindTelephonyFilters(false).Topology)
    {
        HANDLE filter = OpenFilter(path);
        if (filter == INVALID_HANDLE_VALUE)
        {
            continue;
        }

        struct
        {
            KSPROPERTY_DESCRIPTION Description;
            KSPROPERTY_MEMBERSHEADER Members;
            KSPROPERTY_STEPPING_LONG Range;
        } support = {};

        DWORD size = 0;
        bool stepped = !Property(filter, KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_VOLUME,
                                 KSPROPERTY_TYPE_BASICSUPPORT, &support, sizeof(support), &size) &&
                       size >= sizeof(support) && support.Description.PropTypeSet.Id == VT_I4 &&
                       support.Members.MembersFlags == KSPROPERTY_MEMBER_STEPPEDRANGES &&
                       support.Members.MembersCount && support.Range.SteppingDelta;
        LONG value =
            VolumeValue(level, stepped ? support.Range.SteppingDelta : 0,
                        support.Range.Bounds.SignedMinimum, support.Range.Bounds.SignedMaximum);
        //
        // Not every driver has a call volume.
        //
        DWORD error = Property(filter, KSPROPSETID_TelephonyTopology, KSPROPERTY_TELEPHONY_VOLUME,
                               KSPROPERTY_TYPE_SET, &value, sizeof(value));
        if (error)
        {
            Log("call volume %ld: %lu", value, error);
        }
        CloseHandle(filter);
    }
}

/*++

Routine Description:

    A call left over from a service that stopped during it.

--*/

void
ResetExecutor(UINT executor)
{
    HANDLE filter = OpenExecutor(executor);
    if (filter == INVALID_HANDLE_VALUE)
    {
        return;
    }
    KSTELEPHONY_CALLINFO info = {};
    DWORD error = Property(filter, KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLINFO,
                           KSPROPERTY_TYPE_GET, &info, sizeof(info));
    if (!error && info.CallState != TELEPHONY_CALLSTATE_DISABLED)
    {
        KSTELEPHONY_CALLCONTROL control = {info.CallType, TELEPHONY_CALLCONTROLOP_DISABLE};
        error = Property(filter, KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_CALLCONTROL,
                         KSPROPERTY_TYPE_SET, &control, sizeof(control));
        Log("audio executor %u had a call left over: %lu", executor, error);
    }
    CloseHandle(filter);
}

/*++

Routine Description:

    The place of the pair in the list of the driver, or -1.

--*/

int
FindEndpointPair(const KSTOPOLOGY_ENDPOINTIDPAIR *pairs,
                 int count,
                 const KSTOPOLOGY_ENDPOINTIDPAIR &wanted)
{
    auto same = [](const KSTOPOLOGY_ENDPOINTID &a, const KSTOPOLOGY_ENDPOINTID &b)
    {
        return a.PinId == b.PinId &&
               !_wcsnicmp(a.TopologyName, b.TopologyName, ARRAYSIZE(a.TopologyName));
    };
    for (int i = 0; i < count; i++)
    {
        if (same(pairs[i].RenderEndpoint, wanted.RenderEndpoint) &&
            same(pairs[i].CaptureEndpoint, wanted.CaptureEndpoint))
        {
            return i;
        }
    }
    return -1;
}

/*++

Routine Description:

    The place of a pair for an endpoint that the user chose, or -1.

    The old service asked for the default device of role 4 (earpiece), 6 (speaker) or 5 (Bluetooth),
    and Windows ranked the devices for these roles. Later builds have no such ranking, so this one
    is from DefaultDeviceHeuristics of 19041: the bus counts first, then the form factor. As on a
    phone, "earpiece" means the headset while one is plugged in, and every choice falls back to what
    there is.

--*/

int
ChooseEndpointPair(const EndpointPair *pairs,
                   int count,
                   CallEndpoint endpoint)
{
    struct Ranking
    {
        CallEndpoint Endpoint;
        int Render[6], Capture[6]; // by EndpointKind
    };
    //
    // Other, Handset, Speaker, Headset, Microphone, Bluetooth
    //
    static const Ranking rankings[] = {
        {CallEndpointEarpiece, {0x11, 0x14, 0x12, 0x15, 0x11, 0x05}, {0x11, 0x13, 0x11, 0x14, 0x12, 0x04}},
        {CallEndpointSpeaker, {0x11, 0x12, 0x17, 0x14, 0x11, 0x04}, {0x11, 0x11, 0x11, 0x12, 0x14, 0x02}},
        {CallEndpointBluetooth, {0x11, 0x14, 0x12, 0x15, 0x11, 0x35}, {0x11, 0x13, 0x11, 0x14, 0x12, 0x34}},
    };

    int chosen = -1, best = 0;
    for (const Ranking &ranking : rankings)
    {
        for (int i = 0; i < count && ranking.Endpoint == endpoint; i++)
        {
            const Endpoint &render = pairs[i].Render, &capture = pairs[i].Capture;
            const int rank = (ranking.Render[render.Kind] << 8) | ranking.Capture[capture.Kind];
            if (render.Connected && capture.Connected && rank > best)
            {
                chosen = i;
                best = rank;
            }
        }
    }
    return chosen;
}

/*++

Routine Description:

    Level 0 to 1 on the scale of the driver, or 16.16 if it gives none (delta 0).

--*/

LONG
VolumeValue(float level,
            ULONG delta,
            LONG minimum,
            LONG maximum)
{
    if (!delta)
    {
        return static_cast<LONG>(level * 65536.0f);
    }
    double steps = static_cast<ULONG>((static_cast<double>(maximum) - minimum) / delta);
    return static_cast<LONG>(minimum +
                             static_cast<double>(static_cast<ULONG>(steps * level + 0.5)) * delta);
}

/*++

Routine Description:

    For the test: adds a rule that changes nothing (a role mapped to itself), reads it back and
    removes it.

--*/

HRESULT
CheckRoutingRules()
{
    PolicyConfig *policy;
    INT64 cookie = 0;
    DynamicRoutingRule rule = CallSoundRule(), copy = {};
    rule.Role = rule.TargetRole;
    HRESULT hr = CreatePolicyConfig(&policy);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = policy->AddDynamicRoutingRule(&rule, &cookie);
    if (SUCCEEDED(hr))
    {
        policy->Release(); // the rule has to outlive the object
        hr = CreatePolicyConfig(&policy);
        if (FAILED(hr))
        {
            return hr;
        }
        hr = policy->GetDynamicRoutingRule(cookie, &copy);
        if (SUCCEEDED(hr) && memcmp(&rule, &copy, sizeof(rule)))
        {
            hr = E_UNEXPECTED;
        }
        HRESULT removed = policy->RemoveDynamicRoutingRule(cookie);
        if (SUCCEEDED(hr))
        {
            hr = removed;
        }
        if (SUCCEEDED(hr) && SUCCEEDED(policy->GetDynamicRoutingRule(cookie, &copy)))
        {
            hr = E_UNEXPECTED;
        }
    }
    policy->Release();
    return hr;
}
