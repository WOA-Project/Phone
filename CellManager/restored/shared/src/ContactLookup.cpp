/*++

Module Name:

    ContactLookup.cpp

Abstract:

    Finds the contact of a phone number: PoomContactWorkItem, FindContact and the end of
    CallerLookup of the phone service of 23595. The libraries behind it are those of Windows,
    unchanged up to 29712.

    Quiet hours are in QuietHours.cpp. The picture of the user is not a matter of the call
    history.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallHistory.h"
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
const DWORD PropertyId = 0x10020041;
const DWORD PropertyDisplayName = 0x10A4001F; // of the linked contacts together
const DWORD PropertyPicture = 0x01A9001F;     // LargeDisplayPicturePath, also of all of them
const DWORD PropertyRingTone = 0x00A8001F;
const DWORD PropertyPhones = 0x41000041;      // more numbers, in one block

const DWORD PhoneProperties[] = {0x0096001F, 0x009E001F, 0x0099001F, 0x009A001F, 0x0097001F,
                                 0x0098001F, 0x00A0001F, 0x009D001F, 0x009F001F, 0x00A1001F,
                                 0x009B001F, 0x009C001F, 0x10A2001F, PropertyPhones};

const WORD PropertyMissing = 0x100;
const WORD AllocateValues = 1;
const DWORD MatchNumber = 1;
const DWORD MatchName = 4;

enum PhoneBlockTag : WORD
{
    PhoneBlockLabel = 1,
    PhoneBlockKind = 2,
    PhoneBlockNumber = 256
};

struct PropertyValue
{
    DWORD Id;
    WORD Size;
    WORD Flags;
    union
    {
        PCWSTR Text;
        DWORD BlockSize;
    };
    const BYTE *Block;
};
static_assert(sizeof(PropertyValue) == 24, "PropertyValue");

struct IPimAggregate : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetProps(const DWORD *ids, DWORD flags, WORD count, PropertyValue **values,
                                               DWORD *size, HANDLE heap) = 0; // 3
};

struct IPimItem : IUnknown
{
    virtual void Reserved3() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProps(const DWORD *ids, DWORD flags, WORD count, PropertyValue **values,
                                               DWORD *size, HANDLE heap) = 0; // 4
    virtual void Reserved5() = 0;
    virtual void Reserved6() = 0;
    virtual void Reserved7() = 0;
    virtual void Reserved8() = 0;
    virtual void Reserved9() = 0;
    virtual void Reserved10() = 0;
    virtual void Reserved11() = 0;
    virtual void Reserved12() = 0;
    virtual void Reserved13() = 0;
    virtual void Reserved14() = 0;
    virtual void Reserved15() = 0;
    virtual void Reserved16() = 0;
    virtual void Reserved17() = 0;
    virtual void Reserved18() = 0;
    virtual void Reserved19() = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Aggregate(IPimAggregate **aggregate) = 0; // 20
};

struct IPimApp : IUnknown
{
    virtual void Reserved3() = 0;
    virtual void Reserved4() = 0;
    virtual void Reserved5() = 0;
    virtual void Reserved6() = 0;
    virtual void Reserved7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Logoff() = 0; // 8
    virtual void Reserved9() = 0;
    virtual void Reserved10() = 0;
    virtual void Reserved11() = 0;
    virtual void Reserved12() = 0;
    virtual void Reserved13() = 0;
    virtual void Reserved14() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetItemFromItemId(const ContactId *id, IPimItem **item) = 0; // 15
};

struct __declspec(uuid("3e8722b2-8cbf-42fc-a324-9362619e881c")) IPOutlookAppStoreHook : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE SetUSStoreManager(IUnknown *manager) = 0; // 3
};

using GetAppFunction = HRESULT(STDAPICALLTYPE *)(IPimApp **app);
using FindFunction = HRESULT(STDAPICALLTYPE *)(IPimApp *app, PCWSTR text, DWORD how, IUnknown *store,
                                               IPimItem **item, DWORD *phone);
using ClearCacheFunction = void(STDAPICALLTYPE *)();
using CreateManagerFunction = HRESULT(STDAPICALLTYPE *)(HANDLE process, void *reserved, IUnknown **manager);
using QueryHandleFunction = HRESULT(STDAPICALLTYPE *)(DWORD process, HANDLE *handle);
using ImpersonateFunction = HRESULT(STDAPICALLTYPE *)(void *reserved);
using DialableFunction = HRESULT(STDAPICALLTYPE *)(PCWSTR number, PWSTR *dialable);
using CompareFunction = BOOL(STDAPICALLTYPE *)(PCWSTR first, PCWSTR second, BOOL withTones);

struct Libraries
{
    GetAppFunction GetApp;
    FindFunction Find;
    ClearCacheFunction ClearCache;
    CreateManagerFunction CreateManager;
    QueryHandleFunction QueryHandle;
    ImpersonateFunction Impersonate;
    DialableFunction GetDialable;
    CompareFunction Compare;

    template <class Function>
    static void Load(PCWSTR file, PCSTR name, Function& function)
    {
        const HMODULE module = LoadLibraryExW(file, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        function = (module != nullptr)
                       ? reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(module, name)))
                       : nullptr;
    }

    Libraries()
    {
        Load(L"pimstore.dll", "GetActiveOutlookApp", GetApp);
        Load(L"pimstore.dll", "FindMatchingContactEx", Find);
        Load(L"unistore.dll", "ClearUSCache", ClearCache);
        Load(L"unistore.dll", "CreateStoreManagerWithToken", CreateManager);
        Load(L"UserDataPlatformHelperUtil.dll", "GetQueryProcessHandle", QueryHandle);
        Impersonate = PhoneUtilFunction<ImpersonateFunction>("ImpersonateSignedInUser");
        GetDialable = PhoneUtilFunction<DialableFunction>("GetDialableNumber");
        Compare = PhoneUtilFunction<CompareFunction>("ComparePhoneNumbers");
    }

    bool Complete() const
    {
        return GetApp && Find && ClearCache && CreateManager && QueryHandle && Impersonate && GetDialable && Compare;
    }
};

class SignedInUser
{
    HRESULT m_result;

public:
    explicit SignedInUser(const Libraries& libraries) : m_result(libraries.Impersonate(nullptr))
    {
    }
    SignedInUser(const SignedInUser&) = delete;
    SignedInUser& operator=(const SignedInUser&) = delete;
    ~SignedInUser()
    {
        if (SUCCEEDED(m_result))
        {
            RevertToSelf();
        }
    }
    HRESULT Result() const
    {
        return m_result;
    }
};

class Properties
{
    PropertyValue *m_values = nullptr;

public:
    Properties() = default;
    Properties(const Properties&) = delete;
    Properties& operator=(const Properties&) = delete;
    ~Properties()
    {
        LocalFree(m_values);
    }

    template <class Source>
    HRESULT Get(Source *source, const DWORD *ids, WORD count)
    {
        DWORD size = 0;
        const HRESULT hr = source->GetProps(ids, AllocateValues, count, &m_values, &size, GetProcessHeap());
        return (SUCCEEDED(hr) && (m_values == nullptr)) ? E_UNEXPECTED : hr;
    }

    const PropertyValue& operator[](size_t index) const
    {
        return m_values[index];
    }
};

//
// PoomContactWorkItem::_LogonToPoom
//
HRESULT Logon(const Libraries& libraries, IPimApp **app)
{
    *app = nullptr;
    HANDLE process = nullptr;
    HRESULT hr = libraries.QueryHandle(GetCurrentProcessId(), &process);
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IUnknown> manager;
    ComPtr<IPimApp> created;
    libraries.ClearCache();
    hr = libraries.CreateManager(process, nullptr, manager.GetAddressOf());
    if (SUCCEEDED(hr))
    {
        hr = libraries.GetApp(created.GetAddressOf());
    }
    if (SUCCEEDED(hr))
    {
        ComPtr<IPOutlookAppStoreHook> hook;
        hr = created.As(&hook);
        if (SUCCEEDED(hr))
        {
            hr = hook->SetUSStoreManager(manager.Get());
        }
        if (FAILED(hr))
        {
            created->Logoff();
        }
    }
    if (SUCCEEDED(hr))
    {
        *app = created.Detach();
    }
    CloseHandle(process);
    return hr;
}

HRESULT GetContactId(IPimItem *item, ContactId& contact)
{
    Properties id;
    const HRESULT hr = id.Get(item, &PropertyId, 1);
    if (FAILED(hr))
    {
        return hr;
    }
    if ((id[0].Id != PropertyId) || (id[0].BlockSize != sizeof(contact)) || (id[0].Block == nullptr))
    {
        return E_UNEXPECTED;
    }
    CopyMemory(&contact, id[0].Block, sizeof(contact));
    return S_OK;
}

//
// ContactPropsFromBlob: a list of numbers, each with its size in front. A number has its parts
// in any order.
//
bool BlockHasNumber(const Libraries& libraries, const BYTE *block, DWORD size, PCWSTR number)
{
    const BYTE *const end = block + size;
    while (end - block > static_cast<ptrdiff_t>(sizeof(DWORD)))
    {
        DWORD length;
        CopyMemory(&length, block, sizeof(length));
        block += sizeof(length);
        if (length > static_cast<size_t>(end - block))
        {
            return false;
        }
        const BYTE *part = block;
        block += length;
        while (block - part >= static_cast<ptrdiff_t>(sizeof(WORD)))
        {
            WORD tag;
            CopyMemory(&tag, part, sizeof(tag));
            part += sizeof(tag);
            if (tag == PhoneBlockKind)
            {
                part += sizeof(DWORD);
                continue;
            }
            if ((tag != PhoneBlockLabel) && (tag != PhoneBlockNumber))
            {
                return false;
            }
            std::wstring text;
            WCHAR character = 1;
            while ((character != 0) && (block - part >= static_cast<ptrdiff_t>(sizeof(character))))
            {
                CopyMemory(&character, part, sizeof(character));
                part += sizeof(character);
                if (character != 0)
                {
                    text += character;
                }
            }
            if ((tag == PhoneBlockNumber) && libraries.Compare(text.c_str(), number, FALSE))
            {
                return true;
            }
        }
    }
    return false;
}

//
// FindContact::_HasMatchingPropForPhone
//
bool HasNumber(const Libraries& libraries, IPimApp *app, const ContactId& contact, PCWSTR number, DWORD& phone)
{
    ComPtr<IPimItem> item;
    Properties values;
    if (FAILED(app->GetItemFromItemId(&contact, item.GetAddressOf())) ||
        FAILED(values.Get(item.Get(), PhoneProperties, ARRAYSIZE(PhoneProperties))))
    {
        return false;
    }
    for (size_t i = 0; i < ARRAYSIZE(PhoneProperties); i++)
    {
        const PropertyValue& value = values[i];
        if ((value.Flags & PropertyMissing) != 0)
        {
            continue;
        }
        const bool same = (PhoneProperties[i] == PropertyPhones)
                              ? (value.Block != nullptr) &&
                                    BlockHasNumber(libraries, value.Block, value.BlockSize, number)
                              : libraries.Compare(value.Text, number, FALSE) != FALSE;
        if (same)
        {
            phone = value.Id;
            return true;
        }
    }
    return false;
}

//
// FindContact::CIDFindContact: a contact with the name the network gave, if the number is one
// of its numbers, otherwise any contact with the number.
//
HRESULT Find(const Libraries& libraries, IPimApp *app, PCWSTR number, PCWSTR name, ContactMatch& match)
{
    PWSTR dialable = nullptr;
    HRESULT hr = libraries.GetDialable(number, &dialable);
    LocalFree(dialable); // only a check
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IPimItem> item;
    if ((name != nullptr) && (*name != 0) &&
        SUCCEEDED(libraries.Find(app, name, MatchName, nullptr, item.GetAddressOf(), nullptr)) && (item != nullptr))
    {
        hr = GetContactId(item.Get(), match.Contact);
        if (FAILED(hr))
        {
            return hr;
        }
        if (HasNumber(libraries, app, match.Contact, number, match.ContactPhone))
        {
            return S_OK;
        }
    }

    match.ContactPhone = 0;
    hr = libraries.Find(app, number, MatchNumber, nullptr, item.ReleaseAndGetAddressOf(), &match.ContactPhone);
    if ((hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) || (SUCCEEDED(hr) && (item == nullptr)))
    {
        return S_FALSE;
    }
    return SUCCEEDED(hr) ? GetContactId(item.Get(), match.Contact) : hr;
}

//
// CallerLookup::OnLookupCompleted, as far as the history and the service can take it. The ring
// tone of the contact itself comes before that of the linked ones.
//
std::wstring TextOf(const PropertyValue& value)
{
    return (((value.Flags & PropertyMissing) == 0) && (value.Text != nullptr)) ? value.Text : L"";
}

HRESULT GetName(IPimApp *app, ContactMatch& match)
{
    ComPtr<IPimItem> item;
    ComPtr<IPimAggregate> aggregate;
    Properties own;
    Properties linked;

    HRESULT hr = app->GetItemFromItemId(&match.Contact, item.GetAddressOf());
    if (SUCCEEDED(hr))
    {
        hr = item->get_Aggregate(aggregate.GetAddressOf());
    }
    if (SUCCEEDED(hr))
    {
        const DWORD ids[] = {PropertyDisplayName, PropertyPicture, PropertyRingTone};
        hr = linked.Get(aggregate.Get(), ids, ARRAYSIZE(ids));
    }
    if (SUCCEEDED(hr))
    {
        match.Name = TextOf(linked[0]);
        match.Picture = TextOf(linked[1]);
        if (SUCCEEDED(own.Get(item.Get(), &PropertyRingTone, 1)))
        {
            match.RingTone = TextOf(own[0]);
        }
        if (match.RingTone.empty())
        {
            match.RingTone = TextOf(linked[2]);
        }
    }
    return hr;
}
}

HRESULT FindContact(PCWSTR number, PCWSTR name, ContactMatch& match)
{
    static const Libraries libraries;
    if (!libraries.Complete())
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    const SignedInUser user(libraries);
    if (FAILED(user.Result()))
    {
        return user.Result();
    }
    ComPtr<IPimApp> app;
    HRESULT hr = Logon(libraries, app.GetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    hr = Find(libraries, app.Get(), number, name, match);
    if (hr != S_OK)
    {
        match = {};
        hr = S_FALSE; // the original went on without a contact after an error
    }
    else if (FAILED(GetName(app.Get(), match)))
    {
        hr = S_FALSE; // quiet hours still need the id
    }
    app->Logoff();
    return hr;
}
