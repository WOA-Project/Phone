/*++

Module Name:

    DeviceRank.cpp

Abstract:

    Finds the earpiece, the speaker and the Bluetooth device of a phone. Windows ranked devices
    for these roles until 23595. Recovered from CLocalEndpointDevice::GetRank and
    getRankFromHeuristics of MMDevAPI.dll, and from CDefaultDeviceManager::GetDefaultEndpoint
    of audiosrv.dll.

    The tables with the weights are those of 23595 as well. The roles 4 and 5 of today are
    different ones, so the tables have a place of their own, see CallAudio.inf. A phone can put
    its own next to them, under OEM instead of Default, as before.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneCallAudio.h"
#include <propvarutil.h>
#include <stdio.h>

namespace
{
const WCHAR HeuristicsKey[] =
    L"SOFTWARE\\Classes\\CLSID\\{27f71832-6815-48cb-902a-7a1d891ba962}\\DefaultDeviceHeuristics";

const PROPERTYKEY FormFactorKey = {{0x1da5d803, 0xd492, 0x4edd, {0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e}}, 0};
const PROPERTYKEY JackSubTypeKey = {{0x1da5d803, 0xd492, 0x4edd, {0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e}}, 8};
const PROPERTYKEY CreationTimeKey = {{0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}}, 15};
const PROPERTYKEY IsBluetoothKey = {{0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}}, 16};
const PROPERTYKEY IsUsbKey = {{0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}}, 37};
const PROPERTYKEY EnumeratorNameKey = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 24};
const PROPERTYKEY ArrayGeometryKey = {{0xa1829ea2, 0x27eb, 0x459e, {0x93, 0x5d, 0xb2, 0xfa, 0xd7, 0xb0, 0x77, 0x62}}, 2};
const PROPERTYKEY TelephonyCapableKey = {{0xd43fe3a9, 0xcfdb, 0x4627, {0xb0, 0xe6, 0x6d, 0xb2, 0x76, 0xb8, 0xe5, 0xdb}}, 0};
const PROPERTYKEY FarFieldKey = {{0x8943b373, 0x388c, 0x4395, {0xb5, 0x57, 0xbc, 0x6d, 0xba, 0xff, 0xaf, 0xdb}}, 6};
const PROPERTYKEY KeywordKey = {{0x795270c4, 0xa3c0, 0x4934, {0x8e, 0x8b, 0x05, 0xfa, 0x1a, 0x54, 0x58, 0x8f}}, 40};

const GUID MicrophoneType = {0xdff21be5, 0xf70f, 0x11d0, {0xb9, 0x17, 0x00, 0xa0, 0xc9, 0x22, 0x31, 0x96}};
const GUID MicrophoneArrayType = {0xdff21be6, 0xf70f, 0x11d0, {0xb9, 0x17, 0x00, 0xa0, 0xc9, 0x22, 0x31, 0x96}};

const WCHAR *const FormFactorNames[] = {L"RemoteNetworkDevice", L"Speakers", L"LineLevel", L"Headphones",
                                        L"Microphone", L"Headset", L"Handset", L"UnknownDigitalPassthrough",
                                        L"SPDIF", L"DigitalAudioDisplayDevice", L"UnknownFormFactor"};
const WCHAR *const BusTypeNames[] = {L"HDAUDIO", L"BTHENUM", L"BTHHFENUM", L"USB", L"PCI", L"UnknownBusType"};
const WCHAR *const GenLocNames[] = {L"GenLocPrimaryBox", L"GenLocInternal", L"GenLocSeparate", L"GenLocOther"};
const WCHAR *const GeoLocNames[] = {nullptr, L"GeoLocRear", L"GeoLocFront", L"GeoLocLeft", L"GeoLocRight",
                                    L"GeoLocTop", L"GeoLocBottom", L"GeoLocRearPanel", L"GeoLocRiser",
                                    L"GeoLocInsideMobileLid", L"GeoLocDrivebay", L"GeoLocHDMI",
                                    L"GeoLocOutsideMobileLid", L"GeoLocATAPI", L"GeoLocReserved5",
                                    L"GeoLocReserved6"};
const WCHAR *const SupportNames[] = {L"NotSupport", L"Support"};
const WCHAR *const TelephonyNames[] = {L"NotSupport", L"CellularSupport"};

enum BusType
{
    BusHdAudio = 0,
    BusBluetooth = 1,
    BusHandsFree = 2,
    BusUsb = 3,
    BusPci = 4,
    BusUnknown = 5
};

enum Factor
{
    FactorSubType = 0,
    FactorFormFactor = 1,
    FactorBusType = 2,
    FactorJackDetection = 3,
    FactorGenLocation = 4,
    FactorGeoLocation = 5,
    FactorSubTypeSpecific = 6,
    FactorTelephonyCapable = 7,
    FactorFarField = 8,
    FactorKeyword = 9,
    FactorCount = 10
};

struct DeviceFacts
{
    GUID SubType;
    bool Known[FactorCount];
    ULONG Value[FactorCount]; // not for the sub type
};

struct ExceptionRule
{
    ULONG Index;
    bool Valid;
    ULONG Type;
    ULONG Allowed[FactorCount]; // all bits set: does not matter
    ULONG SubTypeCount;
    GUID *SubTypes;
};

class Property
{
    PROPVARIANT m_value;

public:
    Property(IPropertyStore *store, const PROPERTYKEY& key)
    {
        PropVariantInit(&m_value);
        if (FAILED(store->GetValue(key, &m_value)))
        {
            PropVariantClear(&m_value);
        }
    }

    Property(const Property&) = delete;
    Property& operator=(const Property&) = delete;

    ~Property()
    {
        PropVariantClear(&m_value);
    }

    const PROPVARIANT *operator->() const
    {
        return &m_value;
    }

    const PROPVARIANT& Get() const
    {
        return m_value;
    }

    bool IsTrue() const
    {
        return (m_value.vt == VT_BOOL) && (m_value.boolVal != VARIANT_FALSE);
    }
};

bool ReadDword(HKEY key, LPCWSTR subKey, LPCWSTR name, ULONG *value)
{
    DWORD size = sizeof(*value);
    return RegGetValueW(key, subKey, name, RRF_RT_REG_DWORD, nullptr, value, &size) == ERROR_SUCCESS;
}

//
// Opens the table of a role. What a phone brought itself comes first.
//
HKEY OpenTable(ULONG role, LPCWSTR name, bool needsWeight)
{
    for (LPCWSTR owner : {L"OEM", L"Default"})
    {
        WCHAR path[MAX_PATH];
        swprintf_s(path, L"%s\\%s\\Role_%u\\%s", HeuristicsKey, owner, role, name);

        HKEY key;
        ULONG weight;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &key) == ERROR_SUCCESS)
        {
            if (!needsWeight || ReadDword(key, nullptr, L"WeightFactor", &weight))
            {
                return key;
            }
            RegCloseKey(key);
        }
    }
    return nullptr;
}

//
// GetHeuristicData and GetTargetEntry: how much one fact about the device counts
//
ULONG GetWeight(ULONG role, EDataFlow flow, ULONG factor, const DeviceFacts& facts)
{
    if (!facts.Known[factor])
    {
        return 0;
    }

    WCHAR subType[64];
    LPCWSTR subKey = nullptr;
    LPCWSTR name = nullptr;
    const ULONG value = facts.Value[factor];
    switch (factor)
    {
    case FactorSubType:
        StringFromGUID2(facts.SubType, subType, ARRAYSIZE(subType));
        name = subType;
        break;
    case FactorFormFactor:
        subKey = (flow == eRender) ? L"Render" : L"Capture";
        name = FormFactorNames[value];
        break;
    case FactorBusType:
        name = BusTypeNames[value];
        break;
    case FactorJackDetection:
        name = SupportNames[(value & 2) != 0];
        break;
    case FactorGenLocation:
        name = GenLocNames[value];
        break;
    case FactorGeoLocation:
        name = GeoLocNames[value];
        break;
    case FactorTelephonyCapable:
        name = (value < ARRAYSIZE(TelephonyNames)) ? TelephonyNames[value] : nullptr;
        break;
    default:
        name = SupportNames[value != 0];
        break;
    }
    if (name == nullptr)
    {
        return 0;
    }

    WCHAR table[16];
    swprintf_s(table, L"Factor_%u", factor);
    const HKEY key = OpenTable(role, table, true);
    ULONG weight = 0;
    ULONG points = 0;
    if (key != nullptr)
    {
        if (!ReadDword(key, nullptr, L"WeightFactor", &weight) || !ReadDword(key, subKey, name, &points))
        {
            weight = 0;
        }
        RegCloseKey(key);
    }
    return weight * points;
}

void ExtractExceptionRuleInfo(HKEY key, ExceptionRule *rule)
{
    static const WCHAR *const names[FactorCount] = {nullptr, L"FormFactor", L"BusType", L"JackDetection",
                                                    L"GenLocation", L"GeoLocation", L"SubtypeSpecific",
                                                    L"TelephonyCapable", L"FarfieldCapable", L"KeywordCapable"};
    ULONG rank;
    if (!ReadDword(key, nullptr, L"RankValue", &rank) || !ReadDword(key, nullptr, L"ExceptionType", &rule->Type))
    {
        return;
    }
    for (ULONG i = 1; i < FactorCount; i++)
    {
        WCHAR table[16];
        swprintf_s(table, L"Factor_%u", i);
        if (!ReadDword(key, table, names[i], &rule->Allowed[i]))
        {
            rule->Allowed[i] = MAXDWORD;
        }
    }

    HKEY types;
    const LSTATUS status = RegOpenKeyExW(key, L"Factor_0", 0, KEY_READ, &types);
    if (status == ERROR_FILE_NOT_FOUND)
    {
        rule->Valid = true;
    }
    if (status != ERROR_SUCCESS)
    {
        return;
    }

    DWORD count = 0;
    if (RegQueryInfoKeyW(types, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &count, nullptr, nullptr, nullptr,
                         nullptr) == ERROR_SUCCESS)
    {
        rule->Valid = true;
        rule->SubTypes = (count != 0) ? new (std::nothrow) GUID[count] : nullptr;
        for (DWORD i = 0; (rule->SubTypes != nullptr) && (i < count); i++)
        {
            WCHAR name[40];
            DWORD length = ARRAYSIZE(name);
            if ((RegEnumValueW(types, i, name, &length, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) &&
                SUCCEEDED(CLSIDFromString(name, &rule->SubTypes[rule->SubTypeCount])))
            {
                rule->SubTypeCount++;
            }
        }
    }
    RegCloseKey(types);
}

bool IsMatchedRule(const ExceptionRule& rule, const DeviceFacts& facts)
{
    if (!rule.Valid)
    {
        return false;
    }
    for (ULONG i = 1; i < FactorCount; i++)
    {
        if (!facts.Known[i])
        {
            continue;
        }
        const ULONG value = facts.Value[i];
        const ULONG allowed = rule.Allowed[i];
        bool matches;
        switch (i)
        {
        case FactorJackDetection:
            matches = (allowed & value) != 0;
            break;
        case FactorSubTypeSpecific:
        case FactorFarField:
        case FactorKeyword:
            matches = (allowed == MAXDWORD) || ((value == 0) == (allowed == 0));
            break;
        default:
            matches = ((1u << (value & 31)) & allowed) != 0;
            break;
        }
        if (!matches)
        {
            return false;
        }
    }

    if (!facts.Known[FactorSubType] || (rule.SubTypeCount == 0))
    {
        return true;
    }
    for (ULONG i = 0; i < rule.SubTypeCount; i++)
    {
        if ((rule.SubTypes[i] == GUID_NULL) || (rule.SubTypes[i] == facts.SubType))
        {
            return true;
        }
    }
    return false;
}

//
// GetRankFromExceptionRules: the matching rule with the highest number wins.
//
bool FindExceptionType(ULONG role, const DeviceFacts& facts, ULONG *type)
{
    const HKEY key = OpenTable(role, L"Exceptions", false);
    if (key == nullptr)
    {
        return false;
    }

    bool found = false;
    ULONG best = 0;
    WCHAR name[4];
    DWORD length = ARRAYSIZE(name);
    for (DWORD i = 0; RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_NO_MORE_ITEMS; i++)
    {
        ExceptionRule rule = {};
        rule.Index = wcstoul(name, nullptr, 10);
        HKEY entry;
        if ((length < ARRAYSIZE(name)) && (rule.Index < 255) &&
            (RegOpenKeyExW(key, name, 0, KEY_READ, &entry) == ERROR_SUCCESS))
        {
            ExtractExceptionRuleInfo(entry, &rule);
            RegCloseKey(entry);
            if (IsMatchedRule(rule, facts) && (!found || (rule.Index > best)))
            {
                found = true;
                best = rule.Index;
                *type = rule.Type;
            }
            delete[] rule.SubTypes;
        }
        length = ARRAYSIZE(name);
    }
    RegCloseKey(key);
    return found;
}

ULONG GetRankFromHeuristics(ULONG role, EDataFlow flow, const DeviceFacts& facts)
{
    ULONG base = 0x60000000;
    ULONG type;
    if (FindExceptionType(role, facts, &type))
    {
        switch (type)
        {
        case 0:
            base = 0xa0000000;
            break;
        case 1:
            base = 0x20000000;
            break;
        case 2:
            return 0xd0000000;
        case 3:
            return 0x20000000;
        }
    }

    ULONG sum = 0;
    for (ULONG i = 0; i < FactorCount; i++)
    {
        sum += GetWeight(role, flow, i, facts);
    }
    return base + min(sum, 0x3ffffffful);
}

ULONG GetBusType(IPropertyStore *store, LPCWSTR enumerator)
{
    if (_wcsicmp(enumerator, L"BTHHFENUM") == 0)
    {
        return BusHandsFree;
    }
    if (Property(store, IsBluetoothKey).IsTrue())
    {
        return BusBluetooth;
    }
    if (_wcsicmp(enumerator, L"HDAUDIO") == 0)
    {
        return BusHdAudio;
    }
    if (Property(store, IsUsbKey).IsTrue() || (_wcsicmp(enumerator, L"USB") == 0))
    {
        return BusUsb;
    }
    return (_wcsicmp(enumerator, L"PCI") == 0) ? BusPci : BusUnknown;
}

//
// A microphone array that covers everything around it
//
bool IsWideArray(IPropertyStore *store)
{
    const Property geometry(store, ArrayGeometryKey);
    if ((geometry->vt != (VT_VECTOR | VT_UI1)) || (geometry->caub.pElems == nullptr) || (geometry->caub.cElems < 0x1e))
    {
        return false;
    }
    SHORT angles[2];
    CopyMemory(angles, geometry->caub.pElems + 8, sizeof(angles));
    return (angles[0] == -31416) && (angles[1] == 31416);
}

HRESULT GetFacts(IMMDevice *device, EDataFlow flow, IPropertyStore *store, DeviceFacts *facts)
{
    const Property form(store, FormFactorKey);
    if ((form->vt == VT_UI4) && (LOWORD(form->ulVal) < ARRAYSIZE(FormFactorNames)))
    {
        facts->Known[FactorFormFactor] = true;
        facts->Value[FactorFormFactor] = LOWORD(form->ulVal);
    }

    PROPVARIANT enumerator;
    HRESULT hr = store->GetValue(EnumeratorNameKey, &enumerator);
    if (FAILED(hr))
    {
        return hr;
    }
    if (enumerator.vt == VT_LPWSTR)
    {
        facts->Known[FactorBusType] = true;
        facts->Value[FactorBusType] = GetBusType(store, enumerator.pwszVal);
    }
    PropVariantClear(&enumerator);

    const Property subType(store, JackSubTypeKey);
    facts->Known[FactorSubType] =
        (subType->vt != VT_EMPTY) && SUCCEEDED(PropVariantToGUID(subType.Get(), &facts->SubType));

    ComPtr<IDeviceTopology> topology;
    ComPtr<IConnector> connector;
    ComPtr<IConnector> connected;
    ComPtr<IPart> part;
    hr = device->Activate(__uuidof(IDeviceTopology), CLSCTX_INPROC_SERVER, nullptr,
                          reinterpret_cast<void **>(topology.GetAddressOf()));
    if (SUCCEEDED(hr))
    {
        hr = topology->GetConnector(0, &connector);
    }
    if (SUCCEEDED(hr))
    {
        hr = connector->GetConnectedTo(&connected);
    }
    if (SUCCEEDED(hr))
    {
        hr = connected.As(&part);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IKsJackDescription2> jack2;
    KSJACK_DESCRIPTION2 description2 = {};
    if (SUCCEEDED(part->Activate(CLSCTX_INPROC_SERVER, __uuidof(IKsJackDescription2),
                                 reinterpret_cast<void **>(jack2.GetAddressOf()))) &&
        SUCCEEDED(jack2->GetJackDescription2(0, &description2)))
    {
        facts->Known[FactorJackDetection] = true;
        facts->Value[FactorJackDetection] =
            ((description2.JackCapabilities & JACKDESC2_PRESENCE_DETECT_CAPABILITY) != 0) ? 2 : 1;
    }

    ComPtr<IKsJackDescription> jack;
    KSJACK_DESCRIPTION description = {};
    if (SUCCEEDED(part->Activate(CLSCTX_INPROC_SERVER, __uuidof(IKsJackDescription),
                                 reinterpret_cast<void **>(jack.GetAddressOf()))) &&
        SUCCEEDED(jack->GetJackDescription(0, &description)))
    {
        if (!facts->Known[FactorJackDetection])
        {
            facts->Known[FactorJackDetection] = true;
            facts->Value[FactorJackDetection] = 2;
        }
        facts->Known[FactorGenLocation] = true;
        facts->Value[FactorGenLocation] =
            (static_cast<ULONG>(description.GenLocation) < ARRAYSIZE(GenLocNames)) ? description.GenLocation : 0;
        facts->Known[FactorGeoLocation] = true;
        facts->Value[FactorGeoLocation] =
            (static_cast<ULONG>(description.GeoLocation) < ARRAYSIZE(GeoLocNames)) ? description.GeoLocation : 1;
    }

    //
    // What is plugged in or connected by radio is always noticed.
    //
    const ULONG bus = facts->Value[FactorBusType];
    if (facts->Known[FactorBusType] && ((bus == BusBluetooth) || (bus == BusHandsFree) || (bus == BusUsb)))
    {
        facts->Known[FactorJackDetection] = true;
        facts->Value[FactorJackDetection] = 2;
    }

    if ((flow == eCapture) && facts->Known[FactorSubType] &&
        ((facts->SubType == MicrophoneType) || (facts->SubType == MicrophoneArrayType)))
    {
        facts->Known[FactorSubTypeSpecific] = true;
        facts->Value[FactorSubTypeSpecific] = IsWideArray(store);
    }

    const Property telephony(store, TelephonyCapableKey);
    facts->Known[FactorTelephonyCapable] = true;
    facts->Value[FactorTelephonyCapable] = (telephony->vt == VT_UI4) ? LOWORD(telephony->ulVal) : 0;
    const Property farField(store, FarFieldKey);
    facts->Known[FactorFarField] = true;
    facts->Value[FactorFarField] = (farField->vt == VT_UI4) ? LOWORD(farField->ulVal) : 0;
    facts->Known[FactorKeyword] = true;
    facts->Value[FactorKeyword] = Property(store, KeywordKey).IsTrue();
    return S_OK;
}

ULONG GetRank(IMMDevice *device, EDataFlow flow, IPropertyStore *store, ULONG role)
{
    DeviceFacts facts = {};
    return SUCCEEDED(GetFacts(device, flow, store, &facts)) ? GetRankFromHeuristics(role, flow, facts) : 0;
}
}

//
// The device with the highest rank. With the same rank it is the one Windows learned about last.
//
HRESULT FindEndpointForRole(IMMDeviceEnumerator *enumerator, EDataFlow flow, ULONG role, IMMDevice **device)
{
    *device = nullptr;
    ComPtr<IMMDeviceCollection> devices;
    UINT count = 0;
    HRESULT hr = enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &devices);
    if (SUCCEEDED(hr))
    {
        hr = devices->GetCount(&count);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IMMDevice> best;
    ULONG bestRank = 0;
    FILETIME bestTime = {};
    for (UINT i = 0; i < count; i++)
    {
        ComPtr<IMMDevice> candidate;
        ComPtr<IPropertyStore> store;
        if (FAILED(devices->Item(i, &candidate)) || FAILED(candidate->OpenPropertyStore(STGM_READ, &store)))
        {
            continue;
        }

        FILETIME time = {};
        const Property created(store.Get(), CreationTimeKey);
        if ((created->vt == VT_BLOB) && (created->blob.cbSize == sizeof(SYSTEMTIME)))
        {
            SYSTEMTIME systemTime;
            CopyMemory(&systemTime, created->blob.pBlobData, sizeof(systemTime));
            SystemTimeToFileTime(&systemTime, &time);
        }

        const ULONG rank = GetRank(candidate.Get(), flow, store.Get(), role);
        if ((rank > bestRank) || ((rank == bestRank) && (CompareFileTime(&time, &bestTime) > 0)))
        {
            best = candidate;
            bestRank = rank;
            bestTime = time;
        }
    }
    *device = best.Detach();
    return (*device != nullptr) ? S_OK : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
