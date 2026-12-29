/*++

Module Name:

    PresenterDispatcher.cpp

Abstract:

    Runs a call on the thread of the call window. After Shutdown() the calls that still wait are
    dropped.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <windows.ui.core.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <wrl/ftm.h>
#include <wrl/implements.h>
#include "DeferredCall.h"
#include "EventSinks.h"
#include "Platform.h"

using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::UI::Core;
using namespace Microsoft::WRL;

namespace
{
//
// The object answers for this id as well
//
const IID OtherDispatcherId = {0x1eef9f0a, 0x7eb6, 0x4f59, {0x9f, 0x35, 0xee, 0xa9, 0x9d, 0x6c, 0x78, 0x38}};

class PresenterDispatcher : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IPresenterDispatcher>
{
public:
    ~PresenterDispatcher();

    HRESULT RuntimeClassInitialize();
    bool IsShutDown();

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override;
    IFACEMETHODIMP CreateDispatcher(IPresenterDispatcher **dispatcher) override;
    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP Post(IDeferredCall *call) override;

private:
    BOOL m_isShutDown = FALSE;
    CriticalSection m_lock;
    ComPtr<ICoreDispatcher> m_dispatcher;
};

class DispatchedCall : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IDispatchedHandler, FtmBase>
{
public:
    DispatchedCall(PresenterDispatcher *owner, IDeferredCall *call);

    IFACEMETHODIMP Invoke() override;

private:
    ComPtr<PresenterDispatcher> m_owner;
    ComPtr<IDeferredCall> m_call;
};

PresenterDispatcher::~PresenterDispatcher()
{
    Expect(m_isShutDown);
}

//
// The phone can run without a view. The desktop host needs the dispatcher
// to post the controller's first Start, so fail activation if it is missing.
//
HRESULT PresenterDispatcher::RuntimeClassInitialize()
{
    HRESULT hr = GetShellDispatcher(&m_dispatcher);
    if (hr == E_ILLEGAL_METHOD_CALL && !IsDesktopHost())
    {
        return S_OK;
    }
    return FAILED(hr) ? hr : S_OK;
}

bool PresenterDispatcher::IsShutDown()
{
    ScopedLock lock(m_lock);
    return m_isShutDown != FALSE;
}

IFACEMETHODIMP PresenterDispatcher::QueryInterface(REFIID iid, void **object)
{
    return RuntimeClass::QueryInterface(iid == OtherDispatcherId ? __uuidof(IPresenterDispatcher) : iid, object);
}

//
// A new one with a shutdown of its own, for the same thread
//
IFACEMETHODIMP PresenterDispatcher::CreateDispatcher(IPresenterDispatcher **dispatcher)
{
    return CreatePresenterDispatcher(dispatcher);
}

IFACEMETHODIMP PresenterDispatcher::Shutdown()
{
    ScopedLock lock(m_lock);
    m_isShutDown = TRUE;
    return S_OK;
}

IFACEMETHODIMP PresenterDispatcher::Post(IDeferredCall *call)
{
    if (m_dispatcher == nullptr)
    {
        return S_OK;
    }
    if (IsShutDown())
    {
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    }

    // Let the handler own the call even when the dispatcher rejects or drops it.
    ComPtr<DispatchedCall> handler = Make<DispatchedCall>(this, call);
    if (handler == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    ComPtr<IAsyncAction> action;
    HRESULT hr = m_dispatcher->RunAsync(CoreDispatcherPriority_Normal, handler.Get(), &action);
    return FAILED(hr) ? hr : S_OK;
}

DispatchedCall::DispatchedCall(PresenterDispatcher *owner, IDeferredCall *call) : m_owner(owner), m_call(call)
{
}

IFACEMETHODIMP DispatchedCall::Invoke()
{
    auto call = std::move(m_call);
    if (call && !m_owner->IsShutDown())
    {
        call->Run(nullptr);
    }
    return S_OK;
}
}

HRESULT CreatePresenterDispatcher(IPresenterDispatcher **dispatcher)
{
    *dispatcher = nullptr;
    ComPtr<PresenterDispatcher> made = Make<PresenterDispatcher>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->RuntimeClassInitialize();
    if (FAILED(hr))
    {
        //
        // The destructor finds that it was not shut down, which the original only reports
        //
        return hr;
    }
    *dispatcher = made.Detach();
    return S_OK;
}
