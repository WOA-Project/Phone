/*++

Module Name:

    Host.cpp

Abstract:

    Shows the call window of build 19041 on desktop Windows: CallingControls.dll has its pages,
    CallingShellPresenters.dll its behaviour, both unmodified. In the original the phone shell
    gives every page a place on the screen; here each has a window, which follows IsViewVisible
    of its view model.

Environment:

    User mode, ARM64

--*/

#include "Host.h"
#include "DataSync.h"
#include "Dialogs.h"
#include "Links.h"
#include "Prompt.h"
#include "SimLock.h"
#include "SimToolkit.h"
#include "Simulate.h"
#include "Texts.h"

namespace
{
void
Pump(HANDLE wait)
{
    while (MsgWaitForMultipleObjects(1, &wait, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}

template <class T>
T
Wait(Windows::Foundation::IAsyncOperation<T> const &operation)
{
    handle done(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    operation.Completed([&](auto &&, auto &&) { SetEvent(done.get()); });
    Pump(done.get());
    return operation.GetResults();
}

/*++

Routine Description:

    The texts of the languages of the user, or of their parents. English is always there for
    what they lack.

--*/

void
LoadTexts()
{
    std::vector<std::wstring> languages = {L"en-US"};
    ULONG count = 0, size = 0;
    if (GetThreadPreferredUILanguages(MUI_LANGUAGE_NAME | MUI_UI_FALLBACK, &count, nullptr,
                                      &size) &&
        size)
    {
        std::vector<WCHAR> names(size);
        if (GetThreadPreferredUILanguages(MUI_LANGUAGE_NAME | MUI_UI_FALLBACK, &count, names.data(),
                                          &size))
        {
            for (const WCHAR *name = names.data(); *name; name += wcslen(name) + 1)
            {
                if (_wcsicmp(name, L"en-US"))
                {
                    languages.push_back(name);
                }
            }
        }
    }
    auto files = single_threaded_vector<Windows::Storage::IStorageFile>();
    for (const std::wstring &language : languages)
    {
        const std::wstring path = g_folder + L"ShellComponents.Calling." + language + L".pri";
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            continue;
        }
        files.Append(Wait(Windows::Storage::StorageFile::GetFileFromPathAsync(path)));
        Log(L"texts " + language);
    }
    files.Append(Wait(
        Windows::Storage::StorageFile::GetFileFromPathAsync(g_folder + L"ShellComponents.pri")));
    if (files.Size())
    {
        Windows::ApplicationModel::Resources::Core::ResourceManager::Current().LoadPriFiles(files);
    }
}

HMODULE
LoadHere(const wchar_t *name)
{
    HMODULE module =
        LoadLibraryExW((g_folder + name).c_str(), nullptr,
                       LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module)
    {
        throw hresult_error(HRESULT_FROM_WIN32(GetLastError()), name);
    }
    return module;
}

void
Run()
{
    HMODULE controls = LoadHere(L"WindowsInternal.ComposableShell.Experiences.CallingControls.dll");
    PatchImports(controls);
    PatchImports(GetModuleHandleW(L"CallingShellPresenters.dll"));
    PatchTexts(GetModuleHandleW(L"CallingShellPresenters.dll"));
    PatchImports(GetModuleHandleW(L"PhoneUtil.dll"));
    g_getFactory =
        reinterpret_cast<GetFactoryFunction>(GetProcAddress(controls, "DllGetActivationFactory"));
    HMODULE shell = LoadHere(L"WindowsInternal.ComposableShell.Experiences.ViewHosting.dll");
    auto setCallback = reinterpret_cast<void(__stdcall *)(void(__stdcall *)(boolean))>(
        GetProcAddress(shell, "SetDisplayCallback"));
    if (setCallback)
    {
        setCallback(&OnDisplay);
    }

    g_app = make_self<App>();
    auto manager = Hosting::WindowsXamlManager::InitializeForCurrentThread();
    SetIslandWindow(
        static_cast<::IUnknown *>(get_abi(Windows::UI::Core::CoreWindow::GetForCurrentThread())));
    LoadActionDialogs();
    LoadTexts();

    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"InCallHost";
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&windowClass);

    com_ptr<CoordinatorStatics> statics;
    check_hresult(Factory(CALLING L"CallingShellCoordinator")
                      ->QueryInterface(IID_CoordinatorStatics, statics.put_void()));
    check_hresult(statics->GetForComposer(composer, put_abi(g_coordinator)));
    ChoosePages();
    AllowViews();
    for (Page &page : g_pages)
    {
        Open(page);
    }
    if (!StartStore())
    {
        Log(L"no store");
    }
    if (g_test && g_looks.find(L"dialog") != g_looks.npos)
    {
        ShowTestDialog();
    }
    else if (!g_test)
    {
        try
        {
            WatchPhoneDialogs();
        }
        catch (hresult_error const &e)
        {
            Report((std::wstring(L"messages: ") + e.message().c_str()).c_str()); // calls still work
        }
    }
    Log(L"ready");

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        BOOL handled = FALSE;
        for (Page &page : g_pages)
        {
            if (!handled)
            {
                page.Source.as<IDesktopWindowXamlSourceNative2>()->PreTranslateMessage(&message,
                                                                                       &handled);
            }
        }
        if (handled || TranslateForDialogs(&message))
        {
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    for (Page &page : g_pages)
    {
        if (page.Where == Top)
        {
            Reserve(page.Window, nullptr);
        }
    }
    statics->ReleaseForComposer(composer);
}

} // namespace

GetFactoryFunction g_getFactory;

bool g_test, g_reserve;

std::wstring g_folder, g_looks; // the second one for the test

/*++

Routine Description:

    /logon: started by Windows. Failures go to the event log instead of a message, and Windows
    starts it again after a crash. /test: writes what happens to the standard output, does not
    take the focus, and keeps the registry, the other windows and other apps out of it.
    /testbar: the same, but the bar reserves its strip. Both take the words of Simulate.h, and
    rtl.

--*/

int WINAPI
wWinMain(HINSTANCE,
         HINSTANCE,
         PWSTR arguments,
         int)
{
    const std::wstring mode(arguments, wcscspn(arguments, L" "));
    const bool bar = mode == L"/testbar", logon = mode == L"/logon";
    g_test = bar || mode == L"/test";
    g_reserve = bar || !g_test;
    HANDLE single =
        CreateMutexW(nullptr, FALSE, g_test ? L"Local\\InCallHostTest" : L"Local\\InCallHost");
    if (!single || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        return 0;
    }
    const std::wstring testKey =
        L"Software\\InCallHostTest" + std::to_wstring(GetCurrentProcessId());
    HKEY root = nullptr;
    if (g_test)
    {
        if (RegCreateKeyExW(HKEY_CURRENT_USER, testKey.c_str(), 0, nullptr, REG_OPTION_VOLATILE,
                            KEY_ALL_ACCESS, nullptr, &root, nullptr))
        {
            return 1;
        }
        for (const wchar_t *name :
             {L"Software\\Microsoft\\Phone\\Settings", L"Software\\Microsoft\\Phone\\ShellUI"})
        {
            HKEY key;
            if (!RegCreateKeyExW(root, name, 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS,
                                 nullptr, &key, nullptr))
            {
                RegCloseKey(key);
            }
        }
        SetTestRegistry(root);
        SetTestLinks([](const wchar_t *text) { Log(text); });
        SetTestTexts([](const wchar_t *text) { Log(text); });
        WatchSimToolkit([] { Log(L"open SIM Toolkit"); });
        g_looks = arguments + mode.size();
        Simulate(g_looks.c_str());
        AddVectoredExceptionHandler(1, LogCrash);
    }
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    g_folder.assign(path, wcsrchr(path, L'\\') + 1);

    //
    // Windows has a PhoneUtil.dll too, with less in it, and its PhoneOm.dll loads that one. The
    // name counts for the loader: whichever comes first is the one for everybody. This one has to.
    //
    LoadLibraryExW((g_folder + L"PhoneUtil.dll").c_str(), nullptr,
                   LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    DWORD desktop = 0, size = sizeof(desktop);
    if (g_test)
    {
        g_desktop = g_looks.find(L"desktop") != g_looks.npos;
    }
    else if (!RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Phone\\Settings",
                           L"DesktopCallWindows", RRF_RT_REG_DWORD, nullptr, &desktop, &size))
    {
        g_desktop = desktop != 0;
    }
    if (logon)
    {
        SetErrorMode(SEM_FAILCRITICALERRORS);
        RegisterApplicationRestart(L"/logon", RESTART_NO_PATCH | RESTART_NO_REBOOT);
        WatchSimLock();
        WatchSimToolkit();
        WatchPhoneErrors();
        WatchDataSync();
    }
    UINT code = 0;
    init_apartment(apartment_type::single_threaded);
    try
    {
        Run();
    }
    catch (hresult_error const &e)
    {
        code = static_cast<UINT>(e.code());
        WCHAR text[600];
        swprintf_s(text, L"%08x %.500s", code, e.message().c_str());
        Log(text);
        if (logon)
        {
            Report(text);
        }
        else if (!g_test)
        {
            ShowDialog(L"InCallHost", text);
        }
    }
    if (root)
    {
        RegCloseKey(root);
        RegDeleteTreeW(HKEY_CURRENT_USER, testKey.c_str());
        RegDeleteKeyW(HKEY_CURRENT_USER, testKey.c_str());
    }
    TerminateProcess(GetCurrentProcess(), code); // the original DLLs do not stop their threads
    return 0;
}
