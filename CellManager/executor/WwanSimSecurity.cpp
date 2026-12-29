/*++

Module Name:

    WwanSimSecurity.cpp

Abstract:

    Starts the app for the PIN of the card: the part of CWwanPinCommon of
    wwansvc.dll 18908 that does, and what it had from platformextensiontools.h.

--*/

#include "pch.h"
#include <roapi.h>
#include <winstring.h>
#include <wrl.h>
#include <wrl/ftm.h>
#include "CellService.h"
#include "Telemetry.h"
#include "WwanExecutor.h"
#include "WwanSimSecurity.h"
#include "WwanTimerWrapper.h"

using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;
using ABI::Windows::Foundation::AsyncStatus;

#ifndef MICROSOFT_KEYWORD_TELEMETRY
#define MICROSOFT_KEYWORD_TELEMETRY 0x0000200000000000
#endif

//
// api-ms-win-shcore-taskpool-l1-1-0.dll. Only the way the service calls it is
// known, so the meaning of the zeros is not.
//
MIDL_INTERFACE("47cfcc0e-6012-43ca-81a9-ab7bc86ad5d4")
IComPoolTask : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Run() = 0;
};

extern "C" HRESULT WINAPI SHTaskPoolQueueTask(
    ULONGLONG unknown0, ULONGLONG unknown1, DWORD threadId, ULONGLONG unknown3, IComPoolTask *task,
    ULONGLONG unknown5);

namespace
{
const WCHAR SimPinExperience[] = L"Windows.Internal.PlatformExtensions.SimPinExperience";
const WCHAR UserManager[] = L"Windows.System.Internal.UserManager";
const WCHAR RedirectorContextClass[] =
    L"Windows.Internal.Foundation.Contracts.ActivationFactoryContractRedirectorContext";

//
// How long the app may stay, in seconds.
//
const int SimSecurityAppTimeout = 300;

const ULONG MaxExtensionName = 128;

//
// Windows.System.Internal.UserManager
//
const IID IID_UserManagerFactory =
    {0x252e7f79, 0xacfa, 0x4ea2, {0x9a, 0x7e, 0xfa, 0x27, 0xa8, 0xa4, 0xd3, 0xd9}};

MIDL_INTERFACE("100eb64b-b24c-4c38-8964-720d926d05a4")
IUserManagerInternal : public IInspectable      // name ours
{
    virtual HRESULT STDMETHODCALLTYPE unknown30() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown38() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown40() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown48() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown50() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown58() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown60() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown68() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown70() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown78() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown80() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown88() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown90() = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown98() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUser(ULONG64 sourceHandle, IInspectable **user) = 0;   // 0xA0
};

//
// Windows.Internal.Foundation.Contracts. An activation factory with the
// redirector chooses the object itself, by the window or process that asks.
//
MIDL_INTERFACE("7d6e17e4-e332-45e3-a8c9-b7291a38c23b")
IActivationFactoryContractRedirectorContext : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE put_WindowId(ULONG windowId) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_WindowId(ULONG *windowId) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ProcessId(ULONG processId) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ProcessId(ULONG *processId) = 0;
};

MIDL_INTERFACE("da805a35-961f-4194-a4bb-e9e86347d589")
IActivationFactoryContractRedirector : public IInspectable      // name ours
{
    virtual HRESULT STDMETHODCALLTYPE ActivateInstance(
        HSTRING extensionPoint, IActivationFactoryContractRedirectorContext *context, IInspectable **instance) = 0;
};

class ActivationFactoryContractRedirectorContext :
    public RuntimeClass<
        RuntimeClassFlags<WinRtClassicComMix>, IActivationFactoryContractRedirectorContext, FtmBase>
{
    InspectableClass(RedirectorContextClass, BaseTrust);

public:
    HRESULT RuntimeClassInitialize(ULONG windowId)
    {
        m_windowId = windowId;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE put_WindowId(ULONG windowId) override
    {
        m_windowId = windowId;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_WindowId(ULONG *windowId) override
    {
        *windowId = m_windowId;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE put_ProcessId(ULONG processId) override
    {
        m_processId = processId;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_ProcessId(ULONG *processId) override
    {
        *processId = m_processId;
        return S_OK;
    }

private:
    ULONG m_processId = 0;
    ULONG m_windowId = 0;
};

class RegistryKey
{
public:
    RegistryKey() = default;
    ~RegistryKey()
    {
        if (m_key != nullptr)
        {
            RegCloseKey(m_key);
        }
    }
    RegistryKey(const RegistryKey&) = delete;
    RegistryKey& operator=(const RegistryKey&) = delete;

    HKEY m_key = nullptr;
};

//
// An optional value stays as it is when it is missing.
//
HRESULT ReadOptionalValue(HKEY key, PCWSTR name, ULONG flags, void *data, ULONG size)
{
    const LSTATUS error = RegGetValueW(key, nullptr, name, flags, nullptr, data, &size);
    return (error == ERROR_FILE_NOT_FOUND) ? S_OK : HRESULT_FROM_WIN32(error);
}

//
// Each subkey of the extension point is an implementation. One without
// ExtensionClass is the default and wins; those for tests do not count. The
// feature id (VelocityFeatureId) is read, but nothing depends on it.
//
HRESULT TryLookupExtensionPointImplementationAcid(HSTRING extensionPoint, PWSTR classId, ULONG classIdLength)
{
    classId[0] = L'\0';

    WCHAR path[MaxExtensionName];
    HRESULT hr = StringCchPrintfW(
        path, ARRAYSIZE(path), L"SOFTWARE\\Classes\\OneCoreContracts\\%s",
        WindowsGetStringRawBuffer(extensionPoint, nullptr));
    if (FAILED(hr))
    {
        return hr;
    }

    RegistryKey registrations;
    if (RegOpenKeyExW(
            HKEY_LOCAL_MACHINE, path, 0, KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | KEY_NOTIFY | READ_CONTROL,
            &registrations.m_key) != ERROR_SUCCESS)
    {
        return S_OK;
    }

    DWORD count = 0;
    LSTATUS error = RegQueryInfoKeyW(
        registrations.m_key, nullptr, nullptr, nullptr, &count, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        nullptr);
    if (error != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(error);
    }

    bool hasDefault = false;
    int others = 0;
    for (DWORD index = 0; (index < count) && !hasDefault; index++)
    {
        WCHAR name[MaxExtensionName];
        DWORD nameLength = ARRAYSIZE(name);
        error = RegEnumKeyExW(registrations.m_key, index, name, &nameLength, nullptr, nullptr, nullptr, nullptr);
        if (error != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(error);
        }

        RegistryKey registration;
        error = RegOpenKeyExW(
            registrations.m_key, name, 0, KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | KEY_NOTIFY | READ_CONTROL,
            &registration.m_key);
        if (error != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(error);
        }

        WCHAR extensionClass[MaxExtensionName] = {};
        DWORD isTest = 0;
        DWORD featureId = 0;
        hr = ReadOptionalValue(
            registration.m_key, L"ExtensionClass", RRF_RT_REG_SZ, extensionClass, sizeof(extensionClass));
        if (SUCCEEDED(hr))
        {
            hr = ReadOptionalValue(registration.m_key, L"Test", RRF_RT_REG_DWORD, &isTest, sizeof(isTest));
        }
        if (SUCCEEDED(hr))
        {
            hr = ReadOptionalValue(
                registration.m_key, L"VelocityFeatureId", RRF_RT_REG_DWORD, &featureId, sizeof(featureId));
        }
        if (FAILED(hr))
        {
            return hr;
        }
        if (isTest != 0)
        {
            continue;
        }

        DWORD size = classIdLength * sizeof(WCHAR);
        error = RegGetValueW(
            registration.m_key, nullptr, L"ActivatableClassID", RRF_RT_REG_SZ, nullptr, classId, &size);
        if (error != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(error);
        }

        if (extensionClass[0] == L'\0')
        {
            hasDefault = true;
        }
        else
        {
            others++;
        }
    }

    if (!hasDefault && (others > 1))
    {
        WwanLog::Error(
            "TryLookupExtensionPointImplementationAcid", nullptr,
            L"The product platform extension registry is invalid. There are multiple extensions and no default "
            L"registered for the extension point.");
        RaiseFailFastException(nullptr, nullptr, 0);
    }
    return S_OK;
}

class LaunchCompletedHandler :
    public RuntimeClass<RuntimeClassFlags<ClassicCom>, ISimPinExperienceLaunchCompletedHandler, FtmBase>
{
public:
    HRESULT RuntimeClassInitialize()
    {
        m_completed.Attach(CreateEventExW(nullptr, nullptr, 0, EVENT_ALL_ACCESS));
        return m_completed.IsValid() ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }

    HRESULT STDMETHODCALLTYPE Invoke(ISimPinExperienceLaunchOperation *, AsyncStatus status) override
    {
        m_status = status;
        SetEvent(m_completed.Get());
        return S_OK;
    }

    HANDLE GetEvent() const
    {
        return m_completed.Get();
    }

    AsyncStatus GetStatus() const
    {
        return m_status;
    }

private:
    Event m_completed;
    volatile AsyncStatus m_status = AsyncStatus::Started;
};

//
// wil::details::WaitForCompletion
//
HRESULT WaitForCompletion(ISimPinExperienceLaunchOperation *operation, SimPinExperienceStatus *status)
{
    ComPtr<LaunchCompletedHandler> handler;
    HRESULT hr = MakeAndInitialize<LaunchCompletedHandler>(&handler);
    if (FAILED(hr))
    {
        return hr;
    }

    hr = operation->put_Completed(handler.Get());
    if (FAILED(hr))
    {
        return hr;
    }

    HANDLE event = handler->GetEvent();
    DWORD index;
    hr = CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS, INFINITE, 1, &event, &index);
    if (FAILED(hr))
    {
        return hr;
    }

    if (handler->GetStatus() != AsyncStatus::Completed)
    {
        ComPtr<IAsyncInfo> asyncInfo;
        HRESULT errorCode = E_UNEXPECTED;
        if (SUCCEEDED(operation->QueryInterface(IID_PPV_ARGS(&asyncInfo))))
        {
            asyncInfo->get_ErrorCode(&errorCode);
        }
        if (FAILED(errorCode))
        {
            return errorCode;
        }
    }
    return operation->GetResults(status);
}

ULONG ErrorFromHResult(HRESULT hr)
{
    return (HRESULT_FACILITY(hr) == FACILITY_WIN32) ? HRESULT_CODE(hr) : (ULONG)hr;
}
}

HRESULT TryActivateContractExtension(HSTRING extensionPoint, ULONG windowId, ISimPinExperience **extension)
{
    *extension = nullptr;

    WCHAR classId[MaxExtensionName];
    HRESULT hr = TryLookupExtensionPointImplementationAcid(extensionPoint, classId, ARRAYSIZE(classId));
    if (FAILED(hr) || (classId[0] == L'\0'))
    {
        return hr;
    }

    ComPtr<IActivationFactory> factory;
    hr = RoGetActivationFactory(HStringReference(classId).Get(), IID_PPV_ARGS(&factory));
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IInspectable> instance;
    ComPtr<IActivationFactoryContractRedirector> redirector;
    if (SUCCEEDED(factory.As(&redirector)))
    {
        ComPtr<IActivationFactoryContractRedirectorContext> context;
        hr = MakeAndInitialize<ActivationFactoryContractRedirectorContext>(&context, windowId);
        if (SUCCEEDED(hr))
        {
            hr = redirector->ActivateInstance(extensionPoint, context.Get(), &instance);
        }
    }
    else
    {
        hr = factory->ActivateInstance(&instance);
    }

    if (SUCCEEDED(hr) && (instance != nullptr))
    {
        hr = instance.CopyTo(extension);
    }
    return hr;
}

//
// What the task needs of the executor. The original had only a pointer to it,
// which did not survive the removal of the modem while the task waited.
//
struct CWwanPinCommon::SIM_SECURITY_LAUNCH
{
    GUID InterfaceId;
    ComPtr<ISimPinExperience> Experience;
    std::shared_ptr<WwanTimerWrapper> Timer;
    ULONG64 SourceHandle;
    std::wstring Arguments;
    ULONG RequestId;
};

class CWwanPinCommon::LaunchTask : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IComPoolTask>
{
public:
    explicit LaunchTask(SIM_SECURITY_LAUNCH&& launch) : m_launch(std::move(launch))
    {
    }

    HRESULT STDMETHODCALLTYPE Run() override
    {
        ULONG error = LaunchSIMSecurityAppInternal(m_launch);
        if (error == ERROR_SUCCESS)
        {
            error = m_launch.Timer->StartTimer(m_launch.RequestId, SimSecurityAppTimeout);
        }
        return (HRESULT)error;
    }

private:
    SIM_SECURITY_LAUNCH m_launch;
};

CWwanPinCommon::CWwanPinCommon(
    const GUID& interfaceId,
    _WWAN_INTERFACE_TYPE interfaceType,
    const _WWAN_DRIVER_CAPS& driverCaps,
    const _WWAN_DEVICE_CAPS& deviceCaps) :
    CWwanInterface(interfaceId, interfaceType, driverCaps, deviceCaps),
    m_simSecurityTimer(std::make_shared<WwanTimerWrapper>())
{
    m_simSecurityTimer->CreateTimer(&m_interfaceId, [](const GUID *timerInterfaceId, ULONG timerId) {
        IWwanExecutorSink *sink = CWwanManager::GetExecutorSink();
        const ULONG error = (sink != nullptr)
            ? sink->QueueTimeExpiredEvent(*timerInterfaceId, WwanDestinationPinTimer, timerId) : ERROR_INVALID_STATE;

        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "WwanSimPin_SimSecurityApp_Timeout",
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_TELEMETRY),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingGuid(*timerInterfaceId, "interfaceId"),
            TraceLoggingUInt32(timerId, "requestId"),
            TraceLoggingUInt32(error, "status"));
    });
}

CWwanPinCommon::~CWwanPinCommon()
{
    m_simSecurityTimer->DeleteTimer();

    if (!m_pinRequests.empty())
    {
        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "WwanSimPin_OrphanedRequests",
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingUInt32((ULONG)m_pinRequests.size(), "count"),
            TraceLoggingGuid(m_interfaceId, "interfaceId"));
    }
}

//
// Has the user enter the PIN in the app. The result of the launch comes as
// WwanNotificationSimSecurityAppLaunched with the id of the request.
//
ULONG CWwanPinCommon::TryLaunchSIMSecurityUX(
    const _WWAN_PIN_ACTION *pinAction, const _WWAN_PIN_INFO *pinInfo, ULONG64 sourceHandle, ULONG *requestId)
{
    ULONG error = ERROR_SUCCESS;
    std::wstring arguments;
    *requestId = 0;

    bool isRunning = false;
    if (m_simPinExperience != nullptr)
    {
        SimPinExperienceStatus status = (SimPinExperienceStatus)0;
        const HRESULT hr = m_simPinExperience->get_Status(&status);
        UpdateOnSIMSecurityAppStateChange((ULONG)status);
        isRunning = SUCCEEDED(hr) && (status == SimPinExperienceStatusLaunched);
    }

    if (!isRunning)
    {
        if (!IsPinStateReadyForSimSecurityAppLaunch(pinInfo))
        {
            error = ERROR_INVALID_STATE;
        }
        else
        {
            error = CreateAppArguments(m_interfaceId, pinAction, arguments);
        }

        if ((error == ERROR_SUCCESS) && (m_simPinExperience == nullptr))
        {
            const HRESULT hr = TryActivateContractExtension(
                HStringReference(SimPinExperience).Get(), 0, &m_simPinExperience);
            if (FAILED(hr))
            {
                error = ErrorFromHResult(hr);
            }
            else if (m_simPinExperience == nullptr)
            {
                error = (ULONG)E_NOTIMPL;
            }
        }

        if (error == ERROR_SUCCESS)
        {
            UpdateOnSIMSecurityAppStateChange(WwanPinOperationStateAppLaunching);
            *requestId = CWwanManager::GetNextRequestId();

            ComPtr<LaunchTask> task = Make<LaunchTask>(SIM_SECURITY_LAUNCH{
                m_interfaceId, m_simPinExperience, m_simSecurityTimer, sourceHandle, arguments, *requestId});
            error = ErrorFromHResult(SHTaskPoolQueueTask(0, 0, GetCurrentThreadId(), 0, task.Get(), 0));
            if (error != ERROR_SUCCESS)
            {
                UpdateOnSIMSecurityAppStateChange(WwanPinOperationStateNone);
                *requestId = 0;
            }
        }
    }

    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "WwanSimPin_SimSecurityAppLaunching",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_TELEMETRY),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingUInt32(error, "status"),
        TraceLoggingUInt32(*requestId, "requestId"),
        TraceLoggingGuid(m_interfaceId, "interfaceId"),
        TraceLoggingWideString(arguments.c_str(), "appArguments"));
    return error;
}

ULONG CWwanPinCommon::CreateAppArguments(
    const GUID& interfaceId, const _WWAN_PIN_ACTION *pinAction, std::wstring& arguments)
{
    ULONG error = ERROR_SUCCESS;

    switch (pinAction->PinOperation)
    {
    case WwanPinOperationEnter:
        arguments += L"WwanPinOperationEnter";
        break;
    case WwanPinOperationEnable:
        arguments += L"WwanPinOperationEnable";
        break;
    case WwanPinOperationDisable:
        arguments += L"WwanPinOperationDisable";
        break;
    case WwanPinOperationChange:
        arguments += L"WwanPinOperationChange";
        break;
    default:
        error = ERROR_INVALID_PARAMETER;
        break;
    }
    arguments += L";";

    switch (pinAction->PinType)
    {
    case WwanPinTypePin1:
        arguments += L"WwanPinTypePin1";
        break;
    case WwanPinTypePin2:
        arguments += L"WwanPinTypePin2";
        break;
    case WwanPinTypeNetworkPin:
        arguments += L"WwanPinTypeNetworkPin";
        break;
    case WwanPinTypePuk1:
        arguments += L"WwanPinTypePuk1";
        break;
    case WwanPinTypePuk2:
        arguments += L"WwanPinTypePuk2";
        break;
    default:
        error = ERROR_INVALID_PARAMETER;
        break;
    }
    arguments += L";";

    PWSTR interfaceName = nullptr;
    if (SUCCEEDED(StringFromCLSID(interfaceId, &interfaceName)))
    {
        try
        {
            arguments += interfaceName;
        }
        catch (...)
        {
            CoTaskMemFree(interfaceName);
            throw;
        }
    }
    CoTaskMemFree(interfaceName);
    return error;
}

//
// On a thread of the task pool: starts the app for the user whose client asked,
// and waits for it to be there.
//
ULONG CWwanPinCommon::LaunchSIMSecurityAppInternal(const SIM_SECURITY_LAUNCH& launch)
{
    WWAN_INTF_OP_INFO result = {};
    result.RequestId = launch.RequestId;
    result.DataOffset = sizeof(result);

    ULONG error = ERROR_INVALID_STATE;
    if (launch.Experience != nullptr)
    {
        HRESULT hr = S_OK;
        ComPtr<IInspectable> user;
        if (launch.SourceHandle != 0)
        {
            ComPtr<IInspectable> factory;
            hr = RoGetActivationFactory(
                HStringReference(UserManager).Get(), IID_UserManagerFactory,
                reinterpret_cast<void **>(factory.GetAddressOf()));
            if (SUCCEEDED(hr))
            {
                ComPtr<IUserManagerInternal> userManager;
                hr = factory.As(&userManager);
                if (SUCCEEDED(hr))
                {
                    hr = userManager->GetUser(launch.SourceHandle, &user);
                }
            }
        }

        if (SUCCEEDED(hr))
        {
            ComPtr<ISimPinExperienceLaunchOperation> operation;
            hr = launch.Experience->LaunchAsync(
                HStringReference(launch.Arguments.c_str()).Get(), user.Get(), &operation);
            if (SUCCEEDED(hr))
            {
                SimPinExperienceStatus status = (SimPinExperienceStatus)0;
                hr = WaitForCompletion(operation.Get(), &status);
            }
        }
        error = SUCCEEDED(hr) ? ERROR_SUCCESS : ErrorFromHResult(hr);
    }

    //
    // The status of the app itself makes no difference.
    //
    result.Status = error;
    WwanNhNotificationDispatcherWithHeader(
        WwanDestinationInterface, WwanNotificationSimSecurityAppLaunched, launch.InterfaceId, 0, nullptr,
        sizeof(result), &result);
    return error;
}

//
// The app was there for too long.
//
void CWwanPinCommon::OnTimerExpiration(ULONG destination, const GUID *interfaceId, ULONG timerId)
{
    if (!InlineIsEqualGUID(*interfaceId, m_interfaceId))
    {
        WwanLog::Error("CWwanUicc::OnTimerExpiration", interfaceId, L"interfaceGUID does not match");
    }
    else if (destination == WwanDestinationPinTimer)
    {
        if (m_simPinExperience != nullptr)
        {
            m_simPinExperience->Dismiss();
        }
        m_simSecurityTimer->StopTimer(timerId);
        RemoveRequest(timerId, false);
    }
}
