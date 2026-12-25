/*++

Module Name:

    Adapter.cpp

Abstract:

    Presents the 19564 cellular provider to the phone service of later builds: the log, the
    factories and the entry points of the DLL.

    The objects themselves are in LineHosts.h (what the provider sees of the service) and Line.h
    (what the service sees of the provider).

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "AdapterObjects.h"
#include "LineHosts.h"
#include "Line.h"
#include <objbase.h>
#include <stdio.h>
#include <stdarg.h>

namespace
{

class FactoryHost : public Object<OldFactoryHost>
{
    NewFactoryHost *m_host;
    EmergencyNumbers *m_emergency;
    ServiceLayout m_layout;

  public:
    FactoryHost(NewFactoryHost *host,
                EmergencyNumbers *emergency,
                ServiceLayout layout)
        : m_host(host),
          m_emergency(emergency),
          m_layout(layout)
    {
        host->AddRef();
        emergency->AddRef();
    }

    ~FactoryHost()
    {
        m_host->Release();
        m_emergency->Release();
    }

    STDMETHODIMP_(void)

    OnNewLineCreated(IUnknown *old,
                     const GUID *lineId,
                     const GUID *lineType) override
    {
        IUnknown *line = nullptr;
        LineState *state = nullptr; // belongs to the line
        HRESULT hr = !old                        ? E_POINTER
                     : m_layout == LayoutReduced ? Line::Create(old, m_emergency, &line, &state)
                     : m_layout == LayoutMiddle
                         ? WideLine<true, const void *>::Create(old, m_emergency, &line, &state)
                         : WideLine<false>::Create(old, m_emergency, &line, &state);
        if (FAILED(hr))
        {
            Log("line rejected: %08lx", hr);
            return;
        }
        if (lineId)
        {
            state->Id = *lineId;
        }
        if (m_layout != LayoutFull && lineId)
        {
            AddChannelLine(*lineId, old, state);
        }
        m_host->OnNewLineCreated(line, lineId, lineType);
        line->Release();
    }

    STDMETHODIMP
    OnReleaseLine(const GUID *lineId,
                  int reason) override
    {
        if (lineId)
        {
            RemoveChannelLine(*lineId);
        }
        return m_host->OnReleaseLine(lineId, reason);
    }

    STDMETHODIMP
    GetVideoCapabilityPublisher(VideoCapabilityPublisher **publisher) override
    {
        if (!publisher)
        {
            return E_POINTER;
        }
        if (m_layout == LayoutFull)
        {
            return static_cast<OldFactoryHost *>(static_cast<IUnknown *>(m_host))
                ->GetVideoCapabilityPublisher(publisher);
        }
        *publisher = CreateVideoPublisher();
        return S_OK;
    }
};

class Factory : public Object<LineFactory>
{
    LineFactory *m_factory = nullptr;
    EmergencyNumbers *m_emergency = new EmergencyNumbers;

  public:
    ~Factory()
    {
        SafeRelease(m_factory);
        m_emergency->Release();
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (object && iid == IID_LineFactory)
        {
            *object = this;
            AddRef();
            return S_OK;
        }
        return Object<LineFactory>::QueryInterface(iid, object);
    }

    STDMETHODIMP
    Initialize(IUnknown *host,
               IUnknown *serviceAudio) override
    {
        if (!host)
        {
            return E_POINTER;
        }
        ServiceLayout layout = GetServiceLayout(GetModuleHandleW(L"PhoneService.dll"));
        if (layout == LayoutUnknown)
        {
            Log("this phone service is not known");
            return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        }
        HRESULT hr = m_factory ? S_OK : CreateOldFactory(&m_factory);
        if (FAILED(hr))
        {
            return hr;
        }
        FactoryHost *wrapper =
            new FactoryHost(static_cast<NewFactoryHost *>(host), m_emergency, layout);
        //
        // The full service still routes cellular audio and knows emergency numbers itself.
        //
        IUnknown *audio = serviceAudio;
        if (layout != LayoutFull || !audio)
        {
            audio = CreateAudioFactory(layout == LayoutReduced ? serviceAudio : nullptr);
        }
        else
        {
            audio->AddRef();
        }
        if (layout != LayoutFull)
        {
            StartChannel();
        }
        LeaveCallsToCallWindow();
        hr = m_factory->Initialize(wrapper, audio);
        audio->Release();
        wrapper->Release();
        if (FAILED(hr))
        {
            StopChannel();
            Log("provider does not start: %08lx", hr);
        }
        else if (layout != LayoutFull)
        {
            m_emergency->Start(m_factory);
        }
        return hr;
    }

    STDMETHODIMP_(void) Shutdown() override
    {
        StopChannel();
        m_emergency->Stop();
        if (m_factory)
        {
            m_factory->Shutdown();
        }
    }

    STDMETHODIMP
    GetFactorySupportedCallingExperience(void *experience) override
    {
        HRESULT hr = m_factory ? S_OK : CreateOldFactory(&m_factory);
        return FAILED(hr) ? hr : m_factory->GetFactorySupportedCallingExperience(experience);
    }
};

HRESULT
CreateFactory(REFIID iid,
              void **object)
{
    Factory *factory = new Factory;
    HRESULT hr = factory->QueryInterface(iid, object);
    factory->Release();
    return hr;
}

HRESULT
CreateActivator(REFIID iid,
                void **object)
{
    IUnknown *activator = CreateNotificationActivator();
    HRESULT hr = activator->QueryInterface(iid, object);
    activator->Release();
    return hr;
}

class ClassFactory : public IClassFactory
{
    HRESULT (*m_create)(REFIID,
                        void **);

  public:
    explicit ClassFactory(HRESULT (*create)(REFIID,
                                            void **))
        : m_create(create)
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
        *object = iid == __uuidof(IUnknown) || iid == __uuidof(IClassFactory) ? this : nullptr;
        return *object ? S_OK : E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return 2;
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        return 1;
    }

    STDMETHODIMP
    CreateInstance(IUnknown *outer,
                   REFIID iid,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        *object = nullptr;
        if (outer)
        {
            return CLASS_E_NOAGGREGATION;
        }
        return m_create(iid, object);
    }

    STDMETHODIMP
    LockServer(BOOL) override
    {
        return S_OK;
    }
} g_classFactory(CreateFactory),

    g_activatorFactory(CreateActivator);

} // namespace

HMODULE g_module;

void
Log(const char *format,
    ...)
{
    char text[512] = "CellularLineAdapter: ";
    size_t start = strlen(text);
    va_list arguments;
    va_start(arguments, format);
    _vsnprintf_s(text + start, sizeof(text) - start - 1, _TRUNCATE, format, arguments);
    va_end(arguments);
    strcat_s(text, "\n");
    OutputDebugStringA(text);
}

STDAPI
DllGetClassObject(REFCLSID clsid,
                  REFIID iid,
                  void **object)
{
    if (!object)
    {
        return E_POINTER;
    }
    *object = nullptr;
    if (clsid == CLSID_CellularLineFactory)
    {
        return g_classFactory.QueryInterface(iid, object);
    }
    return clsid == CLSID_NotificationActivator ? g_activatorFactory.QueryInterface(iid, object)
                                                : CLASS_E_CLASSNOTAVAILABLE;
}

/*++

Routine Description:

    The private modules stay loaded, so this one does too.

--*/

STDAPI
DllCanUnloadNow()
{
    return S_FALSE;
}

BOOL WINAPI
DllMain(HINSTANCE module,
        DWORD reason,
        void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
