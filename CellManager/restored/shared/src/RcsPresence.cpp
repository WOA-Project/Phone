/*++

Module Name:

    RcsPresence.cpp

Abstract:

    RcsPresenceManager of the phone service of 23595: asks the network what a contact can do in
    a call, and tells it what this phone can do.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "RcsPresence.h"
#include <roapi.h>
#include <winstring.h>
#include <wrl/wrappers/corewrappers.h>
#include <map>
#include <string>
#include <vector>

using namespace Microsoft::WRL;
using Microsoft::WRL::Wrappers::HStringReference;

ActivateRcsClass g_activateRcsClass = RoActivateInstance;

namespace
{
const WCHAR ConfigKey[] = L"Software\\Microsoft\\RcsPresence";
const WCHAR PresenceServiceClass[] = L"Windows.Phone.Restricted.Cellular.RcsPresence.RcsPresenceService";
const WCHAR AddressClass[] = L"Windows.Phone.Restricted.Cellular.RcsPresence.RcsAddress";
const WCHAR DescriptionClass[] = L"Windows.Phone.Restricted.Cellular.RcsPresence.RcsServiceDescription";
const WCHAR CallService[] = L"org.3gpp.urn:urn-7:3gpp-service.ims.icsi.mmtel";
const std::chrono::milliseconds LockTime(500);
const HRESULT Busy = HRESULT_FROM_WIN32(RPC_S_CALL_IN_PROGRESS);
const DWORD LongestCacheSeconds = 3600;
const int ResponseOk = 200;

DWORD ReadConfig(PCWSTR name, DWORD fallback)
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    return (RegGetValueW(HKEY_LOCAL_MACHINE, ConfigKey, name, RRF_RT_REG_DWORD, nullptr, &value, &size) ==
            ERROR_SUCCESS)
               ? value
               : fallback;
}

HRESULT LastError()
{
    const DWORD error = GetLastError();
    return HRESULT_FROM_WIN32(error);
}

template <class T>
HRESULT Activate(PCWSTR name, ComPtr<T>& object)
{
    ComPtr<IInspectable> instance;
    const HRESULT hr = g_activateRcsClass(HStringReference(name, static_cast<UINT>(wcslen(name))).Get(), &instance);
    return SUCCEEDED(hr) ? instance.CopyTo(__uuidof(T), reinterpret_cast<void **>(object.ReleaseAndGetAddressOf())) : hr;
}

//
// Keeps this module and its count of objects right for the WRL classes here.
//
class Counted
{
protected:
    Counted()
    {
        InterlockedIncrement(&g_objects);
    }
    ~Counted()
    {
        InterlockedDecrement(&g_objects);
    }
};

//
// WaitForCompletion. There is no limit in time.
//
template <class Handler>
class Completed : public RuntimeClass<RuntimeClassFlags<ClassicCom>, Handler, FtmBase>, Counted
{
public:
    Wrappers::Event Done;
    volatile LONG Status = static_cast<LONG>(AsyncStatus::Started);

    Completed()
        : Done(CreateEventExW(nullptr, nullptr, 0, EVENT_ALL_ACCESS))
    {
    }

    STDMETHODIMP Invoke(IInspectable *, AsyncStatus status) override
    {
        InterlockedExchange(&Status, static_cast<LONG>(status));
        SetEvent(Done.Get());
        return S_OK;
    }
};

template <class Handler, class Result>
HRESULT WaitForResult(RcsOperation<Handler, Result> *operation, Result *result)
{
    if (operation == nullptr)
    {
        return E_UNEXPECTED;
    }
    const ComPtr<Completed<Handler>> completed = Make<Completed<Handler>>();
    if (completed == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    if (!completed->Done.IsValid())
    {
        return LastError();
    }

    HRESULT hr = operation->put_Completed(completed.Get());
    if (SUCCEEDED(hr))
    {
        HANDLE done = completed->Done.Get();
        DWORD index;
        hr = CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS, INFINITE, 1, &done, &index);
    }
    if (SUCCEEDED(hr) && (completed->Status != static_cast<LONG>(AsyncStatus::Completed)))
    {
        ComPtr<IAsyncInfo> info;
        if (SUCCEEDED(operation->QueryInterface(IID_PPV_ARGS(&info))))
        {
            info->get_ErrorCode(&hr);
        }
    }
    return SUCCEEDED(hr) ? operation->GetResults(result) : hr;
}

HRESULT WaitForResponse(RcsResponseOperation *operation)
{
    ComPtr<IRcsResponse> response;
    int code = 0;
    HRESULT hr = WaitForResult(operation, response.GetAddressOf());
    if (SUCCEEDED(hr))
    {
        hr = (response != nullptr) ? response->get_ResponseCode(&code) : E_UNEXPECTED;
    }
    return FAILED(hr) ? hr : (code == ResponseOk) ? S_OK : E_FAIL;
}

//
// The list of descriptions to publish
//
class DescriptionIterator : public RuntimeClass<RuntimeClassFlags<WinRt>, IRcsDescriptionIterator, FtmBase>, Counted
{
    InspectableClass(L"Windows.Foundation.Collections.IIterator`1<Windows.Phone.Restricted.Cellular.RcsPresence."
                     L"RcsServiceDescription>",
                     BaseTrust)

    const std::vector<ComPtr<IRcsServiceDescription>> m_items;
    size_t m_index = 0;

public:
    explicit DescriptionIterator(const std::vector<ComPtr<IRcsServiceDescription>>& items)
        : m_items(items)
    {
    }

    STDMETHODIMP get_Current(IRcsServiceDescription **item) override
    {
        *item = nullptr;
        return (m_index < m_items.size()) ? m_items[m_index].CopyTo(item) : E_BOUNDS;
    }

    STDMETHODIMP get_HasCurrent(boolean *has) override
    {
        *has = m_index < m_items.size();
        return S_OK;
    }

    STDMETHODIMP MoveNext(boolean *has) override
    {
        if (m_index < m_items.size())
        {
            m_index++;
        }
        return get_HasCurrent(has);
    }

    STDMETHODIMP GetMany(unsigned capacity, IRcsServiceDescription **items, unsigned *count) override
    {
        *count = 0;
        while ((*count < capacity) && (m_index < m_items.size()))
        {
            m_items[m_index++].CopyTo(&items[(*count)++]);
        }
        return S_OK;
    }
};

class DescriptionList : public RuntimeClass<RuntimeClassFlags<WinRt>, IRcsDescriptionList, FtmBase>, Counted
{
    InspectableClass(L"Windows.Foundation.Collections.IVector`1<Windows.Phone.Restricted.Cellular.RcsPresence."
                     L"RcsServiceDescription>",
                     BaseTrust)

public:
    std::vector<ComPtr<IRcsServiceDescription>> Items;

    STDMETHODIMP First(IRcsDescriptionIterator **iterator) override
    {
        *iterator = nullptr;
        try
        {
            const ComPtr<DescriptionIterator> made = Make<DescriptionIterator>(Items);
            return (made != nullptr) ? made.CopyTo(iterator) : E_OUTOFMEMORY;
        }
        catch (const std::exception&)
        {
            return E_OUTOFMEMORY;
        }
    }
};

//
// Keeps the last answer about a contact.
//
class CapabilitiesReceivedHandler
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IRcsCapabilitiesReceivedHandler, FtmBase>, Counted
{
    SRWLOCK m_lock = SRWLOCK_INIT;
    ComPtr<IRcsCapabilitiesReceivedArgs> m_args;

public:
    Wrappers::Event Received;

    HRESULT RuntimeClassInitialize()
    {
        Received.Attach(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        return Received.IsValid() ? S_OK : LastError();
    }

    ComPtr<IRcsCapabilitiesReceivedArgs> GetArgs()
    {
        AcquireSRWLockShared(&m_lock);
        ComPtr<IRcsCapabilitiesReceivedArgs> args = m_args;
        ReleaseSRWLockShared(&m_lock);
        return args;
    }

    STDMETHODIMP Invoke(IInspectable *, IRcsCapabilitiesReceivedArgs *args) override
    {
        ComPtr<IRcsCapabilitiesReceivedArgs> old = args;
        AcquireSRWLockExclusive(&m_lock);
        m_args.Swap(old);
        ReleaseSRWLockExclusive(&m_lock);
        SetEvent(Received.Get());
        return S_OK;
    }
};

//
// The network wants to hear again what the phone can do.
//
class PublishRequestedHandler
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IRcsPublishRequestedHandler, FtmBase>, Counted
{
    Wrappers::CriticalSection m_lock;
    WeakRef m_manager;

public:
    HRESULT RuntimeClassInitialize(IRcsPresencePublisherStateChanged *manager)
    {
        return AsWeak(manager, &m_manager);
    }

    STDMETHODIMP Invoke(IInspectable *, IRcsPublishCapabilitiesRequestedArgs *args) override
    {
        int reason = 0;
        int network = 0;
        HRESULT hr = args->get_Reason(&reason);
        if (SUCCEEDED(hr))
        {
            hr = args->get_NetworkType(&network);
        }
        if (FAILED(hr))
        {
            return hr;
        }

        const auto lock = m_lock.Lock();
        ComPtr<IRcsPresencePublisherStateChanged> manager;
        hr = m_manager.As(&manager);
        if (SUCCEEDED(hr) && (manager != nullptr))
        {
            if (reason == RcsPublishNetworkChanged)
            {
                manager->OnNetworkSupportVideoChanged((network == 1) || (network == 8));
            }
            manager->OnPublishRequested();
        }
        return hr;
    }
};

//
// An event of the class that ends with this object
//
class EventToken
{
    typedef HRESULT (STDMETHODCALLTYPE IRcsPresenceService::*RemoveHandler)(EventRegistrationToken);

    ComPtr<IRcsPresenceService> m_service;
    RemoveHandler m_remove = nullptr;
    EventRegistrationToken m_token = {};

public:
    EventToken() = default;
    EventToken(const EventToken&) = delete;
    EventToken& operator=(const EventToken&) = delete;

    ~EventToken()
    {
        Reset();
    }

    void Reset()
    {
        if (m_service != nullptr)
        {
            (m_service.Get()->*m_remove)(m_token);
            m_service.Reset();
        }
    }

    void Set(IRcsPresenceService *service, RemoveHandler remove, EventRegistrationToken token)
    {
        Reset();
        m_service = service;
        m_remove = remove;
        m_token = token;
    }
};

//
// What contacts could do a short while ago, for all managers
//
class PresenceCache
{
    struct Entry
    {
        DWORD Time;
        int Capabilities;
    };

    SRWLOCK m_lock = SRWLOCK_INIT;
    std::map<std::wstring, Entry> m_entries;
    DWORD m_lifetime = 0;
    bool m_known = false;

public:
    void Initialize()
    {
        AcquireSRWLockExclusive(&m_lock);
        if (!m_known)
        {
            m_lifetime = min(ReadConfig(L"MinAvailabilityCacheInSeconds", 10), LongestCacheSeconds) * 1000;
            m_known = true;
        }
        ReleaseSRWLockExclusive(&m_lock);
    }

    bool Get(PCWSTR uri, int *capabilities)
    {
        const DWORD now = GetTickCount();
        bool found = false;
        AcquireSRWLockExclusive(&m_lock);
        for (auto entry = m_entries.begin(); entry != m_entries.end();)
        {
            if (now - entry->second.Time > m_lifetime)
            {
                entry = m_entries.erase(entry);
                continue;
            }
            if (entry->first == uri)
            {
                *capabilities = entry->second.Capabilities;
                found = true;
            }
            ++entry;
        }
        ReleaseSRWLockExclusive(&m_lock);
        return found;
    }

    void Add(PCWSTR uri, int capabilities)
    {
        AcquireSRWLockExclusive(&m_lock);
        try
        {
            m_entries[uri] = {GetTickCount(), capabilities};
        }
        catch (const std::exception&)
        {
            // it is asked for again then
        }
        ReleaseSRWLockExclusive(&m_lock);
    }
} g_cache;

class RcsPresenceManager
    : public RuntimeClass<RuntimeClassFlags<WinRt>, IRcsPresenceManager, IRcsPresencePublisherStateChanged, FtmBase>,
      Counted
{
    InspectableClass(L"WindowsInternal.ApplicationModel.Calls.RcsPresenceManager", BaseTrust)

    std::recursive_timed_mutex m_lock;
    ComPtr<IRcsPresenceService> m_service;
    ComPtr<CapabilitiesReceivedHandler> m_received;
    EventToken m_receivedToken;
    ComPtr<PublishRequestedHandler> m_requested;
    EventToken m_requestedToken;
    bool m_networkHasVideo = false;
    int m_published = VideoCapabilityNone;
    bool m_requestOnly = false;

    typedef std::unique_lock<std::recursive_timed_mutex> Lock;

    HRESULT InitializeService();
    HRESULT EnsureService();
    HRESULT Request(HSTRING uri, ComPtr<IRcsCapabilitiesReceivedArgs>& args);
    static HRESULT HasVideo(IRcsCapabilitiesReceivedArgs *args, bool *video);
    HRESULT Publish(int capabilities);

public:
    HRESULT RuntimeClassInitialize(bool requestOnly)
    {
        m_requestOnly = requestOnly;
        g_cache.Initialize();
        return S_OK;
    }

    STDMETHODIMP RequestCapabilities(HSTRING uri, int *capabilities) override;
    STDMETHODIMP PublishCapabilities(int capabilities) override;
    STDMETHODIMP_(void) OnNetworkSupportVideoChanged(int supported) override;
    STDMETHODIMP_(void) OnPublishRequested() override;
};

HRESULT RcsPresenceManager::InitializeService()
{
    m_received.Reset();
    m_requested.Reset();
    m_service.Reset();

    HRESULT hr = Activate(PresenceServiceClass, m_service);
    if (SUCCEEDED(hr))
    {
        hr = MakeAndInitialize<CapabilitiesReceivedHandler>(&m_received);
    }
    EventRegistrationToken token = {};
    if (SUCCEEDED(hr))
    {
        hr = m_service->add_CapabilitiesReceived(m_received.Get(), &token);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    m_receivedToken.Set(m_service.Get(), &IRcsPresenceService::remove_CapabilitiesReceived, token);

    if (!m_requestOnly)
    {
        hr = MakeAndInitialize<PublishRequestedHandler>(&m_requested,
                                                        static_cast<IRcsPresencePublisherStateChanged *>(this));
        if (SUCCEEDED(hr))
        {
            hr = m_service->add_PublishCapabilitiesRequested(m_requested.Get(), &token);
        }
        if (SUCCEEDED(hr))
        {
            m_requestedToken.Set(m_service.Get(), &IRcsPresenceService::remove_PublishCapabilitiesRequested, token);
        }
    }
    return hr;
}

//
// The class can live in another process, which may have gone since.
//
HRESULT RcsPresenceManager::EnsureService()
{
    HRESULT hr = (m_service != nullptr) ? S_OK : InitializeService();
    ComPtr<IRcsService> service;
    if (SUCCEEDED(hr))
    {
        hr = m_service.As(&service);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    int status = 0;
    if (service->get_Status(&status) == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE))
    {
        hr = InitializeService();
        if (SUCCEEDED(hr))
        {
            hr = m_service.As(&service);
        }
        if (SUCCEEDED(hr))
        {
            hr = service->get_Status(&status);
        }
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (status == RcsServiceRunning)
    {
        return S_OK;
    }

    ComPtr<RcsStatusOperation> operation;
    hr = service->StartAsync(&operation);
    return SUCCEEDED(hr) ? WaitForResult(operation.Get(), &status) : hr;
}

HRESULT RcsPresenceManager::Request(HSTRING uri, ComPtr<IRcsCapabilitiesReceivedArgs>& args)
{
    ComPtr<ABI::Windows::Foundation::IUriRuntimeClassFactory> factory;
    ComPtr<ABI::Windows::Foundation::IUriRuntimeClass> target;
    ComPtr<IRcsAddress> address;
    HRESULT hr = RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Foundation_Uri).Get(),
                                        IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr))
    {
        hr = factory->CreateUri(uri, &target);
    }
    if (SUCCEEDED(hr))
    {
        hr = Activate(AddressClass, address);
    }
    if (SUCCEEDED(hr))
    {
        hr = address->put_Uri(target.Get());
    }
    if (SUCCEEDED(hr) && !ResetEvent(m_received->Received.Get()))
    {
        hr = LastError();
    }
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<RcsResponseOperation> operation;
    hr = m_service->RequestCapabilitiesAsync(address.Get(), &operation);
    if (SUCCEEDED(hr))
    {
        hr = WaitForResponse(operation.Get());
    }
    if (SUCCEEDED(hr))
    {
        HANDLE received = m_received->Received.Get();
        DWORD index;
        hr = CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS,
                                      1000 * ReadConfig(L"MaxWaitForCapabilitiesRequestInSeconds", 10), 1, &received,
                                      &index);
    }
    if (SUCCEEDED(hr))
    {
        args = m_received->GetArgs();
    }
    return hr;
}

HRESULT RcsPresenceManager::HasVideo(IRcsCapabilitiesReceivedArgs *args, bool *video)
{
    ComPtr<IRcsServiceTupleView> tuples;
    unsigned count = 0;
    *video = false;
    HRESULT hr = (args != nullptr) ? args->get_ServiceTuples(&tuples) : E_UNEXPECTED;
    if (SUCCEEDED(hr))
    {
        hr = tuples->get_Size(&count);
    }
    for (unsigned i = 0; SUCCEEDED(hr) && (i < count); i++)
    {
        ComPtr<IRcsServiceTuple> tuple;
        ComPtr<IRcsServiceDescription> description;
        int media = 0;
        hr = tuples->GetAt(i, &tuple);
        if (SUCCEEDED(hr))
        {
            hr = tuple->get_ServiceDescription(&description);
        }
        if (SUCCEEDED(hr))
        {
            hr = description->get_MediaCapabilities(&media);
        }
        if (SUCCEEDED(hr) && (media == RcsMediaVideo))
        {
            Wrappers::HString id;
            hr = description->get_ServiceId(id.GetAddressOf());
            if (SUCCEEDED(hr) && (wcscmp(id.GetRawBuffer(nullptr), CallService) == 0))
            {
                *video = true;
            }
        }
    }
    return hr;
}

STDMETHODIMP RcsPresenceManager::RequestCapabilities(HSTRING uri, int *capabilities)
{
    PCWSTR text = WindowsGetStringRawBuffer(uri, nullptr);
    *capabilities = VideoCapabilityNone;
    if (g_cache.Get(text, capabilities))
    {
        return S_OK;
    }

    const Lock lock(m_lock, LockTime);
    if (!lock)
    {
        return Busy;
    }
    ComPtr<IRcsCapabilitiesReceivedArgs> args;
    bool video = false;
    HRESULT hr = EnsureService();
    if (SUCCEEDED(hr))
    {
        hr = Request(uri, args);
    }
    if (SUCCEEDED(hr))
    {
        hr = HasVideo(args.Get(), &video);
    }
    if (SUCCEEDED(hr))
    {
        if (video)
        {
            *capabilities |= VideoCapabilityCall;
        }
        g_cache.Add(text, *capabilities);
    }
    return hr;
}

//
// The original has one description and puts it into the list twice when there is video, so that both
// then say so. Kept that way.
//
HRESULT RcsPresenceManager::Publish(int capabilities)
try
{
    const ComPtr<DescriptionList> list = Make<DescriptionList>();
    if (list == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    ComPtr<IRcsServiceDescription> description;
    HRESULT hr = Activate(DescriptionClass, description);
    if (SUCCEEDED(hr))
    {
        hr = description->put_ServiceId(HStringReference(CallService).Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = description->put_Version(HStringReference(L"1.0").Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = description->put_Description(HStringReference(L"VoLTE Voice").Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = description->put_MediaCapabilities(RcsMediaVoice);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    list->Items.push_back(description);

    if ((capabilities & VideoCapabilityCall) != 0)
    {
        hr = description->put_Description(HStringReference(L"VoLTE Voice & Video").Get());
        if (SUCCEEDED(hr))
        {
            hr = description->put_MediaCapabilities(RcsMediaVideo);
        }
        if (FAILED(hr))
        {
            return hr;
        }
        list->Items.push_back(description);
    }

    ComPtr<RcsResponseOperation> operation;
    hr = m_service->PublishCapabilitiesAsync(nullptr, list.Get(), &operation);
    return SUCCEEDED(hr) ? WaitForResponse(operation.Get()) : hr;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

STDMETHODIMP RcsPresenceManager::PublishCapabilities(int capabilities)
{
    const Lock lock(m_lock, LockTime);
    if (!lock)
    {
        return Busy;
    }
    if (m_requestOnly)
    {
        m_service.Reset();
        m_requestOnly = false;
    }
    HRESULT hr = EnsureService();
    if (SUCCEEDED(hr))
    {
        hr = Publish(capabilities);
    }
    if (SUCCEEDED(hr))
    {
        m_published = capabilities;
    }
    return hr;
}

STDMETHODIMP_(void) RcsPresenceManager::OnNetworkSupportVideoChanged(int supported)
{
    const Lock lock(m_lock);
    m_networkHasVideo = (supported != 0);
}

STDMETHODIMP_(void) RcsPresenceManager::OnPublishRequested()
{
    PublishCapabilities(m_networkHasVideo ? m_published : (m_published & ~VideoCapabilityCall));
}
}

HRESULT CreateRcsPresenceManager(bool requestOnly, IRcsPresenceManager **manager)
{
    *manager = nullptr;
    ComPtr<RcsPresenceManager> made;
    const HRESULT hr = MakeAndInitialize<RcsPresenceManager>(&made, requestOnly);
    return SUCCEEDED(hr) ? made.CopyTo(manager) : hr;
}
