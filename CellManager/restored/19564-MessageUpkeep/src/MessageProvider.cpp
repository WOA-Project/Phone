/*++

Module Name:

    MessageProvider.cpp

Abstract:

    Finds the messages that are new and marks them, and starts the watch over the contacts. See
    MessageProvider.h.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#include "MessageProvider.h"
#include <exception>

using Microsoft::WRL::ComPtr;

namespace
{
const DWORD FirstBuildWithoutQuietHours = 25227;

//
// The time of a message comes from the network. A message that waited there is older than the last
// one, so its time does not say whether it is new.
//
const UINT64 TimeToLookBack = 3 * 24 * 60 * 60 * 10000000ull;

FILETIME GetFirstTime()
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER time = {{now.dwLowDateTime, now.dwHighDateTime}};
    time.QuadPart -= TimeToLookBack;
    return {time.LowPart, time.HighPart};
}

//
// MessagingAssistantMode::ScreenMessage, plus the write that came after it
//
HRESULT MarkMessage(Message *message)
{
    BOOL outgoing = TRUE;
    HRESULT hr = message->GetOutgoing(&outgoing);
    if (FAILED(hr) || outgoing)
    {
        return hr;
    }
    hr = message->SetSuppressToastPopup(FALSE);
    if (SUCCEEDED(hr))
    {
        hr = message->SetReceivedDuringQuietHours(TRUE);
    }
    return SUCCEEDED(hr) ? message->WriteMessage() : hr;
}
}

MessageProvider::~MessageProvider()
{
    if (m_rethreading != nullptr)
    {
        m_rethreading->Stop();
        m_rethreading->Release();
    }
}

HRESULT MessageProvider::OpenStore()
{
    return (m_store != nullptr) ? S_OK
                                : CoCreateInstance(CLSID_MessageStore, nullptr, CLSCTX_ALL,
                                                   IID_PPV_ARGS(m_store.GetAddressOf()));
}

HRESULT MessageProvider::OpenMessages(MessageEnumerator **messages)
{
    const HRESULT hr = OpenStore();
    if (FAILED(hr))
    {
        return hr;
    }
    return m_store->GetNewIncomingMessagesEnumerator(GetFirstTime(), messages);
}

HRESULT MessageProvider::ReadMessages(bool isQuiet)
{
    ComPtr<MessageEnumerator> messages;
    HRESULT hr = OpenMessages(messages.GetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    if (messages == nullptr)
    {
        return E_UNEXPECTED;
    }

    std::set<DWORD> found;
    HRESULT readError = S_OK;

    while ((hr = messages->MoveNext()) == S_OK)
    {
        ComPtr<Message> message;
        DWORD id = 0;

        HRESULT result = messages->GetCurrent(message.GetAddressOf());
        if (SUCCEEDED(result))
        {
            result = (message != nullptr) ? message->GetObjectId(&id) : E_UNEXPECTED;
        }
        if (FAILED(result))
        {
            if (SUCCEEDED(readError))
            {
                readError = result;
            }
            continue;
        }

        //
        // Screen an incoming message once, even if the enumerator returns it
        // again after WriteMessage.
        //
        const bool first = found.insert(id).second;
        if (first && m_ready && isQuiet && (m_known.count(id) == 0))
        {
            MarkMessage(message.Get());
        }
    }

    if (FAILED(hr) || FAILED(readError))
    {
        //
        // A missing row does not establish that its message was removed.
        // Remember all previous IDs and wait for a complete initial snapshot
        // before treating any message as new.
        //
        found.insert(m_known.begin(), m_known.end());
        m_known.swap(found);
        return FAILED(hr) ? hr : readError;
    }

    m_known.swap(found);
    m_ready = true;
    return S_OK;
}

void MessageProvider::StartRethreading()
{
    if (FAILED(OpenStore()))
    {
        return;
    }
    m_rethreading = new MessageRethreading;
    if (FAILED(m_rethreading->Start(m_store.Get())))
    {
        m_rethreading->Stop();
        SafeRelease(m_rethreading);
    }
}

//
// New messages must go on if something here fails.
//
void MessageProvider::Start(DWORD build)
{
    try
    {
        StartRethreading();
    }
    catch (const std::exception&)
    {
    }

    m_marksMessages = (build >= FirstBuildWithoutQuietHours);
    if (!m_marksMessages)
    {
        return;
    }

    //
    // What is there already is not new.
    //
    try
    {
        ReadMessages(false);
    }
    catch (const std::exception&)
    {
    }
}

void MessageProvider::HandleNewMessages()
{
    const bool isQuiet = IsQuietForMessages();
    AcquireSRWLockExclusive(&m_lock);
    try
    {
        ReadMessages(isQuiet);
    }
    catch (const std::exception&)
    {
    }
    ReleaseSRWLockExclusive(&m_lock);
}

STDMETHODIMP MessageProvider::QueryInterface(REFIID iid, void **object)
{
    return Object::QueryInterface((iid == __uuidof(MessagingNotificationProvider)) ? __uuidof(IUnknown) : iid, object);
}

//
// The answer is that of the empty object of Windows: go on as usual.
//
STDMETHODIMP MessageProvider::HandleEmergencyCallbackMode(BOOL *handled)
{
    if (handled == nullptr)
    {
        return E_POINTER;
    }
    *handled = FALSE;
    if (m_marksMessages)
    {
        HandleNewMessages();
    }
    return S_OK;
}

STDMETHODIMP MessageProvider::HandleAssistantMode(IUnknown *, BOOL *handled)
{
    if (handled == nullptr)
    {
        return E_POINTER;
    }
    *handled = FALSE;
    return S_OK;
}

STDMETHODIMP MessageProvider::HandleDrivingMode(IUnknown *, BOOL *handled)
{
    if (handled == nullptr)
    {
        return E_POINTER;
    }
    *handled = FALSE;
    return S_OK;
}
