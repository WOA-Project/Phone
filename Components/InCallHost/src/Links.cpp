/*++

Module Name:

    Links.cpp

Abstract:

    The call window opens these. What is not in desktop Windows gets the closest thing that is:
      Microsoft.CommsPhone          "Add call": the dialer. If it is not installed, the one of
                                    ..\CommsPhone, else the app for tel: links
      ms-settings:phone             a part of the Settings app that desktop Windows lacks: the app
                                    of ..\CallsSettingsHost, if it is there
      ms-people:, ms-cortana:, ...  the app for it. If there is none, nothing, instead of the
                                    question which app to get

Environment:

    User mode, ARM64

--*/

#include "Links.h"
#include "Package.h"
#include <appmodel.h>
#include <roapi.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <winstring.h>
#include <string>
#include <winrt/Windows.Foundation.h>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace
{
const wchar_t settingsApp[] = L"DuoWOA.PhoneSettings_j16mnr4w8t03y!App";
const wchar_t dialer[] =
    L"DuoWOA.CommsPhone_j16mnr4w8t03y!App"; // takes the arguments of the original
void (*g_report)(const wchar_t *);

bool
IsInstalled(const wchar_t *app)
{
    const std::wstring family(app, wcscspn(app, L"!"));
    UINT32 count = 0, size = 0;
    GetPackagesByPackageFamily(family.c_str(), &count, nullptr, &size, nullptr);
    return count != 0;
}

bool
HasApp(const std::wstring &scheme)
{
    WCHAR id[300];
    DWORD size = ARRAYSIZE(id);
    return SUCCEEDED(AssocQueryStringW(ASSOCF_IS_PROTOCOL | ASSOCF_NOTRUNCATE, ASSOCSTR_PROGID,
                                       scheme.c_str(), nullptr, id, &size));
}

//
// Starting an app can take a while, and the caller holds the lock of the call window.
//
struct Start
{
    std::wstring App, Text;
};

DWORD WINAPI
Open(void *parameter)
{
    const Start *start = static_cast<Start *>(parameter);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (start->App.empty())
    {
        ShellExecuteW(nullptr, nullptr, start->Text.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    else
    {
        OpenApp(start->App, start->Text.c_str());
    }
    CoUninitialize();
    delete start;
    return 0;
}

void
OpenLater(const std::wstring &app,
          const std::wstring &text)
{
    if (g_report)
    {
        g_report((L"open " + (app.empty() ? L"" : app + L" ") + text).c_str());
        return;
    }
    Start *start = new Start{app, text};
    if (HANDLE thread = CreateThread(nullptr, 0, Open, start, 0, nullptr))
    {
        CloseHandle(thread);
    }
    else
    {
        delete start;
    }
}

struct Factory : ::IInspectable
{
    HRESULT __stdcall
    QueryInterface(REFIID,
                   void **object) override
    {
        *object = this;
        return S_OK;
    }

    ULONG __stdcall
    AddRef() override
    {
        return 2;
    }

    ULONG __stdcall
    Release() override
    {
        return 1;
    }

    HRESULT __stdcall
    GetIids(ULONG *count,
            IID **ids) override
    {
        *count = 0;
        *ids = nullptr;
        return S_OK;
    }

    HRESULT __stdcall
    GetRuntimeClassName(HSTRING *name) override
    {
        *name = nullptr;
        return S_OK;
    }

    HRESULT __stdcall
    GetTrustLevel(TrustLevel *level) override
    {
        *level = BaseTrust;
        return S_OK;
    }
};

const GUID IID_ApplicationActivation = {
    0x193d1b8e, 0xe23f, 0x4e26, {0xb4, 0x0f, 0x3b, 0x91, 0xa9, 0x9b, 0x38, 0x3f}};

struct ApplicationActivation : Factory
{
    virtual HRESULT __stdcall
    Activate(HSTRING app,
             HSTRING arguments,
             void *,
             void *,
             void *)
    {
        const wchar_t *id = WindowsGetStringRawBuffer(app, nullptr);
        const std::wstring text(WindowsGetStringRawBuffer(arguments, nullptr));
        if (IsInstalled(id))
        {
            OpenLater(id, text);
        }
        else if (IsInstalled(dialer))
        {
            OpenLater(dialer, text);
        }
        else
        {
            OpenLater(L"", L"tel:");
        }
        return S_OK;
    }
} g_applications;

const GUID IID_LauncherStatics = {
    0x277151c3, 0x9e3e, 0x42f6, {0x91, 0xa4, 0x5d, 0xfd, 0xeb, 0x23, 0x24, 0x51}};

struct LauncherStatics : Factory
{
    virtual HRESULT __stdcall
    LaunchFile(void *,
               void **)
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    LaunchFileWithOptions(void *,
                          void *,
                          void **)
    {
        return E_NOTIMPL;
    }

    //
    // The caller looks at neither the result nor the operation.
    //
    virtual HRESULT __stdcall
    LaunchUri(void *uri,
              void **operation)
    {
        *operation = nullptr;
        try
        {
            winrt::Windows::Foundation::Uri address{nullptr};
            winrt::copy_from_abi(address, uri);
            const std::wstring text(address.AbsoluteUri());
            if (text.rfind(L"ms-settings:phone", 0) == 0 && IsInstalled(settingsApp))
            {
                OpenLater(settingsApp, text);
            }
            else if (HasApp(std::wstring(address.SchemeName())))
            {
                OpenLater(L"", text);
            }
            else if (g_report)
            {
                g_report((L"no app for " + text).c_str());
            }
            return S_OK;
        }
        catch (...)
        {
            return winrt::to_hresult();
        }
    }

    virtual HRESULT __stdcall
    LaunchUriWithOptions(void *,
                         void *,
                         void **)
    {
        return E_NOTIMPL;
    }
} g_launcher;
} // namespace

bool
GetLinkFactory(HSTRING name,
               REFIID id,
               void **factory)
{
    const wchar_t *text = WindowsGetStringRawBuffer(name, nullptr);
    if (id == IID_ApplicationActivation &&
        !wcscmp(text, L"Windows.ApplicationModel.Activation.Private.ApplicationActivation"))
    {
        *factory = &g_applications;
    }
    else if (id == IID_LauncherStatics && !wcscmp(text, L"Windows.System.Launcher"))
    {
        *factory = &g_launcher;
    }
    else
    {
        return false;
    }
    return true;
}

bool
OpenLink(const std::wstring &address)
{
    if (!g_report && !HasApp(address.substr(0, address.find(L':'))))
    {
        return false;
    }
    OpenLater(L"", address);
    return true;
}

void
SetTestLinks(void (*report)(const wchar_t *text))
{
    g_report = report;
}
