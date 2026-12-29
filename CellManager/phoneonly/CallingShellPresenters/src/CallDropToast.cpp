/*++

Module Name:

    CallDropToast.cpp

Abstract:

    The toast after a call over Wi-Fi was lost

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <wrl/client.h>
#include "CallDropToast.h"
#include "ResourceText.h"
#include "Text.h"

using Microsoft::WRL::ComPtr;

namespace
{
//
// What the product is made for. 1: a market that says WLAN instead of Wi-Fi.
//
const CLSID CLSID_PalProductFeatures = {
    0x44af8604, 0x94bb, 0x40fe, {0x8b, 0xd0, 0xa8, 0xd7, 0xd3, 0x6b, 0x44, 0xa7}};

struct __declspec(uuid("5d763a3e-3029-4427-b38c-a97814f16ed1")) __declspec(novtable) IPalProductFeatures : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;
    virtual BOOL STDMETHODCALLTYPE IsFeatureEnabled(int feature) = 0;   //  4
};
const int FeatureUsesWlanName = 1;

//
// The notification platform, for programs without a package
//
const CLSID CLSID_ToastPlatform = {
    0x0c9281f9, 0x6da1, 0x4006, {0x87, 0x29, 0xde, 0x6e, 0x6b, 0x61, 0x58, 0x1c}};

struct ToastOptions
{
    DWORD Values[3];
};

struct IToastSender : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Send(PCWSTR package, PCWSTR application, DWORD value3, DWORD value4, PCWSTR xml,
                                           void *value6, void *value7, ToastOptions options, DWORD value10,
                                           DWORD value11, void *value12, void *value13, void *value14, DWORD value15,
                                           DWORD *id) = 0;              //  8
};

struct __declspec(uuid("df8e9480-ca73-448e-b8f0-da000f581428")) __declspec(novtable) IToastPlatform : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetSender(IToastSender **sender) = 0; //  3
};

//
// The folder with the sounds of the phone
//
const KNOWNFOLDERID FOLDERID_PhoneSounds = {
    0xa56d7d3e, 0xa611, 0x46d3, {0x9e, 0x08, 0x13, 0x24, 0x38, 0xb8, 0x45, 0x33}};

const WCHAR ToastXml[] =
    L"<toast><visual><binding template=\"ToastGeneric\"><image placement=\"appLogoOverride\" src=\"%s\"/>"
    L"<text id=\"1\">%s</text><text id=\"2\">%s</text></binding></visual><audio src=\"%s\"/></toast>";

HRESULT GetFileUri(REFKNOWNFOLDERID folder, PCWSTR file, Text *uri)
{
    PWSTR path = nullptr;
    HRESULT hr = SHGetKnownFolderPath(folder, KF_FLAG_CREATE, nullptr, &path);
    if (SUCCEEDED(hr))
    {
        hr = uri->Assign(L"file:///") && uri->Append(path) && uri->Append(file) ? S_OK : E_OUTOFMEMORY;
    }
    CoTaskMemFree(path);
    return hr;
}

HRESULT SendToast(PCWSTR application, PCWSTR xml)
{
    ComPtr<IToastPlatform> platform;
    HRESULT hr = CoCreateInstance(CLSID_ToastPlatform, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&platform));
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<IToastSender> sender;
    hr = platform->GetSender(&sender);
    if (FAILED(hr))
    {
        return hr;
    }
    DWORD id = 0;
    ToastOptions options = {};
    hr = sender->Send(L"NonImmersivePackage", application, 0, 1, xml, nullptr, nullptr, options, 0, 0, nullptr, nullptr,
                      nullptr, 0, &id);
    return FAILED(hr) ? hr : S_OK;
}
}

HRESULT ShowWifiCallDropToast()
{
    Text title;
    HRESULT hr = LoadResourceText(L"IDS_WIFICALLDROP_WARNING_TITLE", &title);
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IPalProductFeatures> features;
    hr = CoCreateInstance(CLSID_PalProductFeatures, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&features));
    if (FAILED(hr))
    {
        return hr;
    }
    PCWSTR bodyName = features->IsFeatureEnabled(FeatureUsesWlanName) ? L"IDS_NO_NETWORK_CONNECTIVITY_WLAN_DIALOG_BODY"
                                                                      : L"IDS_NO_NETWORK_CONNECTIVITY_DIALOG_BODY";
    Text body;
    hr = LoadResourceText(bodyName, &body);
    if (FAILED(hr))
    {
        return hr;
    }
    Text application;
    hr = LoadResourceText(L"IDS_WIFICALLDROP_WARNING_APP_NAME", &application);
    if (FAILED(hr))
    {
        return hr;
    }

    Text sound;
    hr = GetFileUri(FOLDERID_PhoneSounds, L"\\WifiCallDrop.wav", &sound);
    if (FAILED(hr))
    {
        return hr;
    }
    Text picture;
    hr = GetFileUri(FOLDERID_ProgramFilesCommon, L"\\Comms\\ToastIcons\\Warning_306.png", &picture);
    if (FAILED(hr))
    {
        return hr;
    }

    Text xml;
    hr = xml.Format(ToastXml, picture.Get(), title.Get(), body.Get(), sound.Get());
    if (FAILED(hr))
    {
        return hr;
    }
    return SendToast(application.Get(), xml.Get());
}
