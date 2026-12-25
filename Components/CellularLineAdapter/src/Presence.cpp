/*++

Module Name:

    Presence.cpp

Abstract:

    Which contacts can take video calls, and telling the network that this device can (IR.94).

    This is RcsPresenceManager and VideoCapabilityPublisher of the 19564 service, which current
    desktop builds do not have. Behind it there is a WinRT class that belongs to the modem, as
    before: QcRcsPresSvc on Qualcomm phones. Whatever registers that class is used. Without it
    the activation error is the answer, also as before.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "RcsPresence.h"
#include <map>
#include <roapi.h>
#include <windows.foundation.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HString;
using Microsoft::WRL::Wrappers::HStringReference;
namespace Foundation = ABI::Windows::Foundation;

namespace
{
const HRESULT lockTimeout = static_cast<HRESULT>(0x800705BF);

//
// Small objects of our own
//

template <class Base> class Inspectable : public Object<Base>
{
    const GUID m_id;

  public:
    explicit Inspectable(const GUID &id) : m_id(id)
    {
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IInspectable) &&
            iid != __uuidof(IAgileObject) && iid != m_id)
        {
            return E_NOINTERFACE;
        }
        *object = this;
        this->AddRef();
        return S_OK;
    }

    STDMETHODIMP
    GetIids(ULONG *count,
            IID **ids) override
    {
        if (!count || !ids)
        {
            return E_POINTER;
        }
        *ids = static_cast<IID *>(CoTaskMemAlloc(sizeof(IID)));
        *count = *ids ? 1 : 0;
        if (*ids)
        {
            **ids = m_id;
        }
        return *ids ? S_OK : E_OUTOFMEMORY;
    }

    STDMETHODIMP
    GetRuntimeClassName(HSTRING *name) override
    {
        if (!name)
        {
            return E_POINTER;
        }
        *name = nullptr;
        return S_OK;
    }

    STDMETHODIMP
    GetTrustLevel(TrustLevel *level) override
    {
        if (!level)
        {
            return E_POINTER;
        }
        *level = BaseTrust;
        return S_OK;
    }
};

//
// A list with one entry.
//
class OneCursor : public Inspectable<DescriptionCursor>
{
    ComPtr<ServiceDescription> m_item;
    bool m_done = false;

  public:
    explicit OneCursor(ServiceDescription *item)
        : Inspectable(IID_DescriptionCursor),
          m_item(item)
    {
    }

    STDMETHODIMP
    get_Current(ServiceDescription **item) override
    {
        if (!item)
        {
            return E_POINTER;
        }
        *item = nullptr;
        return m_done ? E_BOUNDS : m_item.CopyTo(item);
    }

    STDMETHODIMP
    get_HasCurrent(boolean *has) override
    {
        if (!has)
        {
            return E_POINTER;
        }
        *has = !m_done;
        return S_OK;
    }

    STDMETHODIMP
    MoveNext(boolean *has) override
    {
        if (!has)
        {
            return E_POINTER;
        }
        m_done = true;
        *has = false;
        return S_OK;
    }

    STDMETHODIMP
    GetMany(unsigned capacity,
            ServiceDescription **items,
            unsigned *count) override
    {
        if (!count || (capacity && !items))
        {
            return E_POINTER;
        }
        *count = !m_done && capacity ? 1 : 0;
        if (!*count)
        {
            return S_OK;
        }
        m_done = true;
        return m_item.CopyTo(items);
    }
};

class OneDescription : public Inspectable<DescriptionList>
{
    ComPtr<ServiceDescription> m_item;

  public:
    explicit OneDescription(ServiceDescription *item)
        : Inspectable(IID_DescriptionList),
          m_item(item)
    {
    }

    STDMETHODIMP
    First(DescriptionCursor **cursor) override
    {
        if (!cursor)
        {
            return E_POINTER;
        }
        *cursor = new OneCursor(m_item.Get());
        return S_OK;
    }
};

//
// An event of the modem class. The target can go away before the class lets go of this.
//
template <class T, class Target> class Handler : public Object<EventHandler<T>>
{
    const GUID m_id;
    SRWLOCK m_lock = SRWLOCK_INIT;
    Target *m_target;
    void (Target::*m_method)(T *);

  public:
    Handler(const GUID &id,
            Target *target,
            void (Target::*method)(T *))
        : m_id(id),
          m_target(target),
          m_method(method)
    {
    }

    void
    Disconnect()
    {
        AcquireSRWLockExclusive(&m_lock);
        m_target = nullptr;
        ReleaseSRWLockExclusive(&m_lock);
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IAgileObject) && iid != m_id)
        {
            return E_NOINTERFACE;
        }
        *object = this;
        this->AddRef();
        return S_OK;
    }

    STDMETHODIMP
    Invoke(IInspectable *,
           T *arguments) override
    {
        AcquireSRWLockShared(&m_lock);
        if (m_target)
        {
            (m_target->*m_method)(arguments);
        }
        ReleaseSRWLockShared(&m_lock);
        return S_OK;
    }
};

HRESULT
SystemActivate(LPCWSTR name,
               IInspectable **object)
{
    return RoActivateInstance(HStringReference(name, static_cast<UINT>(wcslen(name))).Get(),
                              object);
}

template <class T>
HRESULT
Activate(LPCWSTR name,
         ComPtr<T> &object)
{
    ComPtr<IInspectable> instance;
    HRESULT hr = g_activatePresence(name, &instance);
    return FAILED(hr) ? hr : instance.As(&object);
}

DWORD
ReadValue(LPCWSTR name,
          DWORD fallback)
{
    DWORD value, size = sizeof(value);
    return RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\RcsPresence", name,
                        RRF_RT_REG_DWORD, nullptr, &value, &size)
               ? fallback
               : value;
}

DWORD
RequestTime()
{
    return ReadValue(L"MaxWaitForCapabilitiesRequestInSeconds", 10) * 1000;
}

HRESULT
Wait(IInspectable *operation,
     DWORD time)
{
    ComPtr<IAsyncInfo> info;
    Foundation::AsyncStatus status = Foundation::AsyncStatus::Started;
    HRESULT hr = operation ? operation->QueryInterface(IID_PPV_ARGS(&info)) : E_UNEXPECTED;
    for (const ULONGLONG start = GetTickCount64(); SUCCEEDED(hr); Sleep(10))
    {
        hr = info->get_Status(&status);
        if (FAILED(hr) || status != Foundation::AsyncStatus::Started)
        {
            break;
        }
        if (GetTickCount64() - start >= time)
        {
            info->Cancel();
            return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        }
    }
    if (SUCCEEDED(hr) && status != Foundation::AsyncStatus::Completed)
    {
        HRESULT error = E_FAIL;
        info->get_ErrorCode(&error);
        hr = FAILED(error) ? error : E_FAIL;
    }
    return hr;
}

HRESULT
WaitForResponse(Operation<Response *> *operation)
{
    ComPtr<Response> response;
    int code = 0;
    HRESULT hr = Wait(operation, RequestTime());
    if (SUCCEEDED(hr))
    {
        hr = operation->GetResults(&response);
    }
    if (SUCCEEDED(hr))
    {
        hr = response ? response->get_Code(&code) : E_UNEXPECTED;
    }
    if (FAILED(hr) || code == 200)
    {
        return hr;
    }
    HString phrase;
    response->get_Phrase(phrase.GetAddressOf());
    Log("presence: %d %ls", code, phrase.GetRawBuffer(nullptr));
    return E_FAIL;
}

//
// What contacts could do lately. For the whole process, as each request makes its own manager.
//
class Cache
{
    struct Entry
    {
        ULONGLONG Time;
        DWORD Capabilities;
    };

    SRWLOCK m_lock = SRWLOCK_INIT;
    std::map<std::wstring, Entry> m_entries;

  public:
    bool
    Find(const std::wstring &uri,
         DWORD &capabilities)
    {
        const ULONGLONG age = min(ReadValue(L"MinAvailabilityCacheInSeconds", 10), 3600u) * 1000ull,
                        now = GetTickCount64();
        AcquireSRWLockExclusive(&m_lock);
        for (auto i = m_entries.begin(); i != m_entries.end();)
        {
            if (now - i->second.Time >= age)
            {
                i = m_entries.erase(i);
            }
            else
            {
                ++i;
            }
        }
        auto found = m_entries.find(uri);
        if (found != m_entries.end())
        {
            capabilities = found->second.Capabilities;
        }
        const bool known = found != m_entries.end();
        ReleaseSRWLockExclusive(&m_lock);
        return known;
    }

    void
    Add(const std::wstring &uri,
        DWORD capabilities)
    {
        AcquireSRWLockExclusive(&m_lock);
        m_entries[uri] = {GetTickCount64(), capabilities};
        ReleaseSRWLockExclusive(&m_lock);
    }
} g_cache;

class PresenceManager
{
    typedef Handler<ReceivedArguments, PresenceManager> ReceivedHandler;
    typedef Handler<RequestedArguments, PresenceManager> RequestedHandler;
    const bool m_publishes;
    HANDLE m_lock = CreateMutexW(nullptr, FALSE, nullptr),
           m_received = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ComPtr<PresenceService> m_service;
    ReceivedHandler *m_onReceived = nullptr;
    RequestedHandler *m_onRequested = nullptr;
    EventRegistrationToken m_receivedToken = {}, m_requestedToken = {};
    volatile LONG m_video = FALSE, m_wanted = FALSE, m_networkVideo = TRUE;

    class TimedLock
    {
        HANDLE m_handle;

      public:
        HRESULT Result;

        explicit TimedLock(HANDLE handle) : m_handle(handle)
        {
            const DWORD wait = WaitForSingleObject(handle, 500);
            Result = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED ? S_OK : lockTimeout;
        }

        ~TimedLock()
        {
            if (SUCCEEDED(Result))
            {
                ReleaseMutex(m_handle);
            }
        }
    };

    void
    Close()
    {
        if (m_onReceived)
        {
            m_onReceived->Disconnect();
            if (m_service)
            {
                m_service->remove_CapabilitiesReceived(m_receivedToken);
            }
        }
        if (m_onRequested)
        {
            m_onRequested->Disconnect();
            if (m_service)
            {
                m_service->remove_PublishCapabilitiesRequested(m_requestedToken);
            }
        }
        SafeRelease(m_onReceived);
        SafeRelease(m_onRequested);
        m_service.Reset();
    }

    HRESULT
    Open()
    {
        Close();
        HRESULT hr = Activate(classService, m_service);
        if (SUCCEEDED(hr))
        {
            m_onReceived =
                new ReceivedHandler(IID_ReceivedHandler, this, &PresenceManager::OnReceived);
            hr = m_service->add_CapabilitiesReceived(m_onReceived, &m_receivedToken);
            if (FAILED(hr))
            {
                SafeRelease(m_onReceived);
            }
        }
        if (SUCCEEDED(hr) && m_publishes)
        {
            m_onRequested =
                new RequestedHandler(IID_RequestedHandler, this, &PresenceManager::OnRequested);
            hr = m_service->add_PublishCapabilitiesRequested(m_onRequested, &m_requestedToken);
            if (FAILED(hr))
            {
                SafeRelease(m_onRequested);
            }
        }
        if (FAILED(hr))
        {
            Close();
        }
        return hr;
    }

    //
    // The class lives in a service of its own, which can be stopped or gone.
    //
    HRESULT
    Start()
    {
        ComPtr<RcsService> service;
        ComPtr<Operation<int>> operation;
        int status = 0;
        HRESULT hr = m_service ? S_OK : Open();
        if (SUCCEEDED(hr))
        {
            hr = m_service.As(&service);
        }
        if (SUCCEEDED(hr))
        {
            hr = service->get_Status(&status);
        }
        if (hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE))
        {
            hr = Open();
            if (SUCCEEDED(hr))
            {
                hr = m_service.As(&service);
            }
            if (SUCCEEDED(hr))
            {
                hr = service->get_Status(&status);
            }
        }
        if (FAILED(hr) || status == 1)
        {
            return hr;
        }
        hr = service->StartAsync(&operation);
        if (SUCCEEDED(hr))
        {
            hr = Wait(operation.Get(), RequestTime());
        }
        if (SUCCEEDED(hr))
        {
            hr = operation->GetResults(&status);
        }
        return FAILED(hr) ? hr : status == 1 ? S_OK : E_FAIL;
    }

    void
    OnReceived(ReceivedArguments *arguments)
    {
        ComPtr<TupleView> tuples;
        unsigned count = 0;
        LONG video = FALSE;
        if (arguments && SUCCEEDED(arguments->get_Tuples(&tuples)) && tuples)
        {
            tuples->get_Size(&count);
        }
        for (unsigned i = 0; i < count; i++)
        {
            ComPtr<ServiceTuple> tuple;
            ComPtr<ServiceDescription> description;
            HString id;
            int media = 0;
            if (FAILED(tuples->GetAt(i, &tuple)) || !tuple ||
                FAILED(tuple->get_ServiceDescription(&description)) || !description)
            {
                continue;
            }
            if (FAILED(description->get_MediaCapabilities(&media)) ||
                FAILED(description->get_ServiceId(id.GetAddressOf())))
            {
                continue;
            }
            if (media == mediaVideo && !wcscmp(id.GetRawBuffer(nullptr), callService))
            {
                video = TRUE;
            }
        }
        InterlockedExchange(&m_video, video);
        SetEvent(m_received);
    }

    static HRESULT
    Send(PresenceService *service,
         bool video)
    {
        ComPtr<ServiceDescription> description;
        ComPtr<Operation<Response *>> operation;
        HRESULT hr = Activate(classDescription, description);
        if (SUCCEEDED(hr))
        {
            hr = description->put_ServiceId(HStringReference(callService).Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = description->put_Description(video ? HStringReference(L"VoLTE Voice & Video").Get()
                                                    : HStringReference(L"VoLTE Voice").Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = description->put_Version(HStringReference(L"1.0").Get());
        }
        if (SUCCEEDED(hr))
        {
            hr = description->put_MediaCapabilities(video ? mediaVideo : mediaVoice);
        }
        if (FAILED(hr))
        {
            return hr;
        }
        OneDescription *list = new OneDescription(description.Get());
        hr = service->PublishCapabilitiesAsync(nullptr, list, &operation);
        list->Release();
        return FAILED(hr) ? hr : WaitForResponse(operation.Get());
    }

    //
    // The network wants to hear it again, or the kind of the connection changed. Not from inside
    // the event: the class of the modem waits for it to return.
    //
    struct Again
    {
        ComPtr<PresenceService> Service;
        bool Video;
    };

    static void CALLBACK
    PublishAgain(PTP_CALLBACK_INSTANCE instance,
                 void *parameter)
    {
        CallbackMayRunLong(instance);
        Again *again = static_cast<Again *>(parameter);
        HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
        const HRESULT hr = Send(again->Service.Get(), again->Video);
        if (FAILED(hr))
        {
            Log("video capabilities are not published again: %08lx", hr);
        }
        delete again;
        if (SUCCEEDED(apartment))
        {
            RoUninitialize();
        }
    }

    void
    OnRequested(RequestedArguments *arguments)
    {
        int reason = 0, network = 0;
        if (!arguments || FAILED(arguments->get_Reason(&reason)) ||
            FAILED(arguments->get_NetworkType(&network)))
        {
            return;
        }
        if (reason == 1)
        {
            InterlockedExchange(&m_networkVideo,
                                network == 1 || network == 8); // the connections with video
        }
        Again *again = new Again{m_service, m_wanted && m_networkVideo};
        if (!again->Service || !TrySubmitThreadpoolCallback(PublishAgain, again, nullptr))
        {
            delete again;
        }
    }

  public:
    explicit PresenceManager(bool publishes) : m_publishes(publishes)
    {
    }

    ~PresenceManager()
    {
        Close();
        CloseHandle(m_lock);
        CloseHandle(m_received);
    }

    //
    // capabilities: bit 0 video
    //
    HRESULT
    Request(const std::wstring &uri,
            DWORD &capabilities)
    {
        TimedLock lock(m_lock);
        if (FAILED(lock.Result))
        {
            return lock.Result;
        }
        if (g_cache.Find(uri, capabilities))
        {
            return S_OK;
        }
        ComPtr<Foundation::IUriRuntimeClassFactory> uris;
        ComPtr<Foundation::IUriRuntimeClass> object;
        ComPtr<Address> address;
        ComPtr<Operation<Response *>> operation;
        HRESULT hr = Start();
        if (SUCCEEDED(hr))
        {
            hr = Activate(classAddress, address);
        }
        if (SUCCEEDED(hr))
        {
            hr = RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Foundation_Uri).Get(),
                                        IID_PPV_ARGS(&uris));
        }
        if (SUCCEEDED(hr))
        {
            hr = uris->CreateUri(HStringReference(uri.c_str(), static_cast<UINT>(uri.size())).Get(),
                                 &object);
        }
        if (SUCCEEDED(hr))
        {
            hr = address->put_Uri(object.Get());
        }
        if (FAILED(hr))
        {
            return hr;
        }
        ResetEvent(m_received);
        hr = m_service->RequestCapabilitiesAsync(address.Get(), &operation);
        if (SUCCEEDED(hr))
        {
            hr = WaitForResponse(operation.Get());
        }
        if (FAILED(hr))
        {
            return hr;
        }
        if (WaitForSingleObject(m_received, RequestTime()))
        {
            return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        }
        capabilities = m_video ? 1 : 0;
        g_cache.Add(uri, capabilities);
        return S_OK;
    }

    HRESULT
    Publish(bool video)
    {
        TimedLock lock(m_lock);
        if (FAILED(lock.Result))
        {
            return lock.Result;
        }
        HRESULT hr = Start();
        InterlockedExchange(&m_wanted, video);
        return FAILED(hr) ? hr : Send(m_service.Get(), video && m_networkVideo);
    }
};

//
// The publisher the provider works with
//

class Action : public Foundation::IAsyncAction, public IAsyncInfo
{
    LONG m_references = 1;
    SRWLOCK m_lock = SRWLOCK_INIT;
    Foundation::AsyncStatus m_status = Foundation::AsyncStatus::Started;
    HRESULT m_error = S_OK;
    ComPtr<Foundation::IAsyncActionCompletedHandler> m_handler;

  public:
    void
    Finish(HRESULT result)
    {
        ComPtr<Foundation::IAsyncActionCompletedHandler> handler;
        AcquireSRWLockExclusive(&m_lock);
        m_error = result;
        m_status =
            FAILED(result) ? Foundation::AsyncStatus::Error : Foundation::AsyncStatus::Completed;
        handler = m_handler;
        const Foundation::AsyncStatus status = m_status;
        ReleaseSRWLockExclusive(&m_lock);
        if (handler)
        {
            handler->Invoke(this, status);
        }
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IInspectable) ||
            iid == __uuidof(IAgileObject) || iid == __uuidof(Foundation::IAsyncAction))
        {
            *object = static_cast<Foundation::IAsyncAction *>(this);
        }
        else if (iid == __uuidof(IAsyncInfo))
        {
            *object = static_cast<IAsyncInfo *>(this);
        }
        else
        {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        const LONG left = InterlockedDecrement(&m_references);
        if (!left)
        {
            delete this;
        }
        return left;
    }

    STDMETHODIMP
    GetIids(ULONG *count,
            IID **ids) override
    {
        if (!count || !ids)
        {
            return E_POINTER;
        }
        *count = 0;
        *ids = nullptr;
        return S_OK;
    }

    STDMETHODIMP
    GetRuntimeClassName(HSTRING *name) override
    {
        if (!name)
        {
            return E_POINTER;
        }
        *name = nullptr;
        return S_OK;
    }

    STDMETHODIMP
    GetTrustLevel(TrustLevel *level) override
    {
        if (!level)
        {
            return E_POINTER;
        }
        *level = BaseTrust;
        return S_OK;
    }

    STDMETHODIMP
    put_Completed(Foundation::IAsyncActionCompletedHandler *handler) override
    {
        AcquireSRWLockExclusive(&m_lock);
        const bool again = m_handler != nullptr;
        if (!again)
        {
            m_handler = handler;
        }
        const Foundation::AsyncStatus status = m_status;
        ReleaseSRWLockExclusive(&m_lock);
        if (again)
        {
            return E_ILLEGAL_DELEGATE_ASSIGNMENT;
        }
        if (handler && status != Foundation::AsyncStatus::Started)
        {
            handler->Invoke(this, status);
        }
        return S_OK;
    }

    STDMETHODIMP
    get_Completed(Foundation::IAsyncActionCompletedHandler **handler) override
    {
        if (!handler)
        {
            return E_POINTER;
        }
        AcquireSRWLockShared(&m_lock);
        HRESULT hr = m_handler.CopyTo(handler);
        ReleaseSRWLockShared(&m_lock);
        return hr;
    }

    STDMETHODIMP
    GetResults() override
    {
        return m_status == Foundation::AsyncStatus::Started ? E_ILLEGAL_METHOD_CALL : m_error;
    }

    STDMETHODIMP
    get_Id(unsigned *id) override
    {
        if (!id)
        {
            return E_POINTER;
        }
        *id = 1;
        return S_OK;
    }

    STDMETHODIMP
    get_Status(Foundation::AsyncStatus *status) override
    {
        if (!status)
        {
            return E_POINTER;
        }
        *status = m_status;
        return S_OK;
    }

    STDMETHODIMP
    get_ErrorCode(HRESULT *error) override
    {
        if (!error)
        {
            return E_POINTER;
        }
        *error = m_error;
        return S_OK;
    }

    STDMETHODIMP
    Cancel() override
    {
        return S_OK;
    }

    STDMETHODIMP
    Close() override
    {
        return S_OK;
    }
};

class Publisher : public Object<VideoCapabilityPublisher>
{
    PresenceManager m_manager{true};
    volatile LONG m_sharing = FALSE,
                  m_video = FALSE; // nothing is told before the user's choice is known

    struct Work
    {
        Publisher *Self;
        Action *Result;
        bool Change;
        int Value;
    };

    static void CALLBACK
    Run(PTP_CALLBACK_INSTANCE instance,
        void *parameter)
    {
        CallbackMayRunLong(instance);
        Work *work = static_cast<Work *>(parameter);
        HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
        Publisher *self = work->Self;
        InterlockedExchange(work->Change ? &self->m_sharing : &self->m_video, work->Value != 0);
        const HRESULT hr = self->m_manager.Publish(self->m_sharing && self->m_video);
        if (FAILED(hr))
        {
            Log("video capabilities are not published: %08lx", hr);
        }
        work->Result->Finish(hr);
        work->Result->Release();
        self->Release();
        delete work;
        if (SUCCEEDED(apartment))
        {
            RoUninitialize();
        }
    }

    HRESULT
    Start(bool change,
          int value,
          IUnknown **action)
    {
        if (!action)
        {
            return E_POINTER;
        }
        *action = nullptr;
        if (!VideoFeature())
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        }
        Action *result = new Action;
        Work *work = new Work{this, result, change, value};
        AddRef();
        result->AddRef();
        if (!TrySubmitThreadpoolCallback(Run, work, nullptr))
        {
            HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
            result->Release();
            result->Release();
            Release();
            delete work;
            return hr;
        }
        *action = static_cast<Foundation::IAsyncAction *>(result);
        return S_OK;
    }

  public:
    STDMETHODIMP
    PublishCapabilityAsync(LPCWSTR,
                           int video,
                           IUnknown **action) override
    {
        return Start(false, video, action);
    }

    STDMETHODIMP
    UpdateCapabilitySharingAsync(int on,
                                 IUnknown **action) override
    {
        return Start(true, on, action);
    }
};
} // namespace

HRESULT (*g_activatePresence)(LPCWSTR,
                              IInspectable **) = SystemActivate;

HRESULT
GetVideoCapabilities(LPCWSTR uri,
                     DWORD &capabilities)
{
    PresenceManager manager(false);
    return manager.Request(uri, capabilities);
}

VideoCapabilityPublisher *
CreateVideoPublisher()
{
    return new Publisher;
}
