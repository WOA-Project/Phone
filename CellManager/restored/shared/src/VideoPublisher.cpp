/*++

Module Name:

    VideoPublisher.cpp

Abstract:

    VideoCapabilityPublisher of the phone service of 23595. The line of a SIM tells it whether
    video calls are possible, and whether the user agreed to share that. From 25346 on the service
    has none, but the line calls it without a check when the user changes that setting.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "RcsPresence.h"
#include "DialCodes.h"
#include <wrl/async.h>
#include <functional>

using namespace Microsoft::WRL;
using ABI::Windows::Foundation::IAsyncAction;
using ABI::Windows::Foundation::IAsyncActionCompletedHandler;

namespace
{
class Action
    : public RuntimeClass<RuntimeClassFlags<WinRt>, IAsyncAction, AsyncBase<IAsyncActionCompletedHandler>, FtmBase>
{
    InspectableClass(L"Windows.Foundation.IAsyncAction", BaseTrust)

    std::function<HRESULT()> m_work;

    static void CALLBACK Run(PTP_CALLBACK_INSTANCE instance, void *context)
    {
        ComPtr<Action> action;
        action.Attach(static_cast<Action *>(context));
        CallbackMayRunLong(instance);
        const HRESULT started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const HRESULT hr = action->m_work();
        action->m_work = nullptr;
        if (FAILED(hr))
        {
            action->TryTransitionToError(hr);
        }
        action->FireCompletion();
        action.Reset();
        if (SUCCEEDED(started))
        {
            CoUninitialize();
        }
    }

public:
    Action()
    {
        InterlockedIncrement(&g_objects);
    }

    ~Action()
    {
        InterlockedDecrement(&g_objects);
    }

    HRESULT RuntimeClassInitialize(std::function<HRESULT()> work)
    {
        m_work = std::move(work);
        return Start();
    }

    HRESULT Begin()
    {
        AddRef();
        if (!TrySubmitThreadpoolCallback(Run, this, nullptr))
        {
            const DWORD error = GetLastError();
            Release();
            return HRESULT_FROM_WIN32(error);
        }
        return S_OK;
    }

    STDMETHODIMP put_Completed(IAsyncActionCompletedHandler *handler) override
    {
        return PutOnComplete(handler);
    }

    STDMETHODIMP get_Completed(IAsyncActionCompletedHandler **handler) override
    {
        return GetOnComplete(handler);
    }

    STDMETHODIMP GetResults() override
    {
        return CheckValidStateForResultsCall();
    }

protected:
    HRESULT OnStart() override
    {
        return S_OK;
    }

    void OnClose() override
    {
    }

    void OnCancel() override
    {
    }
};

class VideoCapabilityPublisher : public Object<IVideoCapabilityPublisher>
{
    SRWLOCK m_lock = SRWLOCK_INIT;
    ComPtr<IRcsPresenceManager> m_manager;
    int m_sharing = 0;

    HRESULT CheckVideoFeatureEnabled(ComPtr<IRcsPresenceManager>& manager);
    HRESULT StartAction(std::function<HRESULT()> work, IAsyncAction **action);
    HRESULT PublishCapability(IRcsPresenceManager *manager, int video);
    HRESULT UpdateCapabilitySharing(IRcsPresenceManager *manager, int sharing);

public:
    STDMETHODIMP PublishCapabilityAsync(PCWSTR number, int video, IAsyncAction **action) override;
    STDMETHODIMP UpdateCapabilitySharingAsync(int sharing, IAsyncAction **action) override;
};

HRESULT VideoCapabilityPublisher::CheckVideoFeatureEnabled(ComPtr<IRcsPresenceManager>& manager)
{
    if (ReadPhoneNumber(SettingsKey, L"EnableIR94Feature", 0) == 0)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }
    AcquireSRWLockExclusive(&m_lock);
    const HRESULT hr = (m_manager != nullptr) ? S_OK : CreateRcsPresenceManager(false, &m_manager);
    manager = m_manager;
    ReleaseSRWLockExclusive(&m_lock);
    return hr;
}

HRESULT VideoCapabilityPublisher::StartAction(std::function<HRESULT()> work, IAsyncAction **action)
{
    ComPtr<Action> made;
    HRESULT hr = MakeAndInitialize<Action>(&made, std::move(work));
    if (SUCCEEDED(hr))
    {
        hr = made->Begin();
    }
    return (SUCCEEDED(hr) && (action != nullptr)) ? made.CopyTo(action) : hr;
}

//
// While the user does not share it, others hear that there is no video.
//
HRESULT VideoCapabilityPublisher::PublishCapability(IRcsPresenceManager *manager, int video)
{
    AcquireSRWLockShared(&m_lock);
    const int sharing = m_sharing;
    ReleaseSRWLockShared(&m_lock);
    return manager->PublishCapabilities(((sharing != 0) && (video != 0)) ? VideoCapabilityCall : VideoCapabilityNone);
}

HRESULT VideoCapabilityPublisher::UpdateCapabilitySharing(IRcsPresenceManager *manager, int sharing)
{
    AcquireSRWLockExclusive(&m_lock);
    const bool changed = (m_sharing != sharing);
    m_sharing = sharing;
    ReleaseSRWLockExclusive(&m_lock);
    if (!changed)
    {
        return S_OK;
    }
    ComPtr<IRcsPresencePublisherStateChanged> state;
    const HRESULT hr = manager->QueryInterface(IID_PPV_ARGS(&state));
    if (SUCCEEDED(hr))
    {
        state->OnPublishRequested();
    }
    return hr;
}

STDMETHODIMP VideoCapabilityPublisher::PublishCapabilityAsync(PCWSTR, int video, IAsyncAction **action)
try
{
    ComPtr<IRcsPresenceManager> manager;
    const HRESULT hr = CheckVideoFeatureEnabled(manager);
    const ComPtr<VideoCapabilityPublisher> self = this;
    return SUCCEEDED(hr)
               ? StartAction([self, manager, video] { return self->PublishCapability(manager.Get(), video); }, action)
               : hr;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

STDMETHODIMP VideoCapabilityPublisher::UpdateCapabilitySharingAsync(int sharing, IAsyncAction **action)
try
{
    ComPtr<IRcsPresenceManager> manager;
    const HRESULT hr = CheckVideoFeatureEnabled(manager);
    const ComPtr<VideoCapabilityPublisher> self = this;
    return SUCCEEDED(hr) ? StartAction([self, manager, sharing] {
                               return self->UpdateCapabilitySharing(manager.Get(), sharing);
                           }, action)
                         : hr;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}
}

HRESULT CreateVideoCapabilityPublisher(IUnknown **publisher)
{
    *publisher = new (std::nothrow) VideoCapabilityPublisher;
    return (*publisher != nullptr) ? S_OK : E_OUTOFMEMORY;
}
