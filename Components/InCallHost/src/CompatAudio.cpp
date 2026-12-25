/*++

Module Name:

    CompatAudio.cpp

Abstract:

    The ringtone: the interface of the audio player that current Windows changed.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "CompatInternal.h"

namespace
{
//
// The ringtone
// AudioPlayerFacade of audioses.dll has a new interface since 26100: the same functions, with one
// more at slot 9.
//

const GUID CLSID_AudioPlayerFacade = {
    0xdad220c1, 0xb1a2, 0x43a8, {0x8b, 0x11, 0x51, 0xc3, 0xef, 0xf0, 0x50, 0x53}};

const GUID IID_OldFacade = {
    0x21d4fba9, 0x6c76, 0x4aca, {0xb6, 0x94, 0x48, 0xc7, 0xc6, 0x7f, 0x61, 0xdb}};

const GUID IID_NewFacade = {
    0x4d19ad40, 0x4049, 0x4c52, {0xaa, 0x2a, 0x84, 0xe4, 0xe5, 0x2e, 0x9e, 0xc2}};

struct Facade
{
    void **Functions;
    LONG References;
    ::IUnknown *Real;
};

HRESULT __stdcall
FacadeQuery(Facade *facade,
            REFIID id,
            void **object)
{
    if (!object)
    {
        return E_POINTER;
    }
    *object = nullptr;
    if (id != __uuidof(::IUnknown) && id != IID_OldFacade)
    {
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&facade->References);
    *object = facade;
    return S_OK;
}

ULONG __stdcall
FacadeAddRef(Facade *facade)
{
    return InterlockedIncrement(&facade->References);
}

ULONG __stdcall
FacadeRelease(Facade *facade)
{
    const LONG left = InterlockedDecrement(&facade->References);
    if (!left)
    {
        facade->Real->Release();
        delete facade;
    }
    return left;
}

template <int Slot>
HRESULT __stdcall
FacadeCall(Facade *facade,
           void *a,
           void *b,
           void *c,
           void *d,
           void *e,
           void *f)
{
    typedef HRESULT(__stdcall * Function)(void *, void *, void *, void *, void *, void *, void *);
    return reinterpret_cast<Function>((*reinterpret_cast<void ***>(facade->Real))[Slot])(
        facade->Real, a, b, c, d, e, f);
}

void *facadeFunctions[] = {
    &FacadeQuery,   &FacadeAddRef,   &FacadeRelease,  &FacadeCall<3>,
    &FacadeCall<4>, &FacadeCall<5>,  &FacadeCall<6>,  &FacadeCall<7>,
    &FacadeCall<8>, &FacadeCall<10>, &FacadeCall<11>,
};

struct FacadeFactory : ::IClassFactory
{
    explicit FacadeFactory(::IClassFactory *real) : m_real(real)
    {
    }

    HRESULT __stdcall
    QueryInterface(REFIID id,
                   void **object) override
    {
        *object = nullptr;
        if (id != __uuidof(::IUnknown) && id != __uuidof(::IClassFactory))
        {
            return E_NOINTERFACE;
        }
        AddRef();
        *object = this;
        return S_OK;
    }

    ULONG __stdcall
    AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    ULONG __stdcall
    Release() override
    {
        const LONG left = InterlockedDecrement(&m_references);
        if (!left)
        {
            m_real->Release();
            delete this;
        }
        return left;
    }

    HRESULT __stdcall
    CreateInstance(::IUnknown *outer,
                   REFIID id,
                   void **object) override
    {
        HRESULT hr = m_real->CreateInstance(outer, id, object);
        if (hr != E_NOINTERFACE || id != IID_OldFacade)
        {
            return hr;
        }
        ::IUnknown *real = nullptr;
        hr = m_real->CreateInstance(outer, IID_NewFacade, reinterpret_cast<void **>(&real));
        if (SUCCEEDED(hr))
        {
            *object = new Facade{facadeFunctions, 1, real};
        }
        return hr;
    }

    HRESULT __stdcall
    LockServer(BOOL lock) override
    {
        return m_real->LockServer(lock);
    }

  private:
    ::IClassFactory *m_real;
    LONG m_references = 1;
};

} // namespace

GetClassObjectFunction g_getAudioClass;

HRESULT WINAPI
GetAudioClass(REFCLSID classId,
              REFIID id,
              void **object)
{
    HRESULT hr = g_getAudioClass(classId, id, object);
    if (hr == S_OK && classId == CLSID_AudioPlayerFacade && id == __uuidof(::IClassFactory))
    {
        *object = new FacadeFactory(static_cast<::IClassFactory *>(*object));
    }
    return hr;
}
