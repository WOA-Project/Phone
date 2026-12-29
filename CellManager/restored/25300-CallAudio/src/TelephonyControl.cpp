/*++

Module Name:

    TelephonyControl.cpp

Abstract:

    The class {27f71832-6815-48cb-902a-7a1d891ba962}. In 23595 it was CTelephonyControl in
    AudioSes.dll, which passed every call on to one object in the audio service.

    The object is in this module now, and shared by everything in the phone service. Other
    processes do not get the class: a second object would end the calls of the first one.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneCallAudio.h"

volatile LONG g_objects;

namespace
{
SRWLOCK g_audioLock = SRWLOCK_INIT;
PhoneCallAudio *g_audio;
ULONG g_audioUsers;

HRESULT OpenPhoneCallAudio(PhoneCallAudio **audio)
{
    HRESULT hr = S_OK;
    AcquireSRWLockExclusive(&g_audioLock);
    if (g_audio == nullptr)
    {
        hr = PhoneCallAudio::CreateInstance(&g_audio);
    }
    if (SUCCEEDED(hr))
    {
        g_audioUsers++;
        *audio = g_audio;
        g_audio->AddRef();
    }
    ReleaseSRWLockExclusive(&g_audioLock);
    return hr;
}

void ClosePhoneCallAudio()
{
    AcquireSRWLockExclusive(&g_audioLock);
    if (--g_audioUsers == 0)
    {
        g_audio->Shutdown();
        g_audio->Release();
        g_audio = nullptr;
    }
    ReleaseSRWLockExclusive(&g_audioLock);
}

class TelephonyControlClass : public Object<TelephonyControl>, public TelephonyControlInternal
{
    ComPtr<PhoneCallAudio> m_audio;
    SRWLOCK m_lock = SRWLOCK_INIT;
    ULONGLONG m_sessionGeneration = 0;

    ~TelephonyControlClass()
    {
        if (m_audio != nullptr)
        {
            EndSession();
            ClosePhoneCallAudio();
        }
    }

public:
    HRESULT Initialize()
    {
        return OpenPhoneCallAudio(&m_audio);
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        if ((iid == IID_TelephonyControl) || (iid == __uuidof(IUnknown)))
        {
            *object = static_cast<TelephonyControl *>(this);
        }
        else if (iid == IID_TelephonyControlInternal)
        {
            *object = static_cast<TelephonyControlInternal *>(this);
        }
        else
        {
            *object = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return Object<TelephonyControl>::AddRef();
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        return Object<TelephonyControl>::Release();
    }

    STDMETHODIMP StartSession(ULONG policy) override
    {
        AcquireSRWLockExclusive(&m_lock);
        const HRESULT hr = m_audio->StartSession(policy, m_sessionGeneration);
        ReleaseSRWLockExclusive(&m_lock);
        return hr;
    }

    STDMETHODIMP IsSessionStarted(BOOL *started) override
    {
        if (started == nullptr)
        {
            return E_POINTER;
        }
        *started = m_audio->IsSessionStarted();
        return S_OK;
    }

    STDMETHODIMP EndSession() override
    {
        HRESULT hr = S_OK;
        AcquireSRWLockExclusive(&m_lock);
        if (m_sessionGeneration != 0)
        {
            hr = m_audio->EndSession(m_sessionGeneration);
        }
        ReleaseSRWLockExclusive(&m_lock);
        return hr;
    }

    STDMETHODIMP SetRoutingPolicy(ULONG policy) override
    {
        return m_audio->SetRoutingPolicy(policy);
    }

    STDMETHODIMP GetRoutingPolicy(ULONG *policy) override
    {
        return (policy != nullptr) ? m_audio->GetRoutingPolicy(policy) : E_POINTER;
    }

    STDMETHODIMP SetCallState(const TelephonyInstanceData *data, ULONG state) override
    {
        return (data != nullptr) ? m_audio->SetCallState(*data, state) : E_POINTER;
    }

    STDMETHODIMP GetCallState(const TelephonyInstanceData *data, ULONG *state) override
    {
        return ((data != nullptr) && (state != nullptr)) ? m_audio->GetCallState(*data, state, false) : E_POINTER;
    }

    STDMETHODIMP ProviderChange(const TelephonyInstanceData *data, ULONG operation) override
    {
        return (data != nullptr) ? m_audio->ProviderChange(*data, operation) : E_POINTER;
    }

    STDMETHODIMP SetMute(const TelephonyInstanceData *data, ULONG flow, BOOL mute) override
    {
        return (data != nullptr) ? m_audio->SetMute(*data, flow, mute) : E_POINTER;
    }

    STDMETHODIMP GetMute(const TelephonyInstanceData *data, ULONG flow, BOOL *mute) override
    {
        return ((data != nullptr) && (mute != nullptr)) ? m_audio->GetMute(*data, flow, mute, false) : E_POINTER;
    }

    //
    // The audio service of 23595 did not have these either.
    //
    STDMETHODIMP SetVOIPMute(BOOL) override
    {
        return E_NOTIMPL;
    }

    STDMETHODIMP GetVOIPMute(BOOL *) override
    {
        return E_NOTIMPL;
    }

    STDMETHODIMP SetVolume(float volume) override
    {
        return m_audio->SetVolume(volume);
    }

    STDMETHODIMP GetMaxCallInstanceCount(ULONG *count) override
    {
        return (count != nullptr) ? m_audio->GetMaxCallInstanceCount(count) : E_POINTER;
    }

    STDMETHODIMP GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data) override
    {
        return (data != nullptr) ? m_audio->GetValidTelephonyInstance(index, data) : E_POINTER;
    }

    STDMETHODIMP GetCallStateSync(const TelephonyInstanceData *data, ULONG *state) override
    {
        return ((data != nullptr) && (state != nullptr)) ? m_audio->GetCallState(*data, state, true) : E_POINTER;
    }

    STDMETHODIMP GetMuteSync(const TelephonyInstanceData *data, ULONG flow, BOOL *mute) override
    {
        return ((data != nullptr) && (mute != nullptr)) ? m_audio->GetMute(*data, flow, mute, true) : E_POINTER;
    }
};

class ClassFactory : public Object<IClassFactory>
{
public:
    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if ((object != nullptr) && (iid == IID_IClassFactory))
        {
            *object = static_cast<IClassFactory *>(this);
            AddRef();
            return S_OK;
        }
        return Object<IClassFactory>::QueryInterface(iid, object);
    }

    STDMETHODIMP CreateInstance(IUnknown *outer, REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (outer != nullptr)
        {
            return CLASS_E_NOAGGREGATION;
        }
        ComPtr<TelephonyControlClass> control;
        control.Attach(new (std::nothrow) TelephonyControlClass);
        if (control == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        const HRESULT hr = control->Initialize();
        return SUCCEEDED(hr) ? control->QueryInterface(iid, object) : hr;
    }

    STDMETHODIMP LockServer(BOOL) override
    {
        return S_OK;
    }
};
}

STDAPI DllGetClassObject(REFCLSID classId, REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }
    *object = nullptr;
    if ((classId != CLSID_TelephonyControl) || (GetModuleHandleW(L"PhoneService.dll") == nullptr))
    {
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    ComPtr<ClassFactory> factory;
    factory.Attach(new (std::nothrow) ClassFactory);
    return (factory != nullptr) ? factory->QueryInterface(iid, object) : E_OUTOFMEMORY;
}

//
// Threads of the thread pool may still be inside.
//
STDAPI DllCanUnloadNow()
{
    return S_FALSE;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
