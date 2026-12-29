/*++

Module Name:

    MessageStore.h

Abstract:

    The parts of MessagingDataModel2.dll that are needed here. The positions of the functions are
    the same from 19564 to 29712.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#pragma once
#include "ContactStore.h"

//
// Windows makes this object when it starts to watch for new messages, and asks it about every new
// message before the chat app hears of it. No build has one, so it uses an empty one of its own.
//
struct __declspec(uuid("98f831ec-4b96-4ca3-82d9-f58f0f34d562")) MessagingNotificationProvider : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE HandleEmergencyCallbackMode(BOOL *handled) = 0; // 3

    //
    // Until 23595
    //
    virtual HRESULT STDMETHODCALLTYPE HandleAssistantMode(IUnknown *message, BOOL *handled) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE HandleDrivingMode(IUnknown *message, BOOL *handled) = 0;   // 5
};

struct MessageId : Skip<IUnknown, 8>
{
    virtual HRESULT STDMETHODCALLTYPE GetObjectId(DWORD *id) = 0; // 11
};

struct MessageWrite : Skip<MessageId, 17>
{
    virtual HRESULT STDMETHODCALLTYPE WriteMessage() = 0; // 29
};

struct MessageToast : Skip<MessageWrite, 6>
{
    virtual HRESULT STDMETHODCALLTYPE SetSuppressToastPopup(BOOL suppress) = 0; // 36
};

struct MessageDirection : Skip<MessageToast, 17>
{
    virtual HRESULT STDMETHODCALLTYPE GetOutgoing(BOOL *outgoing) = 0; // 54
};

struct Message : Skip<MessageDirection, 48>
{
    virtual HRESULT STDMETHODCALLTYPE SetReceivedDuringQuietHours(BOOL quiet) = 0; // 103
};

struct MessageEnumerator : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE MoveNext() = 0; // 3, S_OK while there is one
    virtual HRESULT STDMETHODCALLTYPE GetCurrent(Message **message) = 0; // 4
};

const int RecipientPhoneOrMail = 1;
const int RecipientChat = 3;

struct __declspec(uuid("22f73986-0e72-4b34-be10-cea0fadde335")) MessageRecipient : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetAddress(PWSTR *address) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE SetAddress(PCWSTR address) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE GetType(int *type) = 0;         // 5
    virtual HRESULT STDMETHODCALLTYPE SetType(int type) = 0;          // 6
    virtual void Reserved7() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProviderId(DWORD provider) = 0; // 8
};

struct __declspec(uuid("7fe02dbd-7d62-419f-9e37-87c89b8799e6")) MessageRecipients : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE AddRecipient(PCWSTR address, int type, DWORD provider, LONG contact) = 0; // 3
    virtual void Reserved4() = 0;
    virtual void Reserved5() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRecipient(DWORD index, MessageRecipient **recipient) = 0; // 6
};

struct MessageStoreFirst : Skip<IUnknown, 28>
{
    virtual HRESULT STDMETHODCALLTYPE GetNewIncomingMessagesEnumerator(FILETIME since,
                                                                       MessageEnumerator **messages) = 0; // 31
};

//
// The last two move a part of the messages at a time, until there is no more.
//
struct __declspec(uuid("75b53853-1060-4c3b-921d-0d71ec07ed3c")) MessageStore : Skip<MessageStoreFirst, 8>
{
    virtual HRESULT STDMETHODCALLTYPE RethreadConversationByAggregateIDInBatches(const ItemId *from, const ItemId *to,
                                                                                 BOOL *more) = 0; // 40
    virtual HRESULT STDMETHODCALLTYPE RethreadConversationByRawAddressInBatches(MessageRecipient *from,
                                                                                const ItemId *to, BOOL *more) = 0; // 41
};

// {A1BD5AC8-E534-4FB0-9584-A9A4BE484149}
const CLSID CLSID_MessagingNotificationProvider = {
    0xa1bd5ac8, 0xe534, 0x4fb0, {0x95, 0x84, 0xa9, 0xa4, 0xbe, 0x48, 0x41, 0x49}};
// {FB4D76FE-8863-4027-9D8A-4A00BEDF74D7}
const CLSID CLSID_MessageStore = {
    0xfb4d76fe, 0x8863, 0x4027, {0x9d, 0x8a, 0x4a, 0x00, 0xbe, 0xdf, 0x74, 0xd7}};
// {630BB917-AA3B-4CF5-9D24-AAD1F7D4297A}
const CLSID CLSID_MessageRecipients = {
    0x630bb917, 0xaa3b, 0x4cf5, {0x9d, 0x24, 0xaa, 0xd1, 0xf7, 0xd4, 0x29, 0x7a}};
// {A35C5B62-6032-4CAF-BB23-F0556BFF94FF}
const CLSID CLSID_MessageRecipient = {
    0xa35c5b62, 0x6032, 0x4caf, {0xbb, 0x23, 0xf0, 0x55, 0x6b, 0xff, 0x94, 0xff}};
