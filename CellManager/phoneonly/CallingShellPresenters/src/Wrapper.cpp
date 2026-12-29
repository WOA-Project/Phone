/*++

Module Name:

    Wrapper.cpp

Abstract:

    Retains the presenter store that CallingControls creates during
    synchronous activation of its native wrapper.

Environment:

    User mode, ARM64

--*/

#include "Wrapper.h"
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
//
// Only the factory call on the activating thread may return a store to the
// host. The address is valid for the duration of ActivateInstance.
//
thread_local ComPtr<ICallingShellPresenterStore> *receiving = nullptr;

class ReceiveStore
{
public:
    explicit ReceiveStore(ComPtr<ICallingShellPresenterStore>& store)
    {
        receiving = &store;
    }

    ~ReceiveStore()
    {
        receiving = nullptr;
    }
};
}

//
// Store creation outside wrapper activation is valid. An activation that
// requests a second store would leave the host with an ambiguous result.
//
HRESULT CaptureCallStore(ICallingShellPresenterStore *store)
{
    if (!store)
    {
        return E_POINTER;
    }

    if (!receiving)
    {
        return S_FALSE;
    }

    if (receiving->Get())
    {
        return E_UNEXPECTED;
    }

    *receiving = store;
    return S_OK;
}

extern "C" HRESULT WINAPI ActivateCallStoreWrapper(
    IActivationFactory *factory,
    IInspectable **wrapper,
    ICallingShellPresenterStore **store)
{
    if (wrapper)
    {
        *wrapper = nullptr;
    }
    if (store)
    {
        *store = nullptr;
    }

    if (!factory || !wrapper || !store)
    {
        return E_POINTER;
    }

    if (receiving)
    {
        return E_UNEXPECTED;
    }

    ComPtr<ICallingShellPresenterStore> acquired;
    ComPtr<IInspectable> result;
    HRESULT hr;

    {
        ReceiveStore receive(acquired);
        hr = factory->ActivateInstance(&result);
    }

    //
    // Activation may have created the store before the wrapper failed.
    // Shut down that store while the dispatcher is still available.
    //
    if (FAILED(hr) || !result || !acquired)
    {
        if (acquired)
        {
            acquired->Shutdown();
        }

        return FAILED(hr) ? hr : E_UNEXPECTED;
    }

    *wrapper = result.Detach();
    *store = acquired.Detach();
    return S_OK;
}
