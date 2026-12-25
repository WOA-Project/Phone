/*++

Module Name:

    PhoneString.h

Abstract:

    The string class of the phone's services, as far as a shim has to fill one in.

    Short texts are kept inside of it. Longer ones are in memory of msvcrt.dll, which the service
    frees or grows itself, so nothing else can be used for it.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#pragma once

#include <windows.h>

typedef struct _PHONE_STRING
{
    WCHAR *Begin;
    WCHAR *End;

    union
    {
        WCHAR Inline[8];
        WCHAR *Last; // where the null of the longest text that fits goes
    } Storage;
} PHONE_STRING;

/*++

Routine Description:

    malloc and free of msvcrt.dll. There is no import library for it, and every caller of a shim
    that fills in strings has it loaded already.

--*/

static __forceinline void *
PhoneAllocate(SIZE_T Size)
{
    HMODULE Module = GetModuleHandleW(L"msvcrt.dll");
    void *(__cdecl * Allocate)(SIZE_T) =
        Module != NULL ? (void *(__cdecl *)(SIZE_T))GetProcAddress(Module, "malloc") : NULL;

    return Allocate != NULL ? Allocate(Size) : NULL;
}

static __forceinline void
PhoneFree(void *Memory)
{
    HMODULE Module = GetModuleHandleW(L"msvcrt.dll");
    void(__cdecl * Free)(void *) =
        Module != NULL ? (void(__cdecl *)(void *))GetProcAddress(Module, "free") : NULL;

    if (Free != NULL)
    {
        Free(Memory);
    }
}

/*++

Routine Description:

    Replaces the text of a string.

Arguments:

    Text, Length - the new text, without its null

--*/

static __forceinline HRESULT
SetPhoneString(PHONE_STRING *String,
               const WCHAR *Text,
               SIZE_T Length)
{
    WCHAR *Target = String->Begin;
    BOOL IsInline = Target == String->Storage.Inline;
    SIZE_T Room = (IsInline ? &String->Storage.Inline[ARRAYSIZE(String->Storage.Inline) - 1]
                            : String->Storage.Last) -
                  Target;
    SIZE_T Index;

    if (Length > Room)
    {
        Target = (WCHAR *)PhoneAllocate((Length + 1) * sizeof(WCHAR));
        if (Target == NULL)
        {
            return E_OUTOFMEMORY;
        }

        if (!IsInline)
        {
            PhoneFree(String->Begin);
        }

        String->Begin = Target;
        String->Storage.Last = Target + Length;
    }

    for (Index = 0; Index < Length; Index++)
    {
        ((volatile WCHAR *)Target)[Index] = Text[Index];
    }

    Target[Length] = L'\0';
    String->End = Target + Length;
    return S_OK;
}
