/*++

Module Name:

    ContactStore.h

Abstract:

    The parts of PimStore.dll (contacts) and POSyncServices.dll (which contacts changed since the
    last time) that are needed here. The positions of the functions and the structures are the same
    from 19041 to 29712.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#pragma once
#include "Positions.h"

struct ItemId
{
    DWORD Store;
    DWORD Kind;
    DWORD Object;
};
static_assert(sizeof(ItemId) == 12, "ItemId");

const DWORD KindAggregate = 0x00070002; // a person, which can be more than one contact

struct ContactProperty
{
    DWORD Id;
    WORD Length;
    WORD Flags;
    union
    {
        WORD Short;
        DWORD Long;
        PCWSTR Text;
        struct
        {
            DWORD Size;
            const BYTE *Data;
        } Blob;
    };
};
static_assert(sizeof(ContactProperty) == 24, "ContactProperty");

const WORD PropertyNotFound = 0x100;

struct ContactEvent
{
    DWORD Change;
    DWORD Reserved4[2];
    DWORD ObjectType;
    DWORD Reserved16[10];
    DWORD PropertyCount;
    DWORD Reserved60;
    const DWORD *Properties;
    BYTE Reserved72[24];
};
static_assert((sizeof(ContactEvent) == 96) && (FIELD_OFFSET(ContactEvent, ObjectType) == 12) &&
                  (FIELD_OFFSET(ContactEvent, PropertyCount) == 56) && (FIELD_OFFSET(ContactEvent, Properties) == 64),
              "ContactEvent");

const DWORD ChangeAdded = 4;
const DWORD ChangeRemoved = 8;
const DWORD ChangeModified = 16;
const DWORD ObjectTypeStore = 0x10000;
const DWORD ObjectTypeContact = 0x30001;
const DWORD EventsLost = 8;

struct AdviseSettings
{
    DWORD Changes;
    DWORD Flags;
    UINT64 Objects;
    DWORD Reserved16[4];
    UINT64 PropertyCount;
    const DWORD *Properties;
};
static_assert(sizeof(AdviseSettings) == 48, "AdviseSettings");

const UINT64 AdviseStores = 1;
const UINT64 AdviseContacts = 8;

struct __declspec(uuid("c93a09c4-5faf-4688-bfe6-7d1b6092d4e9")) ChangeEventSink : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnEvent(DWORD flags, UINT count, const ContactEvent *events) = 0; // 3
};

struct ContactItem : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetId(ItemId *id) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE GetProps(const DWORD *ids, DWORD mode, WORD count, ContactProperty **properties,
                                               DWORD *size, HANDLE heap) = 0; // 4
};

struct ContactFolder : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetId(ItemId *id) = 0; // 3
};

struct ContactFolders : Skip<IUnknown, 7>
{
    virtual HRESULT STDMETHODCALLTYPE Find(PCWSTR filter, ContactFolder **folder) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE FindNext(ContactFolder **folder) = 0;            // 11
    virtual void Reserved12() = 0;
    virtual HRESULT STDMETHODCALLTYPE Restrict(PCWSTR filter, ContactFolders **folders) = 0; // 13
};

struct ContactStoreFirst : Skip<IUnknown, 4>
{
    virtual HRESULT STDMETHODCALLTYPE GetId(ItemId *id) = 0; // 7
};

struct ContactStore : Skip<ContactStoreFirst, 7>
{
    virtual HRESULT STDMETHODCALLTYPE GetFolders(ContactFolders **folders) = 0; // 15
};

struct ContactStores : Skip<IUnknown, 4>
{
    virtual HRESULT STDMETHODCALLTYPE GetCount(int *count) = 0; // 7
    virtual void Reserved8() = 0;
    virtual void Reserved9() = 0;
    virtual HRESULT STDMETHODCALLTYPE Find(PCWSTR filter, ContactStore **store) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE FindNext(ContactStore **store) = 0;            // 11
};

struct ContactsFirst : Skip<IUnknown, 7>
{
    virtual HRESULT STDMETHODCALLTYPE GetDefaultStoreId(ItemId *id) = 0;       // 10
    virtual HRESULT STDMETHODCALLTYPE GetStores(ContactStores **stores) = 0;   // 11
    virtual void Reserved12() = 0;
    virtual void Reserved13() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetStoreFromId(const ItemId *id, ContactStore **store) = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE GetItemFromId(const ItemId *id, ContactItem **item) = 0;    // 15
    virtual void Reserved16() = 0;
    virtual void Reserved17() = 0;
    virtual void Reserved18() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unadvise(DWORD cookie) = 0; // 19
};

struct __declspec(uuid("a65ccaeb-6558-4656-ad3d-eccc00d00f0d")) Contacts : Skip<ContactsFirst, 21>
{
    virtual HRESULT STDMETHODCALLTYPE AdviseEx(const AdviseSettings *settings, ChangeEventSink *sink,
                                               DWORD *cookie) = 0; // 41
};

//
// Which properties of a contact count as a change, one entry for each type of item
//
struct TrackedProperty
{
    DWORD Kind;
    DWORD Reserved4;
    DWORD Reserved8;
    DWORD Id;
    UINT64 Reserved16;
};
static_assert(sizeof(TrackedProperty) == 24, "TrackedProperty");

struct TrackedUnit
{
    DWORD Kind;
    DWORD Count;
    const TrackedProperty *Properties;
};

struct TrackedType
{
    DWORD Mode;
    DWORD Count;
    const TrackedUnit *Units;
};

struct TrackSchema
{
    TrackedType Types[15];
};
static_assert(sizeof(TrackSchema) == 240, "TrackSchema");

const DWORD TrackUnits = 2;
const int TypeContact = 1;

struct NamedProperty
{
    DWORD Type;
    PCWSTR Name;
};

const DWORD IdIsItemId = 0;

//
// Our own notes about a contact
//
struct ContactNoteFirst : Skip<IUnknown, 1>
{
    virtual HRESULT STDMETHODCALLTYPE GetProps(DWORD count, DWORD *ids, ContactProperty **properties) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE SetProps(DWORD count, const ContactProperty *properties) = 0;        // 5
};

struct ContactNote : Skip<ContactNoteFirst, 10>
{
    virtual HRESULT STDMETHODCALLTYPE Delete() = 0; // 16
};

struct ContactNotesFirst : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetIdsFromNames(DWORD count, const NamedProperty *names, DWORD *ids) = 0; // 3
};

struct ContactNotes : Skip<ContactNotesFirst, 13>
{
    virtual HRESULT STDMETHODCALLTYPE AddItem(int idType, DWORD size, const ItemId *id, PCWSTR remoteId,
                                              ContactNote **note) = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE LookupItem(int idType, DWORD size, const ItemId *id,
                                                 ContactNote **note) = 0; // 18
};

const DWORD SyncAdded = 1;
const DWORD SyncModified = 2;
const DWORD SyncRemoved = 4;

struct SyncChange : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetChangeType(DWORD *type) = 0;                       // 3
    virtual HRESULT STDMETHODCALLTYPE GetObjectId(int idType, DWORD *size, ItemId *id) = 0; // 4
};

enum SyncOutcome
{
    SyncAbandoned,
    SyncToBeContinued, // gives a token for the session that finishes it
    SyncDone
};

struct SyncPartnerFirst : Skip<IUnknown, 5>
{
    virtual HRESULT STDMETHODCALLTYPE GetStoreId(int idType, DWORD *size, ItemId *id) = 0; // 8
};

struct SyncPartner : Skip<SyncPartnerFirst, 6>
{
    virtual HRESULT STDMETHODCALLTYPE StartSyncSession(int scope, int idType, DWORD size, const ItemId *folder,
                                                       int conflictPolicy, IUnknown *filter, IUnknown *token) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE GetNextChange(SyncChange **change) = 0;                                      // 16
    virtual void Reserved17() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetExceptionOnChange(int idType, DWORD size, const ItemId *id) = 0; // 18
    virtual void Reserved19() = 0;
    virtual void Reserved20() = 0;
    virtual HRESULT STDMETHODCALLTYPE EndSyncSession(SyncOutcome outcome, IUnknown **token) = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE GetRootFolder(ContactNotes **notes) = 0;                   // 22
};

struct __declspec(uuid("21e1b5a4-0010-437a-bfa7-9d1455238f39")) SyncServices : Skip<IUnknown, 8>
{
    virtual HRESULT STDMETHODCALLTYPE AddSyncPartner(DWORD store, REFGUID id, PCWSTR name, const TrackSchema *schema,
                                                     SyncPartner **partner) = 0;                        // 11
    virtual HRESULT STDMETHODCALLTYPE GetSyncPartner(DWORD store, REFGUID id, SyncPartner **partner) = 0; // 12
};

// {05058F23-20BE-11D2-8F18-0000F87A4335}
const CLSID CLSID_Contacts = {0x05058f23, 0x20be, 0x11d2, {0x8f, 0x18, 0x00, 0x00, 0xf8, 0x7a, 0x43, 0x35}};
// {40B47A8F-C442-4F06-8304-AA1058EDEEA0}
const CLSID CLSID_SyncServices = {0x40b47a8f, 0xc442, 0x4f06, {0x83, 0x04, 0xaa, 0x10, 0x58, 0xed, 0xee, 0xa0}};
