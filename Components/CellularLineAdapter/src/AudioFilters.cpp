/*++

Module Name:

    AudioFilters.cpp

Abstract:

    The audio driver: finds the filters with the telephony properties and reads and sets these.
    Any driver that has them will do; they are found by asking, never by name.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <initguid.h>
#include "AudioInternal.h"
#include <stdio.h>

namespace
{
std::wstring
ReferenceOf(const std::wstring &path)
{
    size_t brace = path.rfind(L"#{"),
           slash = brace == std::wstring::npos ? brace : path.find(L'\\', brace);
    return slash == std::wstring::npos ? std::wstring() : path.substr(slash + 1);
}

SRWLOCK g_filterLock = SRWLOCK_INIT;

TelephonyFilters g_filters;

} // namespace

DWORD
SystemProperty(HANDLE filter,
               void *property,
               DWORD propertySize,
               void *value,
               DWORD valueSize,
               DWORD *returned)
{
    OVERLAPPED overlapped = {};
    DWORD bytes = 0;
    overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!overlapped.hEvent)
    {
        return GetLastError();
    }
    DWORD error = 0;
    if (!DeviceIoControl(filter, IOCTL_KS_PROPERTY, property, propertySize, value, valueSize,
                         nullptr, &overlapped))
    {
        error = GetLastError();
    }
    if (!error || error == ERROR_IO_PENDING)
    {
        error = GetOverlappedResult(filter, &overlapped, &bytes, TRUE) ? 0 : GetLastError();
    }
    CloseHandle(overlapped.hEvent);
    if (returned)
    {
        *returned = bytes;
    }
    return error;
}

DWORD
Property(HANDLE filter,
         void *property,
         DWORD propertySize,
         void *value,
         DWORD valueSize,
         DWORD *returned)
{
    return g_audioSystem.Property(filter, property, propertySize, value, valueSize, returned);
}

DWORD
Property(HANDLE filter,
         const GUID &set,
         ULONG id,
         ULONG flags,
         void *value,
         DWORD size,
         DWORD *returned)
{
    KSPROPERTY property = {};
    property.Set = set;
    property.Id = id;
    property.Flags = flags;
    return Property(filter, &property, sizeof(property), value, size, returned);
}

HANDLE
SystemOpenFilter(const std::wstring &path)
{
    return CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                       FILE_FLAG_OVERLAPPED, nullptr);
}

HANDLE
OpenFilter(const std::wstring &path)
{
    return g_audioSystem.OpenFilter(path);
}

/*++

Routine Description:

    An interface path is \\?\<device>#{<category>}\<reference string>.

--*/

std::wstring
DeviceOf(const std::wstring &path)
{
    return path.substr(0, path.rfind(L"#{"));
}

/*++

Routine Description:

    Every audio and topology filter once. Most are registered in several categories.

--*/

std::vector<std::wstring>
SystemListFilters()
{
    static const GUID categories[] = {KSCATEGORY_AUDIO, KSCATEGORY_TOPOLOGY};
    std::vector<std::wstring> result;
    for (GUID category : categories)
    {
        ULONG length = 0;
        if (CM_Get_Device_Interface_List_SizeW(&length, &category, nullptr,
                                               CM_GET_DEVICE_INTERFACE_LIST_PRESENT) ||
            length < 2)
        {
            continue;
        }
        std::vector<WCHAR> list(length);
        if (CM_Get_Device_Interface_ListW(&category, nullptr, list.data(), length,
                                          CM_GET_DEVICE_INTERFACE_LIST_PRESENT))
        {
            continue;
        }
        for (const WCHAR *path = list.data(); *path; path += wcslen(path) + 1)
        {
            bool known = false;
            for (const std::wstring &other : result)
            {
                known = known || (!_wcsicmp(DeviceOf(other).c_str(), DeviceOf(path).c_str()) &&
                                  !_wcsicmp(ReferenceOf(other).c_str(), ReferenceOf(path).c_str()));
            }
            if (!known)
            {
                result.push_back(path);
            }
        }
    }
    return result;
}

std::vector<std::wstring>
ListFilters()
{
    return g_audioSystem.ListFilters();
}

TelephonyFilters
FindTelephonyFilters(bool again)
{
    AcquireSRWLockExclusive(&g_filterLock);
    if (again || g_filters.Control.empty())
    {
        g_filters = TelephonyFilters();
        for (const std::wstring &path : ListFilters())
        {
            HANDLE filter = OpenFilter(path);
            if (filter == INVALID_HANDLE_VALUE)
            {
                continue;
            }
            ULONG id;
            DWORD access = 0;
            if (!Property(filter, KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_PROVIDERID,
                          KSPROPERTY_TYPE_GET, &id, sizeof(id)))
            {
                g_filters.Control.push_back(path);
            }
            if (!Property(filter, KSPROPSETID_TelephonyTopology,
                          KSPROPERTY_TELEPHONY_ENDPOINTIDPAIR, KSPROPERTY_TYPE_BASICSUPPORT,
                          &access, sizeof(access)) &&
                (access & KSPROPERTY_TYPE_SET))
            {
                g_filters.Topology.push_back(path);
            }
            CloseHandle(filter);
        }
        if (g_filters.Control.empty())
        {
            Log("no audio driver with telephony properties");
        }
    }
    TelephonyFilters copy = g_filters;
    ReleaseSRWLockExclusive(&g_filterLock);
    return copy;
}

/*++

Routine Description:

    The wave filter whose provider id is the executor. A driver with a single one serves every
    executor.

--*/

HANDLE
OpenExecutor(UINT executor)
{
    for (int attempt = 0; attempt < 2; attempt++)
    {
        TelephonyFilters filters = FindTelephonyFilters(attempt != 0);
        for (const std::wstring &path : filters.Control)
        {
            ULONG id;
            HANDLE filter = OpenFilter(path);
            if (filter == INVALID_HANDLE_VALUE)
            {
                continue;
            }
            if (!Property(filter, KSPROPSETID_TelephonyControl, KSPROPERTY_TELEPHONY_PROVIDERID,
                          KSPROPERTY_TYPE_GET, &id, sizeof(id)) &&
                (id == executor || (attempt && filters.Control.size() == 1)))
            {
                return filter;
            }
            CloseHandle(filter);
        }
    }
    return INVALID_HANDLE_VALUE;
}

DWORD
SetExecutor(UINT executor,
            ULONG id,
            void *value,
            DWORD size)
{
    HANDLE filter = OpenExecutor(executor);
    DWORD error = ERROR_NOT_FOUND;
    if (filter != INVALID_HANDLE_VALUE)
    {
        error =
            Property(filter, KSPROPSETID_TelephonyControl, id, KSPROPERTY_TYPE_SET, value, size);
        CloseHandle(filter);
    }
    if (error)
    {
        Log("audio executor %u property %lu: %lu", executor, id, error);
    }
    return error;
}

bool
CallType(UINT type,
         TELEPHONY_CALLTYPE &result)
{
    switch (type)
    {
    case 1:
        result = TELEPHONY_CALLTYPE_CIRCUITSWITCHED;
        return true;
    case 2:
        result = TELEPHONY_CALLTYPE_PACKETSWITCHED_LTE;
        return true;
    case 4:
        result = TELEPHONY_CALLTYPE_PACKETSWITCHED_WLAN;
        return true;
    }
    return false;
}

DWORD
CallControl(UINT executor,
            UINT type,
            bool enable)
{
    KSTELEPHONY_CALLCONTROL control = {};
    if (!CallType(type, control.CallType))
    {
        return ERROR_INVALID_PARAMETER;
    }
    control.CallControlOp =
        enable ? TELEPHONY_CALLCONTROLOP_ENABLE : TELEPHONY_CALLCONTROLOP_DISABLE;
    return SetExecutor(executor, KSPROPERTY_TELEPHONY_CALLCONTROL, &control, sizeof(control));
}

DWORD
SetFlag(UINT executor,
        ULONG id,
        BOOL value)
{
    return SetExecutor(executor, id, &value, sizeof(value));
}

/*++

Routine Description:

    What an endpoint is, from the category of its pin, and whether it can be used now.

--*/

Endpoint
DescribeEndpoint(const std::wstring &device,
                 const KSTOPOLOGY_ENDPOINTID &id,
                 const std::vector<std::wstring> &filters)
{
    Endpoint result = {EndpointOther, false};
    WCHAR name[MAX_PATH + 1] = {};
    CopyMemory(name, id.TopologyName, sizeof(id.TopologyName));
    for (const std::wstring &path : filters)
    {
        //
        // The name belongs to the device of the telephony filter.
        //
        if (_wcsicmp(DeviceOf(path).c_str(), device.c_str()) ||
            _wcsicmp(ReferenceOf(path).c_str(), name))
        {
            continue;
        }
        HANDLE filter = OpenFilter(path);
        if (filter == INVALID_HANDLE_VALUE)
        {
            break;
        }
        KSP_PIN property = {};
        property.PinId = id.PinId;
        property.Property.Set = KSPROPSETID_Pin;
        property.Property.Id = KSPROPERTY_PIN_CATEGORY;
        property.Property.Flags = KSPROPERTY_TYPE_GET;
        GUID category = {};
        Property(filter, &property, sizeof(property), &category, sizeof(category));

        struct
        {
            KSMULTIPLE_ITEM Header;
            KSJACK_DESCRIPTION Jacks[8];
        } jacks = {};

        property.Property.Set = KSPROPSETID_Jack;
        property.Property.Id = KSPROPERTY_JACK_DESCRIPTION;
        bool hasJack = !Property(filter, &property, sizeof(property), &jacks, sizeof(jacks)) &&
                       jacks.Header.Count;
        result.Connected = !hasJack; // built in
        for (ULONG i = 0; hasJack && i < jacks.Header.Count && i < ARRAYSIZE(jacks.Jacks); i++)
        {
            result.Connected = result.Connected || jacks.Jacks[i].IsConnected;
        }

        DWORD access = 0;
        if (!Property(filter, KSPROPSETID_BtAudio, KSPROPERTY_ONESHOT_RECONNECT,
                      KSPROPERTY_TYPE_BASICSUPPORT, &access, sizeof(access)))
        {
            result.Kind = EndpointBluetooth;
        }
        else if (category == KSNODETYPE_HANDSET || category == KSNODETYPE_TELEPHONE)
        {
            result.Kind = EndpointHandset;
        }
        else if (category == KSNODETYPE_SPEAKER || category == KSNODETYPE_DESKTOP_SPEAKER ||
                 category == KSNODETYPE_COMMUNICATION_SPEAKER ||
                 category == KSNODETYPE_SPEAKERPHONE_NO_ECHO_REDUCTION)
        {
            result.Kind = EndpointSpeaker;
        }
        else if (category == KSNODETYPE_HEADPHONES || category == KSNODETYPE_HEADSET_SPEAKERS ||
                 category == KSNODETYPE_HEADSET || category == KSNODETYPE_HEADSET_MICROPHONE)
        {
            result.Kind = EndpointHeadset;
        }
        else if (category == KSNODETYPE_MICROPHONE || category == KSNODETYPE_MICROPHONE_ARRAY)
        {
            result.Kind = EndpointMicrophone;
        }
        CloseHandle(filter);
        break;
    }
    return result;
}

/*++

Routine Description:

    For Test.exe audio: what this machine offers.

--*/

void
PrintAudioFilters()
{
    std::vector<std::wstring> all = ListFilters();
    TelephonyFilters telephony = FindTelephonyFilters(true);
    printf("%zu audio filters, %zu with telephony control, %zu with telephony endpoints\n",
           all.size(), telephony.Control.size(), telephony.Topology.size());
    static const char *const kinds[] = {"other",   "earpiece",   "speaker",
                                        "headset", "microphone", "bluetooth"};
    for (const std::wstring &path : all)
    {
        KSTOPOLOGY_ENDPOINTID id = {};
        wcscpy_s(id.TopologyName, ReferenceOf(path).c_str());
        ULONG pins = 0;
        HANDLE filter = OpenFilter(path);
        if (filter != INVALID_HANDLE_VALUE)
        {
            KSP_PIN property = {};
            property.Property.Set = KSPROPSETID_Pin;
            property.Property.Id = KSPROPERTY_PIN_CTYPES;
            property.Property.Flags = KSPROPERTY_TYPE_GET;
            Property(filter, &property.Property, sizeof(property.Property), &pins, sizeof(pins));
            CloseHandle(filter);
        }
        for (id.PinId = 0; id.PinId < pins; id.PinId++)
        {
            Endpoint e = DescribeEndpoint(DeviceOf(path), id, all);
            if (e.Kind != EndpointOther)
            {
                printf("  pin %lu %s %s: %ls\n", id.PinId, kinds[e.Kind],
                       e.Connected ? "ready" : "unplugged", path.c_str());
            }
        }
    }
    KSTOPOLOGY_ENDPOINTIDPAIR current = {};
    HRESULT hr = ReadDefaultPair(current);
    if (FAILED(hr))
    {
        printf("no default communications devices: %08lx\n", hr);
    }
    else
    {
        printf("default communications devices: %.260ls pin %lu, %.260ls pin %lu\n",
               current.RenderEndpoint.TopologyName, current.RenderEndpoint.PinId,
               current.CaptureEndpoint.TopologyName, current.CaptureEndpoint.PinId);
    }
    for (const std::wstring &path : telephony.Topology)
    {
        HANDLE filter = OpenFilter(path);
        if (filter == INVALID_HANDLE_VALUE)
        {
            continue;
        }
        for (const KSTOPOLOGY_ENDPOINTIDPAIR &pair : ReadPairs(filter))
        {
            Endpoint render = DescribeEndpoint(DeviceOf(path), pair.RenderEndpoint, all),
                     capture = DescribeEndpoint(DeviceOf(path), pair.CaptureEndpoint, all);
            printf("  pair %.260ls (%s%s) + %.260ls (%s%s)\n", pair.RenderEndpoint.TopologyName,
                   kinds[render.Kind], render.Connected ? "" : ", unplugged",
                   pair.CaptureEndpoint.TopologyName, kinds[capture.Kind],
                   capture.Connected ? "" : ", unplugged");
        }
        CloseHandle(filter);
    }
}
