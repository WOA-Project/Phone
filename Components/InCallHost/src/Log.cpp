/*++

Module Name:

    Log.cpp

Abstract:

    What goes wrong is reported to the event log. The test version also says on its output what
    it does.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "Host.h"

void
Log(const std::wstring &text)
{
    if (!g_test)
    {
        return;
    }
    const std::string line = to_string(text) + "\n";
    DWORD written;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line.data(), static_cast<DWORD>(line.size()),
              &written, nullptr);
}

void
Report(const WCHAR *text)
{
    HANDLE source = RegisterEventSourceW(nullptr, L"InCallHost");
    if (!source)
    {
        return;
    }
    ReportEventW(source, EVENTLOG_ERROR_TYPE, 0, 1, nullptr, 1, 0, &text, nullptr);
    DeregisterEventSource(source);
}

/*++

Routine Description:

    For the test: where it crashed, as module and offset.

--*/

LONG CALLBACK
LogCrash(EXCEPTION_POINTERS *exception)
{
    static bool done;
    const DWORD code = exception->ExceptionRecord->ExceptionCode;
    if (done || (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION))
    {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    done = true;
    std::wstring text =
        L"crash at " + std::to_wstring(exception->ExceptionRecord->ExceptionInformation[1]);
    void *frames[40];
    frames[0] = exception->ExceptionRecord->ExceptionAddress;
    const USHORT count = 1 + CaptureStackBackTrace(4, ARRAYSIZE(frames) - 1, frames + 1, nullptr);
    for (USHORT i = 0; i < count; i++)
    {
        HMODULE module = nullptr;
        WCHAR path[MAX_PATH] = L"?", offset[30];
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(frames[i]), &module);
        GetModuleFileNameW(module, path, ARRAYSIZE(path));
        const WCHAR *name = wcsrchr(path, L'\\');
        swprintf_s(offset, L"+%llx",
                   static_cast<ULONGLONG>(static_cast<BYTE *>(frames[i]) -
                                          reinterpret_cast<BYTE *>(module)));
        text += std::wstring(L"\n  ") + (name ? name + 1 : path) + offset;
    }
    Log(text);
    return EXCEPTION_CONTINUE_SEARCH;
}
