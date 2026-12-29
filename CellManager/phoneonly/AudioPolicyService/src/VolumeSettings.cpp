/*++

Module Name:

    VolumeSettings.cpp

Abstract:

    Which volume groups there are, and their stored volumes. onecorepolicymanager\volumemanager.cpp of Phone 18362.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#include "VolumeManager.h"
#include <algorithm>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

const PROPERTYKEY EndpointVolumeGroupVolumeKey = {
    {0x39130de6, 0xc60d, 0x476d, {0x98, 0x29, 0xff, 0x9c, 0x05, 0x52, 0x3c, 0x74}}, 2};

namespace
{
const wchar_t VolumeGroupsKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Audio\\Policy\\VolumeGroups";

//
// Phones asked MMDevAPI for a property store on this key, with functions that desktop does not have. This is what it wrote.
//
const wchar_t SettingsKey[] = L"Software\\Microsoft\\Multimedia\\Audio\\Settings";
const wchar_t GlobalVolumeGroupVolumeName[] = L"{cc18f5f2-3d2d-479c-8a10-20095b19cf9a},2";
struct StoredBlobHeader
{
    ULONG Type; // VT_BLOB
    ULONG Version;
    ULONG Size;
};

const PCWSTR CategoryNames[AudioCategoryCount] = {
    L"Other",       L"ForegroundOnlyMedia", L"BackgroundCapableMedia", L"Communications",    L"Alerts",       L"SoundEffects",
    L"GameEffects", L"GameMedia",           L"GameChat",               L"Speech",            L"Movie",        L"Media",
    L"Ringtone",    L"System",              L"Alarm",                  L"InCallNotification", L"DTMF",        L"CameraShutter",
    L"PersonalAssistant", L"ScreenReader",  L"PushToTalk"};

const PCWSTR ApplicationTypeNames[AudioApplicationTypeCount] = {L"none", L"backgroundaudio"};

//
// Symbols of Segoe MDL2 Assets
//
constexpr WORD GlyphMuted = 0xE74F;
constexpr WORD GlyphUnmuted = 0xE767;
constexpr WORD GlyphMutedVibrateOff = 0xE7ED;
constexpr WORD GlyphMutedVibrateOn = 0xE877;

HRESULT Win32Result(LSTATUS status)
{
    return HRESULT_FROM_WIN32(static_cast<DWORD>(status));
}

class RegistryKey
{
    HKEY m_key = nullptr;

public:
    RegistryKey() = default;
    RegistryKey(const RegistryKey&) = delete;
    RegistryKey& operator=(const RegistryKey&) = delete;
    ~RegistryKey()
    {
        if (m_key != nullptr)
        {
            RegCloseKey(m_key);
        }
    }

    LSTATUS Open(HKEY parent, PCWSTR name)
    {
        return RegOpenKeyExW(parent, name, 0, KEY_READ, &m_key);
    }

    LSTATUS Create(HKEY parent, PCWSTR name)
    {
        return RegCreateKeyExW(parent, name, 0, nullptr, 0, KEY_READ | KEY_SET_VALUE, nullptr, &m_key, nullptr);
    }

    operator HKEY() const
    {
        return m_key;
    }
};

ULONG ReadNumber(HKEY key, PCWSTR name, ULONG defaultValue)
{
    DWORD value;
    DWORD size = sizeof(value);
    return (RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS) ? value : defaultValue;
}

std::wstring ReadText(HKEY key, PCWSTR name)
{
    wchar_t text[256] = {};
    DWORD size = sizeof(text);
    return (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS) ? text : L"";
}

//
// Phones published the reference to the text, which the volume control loaded. The limit is 63 characters, too few for the
// path of a driver package, so this loads the text here. That is in the language of the system, not of the user.
//
std::wstring ReadFriendlyName(HKEY key, PCWSTR defaultName)
{
    wchar_t text[256] = {};
    if ((RegLoadMUIStringW(key, L"FriendlyName", text, sizeof(text), nullptr, 0, nullptr) == ERROR_SUCCESS) &&
        (text[0] != L'\0'))
    {
        return text;
    }
    const std::wstring plain = ReadText(key, L"FriendlyName");
    return (plain.empty() || (plain[0] == L'@')) ? defaultName : plain;
}

template <size_t Count>
ULONG FindName(const PCWSTR (&names)[Count], PCWSTR name)
{
    ULONG i = 0;
    while ((i < Count) && (_wcsicmp(names[i], name) != 0))
    {
        i++;
    }
    return i;
}

//
// Each value is the name of a category, no matter what is in it
//
HRESULT ReadCategories(HKEY key, bool includes, VolumeGroup& group)
{
    auto& categories = group.Streams.Categories;
    std::fill(std::begin(categories), std::end(categories), !includes);
    for (DWORD i = 0;; i++)
    {
        wchar_t name[64];
        DWORD length = ARRAYSIZE(name);
        const LSTATUS status = RegEnumValueW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_NO_MORE_ITEMS)
        {
            return S_OK;
        }
        if (status == ERROR_MORE_DATA)
        {
            return E_INVALIDARG; // longer than any of the names
        }
        if (status != ERROR_SUCCESS)
        {
            return Win32Result(status);
        }
        const ULONG category = FindName(CategoryNames, name);
        if (category == AudioCategoryCount)
        {
            return E_INVALIDARG;
        }
        categories[category] = includes;
    }
}
}

std::shared_ptr<BalanceGroup> VolumeManager::GetBalanceGroup(const std::wstring& name)
{
    for (const auto& balance : m_balanceGroups)
    {
        if (balance->Name == name)
        {
            return balance;
        }
    }
    auto balance = std::make_shared<BalanceGroup>();
    balance->Name = name;
    m_balanceGroups.push_back(balance);
    return balance;
}

HRESULT VolumeManager::ReadVolumeGroup(HKEY parent, PCWSTR name)
{
    if (m_groups.find(name) != m_groups.end())
    {
        return E_INVALIDARG;
    }
    RegistryKey key;
    LSTATUS status = key.Open(parent, name);
    if (status != ERROR_SUCCESS)
    {
        return Win32Result(status);
    }

    RegistryKey included;
    RegistryKey excluded;
    const bool includes = included.Open(key, L"IncludeCategories") == ERROR_SUCCESS;
    const bool excludes = excluded.Open(key, L"IncludeAllCategoriesExcept") == ERROR_SUCCESS;
    if (includes == excludes)
    {
        return E_INVALIDARG;
    }

    const auto group = std::make_shared<VolumeGroup>();
    group->Name = name;
    group->FriendlyName = ReadFriendlyName(key, name);
    group->Priority = (std::min)(ReadNumber(key, L"Priority", 0xFFFF), 0xFFFFul);
    group->Steps = static_cast<WORD>((std::max)(ReadNumber(key, L"Steps", 10), 1ul));
    group->DefaultVolumeStep = (std::min)(ReadNumber(key, L"DefaultVolumeStep", group->Steps), static_cast<ULONG>(group->Steps));
    group->GlyphMuted = static_cast<WORD>(ReadNumber(key, L"Glyph_Muted", GlyphMuted));
    group->GlyphUnmuted = static_cast<WORD>(ReadNumber(key, L"Glyph_Unmuted", GlyphUnmuted));
    group->GlyphMutedVibrateOff = static_cast<WORD>(ReadNumber(key, L"Glyph_MutedVibrateOff", GlyphMutedVibrateOff));
    group->GlyphMutedVibrateOn = static_cast<WORD>(ReadNumber(key, L"Glyph_MutedVibrateOn", GlyphMutedVibrateOn));
    group->DefaultDisplay = ReadNumber(key, L"DefaultDisplay", 0) != 0;
    group->DisplayOnlyWhenActive = ReadNumber(key, L"DisplayOnlyWhenActive", 0) != 0;
    group->ExclusiveDisplayWhenActive = ReadNumber(key, L"ExclusiveDisplayWhenActive", 0) != 0;
    group->IsLinkedToSystemRingerToggle = ReadNumber(key, L"IsLinkedToSystemRingerToggle", 0) != 0;
    group->IsDefaultMediaVolumeGroup = ReadNumber(key, L"IsDefaultMediaVolumeGroup", 0) != 0;
    group->ControlsCellularVolume = ReadNumber(key, L"ControlsCellularVolume", 0) != 0;
    group->UniquePerEndpoint = ReadNumber(key, L"UniquePerEndpoint", 0) != 0;

    const std::wstring applicationType = ReadText(key, L"AudioApplicationType");
    if (!applicationType.empty())
    {
        const ULONG type = FindName(ApplicationTypeNames, applicationType.c_str());
        if (type == AudioApplicationTypeCount)
        {
            return E_INVALIDARG;
        }
        for (ULONG i = 0; i < AudioApplicationTypeCount; i++)
        {
            group->Streams.ApplicationTypes[i] = i == type;
        }
    }

    const std::wstring primary = ReadText(key, L"BalanceGroupPrimary");
    if (!primary.empty())
    {
        const std::shared_ptr<BalanceGroup> balance = GetBalanceGroup(primary);
        balance->Primary = group;
        group->Balance = balance;
    }
    const std::wstring secondary = ReadText(key, L"BalanceGroupSecondary");
    if (!secondary.empty())
    {
        GetBalanceGroup(secondary)->Secondary = group;
    }

    const HRESULT hr = ReadCategories(includes ? included : excluded, includes, *group);
    if (SUCCEEDED(hr))
    {
        m_groups[group->Name] = group;
    }
    return hr;
}

HRESULT VolumeManager::InitializePolicyTable()
{
    RegistryKey key;
    if (key.Open(m_system.MachineKey(), VolumeGroupsKey) != ERROR_SUCCESS)
    {
        //
        // One volume for everything, as on a desktop
        //
        const auto group = std::make_shared<VolumeGroup>();
        group->Name = L"Default";
        group->FriendlyName = L"Endpoint Volume";
        std::fill(std::begin(group->Streams.Categories), std::end(group->Streams.Categories), true);
        group->DefaultDisplay = true;
        group->UniquePerEndpoint = true;
        group->ControlsCellularVolume = true;
        group->GlyphMuted = GlyphMuted;
        group->GlyphUnmuted = GlyphUnmuted;
        group->GlyphMutedVibrateOff = GlyphMutedVibrateOff;
        group->GlyphMutedVibrateOn = GlyphMutedVibrateOn;
        m_groups[group->Name] = group;
        return S_OK;
    }

    for (DWORD i = 0;; i++)
    {
        wchar_t name[256];
        DWORD length = ARRAYSIZE(name);
        const LSTATUS status = RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_NO_MORE_ITEMS)
        {
            break;
        }
        const HRESULT hr = (status == ERROR_SUCCESS) ? ReadVolumeGroup(key, name) : Win32Result(status);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    for (const auto& balance : m_balanceGroups)
    {
        if ((balance->Primary == nullptr) || (balance->Secondary == nullptr))
        {
            return E_INVALIDARG;
        }
    }
    return S_OK;
}

//
// Version, count, and for each group: volume, mute, bytes of the name with its end, name
//
std::vector<BYTE> VolumeManager::SerializeVolumeGroups(const VolumeGroups& groups)
{
    std::vector<BYTE> data;
    const auto add = [&data](const void *value, size_t size) {
        const BYTE *const bytes = static_cast<const BYTE *>(value);
        data.insert(data.end(), bytes, bytes + size);
    };
    const ULONG header[] = {1, static_cast<ULONG>(groups.size())};
    add(header, sizeof(header));
    for (const auto& entry : groups)
    {
        const VolumeGroup& group = *entry.second;
        const ULONG mute = group.Mute;
        const ULONG size = static_cast<ULONG>((group.Name.size() + 1) * sizeof(wchar_t));
        add(&group.Volume, sizeof(group.Volume));
        add(&mute, sizeof(mute));
        add(&size, sizeof(size));
        add(group.Name.c_str(), size);
    }
    return data;
}

//
// Applies what SerializeVolumeGroups wrote
//
HRESULT VolumeManager::DeserializeVolumeGroups(const BYTE *data, ULONG size, PCWSTR endpoint)
{
    const auto read = [&data, &size](void *value, ULONG count) {
        if (count > size)
        {
            return false;
        }
        memcpy(value, data, count);
        data += count;
        size -= count;
        return true;
    };

    ULONG version;
    ULONG count;
    if (!read(&version, sizeof(version)) || !read(&count, sizeof(count)) || (version != 1))
    {
        return E_INVALIDARG;
    }
    for (ULONG i = 0; i < count; i++)
    {
        float volume;
        ULONG mute;
        ULONG nameSize;
        if (!read(&volume, sizeof(volume)) || !read(&mute, sizeof(mute)) || !read(&nameSize, sizeof(nameSize)) ||
            (nameSize < sizeof(wchar_t)) || (nameSize % sizeof(wchar_t) != 0) || (nameSize > size))
        {
            return E_INVALIDARG;
        }
        std::wstring name(nameSize / sizeof(wchar_t), L'\0');
        read(&name[0], nameSize);
        if (name.back() != L'\0')
        {
            return E_INVALIDARG;
        }
        name.pop_back();

        const HRESULT hr = RestoreVolumeGroup(endpoint, name.c_str(), volume, mute != 0);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT VolumeManager::RestoreVolumeGroup(PCWSTR endpoint, PCWSTR group, float volume, bool mute)
{
    UpdateLastRequestedVolumeGroupVolume(endpoint, group, volume);
    bool changed;
    const HRESULT hr = UpdateVolumeForVolumeGroup(endpoint, group, changed, GUID_NULL);
    return FAILED(hr) ? hr : UpdateMuteForVolumeGroup(endpoint, group, mute, changed);
}

HRESULT VolumeManager::PersistPerEndpointVolumeGroupSettings(PCWSTR endpoint)
{
    const EndpointVolumeContext *const context = FindEndpoint(endpoint);
    if (context == nullptr)
    {
        return E_INVALIDARG;
    }
    ComPtr<IMMDevice> device;
    HRESULT hr = m_system.Enumerator()->GetDevice(endpoint, &device);
    ComPtr<IPropertyStore> properties;
    if (SUCCEEDED(hr))
    {
        hr = device->OpenPropertyStore(STGM_WRITE, &properties);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    std::vector<BYTE> data = SerializeVolumeGroups(context->Groups);
    PROPVARIANT value;
    PropVariantInit(&value);
    value.vt = VT_BLOB;
    value.blob.cbSize = static_cast<ULONG>(data.size());
    value.blob.pBlobData = data.data();
    return properties->SetValue(EndpointVolumeGroupVolumeKey, value);
}

HRESULT VolumeManager::PersistGlobalVolumeGroupSettings()
{
    RegistryKey key;
    LSTATUS status = key.Create(m_system.MachineKey(), SettingsKey);
    if (status == ERROR_SUCCESS)
    {
        std::vector<BYTE> data = SerializeVolumeGroups(m_groups);
        const StoredBlobHeader header = {VT_BLOB, 1, static_cast<ULONG>(data.size())};
        const BYTE *const bytes = reinterpret_cast<const BYTE *>(&header);
        data.insert(data.begin(), bytes, bytes + sizeof(header));
        status = RegSetValueExW(key, GlobalVolumeGroupVolumeName, 0, REG_BINARY, data.data(), static_cast<DWORD>(data.size()));
    }
    return Win32Result(status);
}

HRESULT VolumeManager::LoadGlobalVolumeGroupSettings()
{
    RegistryKey key;
    LSTATUS status = key.Open(m_system.MachineKey(), SettingsKey);
    DWORD size = 0;
    if (status == ERROR_SUCCESS)
    {
        status = RegGetValueW(key, nullptr, GlobalVolumeGroupVolumeName, RRF_RT_REG_BINARY, nullptr, nullptr, &size);
    }
    std::vector<BYTE> data(size);
    if (status == ERROR_SUCCESS)
    {
        status = RegGetValueW(key, nullptr, GlobalVolumeGroupVolumeName, RRF_RT_REG_BINARY, nullptr, data.data(), &size);
    }
    if (status != ERROR_SUCCESS)
    {
        return Win32Result(status);
    }

    StoredBlobHeader header;
    if (size < sizeof(header))
    {
        return E_INVALIDARG;
    }
    memcpy(&header, data.data(), sizeof(header));
    if ((header.Type != VT_BLOB) || (header.Size > size - sizeof(header)))
    {
        return E_INVALIDARG;
    }
    return DeserializeVolumeGroups(data.data() + sizeof(header), header.Size, nullptr);
}
