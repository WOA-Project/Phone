/*++

Module Name:

    Module.cpp

Abstract:

    Adds "diagnose" to "netsh mbn".

    The commands of "mbn" are in a table of Windows, nobody else can add one. But below "mbn" there can be other contexts,
    and a context may handle its own arguments. So this one is a context without commands that is called "diagnose".

Environment:

    User mode, ARM64. In netsh.exe

--*/

#include "DiagnoseCommand.h"
#include <netsh.h>
#pragma comment(lib, "netsh.lib")

HINSTANCE g_module;

namespace
{
//
// Older versions of netsh.h have these two. The pReserved of a context points to it.
//
typedef DWORD(WINAPI NS_CONTEXT_ENTRY_FN)(PCWSTR machine, PWSTR *arguments, DWORD count, DWORD flags, PVOID data,
                                          PWSTR newContext);
struct NS_PRIV_CONTEXT_ATTRIBUTES
{
    NS_CONTEXT_ENTRY_FN *pfnEntryFn;
    void *pfnSubEntryFn;
};

// {B572D5F3-E15B-4501-84F2-6626F762AFB1}, the "mbn" of wwancfg.dll. The same in 22631, 26002, 29617 and 29712
const GUID MbnHelper = {0xb572d5f3, 0xe15b, 0x4501, {0x84, 0xf2, 0x66, 0x26, 0xf7, 0x62, 0xaf, 0xb1}};
// {5D0E7C3A-94B8-4C61-8F27-1BA36E92D045}
const GUID DiagnoseHelper = {0x5d0e7c3a, 0x94b8, 0x4c61, {0x8f, 0x27, 0x1b, 0xa3, 0x6e, 0x92, 0xd0, 0x45}};

//
// The first argument is "diagnose" itself. What netsh does around a command is not done for a context: the help, and the
// empty line at the end.
//
DWORD WINAPI Entry(PCWSTR, PWSTR *arguments, DWORD count, DWORD, PVOID, PWSTR)
{
    if ((count == 2) && (MatchToken(arguments[1], L"help") || MatchToken(arguments[1], L"?")))
    {
        ShowDiagnoseUsage();
        PrintMessage(L"\n");
        return ERROR_SHOW_USAGE;
    }
    const DWORD error = DiagnoseCommand(arguments + 1, (count > 0) ? count - 1 : 0);
    PrintMessage(L"\n");
    return error;
}

NS_PRIV_CONTEXT_ATTRIBUTES g_private = {Entry, nullptr};
WCHAR g_name[] = L"diagnose";

DWORD WINAPI Start(const GUID *, DWORD)
{
    NS_CONTEXT_ATTRIBUTES context = {};
    context.dwVersion = 1;
    context.pwszContext = g_name;
    context.guidHelper = DiagnoseHelper;
    context.dwFlags = CMD_FLAG_LOCAL | CMD_FLAG_ONLINE; // as "mbn"
    context.ulPriority = DEFAULT_CONTEXT_PRIORITY;
    context.pReserved = &g_private;
    return RegisterContext(&context);
}
}

extern "C" DWORD WINAPI InitHelperDll(DWORD, PVOID)
{
    NS_HELPER_ATTRIBUTES helper = {};
    helper.dwVersion = 1;
    helper.guidHelper = DiagnoseHelper;
    helper.pfnStart = Start;
    return RegisterHelper(&MbnHelper, &helper);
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
