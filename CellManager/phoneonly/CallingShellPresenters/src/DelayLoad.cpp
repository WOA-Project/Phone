/*++

Module Name:

    DelayLoad.cpp

Abstract:

    What happens when a library that is loaded late is missing, as the ones for the orientation of the
    phone and for text messages are on desktop. The loader of Windows, which the original used, gives the
    caller a function that fails. The one of the compiler raises an exception, unless it is told this.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <delayimp.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace
{
HRESULT STDAPICALLTYPE Missing()
{
    return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

FARPROC WINAPI OnFailure(unsigned notification, DelayLoadInfo *)
{
    switch (notification)
    {
    case dliFailLoadLib:
        //
        // This module stands in for the library. It does not have the function, so the next case follows.
        //
        return reinterpret_cast<FARPROC>(&__ImageBase);

    case dliFailGetProc:
        return reinterpret_cast<FARPROC>(&Missing);
    }
    return nullptr;
}
}

extern "C" const PfnDliHook __pfnDliFailureHook2 = OnFailure;
