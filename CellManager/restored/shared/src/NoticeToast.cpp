/*++

Module Name:

    NoticeToast.cpp

Abstract:

    Shows the toast of a notice to the user who is signed in: CallingSystemDialogAdapter::
    PostNotification and Dismiss of the 23595 phone service.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "DialCodes.h"
#include <roapi.h>
#include <windows.data.xml.dom.h>
#include <windows.ui.notifications.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;
using namespace ABI::Windows::UI::Notifications;
using namespace ABI::Windows::Data::Xml::Dom;

namespace
{
const WCHAR NotifierId[] = L"Windows.SystemToast.Calling.SystemAlertNotification";

class Toast : public NoticeToast
{
public:
    ComPtr<IToastNotifier> Notifier;
    ComPtr<IToastNotification> Notification;

    ~Toast()
    {
        if ((Notifier != nullptr) && (Notification != nullptr))
        {
            Notifier->Hide(Notification.Get());
        }
    }
};

//
// The PhoneUtil.dll of Windows. It is not linked, because another one is beside this module.
//
HRESULT GetUser(ABI::Windows::System::IUser **user)
{
    using Function = HRESULT(STDAPICALLTYPE *)(ABI::Windows::System::IUser **);

    static const HMODULE module = LoadLibraryExW(L"PhoneUtil.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto function = (module != nullptr) ? reinterpret_cast<Function>(reinterpret_cast<void *>(
                                                    GetProcAddress(module, "GetSignedInUserForAppActivation")))
                                              : nullptr;
    if (function == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    const HRESULT hr = function(user);
    return (SUCCEEDED(hr) && (*user == nullptr)) ? E_FAIL : hr;
}

HRESULT Show(const std::wstring& xml, Toast& toast)
{
    ComPtr<ABI::Windows::System::IUser> user;
    HRESULT hr = GetUser(&user);
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IInspectable> instance;
    ComPtr<IXmlDocumentIO> reader;
    ComPtr<IXmlDocument> document;
    hr = RoActivateInstance(HStringReference(RuntimeClass_Windows_Data_Xml_Dom_XmlDocument).Get(), &instance);
    if (SUCCEEDED(hr))
    {
        hr = instance.As(&reader);
    }
    if (SUCCEEDED(hr))
    {
        hr = reader->LoadXml(HStringReference(xml.c_str(), static_cast<UINT>(xml.size())).Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = reader.As(&document);
    }

    ComPtr<IToastNotificationFactory> factory;
    if (SUCCEEDED(hr))
    {
        hr = RoGetActivationFactory(HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotification).Get(),
                                    IID_PPV_ARGS(&factory));
    }
    if (SUCCEEDED(hr))
    {
        hr = factory->CreateToastNotification(document.Get(), &toast.Notification);
    }

    ComPtr<IToastNotificationManagerStatics4> manager;
    ComPtr<IToastNotificationManagerForUser> managerForUser;
    if (SUCCEEDED(hr))
    {
        hr = RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_UI_Notifications_ToastNotificationManager).Get(),
            IID_PPV_ARGS(&manager));
    }
    if (SUCCEEDED(hr))
    {
        hr = manager->GetForUser(user.Get(), &managerForUser);
    }
    if (SUCCEEDED(hr))
    {
        hr = managerForUser->CreateToastNotifierWithId(HStringReference(NotifierId).Get(), &toast.Notifier);
    }
    return SUCCEEDED(hr) ? toast.Notifier->Show(toast.Notification.Get()) : hr;
}
}

HRESULT ShowNoticeToast(const std::wstring& xml, std::unique_ptr<NoticeToast>& toast)
{
    auto shown = std::make_unique<Toast>();
    const HRESULT hr = Show(xml, *shown);
    if (FAILED(hr))
    {
        return hr;
    }
    toast = std::move(shown);
    return S_OK;
}
