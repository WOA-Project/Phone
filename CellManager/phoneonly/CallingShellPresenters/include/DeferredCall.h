/*++

Module Name:

    DeferredCall.h

Abstract:

    Work that is done later on another thread. The presenters post it to the dispatcher of the call
    window or to a queue of their own.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <new>
#include <utility>
#include <wrl/client.h>
#include <wrl/implements.h>

struct __declspec(uuid("75e41b6e-935d-49b6-a8c7-71fc123ee91d")) __declspec(novtable) IDeferredCall : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Run(IUnknown *context) = 0;                               //  3  180014220
    virtual HRESULT STDMETHODCALLTYPE Cancel(IUnknown *context) = 0;                            //  4  180014210, does nothing
};

//
// Object 180017aa0, table 180079408, made by 1800172c8. Slot 5 is its destructor.
//
struct __declspec(uuid("11f7f054-7da2-4e88-ad38-a49223bc99f7")) __declspec(novtable) IPresenterDispatcher : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE CreateDispatcher(IPresenterDispatcher **dispatcher) = 0;  //  3  180017790
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           //  4  1800174f0
protected:
    virtual ~IPresenterDispatcher() = default;                                                  //  5
public:
    virtual HRESULT STDMETHODCALLTYPE Post(IDeferredCall *call) = 0;                            //  6  1800177a0
};

//
// Object with table 18007dbf0, made by 180072fa8: one thread pool thread works off the calls in order
//
struct __declspec(uuid("51ab52b1-f754-44bb-8f84-368313d9500f")) __declspec(novtable) IWorkQueue : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Clear() = 0;                                              //  3  180073890
    virtual HRESULT STDMETHODCALLTYPE ClearAndWait() = 0;                                       //  4  180073850
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           //  5  1800738a0
    virtual HRESULT STDMETHODCALLTYPE Wait() = 0;                                               //  6  1800738e0
    virtual HRESULT STDMETHODCALLTYPE Post(IDeferredCall *call, IUnknown *context) = 0;         //  7  180073650
};

HRESULT CreatePresenterDispatcher(IPresenterDispatcher **dispatcher);                           // 1800172c8
HRESULT CreateWorkQueue(IWorkQueue **queue);                                                    // 180072fa8

template <typename Function>
class DeferredCall : public Microsoft::WRL::RuntimeClass<
                         Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IDeferredCall>
{
public:
    explicit DeferredCall(Function &&function) : m_function(std::move(function))
    {
    }

    IFACEMETHODIMP Run(IUnknown *) override
    {
        m_function();
        return S_OK;
    }

    IFACEMETHODIMP Cancel(IUnknown *) override
    {
        return S_OK;
    }

private:
    Function m_function;
};

template <typename Function>
HRESULT MakeDeferredCall(Function function, IDeferredCall **call)
{
    Microsoft::WRL::ComPtr<IDeferredCall> made = Microsoft::WRL::Make<DeferredCall<Function>>(std::move(function));
    *call = made.Detach();
    return *call != nullptr ? S_OK : E_OUTOFMEMORY;
}

//
// The function is a lambda. What it uses has to be captured with a reference of its own (ComPtr).
//
template <typename Function>
HRESULT PostCall(IPresenterDispatcher *dispatcher, Function function)
{
    Microsoft::WRL::ComPtr<IDeferredCall> call;
    HRESULT hr = MakeDeferredCall(std::move(function), &call);
    return FAILED(hr) ? hr : dispatcher->Post(call.Get());
}

template <typename Function>
HRESULT PostCall(IWorkQueue *queue, Function function)
{
    Microsoft::WRL::ComPtr<IDeferredCall> call;
    HRESULT hr = MakeDeferredCall(std::move(function), &call);
    return FAILED(hr) ? hr : queue->Post(call.Get(), nullptr);
}
