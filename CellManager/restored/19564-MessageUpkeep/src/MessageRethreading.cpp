/*++

Module Name:

    MessageRethreading.cpp

Abstract:

    Finds the contacts that changed and moves their messages. See MessageRethreading.h.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#include "MessageRethreading.h"
#include "RethreadingRules.h"
#include <exception>
#include <string>

using Microsoft::WRL::ComPtr;

namespace
{
enum ContactField
{
    FieldPhones = 12,
    FieldKind,
    FieldAggregate,
    FieldChat,
    FieldCount
};

//
// Numbers and mail addresses first
//
const DWORD g_fields[FieldCount] = {
    0x0096001f, 0x009e001f, 0x0097001f, 0x0098001f, 0x0099001f, 0x009a001f, 0x009f001f, 0x00a0001f,
    0x00a1001f, 0x009b001f, 0x009c001f, 0x009d001f, 0x41000041, 0x01020013, 0x30140013, 0x010a0041};

const TrackedProperty g_tracked[] = {
    {0, 0, 0, 0x0096001f}, {0, 0, 0, 0x009e001f}, {0, 0, 0, 0x0097001f}, {0, 0, 0, 0x0098001f},
    {0, 0, 0, 0x0099001f}, {0, 0, 0, 0x009a001f}, {0, 0, 0, 0x009f001f}, {0, 0, 0, 0x00a0001f},
    {0, 0, 0, 0x00a1001f}, {0, 0, 0, 0x009b001f}, {0, 0, 0, 0x009c001f}, {0, 0, 0, 0x009d001f},
    {0, 0, 0, 0x01ac001f}, {0, 0, 0, 0x01ad001f}, {0, 0, 0, 0x30140013}};
const TrackedUnit g_unit = {0, ARRAYSIZE(g_tracked), g_tracked};
const TrackSchema g_schema = {{{}, {TrackUnits, 1, &g_unit}}};
static_assert(TypeContact == 1, "g_schema");

// {22F9E53D-EAB7-4860-AED9-FC66CF4BEABF}
const GUID PartnerId = {0x22f9e53d, 0xeab7, 0x4860, {0xae, 0xd9, 0xfc, 0x66, 0xcf, 0x4b, 0xea, 0xbf}};

const DWORD TypeDword = 19; // VT_UI4
const size_t ChangesAtOnce = 50000;
const DWORD ChatProviders = 1000; // the providers of chat apps, by store
const LONG NoContact = 0xffffff;

const WORD PhoneNumberTag = 0x100;
const WORD PhoneNameTag = 1;
const WORD PhoneKindTag = 2;

//
// Contacts can be many, and nobody waits for this.
//
class BackgroundWork
{
    enum
    {
        ThreadIoPriority = 22,
        IoPriorityLow = 1
    };
    using Access = LONG(NTAPI *)(HANDLE, int, void *, ULONG);
    using Query = LONG(NTAPI *)(HANDLE, int, void *, ULONG, ULONG *);

    const HANDLE m_thread = GetCurrentThread();
    const HMODULE m_ntdll = GetModuleHandleW(L"ntdll.dll");
    const Query m_query = reinterpret_cast<Query>(GetProcAddress(m_ntdll, "NtQueryInformationThread"));
    const Access m_set = reinterpret_cast<Access>(GetProcAddress(m_ntdll, "NtSetInformationThread"));
    const int m_priority = GetThreadPriority(m_thread);
    const bool m_lowered = SetThreadPriority(m_thread, THREAD_PRIORITY_LOWEST) != FALSE;
    ULONG m_ioPriority = IoPriorityLow;
    const HRESULT m_com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    void SetIoPriority(ULONG priority)
    {
        if (m_set != nullptr)
        {
            m_set(m_thread, ThreadIoPriority, &priority, sizeof(priority));
        }
    }

public:
    BackgroundWork()
    {
        if ((m_query == nullptr) ||
            (m_query(m_thread, ThreadIoPriority, &m_ioPriority, sizeof(m_ioPriority), nullptr) < 0))
        {
            m_ioPriority = IoPriorityLow;
        }
        if (m_ioPriority != IoPriorityLow)
        {
            SetIoPriority(IoPriorityLow);
        }
    }

    ~BackgroundWork()
    {
        if (SUCCEEDED(m_com))
        {
            CoUninitialize();
        }
        if (m_ioPriority != IoPriorityLow)
        {
            SetIoPriority(m_ioPriority);
        }
        if (m_lowered)
        {
            SetThreadPriority(m_thread, m_priority);
        }
    }
};

struct LocalMemory
{
    ContactProperty *Properties = nullptr;

    ~LocalMemory()
    {
        LocalFree(Properties);
    }
};

struct ProcessMemory
{
    ContactProperty *Properties = nullptr;

    ~ProcessMemory()
    {
        if (Properties != nullptr)
        {
            HeapFree(GetProcessHeap(), 0, Properties);
        }
    }
};

bool IsPresent(const ContactProperty& property)
{
    return (property.Flags & PropertyNotFound) == 0;
}

//
// A text with its zero, and nothing after it
//
bool ReadText(const ContactProperty& property, std::wstring& text)
{
    const DWORD length = property.Blob.Size / sizeof(WCHAR);
    if ((property.Blob.Data == nullptr) || (length == 0) || ((property.Blob.Size % sizeof(WCHAR)) != 0))
    {
        return false;
    }
    text.resize(length);
    CopyMemory(&text[0], property.Blob.Data, property.Blob.Size);
    if (text.find(L'\0') != length - 1)
    {
        return false;
    }
    text.pop_back();
    return true;
}

//
// Each number has a size and then its parts, each with a tag.
//
HRESULT ReadPhones(const ContactProperty& property, std::vector<std::wstring>& numbers)
{
    const HRESULT broken = E_UNEXPECTED;
    const BYTE *position = property.Blob.Data;
    DWORD left = (position != nullptr) ? property.Blob.Size : 0;

    while (left != 0)
    {
        DWORD size;
        if (left < sizeof(size))
        {
            return broken;
        }
        CopyMemory(&size, position, sizeof(size));
        position += sizeof(size);
        left -= sizeof(size);
        if (size > left)
        {
            return broken;
        }

        std::wstring number;
        const BYTE *const end = position + size;
        while (position < end)
        {
            WORD tag;
            if (end - position < static_cast<ptrdiff_t>(sizeof(tag)))
            {
                return broken;
            }
            CopyMemory(&tag, position, sizeof(tag));
            position += sizeof(tag);
            if (tag == PhoneKindTag)
            {
                if (end - position < static_cast<ptrdiff_t>(sizeof(DWORD)))
                {
                    return broken;
                }
                position += sizeof(DWORD);
                continue;
            }
            if ((tag != PhoneNumberTag) && (tag != PhoneNameTag))
            {
                return broken;
            }

            std::wstring text;
            for (;;)
            {
                WCHAR character;
                if (end - position < static_cast<ptrdiff_t>(sizeof(character)))
                {
                    return broken;
                }
                CopyMemory(&character, position, sizeof(character));
                position += sizeof(character);
                if (character == L'\0')
                {
                    break;
                }
                text += character;
            }
            if (tag == PhoneNumberTag)
            {
                number = text;
            }
        }
        left -= size;
        numbers.push_back(number);
    }
    return S_OK;
}
}

//
// Drops what was not ended
//
class MessageRethreading::Session
{
    SyncPartner *const m_sync;
    bool m_open = false;

public:
    explicit Session(SyncPartner *sync) : m_sync(sync)
    {
    }

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    ~Session()
    {
        if (m_open)
        {
            End(SyncAbandoned, nullptr);
        }
    }

    HRESULT Start(const ItemId& folder, IUnknown *token)
    {
        const HRESULT hr = m_sync->StartSyncSession(0, IdIsItemId, sizeof(folder), &folder, 1, nullptr, token);
        m_open = SUCCEEDED(hr);
        return hr;
    }

    HRESULT End(SyncOutcome outcome, IUnknown **token)
    {
        m_open = false;
        return m_sync->EndSyncSession(outcome, token);
    }
};

MessageRethreading::MessageRethreading()
{
    InitializeCriticalSection(&m_lock);
}

MessageRethreading::~MessageRethreading()
{
    for (PTP_WAIT wait : {m_contactsWait, m_storesWait})
    {
        if (wait != nullptr)
        {
            CloseThreadpoolWait(wait);
        }
    }
    for (HANDLE event : {m_contactsChanged, m_storesChanged})
    {
        if (event != nullptr)
        {
            CloseHandle(event);
        }
    }
    DeleteCriticalSection(&m_lock);
}

STDMETHODIMP MessageRethreading::QueryInterface(REFIID iid, void **object)
{
    return Object::QueryInterface((iid == __uuidof(ChangeEventSink)) ? __uuidof(IUnknown) : iid, object);
}

//
// The stores are looked through once at the start.
//
HRESULT MessageRethreading::Start(MessageStore *messages)
{
    m_messages = messages;
    HRESULT hr = CreateEvents();
    if (SUCCEEDED(hr))
    {
        hr = Advise();
    }
    if (SUCCEEDED(hr))
    {
        SetEvent(m_storesChanged);
    }
    return hr;
}

HRESULT MessageRethreading::CreateEvents()
{
    m_contactsChanged = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (m_contactsChanged == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    m_contactsWait = CreateThreadpoolWait(OnContactsChanged, this, nullptr);
    if (m_contactsWait == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    m_storesChanged = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (m_storesChanged == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    m_storesWait = CreateThreadpoolWait(OnStoresChanged, this, nullptr);
    if (m_storesWait == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    SetThreadpoolWait(m_contactsWait, m_contactsChanged, nullptr);
    SetThreadpoolWait(m_storesWait, m_storesChanged, nullptr);
    return S_OK;
}

HRESULT MessageRethreading::Advise()
{
    HRESULT hr = CoCreateInstance(CLSID_Contacts, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(m_contacts.GetAddressOf()));
    if (SUCCEEDED(hr))
    {
        hr = AdviseFor({MAXDWORD, ChangeModified, AdviseContacts, {}, ARRAYSIZE(g_fields), g_fields});
    }
    if (SUCCEEDED(hr))
    {
        hr = AdviseFor({ChangeAdded | ChangeRemoved, ChangeModified, AdviseStores});
    }
    return hr;
}

HRESULT MessageRethreading::AdviseFor(const AdviseSettings& settings)
{
    m_cookies.reserve(m_cookies.size() + 1);
    DWORD cookie = 0;
    const HRESULT hr = m_contacts->AdviseEx(&settings, this, &cookie);
    if (SUCCEEDED(hr))
    {
        m_cookies.push_back(cookie);
    }
    return hr;
}

void MessageRethreading::Stop()
{
    m_stop = true;
    for (DWORD cookie : m_cookies)
    {
        if (cookie != 0)
        {
            m_contacts->Unadvise(cookie);
        }
    }
    m_cookies.clear();

    for (PTP_WAIT wait : {m_contactsWait, m_storesWait})
    {
        if (wait != nullptr)
        {
            //
            // A callback that was running may have set it again.
            //
            WaitForThreadpoolWaitCallbacks(wait, TRUE);
            SetThreadpoolWait(wait, nullptr, nullptr);
            WaitForThreadpoolWaitCallbacks(wait, TRUE);
        }
    }
    m_partners.clear();
    m_messages.Reset();
    m_contacts.Reset();
}

STDMETHODIMP MessageRethreading::OnEvent(DWORD flags, UINT count, const ContactEvent *events)
{
    const auto notify = Rethreading::SelectNotifications(flags, count, events, g_fields);

    if (notify.Stores)
    {
        SetEvent(m_storesChanged);
    }
    if (notify.Contacts)
    {
        SetEvent(m_contactsChanged);
    }
    return S_OK;
}

void CALLBACK MessageRethreading::OnContactsChanged(PTP_CALLBACK_INSTANCE, void *context, PTP_WAIT wait, TP_WAIT_RESULT)
{
    MessageRethreading *self = static_cast<MessageRethreading *>(context);
    BackgroundWork background;
    if (!self->m_stop)
    {
        self->UpdateStores();
        SetThreadpoolWait(wait, self->m_contactsChanged, nullptr);
    }
}

void CALLBACK MessageRethreading::OnStoresChanged(PTP_CALLBACK_INSTANCE, void *context, PTP_WAIT wait, TP_WAIT_RESULT)
{
    MessageRethreading *self = static_cast<MessageRethreading *>(context);
    BackgroundWork background;
    if (!self->m_stop)
    {
        EnterCriticalSection(&self->m_lock);
        try
        {
            self->ConfigurePartners();
        }
        catch (const std::exception&)
        {
        }
        LeaveCriticalSection(&self->m_lock);
        SetThreadpoolWait(wait, self->m_storesChanged, nullptr);
    }
}

void MessageRethreading::UpdateStores()
{
    EnterCriticalSection(&m_lock);
    for (const auto& partner : m_partners)
    {
        try
        {
            UpdateStore(partner.second);
        }
        catch (const std::exception&)
        {
        }
    }
    LeaveCriticalSection(&m_lock);
}

//
// Under the lock
//
HRESULT MessageRethreading::ConfigurePartners()
{
    for (auto& partner : m_partners)
    {
        partner.second.Present = false;
    }

    ComPtr<SyncServices> services;
    HRESULT hr = CoCreateInstance(CLSID_SyncServices, nullptr, CLSCTX_ALL, IID_PPV_ARGS(services.GetAddressOf()));
    ComPtr<ContactStores> stores;
    if (SUCCEEDED(hr))
    {
        hr = m_contacts->GetStores(stores.GetAddressOf());
    }
    if (SUCCEEDED(hr))
    {
        //
        // A failed count leaves the existing partners in place. The
        // collection still has to be enumerated when the count is zero.
        //
        int count = 0;
        hr = stores->GetCount(&count);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<ContactStore> store;
    for (hr = stores->Find(nullptr, store.GetAddressOf()); (hr == S_OK) && (store != nullptr);
         hr = stores->FindNext(store.ReleaseAndGetAddressOf()))
    {
        if (m_stop)
        {
            return E_FAIL;
        }
        AddPartner(services.Get(), store.Get());
    }

    for (auto partner = m_partners.begin(); partner != m_partners.end();)
    {
        partner = partner->second.Present ? std::next(partner) : m_partners.erase(partner);
    }
    return S_OK;
}

//
// A store that is new here is looked through at once. The sync service names all contacts the first
// time, and after that only those that changed, also while nobody was watching.
//
HRESULT MessageRethreading::AddPartner(SyncServices *services, ContactStore *store)
{
    ItemId id = {};
    HRESULT hr = store->GetId(&id);
    if (FAILED(hr))
    {
        return hr;
    }
    const auto known = m_partners.find(id.Store);
    if (known != m_partners.end())
    {
        known->second.Present = true;
        return S_OK;
    }

    Partner partner = {};
    hr = services->GetSyncPartner(id.Store, PartnerId, partner.Sync.GetAddressOf());
    if (FAILED(hr))
    {
        hr = services->AddSyncPartner(id.Store, PartnerId, L"MessageRethreadingPartner", &g_schema,
                                      partner.Sync.ReleaseAndGetAddressOf());
    }
    if (SUCCEEDED(hr))
    {
        hr = partner.Sync->GetRootFolder(partner.Notes.GetAddressOf());
    }
    if (SUCCEEDED(hr))
    {
        const NamedProperty name = {TypeDword, L"AggregateId"};
        hr = partner.Notes->GetIdsFromNames(1, &name, &partner.AggregateProperty);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    partner.Store = id.Store;
    partner.Present = true;
    return UpdateStore(m_partners.emplace(id.Store, partner).first->second);
}

HRESULT MessageRethreading::UpdateStore(const Partner& partner)
{
    ItemId id = {};
    DWORD size = sizeof(id);
    HRESULT hr = partner.Sync->GetStoreId(IdIsItemId, &size, &id);
    ComPtr<ContactStore> store;
    if (SUCCEEDED(hr))
    {
        hr = m_contacts->GetStoreFromId(&id, store.GetAddressOf());
    }
    ComPtr<ContactFolders> all;
    if (SUCCEEDED(hr))
    {
        hr = store->GetFolders(all.GetAddressOf());
    }
    ComPtr<ContactFolders> folders;
    if (SUCCEEDED(hr))
    {
        hr = all->Restrict(L"[DefaultItemType]=2", folders.GetAddressOf());
    }
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<ContactFolder> folder;
    for (hr = folders->Find(nullptr, folder.GetAddressOf()); (hr == S_OK) && (folder != nullptr);
         hr = folders->FindNext(folder.ReleaseAndGetAddressOf()))
    {
        if (m_stop)
        {
            return E_FAIL;
        }
        UpdateFolder(partner, folder.Get());
    }
    return S_OK;
}

//
// Until nothing is left, or only what did not work the last time
//
HRESULT MessageRethreading::UpdateFolder(const Partner& partner, ContactFolder *folder)
{
    ItemId id = {};
    HRESULT hr = folder->GetId(&id);
    std::vector<Change> changes;
    std::vector<ItemId> failed;
    while (SUCCEEDED(hr) && !m_stop)
    {
        ComPtr<IUnknown> token;
        hr = CollectChanges(partner, id, changes, token.GetAddressOf());
        if (FAILED(hr) || changes.empty() || (changes.size() == failed.size()))
        {
            break;
        }
        hr = ProcessChanges(partner, changes, failed);
        if (SUCCEEDED(hr))
        {
            hr = FinishChanges(partner, id, failed, token.Get());
        }
    }
    return hr;
}

HRESULT MessageRethreading::CollectChanges(const Partner& partner, const ItemId& folder, std::vector<Change>& changes,
                                           IUnknown **token)
{
    changes.clear();
    Session session(partner.Sync.Get());
    HRESULT hr = session.Start(folder, nullptr);
    while (SUCCEEDED(hr) && (changes.size() < ChangesAtOnce))
    {
        if (m_stop)
        {
            return E_FAIL;
        }
        ComPtr<SyncChange> next;
        const HRESULT result = partner.Sync->GetNextChange(next.GetAddressOf());
        const auto action = Rethreading::ClassifyChange(result, next != nullptr);

        if (action.Process)
        {
            Change change = {};
            DWORD size = sizeof(change.Id);
            hr = next->GetObjectId(IdIsItemId, &size, &change.Id);
            if (SUCCEEDED(hr))
            {
                hr = next->GetChangeType(&change.Type);
            }
            if (SUCCEEDED(hr))
            {
                changes.push_back(change);
            }
        }

        if (!action.Continue)
        {
            break;
        }
    }
    return SUCCEEDED(hr) ? session.End(changes.empty() ? SyncDone : SyncToBeContinued, token) : hr;
}

HRESULT MessageRethreading::ProcessChanges(const Partner& partner, const std::vector<Change>& changes,
                                           std::vector<ItemId>& failed)
{
    failed.clear();
    for (const Change& change : changes)
    {
        if (m_stop)
        {
            return E_FAIL;
        }
        if (FAILED(ProcessChange(partner, change)))
        {
            failed.push_back(change.Id);
        }
    }
    return S_OK;
}

HRESULT MessageRethreading::ProcessChange(const Partner& partner, const Change& change)
{
    if ((change.Type == SyncAdded) || (change.Type == SyncModified))
    {
        return ProcessContact(partner, change);
    }
    if (change.Type != SyncRemoved)
    {
        return S_OK;
    }
    ComPtr<ContactNote> note;
    const HRESULT hr = partner.Notes->LookupItem(IdIsItemId, sizeof(change.Id), &change.Id, note.GetAddressOf());
    return (SUCCEEDED(hr) && (note != nullptr)) ? note->Delete() : hr;
}

HRESULT MessageRethreading::ProcessContact(const Partner& partner, const Change& change)
{
    ComPtr<ContactItem> contact;
    HRESULT hr = m_contacts->GetItemFromId(&change.Id, contact.GetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    ProcessMemory memory;
    DWORD size = 0;
    hr = Rethreading::ReadProperties(contact.Get(), g_fields, &memory.Properties, &size);
    if (FAILED(hr))
    {
        return hr;
    }
    const ContactProperty *const fields = memory.Properties;
    if (IsPresent(fields[FieldKind]) && ((fields[FieldKind].Short == 1) || (fields[FieldKind].Short == 3)))
    {
        return S_OK; // not a person
    }

    const DWORD aggregate = fields[FieldAggregate].Long;
    DWORD previous = aggregate;
    if (change.Type == SyncModified)
    {
        hr = ReadNote(partner, change.Id, previous);
        if (SUCCEEDED(hr) && (previous != aggregate))
        {
            hr = RethreadByAggregate(previous, aggregate);
        }
    }
    if (SUCCEEDED(hr) && ((change.Type == SyncAdded) || (previous != aggregate)))
    {
        hr = WriteNote(partner, change.Id, aggregate);
    }

    for (int i = 0; SUCCEEDED(hr) && (i < FieldCount); i++)
    {
        if ((i == FieldKind) || (i == FieldAggregate) || !IsPresent(fields[i]))
        {
            continue;
        }
        if (i == FieldPhones)
        {
            std::vector<std::wstring> numbers;
            hr = ReadPhones(fields[i], numbers);
            for (size_t j = 0; SUCCEEDED(hr) && (j < numbers.size()); j++)
            {
                hr = RethreadByAddress(numbers[j].c_str(), aggregate);
            }
        }
        else if (i == FieldChat)
        {
            std::wstring address;
            if (ReadText(fields[i], address))
            {
                hr = RethreadByChatAddress(partner.Store, address.c_str(), aggregate);
            }
        }
        else
        {
            hr = RethreadByAddress(fields[i].Text, aggregate);
        }
    }
    return hr;
}

//
// Contacts that did not work come again the next time.
//
HRESULT MessageRethreading::FinishChanges(const Partner& partner, const ItemId& folder,
                                          const std::vector<ItemId>& failed, IUnknown *token)
{
    Session session(partner.Sync.Get());
    HRESULT hr = session.Start(folder, token);
    for (size_t i = 0; SUCCEEDED(hr) && (i < failed.size()); i++)
    {
        hr = partner.Sync->SetExceptionOnChange(IdIsItemId, sizeof(failed[i]), &failed[i]);
    }
    return SUCCEEDED(hr) ? session.End(SyncDone, nullptr) : hr;
}

HRESULT MessageRethreading::ReadNote(const Partner& partner, const ItemId& contact, DWORD& aggregate)
{
    ComPtr<ContactNote> note;
    HRESULT hr = partner.Notes->LookupItem(IdIsItemId, sizeof(contact), &contact, note.GetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    if (note == nullptr)
    {
        return E_FAIL;
    }
    LocalMemory memory;
    DWORD id = partner.AggregateProperty;
    hr = note->GetProps(1, &id, &memory.Properties);
    if (SUCCEEDED(hr))
    {
        aggregate = memory.Properties->Long;
    }
    return hr;
}

HRESULT MessageRethreading::WriteNote(const Partner& partner, const ItemId& contact, DWORD aggregate)
{
    ComPtr<ContactNote> note;
    HRESULT hr = partner.Notes->LookupItem(IdIsItemId, sizeof(contact), &contact, note.GetAddressOf());
    if (SUCCEEDED(hr) && (note == nullptr))
    {
        //
        // The notes want a name, any that is used only once.
        //
        std::wstring name;
        for (size_t i = 0; i < sizeof(contact); i++)
        {
            const BYTE value = reinterpret_cast<const BYTE *>(&contact)[i];
            name += L"0123456789ABCDEF"[value >> 4];
            name += L"0123456789ABCDEF"[value & 0xf];
        }
        const BSTR text = SysAllocString(name.c_str());
        if (text == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        hr = partner.Notes->AddItem(IdIsItemId, sizeof(contact), &contact, text, note.GetAddressOf());
        SysFreeString(text);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    ContactProperty property = {partner.AggregateProperty};
    property.Long = aggregate;
    return note->SetProps(1, &property);
}

HRESULT MessageRethreading::GetAggregateId(DWORD aggregate, ItemId& id)
{
    ItemId store = {};
    const HRESULT hr = m_contacts->GetDefaultStoreId(&store);
    id = {store.Store, KindAggregate, aggregate};
    return hr;
}

HRESULT MessageRethreading::RethreadByAggregate(DWORD from, DWORD to)
{
    ItemId fromId;
    ItemId toId;
    HRESULT hr = GetAggregateId(from, fromId);
    if (SUCCEEDED(hr))
    {
        hr = GetAggregateId(to, toId);
    }
    BOOL more = TRUE;
    while (SUCCEEDED(hr) && more)
    {
        hr = m_stop ? E_FAIL : m_messages->RethreadConversationByAggregateIDInBatches(&fromId, &toId, &more);
    }
    return hr;
}

HRESULT MessageRethreading::RethreadByAddress(PCWSTR address, DWORD to)
{
    ComPtr<MessageRecipients> recipients;
    HRESULT hr =
        CoCreateInstance(CLSID_MessageRecipients, nullptr, CLSCTX_ALL, IID_PPV_ARGS(recipients.GetAddressOf()));
    if (SUCCEEDED(hr))
    {
        hr = recipients->AddRecipient(address, RecipientPhoneOrMail, 0, NoContact);
    }
    ComPtr<MessageRecipient> recipient;
    if (SUCCEEDED(hr))
    {
        hr = recipients->GetRecipient(0, recipient.GetAddressOf());
    }
    ItemId toId;
    if (SUCCEEDED(hr))
    {
        hr = GetAggregateId(to, toId);
    }
    return SUCCEEDED(hr) ? RethreadByRecipient(recipient.Get(), toId) : hr;
}

HRESULT MessageRethreading::RethreadByChatAddress(DWORD store, PCWSTR address, DWORD to)
{
    ItemId toId;
    HRESULT hr = GetAggregateId(to, toId);
    ComPtr<MessageRecipient> recipient;
    if (SUCCEEDED(hr))
    {
        hr = CoCreateInstance(CLSID_MessageRecipient, nullptr, CLSCTX_ALL, IID_PPV_ARGS(recipient.GetAddressOf()));
    }
    if (SUCCEEDED(hr))
    {
        hr = recipient->SetAddress(address);
    }
    if (SUCCEEDED(hr))
    {
        hr = recipient->SetType(RecipientChat);
    }
    if (SUCCEEDED(hr) && (store > MAXDWORD - ChatProviders))
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    if (SUCCEEDED(hr))
    {
        hr = recipient->SetProviderId(store + ChatProviders);
    }
    return SUCCEEDED(hr) ? RethreadByRecipient(recipient.Get(), toId) : hr;
}

HRESULT MessageRethreading::RethreadByRecipient(MessageRecipient *from, const ItemId& to)
{
    HRESULT hr = S_OK;
    BOOL more = TRUE;
    while (SUCCEEDED(hr) && more)
    {
        hr = m_stop ? E_FAIL : m_messages->RethreadConversationByRawAddressInBatches(from, &to, &more);
    }
    return hr;
}
