/*++

Module Name:

    Platform.cpp

Abstract:

    What the presenters need from Windows and the shell that is different on desktop. Nothing in this
    file is recovered code. On a phone build every function does what the original did. On desktop:

    Dispatcher      A desktop process has no main view, but XAML makes a core window for its thread.
    Registry        Only administrators can write below HKLM\Software\Microsoft\Phone, so what cannot
                    be written there is kept in the same place of the user.
    Shell ready     Nobody publishes it. The shell is always ready.
    Device lock     Nobody publishes it. The lock of the session takes its place.
    Screen          Windows publishes it. Where the state is missing, the power manager is asked.
    Ringtone        The audio player has a new interface since build 26100.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <objbase.h>
#include <powrprof.h>
#include <roapi.h>
#include <windows.applicationmodel.core.h>
#include <windows.ui.core.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <wtsapi32.h>
#include <mutex>
#include <new>
#include "Platform.h"

#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "wtsapi32.lib")

using namespace ABI::Windows::ApplicationModel::Core;
using namespace ABI::Windows::UI::Core;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;

namespace
{
const ULONGLONG StateDeviceLock = 0x0D83063EA3BDD075;
const ULONGLONG StateShellReady = 0x0D8E1D2EA3BC2835;
const ULONGLONG StateScreen = 0x41C6013DA3BCA075;

const NTSTATUS StatusNoMemory = static_cast<NTSTATUS>(0xC0000017);
const NTSTATUS StatusUnsuccessful = static_cast<NTSTATUS>(0xC0000001);
const NTSTATUS StatusProcedureNotFound = static_cast<NTSTATUS>(0xC000007A);

//
// Of the device lock state. The phone has a second kind of lock, bit 3, over which an app can be shown.
// There is none on desktop.
//
const DWORD LockFlagLocked = 0x1;

const ULONG DeviceFamilyDesktop = 3;

template <typename Function>
Function GetNtFunction(PCSTR name)
{
    return reinterpret_cast<Function>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name));
}

bool IsDesktop()
{
    typedef void(NTAPI *GetFamily)(ULONGLONG *version, ULONG *family, ULONG *form);
    static const bool isDesktop = [] {
        ULONG family = DeviceFamilyDesktop;
        if (auto getFamily = GetNtFunction<GetFamily>("RtlGetDeviceFamilyInfoEnum"))
        {
            getFamily(nullptr, &family, nullptr);
        }
        return family == DeviceFamilyDesktop;
    }();
    return isDesktop;
}

//
// Dispatcher
//
HRESULT GetDispatcherOfMainView(ICoreDispatcher **dispatcher)
{
    ComPtr<ICoreImmersiveApplication> application;
    HRESULT hr = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_ApplicationModel_Core_CoreApplication).Get(), IID_PPV_ARGS(&application));
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<ICoreApplicationView> view;
    ComPtr<ICoreWindow> window;
    if (FAILED(hr = application->get_MainView(&view)) || FAILED(hr = view->get_CoreWindow(&window)))
    {
        return hr;
    }
    return window->get_Dispatcher(dispatcher);
}

HRESULT GetDispatcherOfThisThread(ICoreDispatcher **dispatcher)
{
    ComPtr<ICoreWindowStatic> windows;
    HRESULT hr = RoGetActivationFactory(HStringReference(RuntimeClass_Windows_UI_Core_CoreWindow).Get(),
                                        IID_PPV_ARGS(&windows));
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<ICoreWindow> window;
    hr = windows->GetForCurrentThread(&window);
    if (FAILED(hr))
    {
        return hr;
    }
    return window == nullptr ? E_ILLEGAL_METHOD_CALL : window->get_Dispatcher(dispatcher);
}

std::mutex g_dispatcherLock;

//
// Never released: the process may end after COM is gone
//
ICoreDispatcher *g_dispatcher;

//
// Registry
//
bool IsPhoneKey(HKEY root, PCWSTR path)
{
    static const WCHAR phone[] = L"Software\\Microsoft\\Phone";
    const size_t length = ARRAYSIZE(phone) - 1;
    return IsDesktop() && root == HKEY_LOCAL_MACHINE && path != nullptr && _wcsnicmp(path, phone, length) == 0 &&
           (path[length] == L'\0' || path[length] == L'\\');
}

REGSAM ReadOnly(REGSAM access)
{
    return KEY_READ | (access & KEY_WOW64_RES);
}

//
// States
//
typedef NTSTATUS(NTAPI *QueryState)(ULONG *, ULONGLONG, ShellStateCallback, void *, const GUID *);
typedef NTSTATUS(NTAPI *SubscribeState)(void **, ULONGLONG, ULONG, ShellStateCallback, void *, const GUID *, ULONG,
                                        ULONG);
typedef NTSTATUS(NTAPI *UnsubscribeState)(void *);

//
// What SubscribeShellState returns
//
class Subscription
{
public:
    virtual ~Subscription() = default;
};

class SystemSubscription : public Subscription
{
public:
    ~SystemSubscription() override
    {
        auto unsubscribe = GetNtFunction<UnsubscribeState>("RtlUnsubscribeWnfNotificationWaitForCompletion");
        if (m_subscription != nullptr && unsubscribe != nullptr)
        {
            unsubscribe(m_subscription);
        }
    }

    NTSTATUS Start(ULONGLONG state, ULONG stamp, ShellStateCallback callback, void *context, const GUID *type,
                   ULONG options, ULONG unknown)
    {
        auto subscribe = GetNtFunction<SubscribeState>("RtlSubscribeWnfStateChangeNotification");
        return subscribe == nullptr
                   ? StatusProcedureNotFound
                   : subscribe(&m_subscription, state, stamp, callback, context, type, options, unknown);
    }

private:
    void *m_subscription = nullptr;
};

//
// Keeps the last value, so that only changes are told
//
class DesktopSubscription : public Subscription
{
public:
    DesktopSubscription(ULONGLONG state, ShellStateCallback callback, void *context)
        : m_state(state), m_callback(callback), m_context(context)
    {
    }

protected:
    void Tell(DWORD value)
    {
        if (m_stamp == 0 || m_value != value)
        {
            m_value = value;
            m_callback(m_state, ++m_stamp, nullptr, m_context, &value, sizeof(value));
        }
    }

private:
    const ULONGLONG m_state;
    const ShellStateCallback m_callback;
    void *const m_context;
    ULONG m_stamp = 0;
    DWORD m_value = 0;
};

//
// A thread with a window, as Windows tells the lock of a session only to windows
//
class SessionLockSubscription : public DesktopSubscription
{
public:
    using DesktopSubscription::DesktopSubscription;

    ~SessionLockSubscription() override
    {
        if (m_window != nullptr)
        {
            PostMessageW(m_window, WM_CLOSE, 0, 0);
        }
        if (m_thread != nullptr)
        {
            WaitForSingleObject(m_thread, INFINITE);
            CloseHandle(m_thread);
        }
        if (m_started != nullptr)
        {
            CloseHandle(m_started);
        }
    }

    NTSTATUS Start()
    {
        m_started = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (m_started == nullptr)
        {
            return StatusNoMemory;
        }
        m_thread = CreateThread(nullptr, 0, Run, this, 0, nullptr);
        if (m_thread == nullptr)
        {
            return StatusNoMemory;
        }
        WaitForSingleObject(m_started, INFINITE);
        return m_window == nullptr ? StatusUnsuccessful : 0;
    }

private:
    static DWORD WINAPI Run(void *context)
    {
        auto self = static_cast<SessionLockSubscription*>(context);
        HWND window = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        if (window != nullptr)
        {
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(OnMessage));
            if (!WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION))
            {
                DestroyWindow(window);
                window = nullptr;
            }
        }
        self->m_window = window;
        SetEvent(self->m_started);
        if (window == nullptr)
        {
            return 0;
        }

        //
        // Registered first, so that no change is missed
        //
        self->Tell(IsSessionLocked() ? LockFlagLocked : 0);
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
        {
            DispatchMessageW(&message);
        }
        return 0;
    }

    static LRESULT CALLBACK OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto self = reinterpret_cast<SessionLockSubscription*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        switch (message)
        {
        case WM_WTSSESSION_CHANGE:
            if (wParam == WTS_SESSION_LOCK || wParam == WTS_SESSION_UNLOCK)
            {
                self->Tell(wParam == WTS_SESSION_LOCK ? LockFlagLocked : 0);
            }
            return 0;

        case WM_CLOSE:
            WTSUnRegisterSessionNotification(window);
            DestroyWindow(window);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    static bool IsSessionLocked()
    {
        WTSINFOEXW *info = nullptr;
        DWORD size = 0;
        bool isLocked = false;
        if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfoEx,
                                        reinterpret_cast<PWSTR*>(&info), &size))
        {
            isLocked = size >= sizeof(*info) && info->Level == 1 &&
                       info->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK;
            WTSFreeMemory(info);
        }
        return isLocked;
    }

    HANDLE m_thread = nullptr;
    HANDLE m_started = nullptr;
    HWND m_window = nullptr;
};

class ScreenSubscription : public DesktopSubscription
{
public:
    using DesktopSubscription::DesktopSubscription;

    ~ScreenSubscription() override
    {
        if (m_registration != nullptr)
        {
            PowerSettingUnregisterNotification(m_registration);
        }
    }

    NTSTATUS Start()
    {
        //
        // Calls back at once with the present state
        //
        DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS parameters = { OnPowerSetting, this };
        return PowerSettingRegisterNotification(&GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_CALLBACK, &parameters,
                                                &m_registration) == ERROR_SUCCESS
                   ? 0
                   : StatusUnsuccessful;
    }

private:
    static ULONG CALLBACK OnPowerSetting(void *context, ULONG type, void *setting)
    {
        auto change = static_cast<const POWERBROADCAST_SETTING*>(setting);
        if (type == PBT_POWERSETTINGCHANGE && change != nullptr && change->DataLength >= sizeof(DWORD))
        {
            //
            // 0: off, 1: on, 2: dimmed
            //
            const DWORD display = *reinterpret_cast<const DWORD*>(change->Data);
            static_cast<ScreenSubscription*>(context)->Tell(display == 0 ? 0 : 1);
        }
        return ERROR_SUCCESS;
    }

    HPOWERNOTIFY m_registration = nullptr;
};

template <typename Type, typename... Arguments>
NTSTATUS StartDesktopSubscription(void **result, Arguments... arguments)
{
    Type *subscription = new (std::nothrow) Type(arguments...);
    if (subscription == nullptr)
    {
        return StatusNoMemory;
    }
    NTSTATUS status = subscription->Start();
    if (status < 0)
    {
        delete subscription;
        return status;
    }
    *result = static_cast<Subscription*>(subscription);
    return status;
}

//
// Ringtone
// AudioPlayerFacade of audioses.dll has a new interface since 26100: the same functions, with one
// more at slot 9. This object has the functions of the old one.
//
const CLSID CLSID_AudioPlayerFacade = {
    0xdad220c1, 0xb1a2, 0x43a8, {0x8b, 0x11, 0x51, 0xc3, 0xef, 0xf0, 0x50, 0x53}};
const IID IID_OldFacade = {
    0x21d4fba9, 0x6c76, 0x4aca, {0xb6, 0x94, 0x48, 0xc7, 0xc6, 0x7f, 0x61, 0xdb}};
const IID IID_NewFacade = {
    0x4d19ad40, 0x4049, 0x4c52, {0xaa, 0x2a, 0x84, 0xe4, 0xe5, 0x2e, 0x9e, 0xc2}};

struct Facade
{
    void *const *Functions;
    LONG References;
    IUnknown *Real;
};

HRESULT STDMETHODCALLTYPE QueryFacade(Facade *facade, REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }
    *object = nullptr;
    if (iid != __uuidof(IUnknown) && iid != IID_OldFacade)
    {
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&facade->References);
    *object = facade;
    return S_OK;
}

ULONG STDMETHODCALLTYPE AddRefFacade(Facade *facade)
{
    return InterlockedIncrement(&facade->References);
}

ULONG STDMETHODCALLTYPE ReleaseFacade(Facade *facade)
{
    const LONG left = InterlockedDecrement(&facade->References);
    if (left == 0)
    {
        facade->Real->Release();
        delete facade;
    }
    return left;
}

template <int Slot>
HRESULT STDMETHODCALLTYPE CallFacade(Facade *facade, void *a, void *b, void *c, void *d, void *e, void *f)
{
    typedef HRESULT(STDMETHODCALLTYPE *Function)(void *, void *, void *, void *, void *, void *, void *);
    return reinterpret_cast<Function>((*reinterpret_cast<void***>(facade->Real))[Slot])(facade->Real, a, b, c, d, e,
                                                                                        f);
}

void *const FacadeFunctions[] = {
    &QueryFacade,   &AddRefFacade,  &ReleaseFacade, &CallFacade<3>, &CallFacade<4>,  &CallFacade<5>,
    &CallFacade<6>, &CallFacade<7>, &CallFacade<8>, &CallFacade<10>, &CallFacade<11>,
};
}

bool IsDesktopHost()
{
    return IsDesktop();
}

HRESULT GetShellDispatcher(ICoreDispatcher **dispatcher)
{
    *dispatcher = nullptr;
    if (!IsDesktop())
    {
        return GetDispatcherOfMainView(dispatcher);
    }

    //
    // The host makes the store on the thread of its call window, so the first thread with a window is
    // the right one. Later calls come from other threads too.
    //
    ICoreDispatcher *selected;
    {
        std::lock_guard<std::mutex> lock(g_dispatcherLock);
        selected = g_dispatcher;
    }
    if (selected == nullptr)
    {
        // Activation can reenter this thread. Publish only a valid dispatcher
        // and leave a dispatcher already published by a nested call intact.
        ComPtr<ICoreDispatcher> candidate;
        HRESULT hr = GetDispatcherOfThisThread(&candidate);
        if (FAILED(hr))
        {
            return hr;
        }
        if (candidate == nullptr)
        {
            return E_UNEXPECTED;
        }
        std::lock_guard<std::mutex> lock(g_dispatcherLock);
        if (g_dispatcher == nullptr)
        {
            g_dispatcher = candidate.Detach();
        }
        selected = g_dispatcher;
    }
    selected->AddRef();
    *dispatcher = selected;
    return S_OK;
}

LSTATUS OpenPhoneKey(HKEY root, PCWSTR path, REGSAM access, HKEY *key)
{
    LSTATUS status = RegOpenKeyExW(root, path, 0, access, key);
    if (!IsPhoneKey(root, path))
    {
        return status;
    }
    if (status == ERROR_ACCESS_DENIED)
    {
        status = RegOpenKeyExW(root, path, 0, ReadOnly(access), key);
    }

    //
    // New builds do not even let users read there, so a refused key counts as not there
    //
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_ACCESS_DENIED)
    {
        status = RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, access, key);
    }
    return status;
}

LSTATUS CreatePhoneKey(HKEY root, PCWSTR path, DWORD options, REGSAM access, HKEY *key, DWORD *disposition)
{
    LSTATUS status = RegCreateKeyExW(root, path, 0, nullptr, options, access, nullptr, key, disposition);
    if (status != ERROR_ACCESS_DENIED || !IsPhoneKey(root, path))
    {
        return status;
    }
    status = RegOpenKeyExW(root, path, 0, ReadOnly(access), key);
    if (status == ERROR_SUCCESS)
    {
        if (disposition != nullptr)
        {
            *disposition = REG_OPENED_EXISTING_KEY;
        }
        return status;
    }
    return RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, nullptr, options, access, nullptr, key, disposition);
}

LSTATUS GetPhoneValue(HKEY root, PCWSTR path, PCWSTR name, DWORD flags, DWORD *type, void *data, DWORD *size)
{
    const DWORD room = size != nullptr ? *size : 0;
    LSTATUS status = RegGetValueW(root, path, name, flags, type, data, size);
    if ((status != ERROR_FILE_NOT_FOUND && status != ERROR_ACCESS_DENIED) || !IsPhoneKey(root, path))
    {
        return status;
    }
    if (size != nullptr)
    {
        *size = room;
    }
    return RegGetValueW(HKEY_CURRENT_USER, path, name, flags, type, data, size);
}

NTSTATUS QueryShellState(ULONG *stamp, ULONGLONG state, ShellStateCallback callback, void *context, const GUID *type)
{
    if (state == StateShellReady && IsDesktop())
    {
        const DWORD isReady = TRUE;
        if (stamp != nullptr)
        {
            *stamp = 1;
        }
        return callback(state, 1, nullptr, context, &isReady, sizeof(isReady));
    }
    auto query = GetNtFunction<QueryState>("RtlQueryWnfStateData");
    return query == nullptr ? StatusProcedureNotFound : query(stamp, state, callback, context, type);
}

NTSTATUS SubscribeShellState(void **subscription, ULONGLONG state, ULONG stamp, ShellStateCallback callback,
                             void *context, const GUID *type, ULONG options, ULONG unknown)
{
    *subscription = nullptr;
    if (IsDesktop() && state == StateDeviceLock)
    {
        return StartDesktopSubscription<SessionLockSubscription>(subscription, state, callback, context);
    }

    SystemSubscription *made = new (std::nothrow) SystemSubscription;
    if (made == nullptr)
    {
        return StatusNoMemory;
    }
    NTSTATUS status = made->Start(state, stamp, callback, context, type, options, unknown);
    if (status >= 0 || (IsDesktop() && state == StateShellReady))
    {
        //
        // Ready is what QueryShellState says, there is nothing to wait for
        //
        *subscription = static_cast<Subscription*>(made);
        return 0;
    }
    delete made;
    return IsDesktop() && state == StateScreen
               ? StartDesktopSubscription<ScreenSubscription>(subscription, state, callback, context)
               : status;
}

NTSTATUS UnsubscribeShellState(void *subscription)
{
    delete static_cast<Subscription*>(subscription);
    return 0;
}

HRESULT CreateAudioClass(REFCLSID classId, REFIID iid, void **object)
{
    typedef HRESULT(STDAPICALLTYPE *GetClassObject)(REFCLSID, REFIID, void **);
    *object = nullptr;

    //
    // Stays loaded: its threads may still run when the player is released
    //
    HMODULE module = LoadLibraryExW(L"audioses.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    auto getClassObject = reinterpret_cast<GetClassObject>(GetProcAddress(module, "DllGetClassObject"));
    if (getClassObject == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    ComPtr<IClassFactory> factory;
    HRESULT hr = getClassObject(classId, IID_PPV_ARGS(&factory));
    if (FAILED(hr))
    {
        return hr;
    }
    hr = factory->CreateInstance(nullptr, iid, object);
    if (hr != E_NOINTERFACE || classId != CLSID_AudioPlayerFacade || iid != IID_OldFacade)
    {
        return hr;
    }

    ComPtr<IUnknown> real;
    hr = factory->CreateInstance(nullptr, IID_NewFacade, reinterpret_cast<void**>(real.GetAddressOf()));
    if (FAILED(hr))
    {
        return hr;
    }
    Facade *facade = new (std::nothrow) Facade{FacadeFunctions, 1, real.Get()};
    if (facade == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    real.Detach();
    *object = facade;
    return S_OK;
}
