/*++

Module Name:

    PhoneUtil.cpp

Abstract:

    The PhoneUtil.dll next to VisualVoicemailWizard.exe. The wizard only takes
    StringToPhoneLineId from it, which goes on to the DLL of Windows. Its other purpose: the
    wizard gives "%s" a whole string object instead of the text. ARM32 finds the text there,
    because the object starts with the pointer to it. ARM64 passes the address of an object of
    that size, so the title of the page showed that address as characters. The program stays as
    it is; only its call of _vsnwprintf_s comes by here.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <stdarg.h>

namespace
{
typedef int(__cdecl *Format)(wchar_t *,
                             size_t,
                             size_t,
                             const wchar_t *,
                             va_list);
typedef HRESULT(WINAPI *ToLineId)(PCWSTR,
                                  GUID *);

struct String
{
    const wchar_t *Begin;
    const wchar_t *End;
}; // utl::basic_string, followed by its short text or its limit

Format g_format;

/*++

Routine Description:

    The only format with an argument in this program is that of a title or a sentence with the
    name of the service.

--*/

int __cdecl
FormatString(wchar_t *text,
             size_t size,
             size_t count,
             const wchar_t *format,
             va_list arguments)
{
    if (!wcsstr(format, L"%s"))
    {
        return g_format(text, size, count, format, arguments);
    }
    va_list next = arguments;
    const wchar_t *begin = va_arg(next, const String *)->Begin;
    return g_format(text, size, count, format, reinterpret_cast<va_list>(&begin));
}

/*++

Routine Description:

    Points the import of the program to the function above.

--*/

void
Redirect()
{
    const auto image = reinterpret_cast<BYTE *>(GetModuleHandleW(nullptr));
    const auto headers = reinterpret_cast<IMAGE_NT_HEADERS *>(
        image + reinterpret_cast<IMAGE_DOS_HEADER *>(image)->e_lfanew);
    const auto &directory = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress)
    {
        return;
    }
    for (auto module =
             reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(image + directory.VirtualAddress);
         module->Name; module++)
    {
        if (_stricmp(reinterpret_cast<char *>(image + module->Name), "msvcrt.dll") ||
            !module->OriginalFirstThunk)
        {
            continue;
        }
        const auto names = reinterpret_cast<IMAGE_THUNK_DATA *>(image + module->OriginalFirstThunk);
        const auto addresses = reinterpret_cast<IMAGE_THUNK_DATA *>(image + module->FirstThunk);
        for (int i = 0; names[i].u1.AddressOfData; i++)
        {
            if (IMAGE_SNAP_BY_ORDINAL(names[i].u1.Ordinal))
            {
                continue;
            }
            if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(image + names[i].u1.AddressOfData)
                           ->Name,
                       "_vsnwprintf_s"))
            {
                continue;
            }
            DWORD protection;
            if (!VirtualProtect(&addresses[i], sizeof addresses[i], PAGE_READWRITE, &protection))
            {
                return;
            }
            g_format = reinterpret_cast<Format>(addresses[i].u1.Function);
            addresses[i].u1.Function = reinterpret_cast<ULONGLONG>(&FormatString);
            VirtualProtect(&addresses[i], sizeof addresses[i], protection, &protection);
            return;
        }
    }
}
} // namespace

extern "C" HRESULT WINAPI
StringToPhoneLineId(PCWSTR text,
                    GUID *line)
{
    static const auto original = []
    {
        wchar_t path[MAX_PATH];
        const UINT length = GetSystemDirectoryW(path, MAX_PATH);
        if (!length || length + 15 > MAX_PATH || wcscat_s(path, L"\\PhoneUtil.dll"))
        {
            return static_cast<ToLineId>(nullptr);
        }
        const HMODULE module = LoadLibraryExW(path, nullptr, 0);
        return module ? reinterpret_cast<ToLineId>(GetProcAddress(module, "StringToPhoneLineId"))
                      : nullptr;
    }();
    return original ? original(text, line) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

BOOL WINAPI
DllMain(HINSTANCE module,
        DWORD reason,
        void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
        Redirect();
    }
    return TRUE;
}
