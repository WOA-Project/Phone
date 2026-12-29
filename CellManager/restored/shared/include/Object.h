/*++

Module Name:

    Object.h

Abstract:

    Reference counting, for every component here.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <new>

extern volatile LONG g_objects;

template <class T>
void
SafeRelease(T *&object)
{
    if (object != nullptr)
    {
        object->Release();
        object = nullptr;
    }
}

//
// Reference counting for objects with one interface.
//
template <class Interface>
class Object : public Interface
{
    volatile LONG m_references = 1;

public:
    Object()
    {
        InterlockedIncrement(&g_objects);
    }

    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (iid != __uuidof(IUnknown))
        {
            return E_NOINTERFACE;
        }
        *object = this;
        this->AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        const LONG references = InterlockedDecrement(&m_references);
        if (references == 0)
        {
            delete this;
        }
        return references;
    }

protected:
    virtual ~Object()
    {
        InterlockedDecrement(&g_objects);
    }
};
