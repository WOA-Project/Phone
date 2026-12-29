/*++

Module Name:

    Launcher.cpp

Abstract:

    Starts other apps and pages, sends text messages through the messaging app and takes the lock screen away

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <objbase.h>
#include <roapi.h>
#include <servprov.h>
#include <windows.foundation.h>
#include <windows.system.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include "Launcher.h"
#include "RingtonePlayer.h"

using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::System;
using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;

//
// MessagingDataModel2.dll: finds the SIM that belongs to a line. Only two functions are known.
//
struct __declspec(novtable) IMessagingMultiSimConverter : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;                                      //  3
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;                                      //  4
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;                                      //  5
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;                                      //  6
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;                                      //  7
    virtual HRESULT STDMETHODCALLTYPE Slot8() = 0;                                      //  8
    virtual HRESULT STDMETHODCALLTYPE Slot9() = 0;                                      //  9
    virtual HRESULT STDMETHODCALLTYPE GetSimOfLine(const GUID *line, DWORD *sim) = 0;   // 10
    virtual HRESULT STDMETHODCALLTYPE Slot11() = 0;                                     // 11
    virtual HRESULT STDMETHODCALLTYPE Slot12() = 0;                                     // 12
    virtual HRESULT STDMETHODCALLTYPE Slot13() = 0;                                     // 13
    virtual HRESULT STDMETHODCALLTYPE Slot14() = 0;                                     // 14
    virtual HRESULT STDMETHODCALLTYPE Slot15() = 0;                                     // 15
    virtual HRESULT STDMETHODCALLTYPE Slot16() = 0;                                     // 16
    virtual HRESULT STDMETHODCALLTYPE Slot17() = 0;                                     // 17
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                   // 18
};

extern "C"
{
//
// MessagingDataModel2.dll
//
HRESULT STDAPICALLTYPE MessagingMultiSimConverter_CreateInstanceWithPhoneOM(IMessagingMultiSimConverter **converter);

//
// MessagingSmsTransport.dll
//
HRESULT STDAPICALLTYPE SendTextMessage(DWORD sim, PCWSTR number, PCWSTR text);
HRESULT STDAPICALLTYPE LaunchComposeNewTextMessage(PCWSTR number);

//
// PhoneUtil.dll
//
HRESULT STDAPICALLTYPE GetSignedInUserForAppActivation(IUnknown **user);
}

namespace
{
//
// Starts an app for a user. The meaning of the two values is not known.
//
struct __declspec(uuid("193d1b8e-e23f-4e26-b40f-3b91a99b383f")) __declspec(novtable) IApplicationActivation
    : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Activate(HSTRING application, HSTRING arguments, DWORD value, void *options,
                                               IUnknown *user) = 0;                     //  6
};

//
// The way from the lock framework to the function that starts an app above the lock screen
//
struct __declspec(uuid("fcc7498e-d8cf-4993-a9ae-804193af19d7")) __declspec(novtable) ILockAppBrokerFactory
    : IInspectable
{
};

struct __declspec(uuid("91398107-1c08-44be-8b18-79322a23a71d")) __declspec(novtable) ILockAppBrokerSource : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetBroker(IUnknown **broker) = 0;                 //  3
};

struct __declspec(uuid("f2f2e6cf-4806-4728-954a-ef83a6301791")) __declspec(novtable) ILockAppBroker : IUnknown
{
};

struct __declspec(uuid("f50a27f7-82b6-4711-be12-9becff694462")) __declspec(novtable) IAboveLockLauncher : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Launch(PCWSTR application, PCWSTR arguments, DWORD *value) = 0; //  3
};

//
// The lock screen of the shell. The names are concluded from the use: if bit 0 of the state is set,
// the screen is there and slot 9 takes it away.
//
const CLSID LockScreenProviderClass = {
    0x39dd352b, 0x7231, 0x4897, {0xbf, 0xe0, 0xe7, 0x37, 0x4a, 0x1c, 0x01, 0x2e}};
const GUID LockScreenService = {0x66e8c57c, 0xe403, 0x4a93, {0x81, 0xec, 0x91, 0x0b, 0xe1, 0x9c, 0x07, 0xa5}};

struct __declspec(uuid("d7ed76d9-4c45-4747-a88d-9e1e91d6ce13")) __declspec(novtable) ILockScreen : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;                                      //  3
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;                                      //  4
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;                                      //  5
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;                                      //  6
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;                                      //  7
    virtual HRESULT STDMETHODCALLTYPE Slot8() = 0;                                      //  8
    virtual HRESULT STDMETHODCALLTYPE Dismiss(void *options) = 0;                       //  9
    virtual HRESULT STDMETHODCALLTYPE Slot10() = 0;                                     // 10
    virtual HRESULT STDMETHODCALLTYPE Slot11() = 0;                                     // 11
    virtual HRESULT STDMETHODCALLTYPE Slot12() = 0;                                     // 12
    virtual HRESULT STDMETHODCALLTYPE Slot13() = 0;                                     // 13
    virtual HRESULT STDMETHODCALLTYPE Slot14() = 0;                                     // 14
    virtual HRESULT STDMETHODCALLTYPE GetState(DWORD *state) = 0;                       // 15
};
const DWORD LockScreenShown = 0x1;

struct LaunchTask
{
    HString Application;
    HString Arguments;

    void Run();
};

HRESULT SetString(PCWSTR text, HString *string)
{
    return text != nullptr ? string->Set(text) : S_OK;
}

//
// The thread does not initialize COM, and nobody hears of an error
//
void LaunchTask::Run()
{
    ComPtr<IApplicationActivation> activation;
    if (FAILED(RoGetActivationFactory(
            HStringReference(L"Windows.ApplicationModel.Activation.Private.ApplicationActivation").Get(),
            IID_PPV_ARGS(&activation))))
    {
        return;
    }
    ComPtr<IUnknown> user;
    GetSignedInUserForAppActivation(&user);
    activation->Activate(Application.Get(), Arguments.Get(), 0, nullptr, user.Get());
}

DWORD WINAPI LaunchThread(void *parameter)
{
    LaunchTask *task = static_cast<LaunchTask*>(parameter);
    task->Run();
    delete task;
    return 0;
}
}

HRESULT SendTextMessage(const GUID *line, PCWSTR number, PCWSTR text)
{
    ComPtr<IMessagingMultiSimConverter> converter;
    HRESULT hr = MessagingMultiSimConverter_CreateInstanceWithPhoneOM(&converter);
    if (FAILED(hr))
    {
        return hr;
    }
    DWORD sim = 0;
    hr = converter->GetSimOfLine(line, &sim);
    if (SUCCEEDED(hr))
    {
        hr = SendTextMessage(sim, number, text);
    }
    converter->Shutdown();
    return FAILED(hr) ? hr : S_OK;
}

//
// The messaging app does not learn from which line the call was
//
HRESULT ComposeTextMessage(const GUID *line, PCWSTR number)
{
    UNREFERENCED_PARAMETER(line);
    HRESULT hr = LaunchComposeNewTextMessage(number);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT LaunchUri(PCWSTR uri)
{
    ComPtr<IUriRuntimeClassFactory> uriFactory;
    HRESULT hr = RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Foundation_Uri).Get(),
                                        IID_PPV_ARGS(&uriFactory));
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<IUriRuntimeClass> target;
    hr = uriFactory->CreateUri(HStringReference(uri, static_cast<unsigned int>(wcslen(uri))).Get(), &target);
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<ILauncherStatics> launcher;
    hr = RoGetActivationFactory(HStringReference(RuntimeClass_Windows_System_Launcher).Get(),
                                IID_PPV_ARGS(&launcher));
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<IAsyncOperation<bool>> operation;
    hr = launcher->LaunchUriAsync(target.Get(), &operation);
    return FAILED(hr) ? hr : S_OK;
}

//
// On a thread of its own, because the activation can take long. If the thread cannot be made the original
// raises an assertion, which ends the process.
//
HRESULT LaunchApplication(PCWSTR application, PCWSTR arguments)
{
    LaunchTask *task = new (std::nothrow) LaunchTask();
    if (task == nullptr)
    {
        DbgRaiseAssertionFailure();
    }
    HRESULT hr;
    if (FAILED(hr = SetString(application, &task->Application)) || FAILED(hr = SetString(arguments, &task->Arguments)))
    {
        delete task;
        return hr;
    }

    HANDLE thread = CreateThread(nullptr, 0, LaunchThread, task, 0, nullptr);
    if (thread == nullptr)
    {
        delete task;
        DbgRaiseAssertionFailure();
    }
    CloseHandle(thread);
    return S_OK;
}

HRESULT LaunchApplicationAboveLock(PCWSTR application, PCWSTR arguments)
{
    ComPtr<ILockAppBrokerFactory> factory;
    HRESULT hr = RoGetActivationFactory(HStringReference(L"lockframework.LockAppBroker").Get(),
                                        IID_PPV_ARGS(&factory));
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<ILockAppBrokerSource> source;
    ComPtr<IUnknown> object;
    ComPtr<ILockAppBroker> broker;
    ComPtr<IServiceProvider> provider;
    ComPtr<IAboveLockLauncher> launcher;
    DWORD value = 0;
    if (FAILED(hr = factory.As(&source)) ||
        FAILED(hr = source->GetBroker(&object)) ||
        FAILED(hr = object.As(&broker)) ||
        FAILED(hr = broker.As(&provider)) ||
        FAILED(hr = provider->QueryService(__uuidof(IAboveLockLauncher), IID_PPV_ARGS(&launcher))) ||
        FAILED(hr = launcher->Launch(application, arguments, &value)))
    {
        return hr;
    }
    return S_OK;
}

HRESULT DismissLockScreen()
{
    ComPtr<IServiceProvider> provider;
    ComPtr<ILockScreen> lockScreen;
    DWORD state = 0;
    HRESULT hr;
    if (FAILED(hr = CoCreateInstance(LockScreenProviderClass, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS(&provider))) ||
        FAILED(hr = provider->QueryService(LockScreenService, IID_PPV_ARGS(&lockScreen))) ||
        FAILED(hr = lockScreen->GetState(&state)))
    {
        return hr;
    }
    if ((state & LockScreenShown) != 0 && FAILED(hr = lockScreen->Dismiss(nullptr)))
    {
        return hr;
    }
    return S_OK;
}

HRESULT Vibrate()
{
    ComPtr<IRingtonePlayer> player;
    HRESULT hr;
    if (FAILED(hr = CreateRingtonePlayer(&player)) || FAILED(hr = player->PlayCallResponse()))
    {
        return hr;
    }
    return S_OK;
}
