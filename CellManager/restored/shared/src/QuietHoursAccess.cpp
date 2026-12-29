/*++

Module Name:

    QuietHoursAccess.cpp

Abstract:

    What QuietHours needs of Windows: the settings of the signed-in user and news of them.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallHistory.h"
#include "QuietHours.h"

using Microsoft::WRL::ComPtr;

namespace
{
const UINT64 WNF_QuietHoursSettingsChanged = 0x0D83063EA3BC3835; // name not known
const WORD OrdinalCreateAsUser = 154;  // CoCreateInstanceAsUser of combase.dll
const WORD OrdinalCompareNumbers = 1;  // ComparePhoneNumbersFromApp of PhoneUtil.dll
const DWORD ContactIdFormat = 0x70002; // of the ids that FormatPoomIdToString knows
const size_t ContactTextSize = 29;

using WnfCallback = LONG(NTAPI *)(UINT64 state, ULONG change, const GUID *type, void *context, const void *data,
                                  ULONG size);
using SubscribeWnf = LONG(NTAPI *)(void **subscription, UINT64 state, ULONG change, WnfCallback callback,
                                   void *context, const GUID *type, ULONG group, ULONG flags);
using UnsubscribeWnf = LONG(NTAPI *)(void *subscription);
using GetUserFunction = HRESULT(STDAPICALLTYPE *)(IUnknown **user);
using GetTokenFunction = HRESULT(STDAPICALLTYPE *)(IUnknown *user, ULONG_PTR *token);
using CreateAsUserFunction = HRESULT(STDAPICALLTYPE *)(REFCLSID classId, IUnknown *outer, DWORD context,
                                                       ULONG_PTR token, REFIID iid, void **object);
using ConvertIdFunction = ContactId(STDAPICALLTYPE *)(const ContactId *id);
using FormatIdFunction = HRESULT(STDAPICALLTYPE *)(const ContactId *id, DWORD size, PWSTR text);
using CompareFunction = BOOL(STDAPICALLTYPE *)(PCWSTR first, PCWSTR second, int digits, BOOL unknown);

template <class Function>
Function ModuleFunction(HMODULE module, PCSTR name)
{
    return (module != nullptr) ? reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(module, name)))
                               : nullptr;
}

struct Watch
{
    QuietHoursCallback Callback;
    void *Context;
    void *Subscription;
};

LONG NTAPI OnSettingsState(UINT64, ULONG, const GUID *, void *context, const void *, ULONG)
{
    const auto watch = static_cast<const Watch *>(context);
    watch->Callback(watch->Context);
    return 0;
}
}

HRESULT WatchQuietHours(QuietHoursCallback callback, void *context, void **result)
{
    *result = nullptr;
    const auto subscribe =
        ModuleFunction<SubscribeWnf>(GetModuleHandleW(L"ntdll.dll"), "RtlSubscribeWnfStateChangeNotification");
    if (subscribe == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    std::unique_ptr<Watch> watch(new (std::nothrow) Watch{callback, context, nullptr});
    if (watch == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    const LONG status = subscribe(&watch->Subscription, WNF_QuietHoursSettingsChanged, 0, OnSettingsState,
                                  watch.get(), nullptr, 0, 0);
    if (status < 0)
    {
        return HRESULT_FROM_NT(status);
    }
    *result = watch.release();
    return S_OK;
}

void UnwatchQuietHours(void *context)
{
    const auto watch = static_cast<Watch *>(context);
    const auto unsubscribe = ModuleFunction<UnsubscribeWnf>(GetModuleHandleW(L"ntdll.dll"),
                                                            "RtlUnsubscribeWnfNotificationWaitForCompletion");
    if ((unsubscribe != nullptr) && (unsubscribe(watch->Subscription) >= 0))
    {
        delete watch;
    }
}

//
// AssistantMode::GetTelephonyQuietHoursSettingsForLogonUser
//
HRESULT OpenQuietHoursObject(REFCLSID classId, REFIID iid, void **object)
{
    static const auto getUser = PhoneUtilFunction<GetUserFunction>("GetSignedInUserForAppActivation");
    static const auto getToken = PhoneUtilFunction<GetTokenFunction>("GetUserContextTokenForUser");
    static const auto create = ModuleFunction<CreateAsUserFunction>(GetModuleHandleW(L"combase.dll"),
                                                                    MAKEINTRESOURCEA(OrdinalCreateAsUser));
    *object = nullptr;
    if ((getUser == nullptr) || (getToken == nullptr) || (create == nullptr))
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    ComPtr<IUnknown> user;
    ULONG_PTR token = 0;
    HRESULT hr = getUser(user.GetAddressOf());
    if (SUCCEEDED(hr))
    {
        hr = getToken(user.Get(), &token);
    }
    return SUCCEEDED(hr) ? create(classId, nullptr, CLSCTX_LOCAL_SERVER | CLSCTX_NO_CODE_DOWNLOAD, token, iid, object)
                         : hr;
}

bool GetQuietHoursOverride(DWORD& value)
{
    DWORD size = sizeof(value);
    value = 0;
    return RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Contacts\\Settings", L"AssistantModeOverride",
                        RRF_RT_DWORD | RRF_ZEROONFAILURE, nullptr, &value, &size) == ERROR_SUCCESS;
}

//
// The settings know a contact by this text.
//
HRESULT GetContactText(const ContactId& contact, std::wstring& text)
{
    static const HMODULE module =
        LoadLibraryExW(L"UserDataTypeHelperUtil.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const auto convert = ModuleFunction<ConvertIdFunction>(module, "UsOidToContactUdmId");
    static const auto format = ModuleFunction<FormatIdFunction>(module, "FormatPoomIdToString");
    if ((convert == nullptr) || (format == nullptr))
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    const ContactId id = convert(&contact);
    if (id.IsEmpty())
    {
        return E_INVALIDARG;
    }
    WCHAR buffer[ContactTextSize] = {};
    if (id.Value[1] == ContactIdFormat)
    {
        const HRESULT hr = format(&id, sizeof(buffer), buffer);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else if (swprintf_s(buffer, L"%lx,%lx,%lx", id.Value[1], id.Value[0], id.Value[2]) < 0)
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }
    text = buffer;
    return S_OK;
}

bool IsSameCaller(PCWSTR first, PCWSTR second)
{
    static const auto compare = PhoneUtilFunction<CompareFunction>(MAKEINTRESOURCEA(OrdinalCompareNumbers));
    return (compare != nullptr) && compare(first, second, 6, TRUE);
}
