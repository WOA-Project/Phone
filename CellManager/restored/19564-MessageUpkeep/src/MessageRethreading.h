/*++

Module Name:

    MessageRethreading.h

Abstract:

    Keeps conversations in line with the contacts. If a number is given to a contact, or two
    contacts become one person, the messages of both end up in the same conversation.

    MessageRethreading of MessagingDataModel2.dll did this for every contact that changed, from the
    start of the user data service on. 19564 dropped it. The store can still move the messages, but
    nothing asks for it any more.

    The original also told a class MessagingOMPhone about the changes. Only phones have that one.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#pragma once
#include "MessageStore.h"
#include "Object.h"
#include <atomic>
#include <map>
#include <vector>
#include <wrl/client.h>

class MessageRethreading : public Object<ChangeEventSink>
{
    //
    // A contact store. The sync service remembers which of its contacts were handled.
    //
    struct Partner
    {
        Microsoft::WRL::ComPtr<SyncPartner> Sync;
        Microsoft::WRL::ComPtr<ContactNotes> Notes;
        DWORD AggregateProperty; // the note about a contact: the person it belonged to
        DWORD Store;
        bool Present;
    };

    struct Change
    {
        ItemId Id;
        DWORD Type;
    };

    class Session;

    CRITICAL_SECTION m_lock;
    Microsoft::WRL::ComPtr<Contacts> m_contacts;
    Microsoft::WRL::ComPtr<MessageStore> m_messages;
    std::vector<DWORD> m_cookies;
    std::map<DWORD, Partner> m_partners; // by store
    std::atomic<bool> m_stop{false};
    HANDLE m_contactsChanged = nullptr;
    HANDLE m_storesChanged = nullptr;
    PTP_WAIT m_contactsWait = nullptr;
    PTP_WAIT m_storesWait = nullptr;

    ~MessageRethreading();

    HRESULT CreateEvents();
    HRESULT Advise();
    HRESULT AdviseFor(const AdviseSettings& settings);

    static void CALLBACK OnContactsChanged(PTP_CALLBACK_INSTANCE, void *context, PTP_WAIT wait, TP_WAIT_RESULT);
    static void CALLBACK OnStoresChanged(PTP_CALLBACK_INSTANCE, void *context, PTP_WAIT wait, TP_WAIT_RESULT);

    void UpdateStores();
    HRESULT ConfigurePartners();
    HRESULT AddPartner(SyncServices *services, ContactStore *store);
    HRESULT UpdateStore(const Partner& partner);
    HRESULT UpdateFolder(const Partner& partner, ContactFolder *folder);
    HRESULT CollectChanges(const Partner& partner, const ItemId& folder, std::vector<Change>& changes,
                           IUnknown **token);
    HRESULT ProcessChanges(const Partner& partner, const std::vector<Change>& changes, std::vector<ItemId>& failed);
    HRESULT ProcessChange(const Partner& partner, const Change& change);
    HRESULT ProcessContact(const Partner& partner, const Change& change);
    HRESULT FinishChanges(const Partner& partner, const ItemId& folder, const std::vector<ItemId>& failed,
                          IUnknown *token);

    HRESULT ReadNote(const Partner& partner, const ItemId& contact, DWORD& aggregate);
    HRESULT WriteNote(const Partner& partner, const ItemId& contact, DWORD aggregate);

    HRESULT GetAggregateId(DWORD aggregate, ItemId& id);
    HRESULT RethreadByAggregate(DWORD from, DWORD to);
    HRESULT RethreadByAddress(PCWSTR address, DWORD to);
    HRESULT RethreadByChatAddress(DWORD store, PCWSTR address, DWORD to);
    HRESULT RethreadByRecipient(MessageRecipient *from, const ItemId& to);

public:
    MessageRethreading();
    HRESULT Start(MessageStore *messages);
    void Stop(); // waits

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override;
    STDMETHODIMP OnEvent(DWORD flags, UINT count, const ContactEvent *events) override;
};
