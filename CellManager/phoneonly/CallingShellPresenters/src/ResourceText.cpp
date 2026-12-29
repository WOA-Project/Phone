/*++

Module Name:

    ResourceText.cpp

Abstract:

    The texts of the call window come from the resources of the shell component, which are read with the
    resource manager of the system

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <roapi.h>
#include <windows.applicationmodel.resources.core.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include "ResourceText.h"

using namespace ABI::Windows::ApplicationModel::Resources::Core;
using namespace ABI::Windows::Foundation::Collections;
using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;

namespace
{
const WCHAR ResourcePrefix[] =
    L"ms-resource://ShellComponents.Calling/WindowsInternal.ComposableShell.Experiences.Calling/resources/";

//
// Not in the SDK. Slot 7 gives a resource manager that knows the packages of the system.
//
struct __declspec(uuid("4a8eac58-b652-459d-8de1-239471e8b22b")) __declspec(novtable) IResourceManagerStaticsInternal
    : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;                                      //  6
    virtual HRESULT STDMETHODCALLTYPE GetSystemResourceManager(IResourceManager **manager) = 0; //  7
};

HRESULT OpenResources(IResourceMap **resources)
{
    ComPtr<IResourceManagerStatics> statics;
    HRESULT hr = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_ApplicationModel_Resources_Core_ResourceManager).Get(),
        IID_PPV_ARGS(&statics));
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IResourceManagerStaticsInternal> internalStatics;
    ComPtr<IResourceManager> manager;
    ComPtr<IMapView<HSTRING, ResourceMap*>> maps;
    if (FAILED(hr = statics.As(&internalStatics)) ||
        FAILED(hr = internalStatics->GetSystemResourceManager(&manager)) ||
        FAILED(hr = manager->get_AllResourceMaps(&maps)) ||
        FAILED(hr = maps->Lookup(HStringReference(L"ShellComponents.Calling").Get(), resources)))
    {
        return hr;
    }
    return S_OK;
}

}

HRESULT LoadResourceText(PCWSTR name, Text *text)
{
    ComPtr<IResourceMap> resources;
    // Let the resource manager own the maps. A static COM reference can
    // outlive the thread's XAML manager and the apartment itself.
    HRESULT hr = OpenResources(&resources);
    if (FAILED(hr))
    {
        return hr;
    }

    Text uri;
    if (!uri.Assign(ResourcePrefix) || !uri.Append(name))
    {
        return E_OUTOFMEMORY;
    }
    ComPtr<IResourceCandidate> candidate;
#pragma warning(suppress : 4996) // The original calls this one, although newer code should pass a context
    hr = resources->GetValue(HStringReference(uri.Get(), static_cast<unsigned int>(uri.Length())).Get(), &candidate);
    if (FAILED(hr))
    {
        return hr;
    }

    HString value;
    hr = candidate->get_ValueAsString(value.GetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    return text->Assign(WindowsGetStringRawBuffer(value.Get(), nullptr)) ? S_OK : E_OUTOFMEMORY;
}

HRESULT LoadResourceText(PCWSTR name, HSTRING *text)
{
    Text found;
    HRESULT hr;
    if (FAILED(hr = LoadResourceText(name, &found)) || FAILED(hr = found.CopyTo(text)))
    {
        return hr;
    }
    return S_OK;
}
