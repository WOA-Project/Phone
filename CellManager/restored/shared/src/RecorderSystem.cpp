/*++

Module Name:

    RecorderSystem.cpp

Abstract:

    The parts of Windows the recording of calls uses. Recovered from CallAudioRouting of the
    23595 phone service.

    Calls can only be recorded if the audio driver has a capture endpoint with both sides of
    the call.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallRecorder.h"
#include <cfgmgr32.h>
#include <devicetopology.h>
#include <mmdeviceapi.h>
#include <roapi.h>
#include <shlobj.h>
#include <wrl/wrappers/corewrappers.h>

using Microsoft::WRL::Wrappers::HStringReference;

namespace
{
//
// The kind of pin that has both sides of a call, and the property of its endpoint with the
// number of the modem
//
const GUID NodeTypeBidi = {0x686d7cc0, 0xd903, 0x4258, {0xb4, 0x43, 0x3a, 0x3d, 0x35, 0x80, 0x74, 0x1c}};
const PROPERTYKEY EndpointTelephonyProviderId = {
    {0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}}, 30};
const GUID FolderRecordedCalls = {0x2f8b40c2, 0x83ed, 0x48ee, {0xb3, 0x83, 0xa1, 0xf1, 0x57, 0xec, 0x6f, 0x9a}};

bool IsEqualNodeType(IMMDevice *device, const GUID& type)
{
    ComPtr<IDeviceTopology> topology;
    ComPtr<IConnector> connector, connected;
    ComPtr<IPart> part;
    GUID found;
    return SUCCEEDED(device->Activate(__uuidof(IDeviceTopology), CLSCTX_INPROC_SERVER, nullptr,
                                      reinterpret_cast<void **>(topology.GetAddressOf()))) &&
           SUCCEEDED(topology->GetConnector(0, &connector)) && SUCCEEDED(connector->GetConnectedTo(&connected)) &&
           SUCCEEDED(connected.As(&part)) && SUCCEEDED(part->GetSubType(&found)) && (found == type);
}

class WindowsRecorderSystem : public RecorderSystem
{
public:
    HRESULT FindBidiEndpoint(ULONG executor, bool *found, std::wstring *path) override
    {
        *found = false;
        ComPtr<IMMDeviceEnumerator> enumerator;
        ComPtr<IMMDeviceCollection> devices;
        UINT count = 0;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&enumerator));
        if (SUCCEEDED(hr))
        {
            hr = enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, &devices);
        }
        if (SUCCEEDED(hr))
        {
            hr = devices->GetCount(&count);
        }

        for (UINT i = 0; SUCCEEDED(hr) && !*found && (i < count); i++)
        {
            ComPtr<IMMDevice> device;
            hr = devices->Item(i, &device);
            if (FAILED(hr) || !IsEqualNodeType(device.Get(), NodeTypeBidi))
            {
                continue;
            }

            ComPtr<IPropertyStore> properties;
            PROPVARIANT provider;
            PropVariantInit(&provider);
            hr = device->OpenPropertyStore(STGM_READ, &properties);
            if (SUCCEEDED(hr))
            {
                hr = properties->GetValue(EndpointTelephonyProviderId, &provider);
            }
            *found = SUCCEEDED(hr) && (provider.vt == VT_UI4) && (provider.ulVal == executor);
            PropVariantClear(&provider);

            if (*found && (path != nullptr))
            {
                PWSTR id = nullptr;
                hr = device->GetId(&id);
                if (SUCCEEDED(hr))
                {
                    hr = GetCaptureInterfacePath(id, *path);
                }
                CoTaskMemFree(id);
            }
        }
        return hr;
    }

    HRESULT ActivateInstance(PCWSTR name, REFIID iid, void **object) override
    {
        ComPtr<IInspectable> instance;
        const HRESULT hr =
            RoActivateInstance(HStringReference(name, static_cast<unsigned>(wcslen(name))).Get(), &instance);
        return SUCCEEDED(hr) ? instance.CopyTo(iid, object) : hr;
    }

    HRESULT GetActivationFactory(PCWSTR name, REFIID iid, void **factory) override
    {
        return RoGetActivationFactory(HStringReference(name, static_cast<unsigned>(wcslen(name))).Get(), iid,
                                      factory);
    }

    //
    // The service runs as LocalService, and the folder is in its profile.
    //
    HRESULT GetRecordingFolder(std::wstring& path, ABI::Windows::Storage::IStorageFolder **folder) override
    {
        using CreateStorageItem = HRESULT(WINAPI *)(PCWSTR, DWORD, REFIID, void **);
        static const HMODULE storage =
            LoadLibraryExW(L"windows.storage.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        static const auto createStorageItem =
            (storage != nullptr) ? reinterpret_cast<CreateStorageItem>(
                                       GetProcAddress(storage, "CreateStorageItemFromPath_FullTrustCaller"))
                                 : nullptr;
        if (createStorageItem == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        }

        PWSTR found = nullptr;
        HRESULT hr = SHGetKnownFolderPath(FolderRecordedCalls, KF_FLAG_CREATE, nullptr, &found);
        if (SUCCEEDED(hr))
        {
            hr = createStorageItem(found, 0, IID_PPV_ARGS(folder));
        }
        if (SUCCEEDED(hr))
        {
            path = found;
        }
        CoTaskMemFree(found);
        return hr;
    }
};
}

//
// The original asked the endpoint, over a private interface that changed its identifier until
// 29712. The path is the same. An unplugged endpoint counts as well.
//
HRESULT GetCaptureInterfacePath(PCWSTR endpointId, std::wstring& path)
{
    GUID capture = {0x2eef81be, 0x33fa, 0x4800, {0x96, 0x70, 0x1c, 0xd4, 0x74, 0x97, 0x2c, 0x3f}};
    std::wstring device = std::wstring(L"SWD\\MMDEVAPI\\") + endpointId;
    ULONG size = 0;
    CONFIGRET result =
        CM_Get_Device_Interface_List_SizeW(&size, &capture, device.data(), CM_GET_DEVICE_INTERFACE_LIST_ALL_DEVICES);
    std::wstring list(size, L'\0');
    if ((result == CR_SUCCESS) && (size > 1))
    {
        result = CM_Get_Device_Interface_ListW(&capture, device.data(), list.data(), size,
                                               CM_GET_DEVICE_INTERFACE_LIST_ALL_DEVICES);
    }
    if (result != CR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(CM_MapCrToWin32Err(result, ERROR_NOT_FOUND));
    }
    path = list.c_str(); // the first one
    return path.empty() ? HRESULT_FROM_WIN32(ERROR_NOT_FOUND) : S_OK;
}

std::unique_ptr<RecorderSystem> CreateRecorderSystem()
{
    return std::make_unique<WindowsRecorderSystem>();
}
