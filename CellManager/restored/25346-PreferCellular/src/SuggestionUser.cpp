/*++

Module Name:

    SuggestionUser.cpp

Abstract:

    The user's side of the suggestion: counts what the SIM has used and shows the notification.

Environment:

    User mode, ARM64. As the signed-in user

--*/

#include "Suggestion.h"
#include <roapi.h>
#include <shlwapi.h>
#include <windows.data.xml.dom.h>
#include <windows.networking.connectivity.h>
#include <windows.ui.notifications.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <wrl/wrappers/corewrappers.h>

using namespace ABI::Windows::Data::Xml::Dom;
using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::Foundation::Collections;
using namespace ABI::Windows::Networking::Connectivity;
using namespace ABI::Windows::UI::Notifications;
using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;

namespace
{
//
// The notification comes from the Settings app of Windows, as in the original
//
const WCHAR SettingsApp[] = L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel";
const WCHAR PhoneSettings[] = L"duowoa-phonesettings";

const LONGLONG Day = 24LL * 60 * 60 * 10000000;
const LONGLONG CountedDays = 60;
const DWORD CountLimit = 30000;

using UsageList = IVectorView<NetworkUsage *>;
using UsageCount = IAsyncOperation<UsageList *>;
using UsageCounted = IAsyncOperationCompletedHandler<UsageList *>;

bool HasPhoneSettings()
{
    WCHAR program[MAX_PATH];
    DWORD length = ARRAYSIZE(program);
    return SUCCEEDED(AssocQueryStringW(ASSOCF_IS_PROTOCOL, ASSOCSTR_PROGID, PhoneSettings, nullptr, program, &length));
}

bool IsWlan()
{
    //
    // Some markets call Wi-Fi WLAN
    //
    using GetPolicyInt = int(WINAPI *)(PCWSTR area, PCWSTR policy);
    const HMODULE module = LoadLibraryExW(L"policymanager.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto get = (module != nullptr) ? (GetPolicyInt)GetProcAddress(module, "PolicyManager_GetPolicyInt") : nullptr;
    return (get != nullptr) && (get(L"Wifi", L"WiFiToWlan") != 0);
}

bool BelongsTo(IConnectionProfile *profile, const GUID &interfaceId, PCWSTR provider)
{
    ComPtr<INetworkAdapter> adapter;
    GUID id = {};
    ComPtr<IConnectionProfile> any(profile);
    ComPtr<IConnectionProfile2> cellular;
    ComPtr<IWwanConnectionProfileDetails> details;
    HString home;
    return SUCCEEDED(profile->get_NetworkAdapter(&adapter)) && (adapter != nullptr) &&
           SUCCEEDED(adapter->get_NetworkAdapterId(&id)) && (id == interfaceId) && SUCCEEDED(any.As(&cellular)) &&
           SUCCEEDED(cellular->get_WwanConnectionProfileDetails(&details)) && (details != nullptr) &&
           SUCCEEDED(details->get_HomeProviderId(home.GetAddressOf())) &&
           (wcscmp(home.GetRawBuffer(nullptr), provider) == 0);
}

HRESULT CountUsage(IConnectionProfile *profile, ULONGLONG *bytes)
{
    ComPtr<IConnectionProfile> any(profile);
    ComPtr<IConnectionProfile2> counted;
    HRESULT result = any.As(&counted);
    if (FAILED(result))
    {
        return result;
    }

    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    const DateTime end = {((LONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime};
    const DateTime start = {end.UniversalTime - CountedDays * Day};
    const NetworkUsageStates all = {TriStates_DoNotCare, TriStates_DoNotCare};
    ComPtr<UsageCount> count;
    result = counted->GetNetworkUsageAsync(start, end, DataUsageGranularity_Total, all, &count);
    if (FAILED(result))
    {
        return result;
    }

    Event done(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    HANDLE signal = done.Get();
    const auto handler = Callback<Implements<RuntimeClassFlags<ClassicCom>, UsageCounted, FtmBase>>(
        [signal](UsageCount *, AsyncStatus) {
            SetEvent(signal);
            return S_OK;
        });
    result = (handler != nullptr) ? count->put_Completed(handler.Get()) : E_OUTOFMEMORY;
    if (FAILED(result))
    {
        return result;
    }
    if (WaitForSingleObject(signal, CountLimit) != WAIT_OBJECT_0)
    {
        //
        // The handler may still come, but the program ends after this
        //
        done.Detach();
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }

    ComPtr<UsageList> usages;
    unsigned size = 0;
    result = count->GetResults(&usages);
    if (SUCCEEDED(result))
    {
        result = usages->get_Size(&size);
    }
    for (unsigned i = 0; SUCCEEDED(result) && (i < size); i++)
    {
        ComPtr<INetworkUsage> usage;
        UINT64 sent = 0;
        UINT64 received = 0;
        result = usages->GetAt(i, &usage);
        if (SUCCEEDED(result) && SUCCEEDED(result = usage->get_BytesSent(&sent)) &&
            SUCCEEDED(result = usage->get_BytesReceived(&received)))
        {
            *bytes += sent + received;
        }
    }
    return result;
}

HRESULT CountSim(const GUID &interfaceId, PCWSTR provider, ULONGLONG *bytes)
{
    ComPtr<INetworkInformationStatics> networks;
    ComPtr<IVectorView<ConnectionProfile *>> profiles;
    unsigned size = 0;
    HRESULT result = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_Networking_Connectivity_NetworkInformation).Get(), IID_PPV_ARGS(&networks));
    if (FAILED(result) || FAILED(result = networks->GetConnectionProfiles(&profiles)) ||
        FAILED(result = profiles->get_Size(&size)))
    {
        return result;
    }
    for (unsigned i = 0; SUCCEEDED(result) && (i < size); i++)
    {
        ComPtr<IConnectionProfile> profile;
        result = profiles->GetAt(i, &profile);
        if (SUCCEEDED(result) && BelongsTo(profile.Get(), interfaceId, provider))
        {
            result = CountUsage(profile.Get(), bytes);
        }
    }
    return result;
}

HRESULT Show(const std::wstring &xml)
{
    ComPtr<IInspectable> object;
    ComPtr<IXmlDocumentIO> loader;
    ComPtr<IXmlDocument> document;
    ComPtr<IToastNotificationFactory> factory;
    ComPtr<IToastNotificationManagerStatics> manager;
    ComPtr<IToastNotification> toast;
    ComPtr<IToastNotifier> notifier;
    HRESULT result = RoActivateInstance(HStringReference(RuntimeClass_Windows_Data_Xml_Dom_XmlDocument).Get(), &object);
    if (FAILED(result) || FAILED(result = object.As(&loader)) || FAILED(result = object.As(&document)) ||
        FAILED(result = loader->LoadXml(HStringReference(xml.c_str(), (unsigned)xml.size()).Get())) ||
        FAILED(result = RoGetActivationFactory(
                   HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotification).Get(), IID_PPV_ARGS(&factory))) ||
        FAILED(result = RoGetActivationFactory(
                   HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotificationManager).Get(),
                   IID_PPV_ARGS(&manager))) ||
        FAILED(result = factory->CreateToastNotification(document.Get(), &toast)) ||
        FAILED(result = manager->CreateToastNotifierWithId(HStringReference(SettingsApp).Get(), &notifier)))
    {
        return result;
    }
    return notifier->Show(toast.Get());
}
}

int SuggestAsUser(PCWSTR interfaceId, PCWSTR provider)
{
    GUID id;
    if (FAILED(CLSIDFromString(interfaceId, &id)))
    {
        return ERROR_INVALID_PARAMETER;
    }
    if (!HasPhoneSettings())
    {
        return ERROR_NOT_FOUND; // later, once there is something to open
    }

    RoInitializeWrapper runtime(RO_INIT_MULTITHREADED);
    ULONGLONG bytes = 0;
    HRESULT result = CountSim(id, provider, &bytes);
    if (SUCCEEDED(result) && IsMuchCellular(bytes))
    {
        result = Show(SuggestionXml(IsWlan()));
    }
    return SUCCEEDED(result) ? ERROR_SUCCESS : HRESULT_CODE(result);
}
