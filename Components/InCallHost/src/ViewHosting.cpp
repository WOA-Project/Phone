/*++

Module Name:

    ViewHosting.cpp

Abstract:

    The classes of WindowsInternal.ComposableShell.Experiences.ViewHosting.dll that
    CallingControls.dll uses, under the same names. The original belongs to the phone shell and
    needs an export of dcomp.dll that newer Windows no longer has.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <inspectable.h>
#include <activation.h>
#include <winstring.h>
#include <roapi.h>
#include <initializer_list>

#define PREFIX L"WindowsInternal.ComposableShell.Experiences.ViewHosting."

namespace
{
const GUID IID_CommonBindableFunctions = {
    0x10c97aad, 0x8b10, 0x32ad, {0x95, 0x73, 0x76, 0x79, 0x72, 0x0f, 0xa0, 0xef}};
const GUID IID_Utils = {
    0x9ba02143, 0x436f, 0x32b4, {0xa6, 0x21, 0xaa, 0x01, 0x31, 0xaa, 0xf2, 0xff}};
const GUID IID_ServiceContainerStatics = {
    0xda6d6ab4, 0x2db2, 0x3d9b, {0x9d, 0x3a, 0xe6, 0xf4, 0xdb, 0x06, 0x56, 0xe7}};
const GUID IID_ServiceContainer = {
    0x436c57c0, 0x0c9c, 0x4652, {0x99, 0x02, 0x2d, 0x9c, 0x10, 0xaa, 0xde, 0xe0}};
const GUID IID_DisplayController = {
    0x1d6af3e1, 0x53ac, 0x318f, {0x98, 0x19, 0x24, 0x78, 0x02, 0x09, 0x15, 0x1a}};

struct GridLength
{
    double Value;
    int Type;
}; // type 1: pixels

typedef void(__stdcall *DisplayCallback)(boolean on);
DisplayCallback g_display;

//
// Every object is a table of functions that lives as long as the DLL.
//
struct Object
{
    void **Functions;
};

void *g_factory[7];
void *g_functions[64], *g_utils[64], *g_containerStatics[16], *g_container[16],
    *g_displayController[16];
Object factory = {g_factory}, functions = {g_functions}, utils = {g_utils},
       containerStatics = {g_containerStatics}, container = {g_container},
       displayController = {g_displayController};

HRESULT __stdcall
Query(Object *,
      REFIID id,
      void **object)
{
    const struct
    {
        const GUID &Id;
        Object &Value;
    } known[] = {
        {IID_CommonBindableFunctions, functions},
        {IID_Utils, utils},
        {IID_ServiceContainerStatics, containerStatics},
        {IID_ServiceContainer, container},
        {IID_DisplayController, displayController},
        {__uuidof(IUnknown), factory},
        {__uuidof(IInspectable), factory},
        {__uuidof(IActivationFactory), factory},
        {__uuidof(IAgileObject), factory},
    };

    for (auto &k : known)
    {
        if (k.Id == id)
        {
            *object = &k.Value;
            return S_OK;
        }
    }
    *object = nullptr;
    return E_NOINTERFACE;
}

ULONG __stdcall
Reference(Object *)
{
    return 1;
}

HRESULT __stdcall
GetIids(Object *,
        ULONG *count,
        IID **ids)
{
    *count = 0;
    *ids = nullptr;
    return S_OK;
}

HRESULT __stdcall
GetName(Object *,
        HSTRING *name)
{
    *name = nullptr;
    return S_OK;
}

HRESULT __stdcall
GetTrust(Object *,
         TrustLevel *level)
{
    *level = BaseTrust;
    return S_OK;
}

HRESULT __stdcall
NotImplemented(Object *)
{
    return E_NOTIMPL;
}

HRESULT __stdcall
Activate(Object *,
         IInspectable **instance)
{
    *instance = nullptr;
    return E_NOTIMPL;
}

/*++

Routine Description:

    CommonBindableFunctions, for bindings of the pages. Visibility: 0 visible, 1 collapsed.

--*/

HRESULT __stdcall
NotToVisibility(Object *,
                boolean value,
                int *visibility)
{
    *visibility = value ? 1 : 0;
    return S_OK;
}

HRESULT __stdcall
IsNotEmptyToVisibility(Object *,
                       HSTRING text,
                       int *visibility)
{
    *visibility = WindowsIsStringEmpty(text) ? 1 : 0;
    return S_OK;
}

HRESULT __stdcall
ToGridLength(Object *,
             double value,
             GridLength *length)
{
    *length = {value, 1};
    return S_OK;
}

/*++

Routine Description:

    Utils: the shell view that holds a control. There is none here, which the pages allow for.

--*/

HRESULT __stdcall
GetHostView(Object *,
            void *,
            void **view)
{
    *view = nullptr;
    return S_OK;
}

/*++

Routine Description:

    ProductShellServiceContainer: the services of the shell, by name. Only this one is asked
    for.

--*/

HRESULT __stdcall
GetCurrentContainer(Object *,
                    void **result)
{
    *result = &container;
    return S_OK;
}

HRESULT __stdcall
GetService(Object *,
           HSTRING name,
           void **service)
{
    *service = wcscmp(WindowsGetStringRawBuffer(name, nullptr), L"DisplayController")
                   ? nullptr
                   : &displayController;
    return S_OK;
}

HRESULT __stdcall
SetCallView(Object *,
            boolean on)
{
    if (g_display)
    {
        g_display(on);
    }
    return S_OK;
}

template <size_t N>
void
Fill(void *(&table)[N])
{
    for (void *&f : table)
    {
        f = &NotImplemented;
    }
    void *common[] = {&Query, &Reference, &Reference, &GetIids, &GetName, &GetTrust};
    for (int i = 0; i < 6; i++)
    {
        table[i] = common[i];
    }
}
} // namespace

/*++

Routine Description:

    The host learns here when the call view comes up and goes.

--*/

extern "C" void __stdcall
SetDisplayCallback(DisplayCallback callback)
{
    g_display = callback;
}

extern "C" HRESULT __stdcall
DllGetActivationFactory(HSTRING name,
                        IActivationFactory **result)
{
    const WCHAR *text = WindowsGetStringRawBuffer(name, nullptr);
    for (const WCHAR *known : {PREFIX L"CommonBindableFunctions", PREFIX L"Utils",
                               PREFIX L"ProductShellServiceContainer"})
    {
        if (!wcscmp(text, known))
        {
            *result = reinterpret_cast<IActivationFactory *>(&factory);
            return S_OK;
        }
    }
    *result = nullptr;
    return CLASS_E_CLASSNOTAVAILABLE;
}

extern "C" HRESULT __stdcall
DllCanUnloadNow()
{
    return S_FALSE;
}

BOOL WINAPI
DllMain(HINSTANCE,
        DWORD reason,
        void *)
{
    if (reason != DLL_PROCESS_ATTACH)
    {
        return TRUE;
    }
    Fill(g_factory);
    Fill(g_functions);
    Fill(g_utils);
    Fill(g_containerStatics);
    Fill(g_container);
    Fill(g_displayController);
    g_factory[6] = &Activate;
    g_functions[8] = &NotToVisibility;
    g_functions[16] = &IsNotEmptyToVisibility;
    g_functions[32] = &ToGridLength;
    g_utils[36] = &GetHostView;
    g_containerStatics[6] = &GetCurrentContainer;
    g_container[7] = &GetService;
    g_displayController[6] = &SetCallView;
    return TRUE;
}
