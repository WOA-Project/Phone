/*++

Module Name:

    LineFactoryShim.cpp

Abstract:

    Lets the phone service use a PhoneProviders.dll of an older build. This DLL stands beside
    the old one and is registered in its place. The interface ids stayed the same, but what is
    behind them did not:

    - Build 20150 added three functions to the end of IPhoneLine. Lines get a longer table:
      their own functions, then the three new ones, with the answers that VoipProvider::Line
      of PhoneProviders.dll 20150 to 29639 gives.
    - Build 25227 changed what the service offers to a line, and later updates changed it
      again, together with the order in IPhoneLine. There a line is wrapped, see Lines.cpp
      and LineHost.h. It also dropped the sound of cellular calls, see CallAudio.h, service codes
      with their notices, see DialCodes.h, and the tones and failure notices of calls, see
      CallProgress.h.

    Windows also creates a class of this DLL in the session of the user, when a notice is
    answered.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallAudio.h"
#include "CallHistory.h"
#include "CallProgress.h"
#include "PhoneCommands.h"
#include "PhoneFront.h"
#include "RcsPresence.h"
#include "PhoneWnfPublisher.h"
#include "RecordingControl.h"
#include "SystemEventTriggers.h"

namespace
{
const ULONG OldFunctionCount = 24;
const ULONG NewFunctionCount = 3;

//
// The new functions of IPhoneLine
//
HRESULT STDMETHODCALLTYPE IsAppOwnershipPolicySupported(IUnknown *, bool *supported)
{
    *supported = false;
    return S_OK;
}

HRESULT STDMETHODCALLTYPE AppOwnershipPolicyCheck(IUnknown *, PCWSTR, PCWSTR)
{
    return S_OK;
}

HRESULT STDMETHODCALLTYPE GetCallControlOwnershipAppIdAndType(IUnknown *, PWSTR *, ULONG *)
{
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}

//
// All lines of a provider have the same table, so there is one copy. It stays until
// the process ends, because lines can outlive the factory.
//
SRWLOCK g_tableLock = SRWLOCK_INIT;
const void *const *g_oldTable;
const void **g_newTable;

HRESULT ExtendLine(IUnknown *line)
{
    IUnknown *phoneLine;
    HRESULT hr = line->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&phoneLine));
    if (FAILED(hr))
    {
        return hr;
    }

    const void *const **table = reinterpret_cast<const void *const **>(phoneLine);

    AcquireSRWLockExclusive(&g_tableLock);
    if ((*table != g_newTable) && (g_newTable == nullptr))
    {
        const SIZE_T size = (OldFunctionCount + NewFunctionCount) * sizeof(void *);
        const void **newTable =
            static_cast<const void **>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (newTable == nullptr)
        {
            hr = E_OUTOFMEMORY;
        }
        else
        {
            CopyMemory(newTable, *table, OldFunctionCount * sizeof(void *));
            newTable[OldFunctionCount] = reinterpret_cast<const void *>(IsAppOwnershipPolicySupported);
            newTable[OldFunctionCount + 1] = reinterpret_cast<const void *>(AppOwnershipPolicyCheck);
            newTable[OldFunctionCount + 2] = reinterpret_cast<const void *>(GetCallControlOwnershipAppIdAndType);

            DWORD oldProtection;
            VirtualProtect(newTable, size, PAGE_READONLY, &oldProtection);
            g_oldTable = *table;
            g_newTable = newTable;
        }
    }

    if (SUCCEEDED(hr) && (*table != g_newTable))
    {
        if (*table == g_oldTable)
        {
            *table = g_newTable;
        }
        else
        {
            hr = E_UNEXPECTED;
        }
    }
    ReleaseSRWLockExclusive(&g_tableLock);

    phoneLine->Release();
    return hr;
}

class FactoryHost : public Object<OldFactoryHost>
{
    NewFactoryHost *m_host; // the first two functions are the same in all builds
    SpecialNumberList *m_numbers;
    CallProgress *m_progress;
    CallHistory *m_history;
    PhoneWnfPublisher *m_publisher;
    SystemEventTriggers *m_triggers;
    ComPtr<RecordingControl> m_recording;
    ComPtr<PhoneCommands> m_commands;
    ComPtr<LineFacts> m_facts;
    ComPtr<EmergencyMode> m_emergency;
    ComPtr<IUnknown> m_videoPublisher; // null: the service has its own
    ServiceShape m_shape;

    ~FactoryHost()
    {
        SafeRelease(m_triggers);
        SafeRelease(m_publisher);
        SafeRelease(m_history);
        SafeRelease(m_progress);
        m_numbers->Release();
        m_host->Release();
    }

public:
    FactoryHost(IUnknown *host, SpecialNumberList *numbers, CallProgress *progress, CallHistory *history,
                PhoneWnfPublisher *publisher, SystemEventTriggers *triggers, RecordingControl *recording,
                PhoneCommands *commands, LineFacts *facts, EmergencyMode *emergency, ServiceShape shape)
        : m_host(static_cast<NewFactoryHost *>(host)), m_numbers(numbers), m_progress(progress), m_history(history),
          m_publisher(publisher), m_triggers(triggers), m_recording(recording), m_commands(commands),
          m_facts(facts), m_emergency(emergency), m_shape(shape)
    {
        m_host->AddRef();
        m_numbers->AddRef();
        if (!DoesCallHistory(m_shape))
        {
            CreateVideoCapabilityPublisher(&m_videoPublisher);
        }
        if (m_progress != nullptr)
        {
            m_progress->AddRef();
        }
        if (m_history != nullptr)
        {
            m_history->AddRef();
        }
        if (m_publisher != nullptr)
        {
            m_publisher->AddRef();
        }
        if (m_triggers != nullptr)
        {
            m_triggers->AddRef();
        }
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        return (iid == __uuidof(IUnknown)) ? Object::QueryInterface(iid, object) : m_host->QueryInterface(iid, object);
    }

    //
    // The service would crash with a line that does not fit, so it does not get to know it.
    //
    STDMETHODIMP_(void) OnNewLineCreated(IUnknown *line, const GUID *lineId, const GUID *lineType) override
    {
        if (m_shape == ServiceExtended)
        {
            if ((line == nullptr) || SUCCEEDED(ExtendLine(line)))
            {
                m_host->OnNewLineCreated(line, lineId, lineType);
            }
            return;
        }

        const LineContext context = {m_numbers, m_progress, m_history, m_publisher, m_triggers,
                                     m_recording.Get(), m_commands.Get(), m_facts.Get(),
                                     DoesServiceCodes(m_shape) ? nullptr : m_emergency.Get(),
                                     (lineId != nullptr) ? *lineId : GUID_NULL, m_shape};
        IUnknown *wrapped;
        if (SUCCEEDED(CreateLine(m_shape, line, context, &wrapped)))
        {
            ComPtr<OldCellularLine> cellular;
            if ((m_recording != nullptr) && (lineId != nullptr) &&
                SUCCEEDED(line->QueryInterface(IID_CellularLine,
                                               reinterpret_cast<void **>(cellular.GetAddressOf()))))
            {
                m_recording->AddLine(*lineId, cellular.Get());
            }
            if ((m_commands != nullptr) && (lineId != nullptr))
            {
                m_commands->AddLine(*lineId, line);
                m_facts->AddLine(*lineId, (lineType != nullptr) ? *lineType : GUID_NULL);
            }
            m_host->OnNewLineCreated(wrapped, lineId, lineType);
            wrapped->Release();
        }
    }

    STDMETHODIMP OnReleaseLine(const GUID *lineId, int reason) override
    {
        if ((m_progress != nullptr) && (lineId != nullptr))
        {
            m_progress->OnLineGone(*lineId);
        }
        if ((m_history != nullptr) && (lineId != nullptr))
        {
            m_history->OnLineGone(*lineId);
        }
        if ((m_triggers != nullptr) && (lineId != nullptr))
        {
            m_triggers->OnLineGone(*lineId);
        }
        if ((m_recording != nullptr) && (lineId != nullptr))
        {
            m_recording->RemoveLine(*lineId);
        }
        if ((m_commands != nullptr) && (lineId != nullptr))
        {
            m_commands->RemoveLine(*lineId);
            m_facts->RemoveLine(*lineId);
        }
        return m_host->OnReleaseLine(lineId, reason);
    }

    //
    // Gone since 25346. The line calls it without a check.
    //
    STDMETHODIMP GetVideoCapabilityPublisher(IUnknown **publisher) override
    {
        if (DoesCallHistory(m_shape))
        {
            return static_cast<OldFactoryHost *>(static_cast<IUnknown *>(m_host))->GetVideoCapabilityPublisher(publisher);
        }
        if (publisher == nullptr)
        {
            return E_POINTER;
        }
        *publisher = nullptr;
        return (m_videoPublisher != nullptr) ? m_videoPublisher.CopyTo(publisher) : E_OUTOFMEMORY;
    }
};

//
// Whether the phone service uses the lines of a SIM. The original had the sounds, notices and
// history of calls only then, but for all lines.
//
bool UsesCellularLines()
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Phone\\Settings\\PhoneLineFactories", 0,
                      KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
    {
        return false;
    }

    bool found = false;
    LSTATUS status = ERROR_SUCCESS;
    for (DWORD i = 0; !found && ((status == ERROR_SUCCESS) || (status == ERROR_MORE_DATA)); i++)
    {
        WCHAR name[64];
        WCHAR text[64] = L"";
        DWORD nameLength = ARRAYSIZE(name);
        DWORD size = sizeof(text) - sizeof(WCHAR);
        DWORD type;
        status = RegEnumValueW(key, i, name, &nameLength, nullptr, &type, reinterpret_cast<BYTE *>(text), &size);
        found = (status == ERROR_SUCCESS) && (type == REG_SZ) &&
                (_wcsicmp(text, L"{ceec07ce-cde4-4b1b-ba82-e36910d1c465}") == 0);
    }
    RegCloseKey(key);
    return found;
}

class Factory : public Object<LineFactory>
{
    LineFactory *m_factory;
    SpecialNumberList *m_numbers;
    CallProgress *m_progress = nullptr;
    CallHistory *m_history = nullptr;
    PhoneWnfPublisher *m_publisher = nullptr;
    SystemEventTriggers *m_triggers = nullptr;
    ComPtr<RecordingControl> m_recording;
    ComPtr<PhoneCommands> m_commands;
    ComPtr<LineFacts> m_facts;
    ComPtr<EmergencyMode> m_emergency;
    ComPtr<PhoneFront> m_front;
    const CLSID m_classId;
    ServiceShape m_shape;

    ~Factory()
    {
        EndCallWatchers();
        m_numbers->Shutdown();
        m_numbers->Release();
        m_factory->Release();
    }

    void EndCallWatchers()
    {
        if (m_front != nullptr)
        {
            m_front->Shutdown();
            m_front.Reset();
        }
        if (m_emergency != nullptr)
        {
            m_emergency->Shutdown();
            m_emergency.Reset();
        }
        if (m_commands != nullptr)
        {
            m_commands->Shutdown();
            m_commands.Reset();
        }
        if (m_recording != nullptr)
        {
            m_recording->Shutdown();
            m_recording.Reset();
        }
        if (m_progress != nullptr)
        {
            m_progress->Shutdown();
            SafeRelease(m_progress);
        }
        if (m_history != nullptr)
        {
            m_history->Shutdown();
            SafeRelease(m_history);
        }
        if (m_publisher != nullptr)
        {
            m_publisher->Shutdown();
            SafeRelease(m_publisher);
        }
        if (m_triggers != nullptr)
        {
            m_triggers->Shutdown();
            SafeRelease(m_triggers);
        }
    }

public:
    Factory(LineFactory *factory, SpecialNumberList *numbers, REFCLSID classId, ServiceShape shape)
        : m_factory(factory), m_numbers(numbers), m_classId(classId), m_shape(shape)
    {
        m_factory->AddRef();
        m_numbers->AddRef();
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        if ((iid != __uuidof(IUnknown)) && (iid != IID_LineFactory))
        {
            return m_factory->QueryInterface(iid, object);
        }
        *object = this;
        AddRef();
        return S_OK;
    }

    STDMETHODIMP Initialize(IUnknown *host, IUnknown *audioFactory) override
    {
        if (host == nullptr)
        {
            return m_factory->Initialize(host, audioFactory);
        }

        bool cellular = false;
        if (m_shape != ServiceExtended)
        {
            ComPtr<IUnknown> cellularFactory;
            cellular = SUCCEEDED(m_factory->QueryInterface(
                IID_CellularFactory, reinterpret_cast<void **>(cellularFactory.GetAddressOf())));
            EndCallWatchers();
            if (!DoesServiceCodes(m_shape))
            {
                m_triggers = new (std::nothrow) SystemEventTriggers;
            }
            if (cellular || UsesCellularLines())
            {
                try
                {
                    m_progress = new CallProgress;
                    m_history = new CallHistory(m_numbers, DoesCallHistory(m_shape));
                    if (cellular && !DoesServiceCodes(m_shape))
                    {
                        m_publisher = new PhoneWnfPublisher;
                    }
                    m_commands.Attach(new PhoneCommands);
                    m_history->AddWatcher(m_commands.Get());
                    m_facts.Attach(new LineFacts);
                    m_emergency.Attach(new EmergencyMode(m_commands.Get(), m_progress));
                    m_history->AddWatcher(m_emergency.Get());
                    if (cellular && (m_shape == ServiceReduced))
                    {
                        m_recording.Attach(new RecordingControl);
                        m_history->AddWatcher(m_recording.Get());
                    }
                }
                catch (const std::exception&)
                {
                    return E_OUTOFMEMORY;
                }
            }
        }

        auto factoryHost = new (std::nothrow) FactoryHost(host, m_numbers, m_progress, m_history, m_publisher, m_triggers,
                                                           m_recording.Get(), m_commands.Get(), m_facts.Get(),
                                                           m_emergency.Get(), m_shape);
        if (factoryHost == nullptr)
        {
            return E_OUTOFMEMORY;
        }

        ComPtr<IUnknown> audio(audioFactory);
        HRESULT hr = S_OK;
        if (!DoesServiceCodes(m_shape) && (audioFactory != nullptr))
        {
            hr = CreateAudioFactory(m_shape, audioFactory, audio.ReleaseAndGetAddressOf());
        }
        if (SUCCEEDED(hr) && (m_recording != nullptr) && (audio != nullptr))
        {
            //
            // Calls work without it, so a failure is not one of the factory.
            //
            ComPtr<CellularAudioRouting> routing;
            if (SUCCEEDED(static_cast<ProviderAudioRoutingFactory *>(audio.Get())->GetCellularAudioRoutingInstance(
                    routing.GetAddressOf())))
            {
                m_recording->Start(routing.Get());
            }
        }
        if (SUCCEEDED(hr))
        {
            hr = m_factory->Initialize(factoryHost, audio.Get());
        }
        factoryHost->Release();

        //
        // The factory of an IMS client has no emergency numbers, and this fails for it.
        //
        if (SUCCEEDED(hr) && (m_shape != ServiceExtended))
        {
            m_numbers->Initialize(m_factory);
        }
        if (SUCCEEDED(hr) && (m_triggers != nullptr))
        {
            m_triggers->Start();
        }
        if (SUCCEEDED(hr) && (m_history != nullptr))
        {
            m_history->Start();
        }
        if (SUCCEEDED(hr) && cellular)
        {
            if (!DoesCallHistory(m_shape))
            {
                m_progress->Start(); // only once, although there can be two factories
            }
            if (m_publisher != nullptr)
            {
                m_publisher->Start();
            }
        }
        if (SUCCEEDED(hr) && (m_commands != nullptr))
        {
            //
            // Only what apps want is missing without it.
            //
            m_front.Attach(new (std::nothrow) PhoneFront(m_commands.Get(), m_recording.Get(), m_facts.Get(),
                                                         m_emergency.Get(), m_progress, m_numbers, m_history));
            if ((m_front != nullptr) && FAILED(m_front->Start(m_classId)))
            {
                m_front->Shutdown();
                m_front.Reset();
            }
        }
        return hr;
    }

    STDMETHODIMP_(void) Shutdown() override
    {
        EndCallWatchers();
        m_numbers->Shutdown();
        m_factory->Shutdown();
    }

    STDMETHODIMP GetFactorySupportedCallingExperience(void *experience) override
    {
        return m_factory->GetFactorySupportedCallingExperience(experience);
    }
};

//
// For NoticeActivator, which needs neither the phone service nor the old provider
//
class NoticeFactory : public Object<IClassFactory>
{
public:
    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if ((object != nullptr) && (iid == IID_IClassFactory))
        {
            *object = this;
            AddRef();
            return S_OK;
        }
        return Object::QueryInterface(iid, object);
    }

    STDMETHODIMP CreateInstance(IUnknown *outer, REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        *object = nullptr;
        return (outer != nullptr) ? CLASS_E_NOAGGREGATION : CreateNoticeActivator(iid, object);
    }

    STDMETHODIMP LockServer(BOOL) override
    {
        return S_OK;
    }
};

class ClassFactory : public Object<IClassFactory>
{
    IClassFactory *m_factory;
    const CLSID m_classId;
    ServiceShape m_shape;

    ~ClassFactory()
    {
        m_factory->Release();
    }

public:
    ClassFactory(IClassFactory *factory, REFCLSID classId, ServiceShape shape)
        : m_factory(factory), m_classId(classId), m_shape(shape)
    {
        m_factory->AddRef();
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        if ((iid != __uuidof(IUnknown)) && (iid != IID_IClassFactory))
        {
            *object = nullptr;
            return E_NOINTERFACE;
        }
        *object = this;
        AddRef();
        return S_OK;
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

        LineFactory *provider;
        HRESULT hr = m_factory->CreateInstance(nullptr, IID_LineFactory, reinterpret_cast<void **>(&provider));
        if (FAILED(hr))
        {
            return hr;
        }

        SpecialNumberList *numbers = new (std::nothrow) SpecialNumberList;
        Factory *factory = (numbers != nullptr) ? new (std::nothrow) Factory(provider, numbers, m_classId, m_shape)
                                               : nullptr;
        SafeRelease(numbers);
        provider->Release();
        if (factory == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        hr = factory->QueryInterface(iid, object);
        factory->Release();
        return hr;
    }

    STDMETHODIMP LockServer(BOOL lock) override
    {
        return m_factory->LockServer(lock);
    }
};
}

HMODULE g_module;
volatile LONG g_objects;

STDAPI DllGetClassObject(REFCLSID classId, REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }
    *object = nullptr;

    if (classId == CLSID_NoticeActivator)
    {
        NoticeFactory *notices = new (std::nothrow) NoticeFactory;
        if (notices == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        const HRESULT created = notices->QueryInterface(iid, object);
        notices->Release();
        return created;
    }

    const ServiceShape shape = GetServiceShape();
    if (shape == ServiceUnknown)
    {
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    if (shape == ServiceOld)
    {
        return GetProviderClassObject(shape, classId, iid, object);
    }

    IClassFactory *provider;
    HRESULT hr = GetProviderClassObject(shape, classId, IID_IClassFactory, reinterpret_cast<void **>(&provider));
    if (FAILED(hr))
    {
        return hr;
    }
    ClassFactory *factory = new (std::nothrow) ClassFactory(provider, classId, shape);
    provider->Release();
    if (factory == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    hr = factory->QueryInterface(iid, object);
    factory->Release();
    return hr;
}

//
// The old modules stay loaded and use functions of this one.
//
STDAPI DllCanUnloadNow()
{
    return S_FALSE;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
