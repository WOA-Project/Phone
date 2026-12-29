/*++

Module Name:

    PresenterObject.h

Abstract:

    A COM object that answers for one interface id only. Its other interfaces have none; whoever
    gets a pointer to one of them and asks for the id gets the first interface back. RuntimeClass
    of WRL cannot do that, it wants an id for every interface.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <new>
#include <unknwn.h>
#include <utility>
#include <wrl/client.h>
#include <wrl/module.h>

template <typename Main, typename... Others>
class PresenterObject : public Main, public Others...
{
public:
    PresenterObject(const PresenterObject&) = delete;
    PresenterObject& operator=(const PresenterObject&) = delete;

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        if (iid != __uuidof(IUnknown) && iid != __uuidof(Main))
        {
            *object = nullptr;
            return E_NOINTERFACE;
        }
        *object = static_cast<Main*>(this);
        AddRef();
        return S_OK;
    }

    IFACEMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    IFACEMETHODIMP_(ULONG) Release() override
    {
        ULONG references = InterlockedDecrement(&m_references);
        if (references == 0)
        {
            delete this;
        }
        return references;
    }

protected:
    PresenterObject()
    {
        if (auto *module = Microsoft::WRL::GetModuleBase())
        {
            module->IncrementObjectCount();
        }
    }

    virtual ~PresenterObject()
    {
        if (auto *module = Microsoft::WRL::GetModuleBase())
        {
            module->DecrementObjectCount();
        }
    }

private:
    LONG m_references = 1;
};

template <typename Object, typename... Arguments>
Microsoft::WRL::ComPtr<Object> MakePresenter(Arguments &&...arguments)
{
    Microsoft::WRL::ComPtr<Object> made;
    made.Attach(new (std::nothrow) Object(std::forward<Arguments>(arguments)...));
    return made;
}
