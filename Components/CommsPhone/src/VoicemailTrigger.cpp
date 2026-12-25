/*++

Module Name:

    VoicemailTrigger.cpp

Abstract:

    PhoneTrigger of PhoneOm.dll, for the one type that current builds of Windows refuse. The
    event broker still knows its event.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "VoicemailTrigger.h"
#include <windows.h>
#include <inspectable.h>
#include <wrl/implements.h>

namespace
{
const ULONG voicemailEvent = 45;
const ULONG telemetryBase = 100;

typedef HRESULT(WINAPI *CreateTelephonyEvent)(ULONG type,
                                              GUID *event);
typedef HRESULT(WINAPI *DeleteEvent)(GUID event,
                                     void *reserved);

//
// Windows.ApplicationModel.Background
//
MIDL_INTERFACE("84b3a058-6027-4b87-9790-bdf3f757dbd7")
BackgroundTrigger : public IInspectable{};

MIDL_INTERFACE("8dcfe99b-d4c5-49f1-b7d3-82e87a0e9dde")
PhoneTriggerInterface : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_OneShot(boolean *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    get_TriggerType(int *value) = 0;
};

//
// What BackgroundTaskBuilder asks a trigger for. Not documented
//
MIDL_INTERFACE("8c6389fa-012c-4ff7-854a-7683725723a5")
BrokerTriggerBuilder : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    Create() = 0;
    virtual HRESULT STDMETHODCALLTYPE
    Delete() = 0;
    virtual HRESULT STDMETHODCALLTYPE
    get_EventId(GUID *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    get_SqmId(ULONG *value) = 0;
};

FARPROC
BrokerFunction(const char *name)
{
    static const HMODULE module =
        LoadLibraryExW(L"SystemEventsBrokerClient.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? GetProcAddress(module, name) : nullptr;
}

class VoicemailTrigger
    : public Microsoft::WRL::RuntimeClass<
          Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::WinRt>, PhoneTriggerInterface,
          BackgroundTrigger, Microsoft::WRL::CloakedIid<BrokerTriggerBuilder>>
{
    InspectableClass(L"Windows.ApplicationModel.Background.PhoneTrigger", BaseTrust);

  public:
    IFACEMETHODIMP
    get_OneShot(boolean *value) override
    {
        *value = FALSE;
        return S_OK;
    }

    IFACEMETHODIMP
    get_TriggerType(int *value) override
    {
        *value = 0; // NewVoicemailMessage
        return S_OK;
    }

    IFACEMETHODIMP
    Create() override
    {
        const auto create = reinterpret_cast<CreateTelephonyEvent>(
            BrokerFunction("SebCreateTelephonyEvent"));
        return create ? create(voicemailEvent, &m_event)
                      : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    IFACEMETHODIMP
    Delete() override
    {
        const auto remove = reinterpret_cast<DeleteEvent>(BrokerFunction("SebDeleteEvent"));
        return remove ? remove(m_event, nullptr) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    IFACEMETHODIMP
    get_EventId(GUID *value) override
    {
        *value = m_event;
        return S_OK;
    }

    IFACEMETHODIMP
    get_SqmId(ULONG *value) override
    {
        *value = telemetryBase + voicemailEvent;
        return S_OK;
    }

  private:
    GUID m_event = {};
};
} // namespace

HRESULT
CreateVoicemailTrigger(IUnknown **trigger)
{
    auto object = Microsoft::WRL::Make<VoicemailTrigger>();
    return object ? object.CopyTo(__uuidof(BackgroundTrigger), reinterpret_cast<void **>(trigger))
                  : E_OUTOFMEMORY;
}
