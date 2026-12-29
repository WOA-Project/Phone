/*++

Module Name:

    MessageProvider.h

Abstract:

    Windows has a place for an object that it makes when it starts to watch for new messages, and
    asks about each of them after it is stored and before the chat app hears of it. Two things that
    MessagingDataModel2.dll did are attached to it.

    19564 dropped the watch over the contacts, see MessageRethreading.h. It runs as long as this
    object exists.

    25227 dropped quiet hours. Messages that arrive while do not disturb is on get a mark, and the messaging app writes
    "During quiet hours" next to them.

    MessagingAssistantMode did this for each message on its way into the store. The mark is set here
    now.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#pragma once
#include "MessageRethreading.h"
#include <set>
#include <wrl/client.h>

class MessageProvider : public Object<MessagingNotificationProvider>
{
    SRWLOCK m_lock = SRWLOCK_INIT;
    Microsoft::WRL::ComPtr<MessageStore> m_store;
    MessageRethreading *m_rethreading = nullptr;
    bool m_marksMessages = false;
    std::set<DWORD> m_known; // the messages of the last days
    bool m_ready = false;    // m_known is read

    ~MessageProvider();
    HRESULT OpenStore();
    void StartRethreading();
    HRESULT OpenMessages(MessageEnumerator **messages);
    HRESULT ReadMessages(bool isQuiet);
    void HandleNewMessages();

public:
    void Start(DWORD build);

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override;
    STDMETHODIMP HandleEmergencyCallbackMode(BOOL *handled) override;
    STDMETHODIMP HandleAssistantMode(IUnknown *message, BOOL *handled) override;
    STDMETHODIMP HandleDrivingMode(IUnknown *message, BOOL *handled) override;
};

//
// QuietHoursOfUser.cpp
//
bool IsQuietForMessages();
