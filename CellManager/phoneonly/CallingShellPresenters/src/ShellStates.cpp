/*++

Module Name:

    ShellStates.cpp

Abstract:

    Watches three states that the shell of the phone publishes

Environment:

    User mode, ARM64

--*/

#include <wrl/client.h>
#include "Platform.h"
#include "PresenterObject.h"
#include "ShellStates.h"

using Microsoft::WRL::ComPtr;

namespace
{
//
// The first two belong to the shell, the third to the power manager
//
const ULONGLONG StateDeviceLock = 0x0D83063EA3BDD075;
const ULONGLONG StateShellReady = 0x0D8E1D2EA3BC2835;
const ULONGLONG StateScreen = 0x41C6013DA3BCA075;

//
// Every subscription holds a reference to the object
//
class ShellStates : public PresenterObject<IShellStates>
{
public:
    ShellStates() = default;
    HRESULT Initialize(void *context, ShellReadyCallback onReady, DeviceLockCallback onLock, ScreenCallback onScreen);
    void Stop();

private:
    ~ShellStates();
    HRESULT Subscribe(ULONGLONG state, void **subscription);
    void Unsubscribe(void **subscription);
    static NTSTATUS NTAPI OnStateChanged(ULONGLONG state, ULONG stamp, const GUID *type, void *context,
                                         const void *data, ULONG size);

    void *m_lockSubscription = nullptr;     // 0x18
    void *m_readySubscription = nullptr;    // 0x20
    void *m_screenSubscription = nullptr;   // 0x28
    void *m_context = nullptr;              // 0x30
    ShellReadyCallback m_onReady = nullptr; // 0x38
    DeviceLockCallback m_onLock = nullptr;  // 0x40
    ScreenCallback m_onScreen = nullptr;    // 0x48
};

ShellStates::~ShellStates()
{
    for (void *subscription : { m_screenSubscription, m_readySubscription, m_lockSubscription })
    {
        if (subscription != nullptr)
        {
            UnsubscribeShellState(subscription);
        }
    }
}

//
// The owner must stop any earlier subscriptions if a later one fails.
//
HRESULT ShellStates::Initialize(void *context, ShellReadyCallback onReady, DeviceLockCallback onLock,
                                ScreenCallback onScreen)
{
    m_context = context;
    m_onReady = onReady;
    m_onLock = onLock;
    m_onScreen = onScreen;

    if (onLock != nullptr)
    {
        HRESULT hr = Subscribe(StateDeviceLock, &m_lockSubscription);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (onReady != nullptr)
    {
        HRESULT hr = Subscribe(StateShellReady, &m_readySubscription);
        if (FAILED(hr))
        {
            return hr;
        }

        //
        // The shell may be ready for a long time already
        //
        ULONG stamp = 0;
        QueryShellState(&stamp, StateShellReady, OnStateChanged, this, nullptr);
    }
    if (onScreen != nullptr)
    {
        HRESULT hr = Subscribe(StateScreen, &m_screenSubscription);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT ShellStates::Subscribe(ULONGLONG state, void **subscription)
{
    AddRef();
    NTSTATUS status = SubscribeShellState(subscription, state, 0, OnStateChanged, this, nullptr, 0, 0);
    if (status < 0)
    {
        Release();
        return HRESULT_FROM_NT(status);
    }
    return S_OK;
}

void ShellStates::Stop()
{
    Unsubscribe(&m_lockSubscription);
    Unsubscribe(&m_readySubscription);
    Unsubscribe(&m_screenSubscription);
}

void ShellStates::Unsubscribe(void **subscription)
{
    if (*subscription != nullptr)
    {
        UnsubscribeShellState(*subscription);
        *subscription = nullptr;
        Release();
    }
}

NTSTATUS NTAPI ShellStates::OnStateChanged(ULONGLONG state, ULONG, const GUID *, void *context, const void *data,
                                           ULONG size)
{
    if (size != sizeof(DWORD))
    {
        return 0;
    }
    ShellStates *states = static_cast<ShellStates*>(context);
    DWORD value = *static_cast<const DWORD*>(data);
    switch (state)
    {
    case StateShellReady:
        if (value != 0)
        {
            states->m_onReady(states->m_context);
        }
        break;
    case StateDeviceLock:
        states->m_onLock(states->m_context, value);
        break;
    case StateScreen:
        states->m_onScreen(states->m_context, static_cast<BOOL>(value));
        break;
    }
    return 0;
}
}

HRESULT CreateShellStates(void *context, ShellReadyCallback onReady, DeviceLockCallback onLock,
                          ScreenCallback onScreen, IShellStates **states)
{
    *states = nullptr;
    ComPtr<ShellStates> made;
    made.Attach(new (std::nothrow) ShellStates);
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(context, onReady, onLock, onScreen);
    if (FAILED(hr))
    {
        // The callbacks borrow their owner's context. This object cannot outlive
        // a failed attempt to start the desktop host.
        made->Stop();
        return hr;
    }
    *states = made.Detach();
    return S_OK;
}

void StopShellStates(IShellStates *states)
{
    static_cast<ShellStates*>(states)->Stop();
}
