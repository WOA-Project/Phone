/*++

Module Name:

    wpcoreutil.c

Abstract:

    Directory and hexadecimal helpers, written after the originals.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include <windows.h>
#include <pathcch.h>

#define REMOVE_READ_ONLY 1 /* also delete read-only files */
#define REMOVE_KEEP_ROOT 2 /* empty the directory, but keep it */
#define REMOVE_IGNORE 4    /* report success even if something is left */

static const WCHAR HexDigits[] = L"0123456789ABCDEF";

static HRESULT
LastErrorResult(void)
{
    return HRESULT_FROM_WIN32(GetLastError());
}

/*++

Routine Description:

    Two digits per byte. Forward: bytes in memory order; otherwise last byte first.

--*/

HRESULT WINAPI
BinaryToHexString(const BYTE *Data,
                  DWORD DataLength,
                  WCHAR *Text,
                  DWORD *TextLength,
                  BOOL Forward)
{
    DWORD Needed;
    DWORD Index;

    if (Data == NULL || DataLength == 0 || TextLength == NULL)
    {
        return E_INVALIDARG;
    }

    if (DataLength > (MAXDWORD - 1) / 2)
    {
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }

    Needed = 2 * DataLength + 1;
    if (Text != NULL && Needed > *TextLength)
    {
        return E_INVALIDARG;
    }

    *TextLength = Needed;
    if (Text != NULL)
    {
        for (Index = 0; Index < DataLength; Index++)
        {
            BYTE Value = Data[Forward ? Index : DataLength - 1 - Index];

            Text[2 * Index] = HexDigits[Value >> 4];
            Text[2 * Index + 1] = HexDigits[Value & 0xF];
        }

        Text[Needed - 1] = L'\0';
    }

    return S_OK;
}

static int
HexDigitValue(WCHAR Digit)
{
    if (Digit >= L'0' && Digit <= L'9')
    {
        return Digit - L'0';
    }

    if (Digit >= L'A' && Digit <= L'F')
    {
        return Digit - L'A' + 10;
    }

    if (Digit >= L'a' && Digit <= L'f')
    {
        return Digit - L'a' + 10;
    }

    return -1;
}

/*++

Routine Description:

    A buffer that is missing or too small only gets the needed length, with success, as in the
    original.

--*/

HRESULT WINAPI
HexStringToBinary(const WCHAR *Text,
                  BYTE *Data,
                  DWORD *DataLength,
                  BOOL Forward)
{
    DWORD TextLength = 0;
    DWORD Count;
    DWORD Index;

    if (Text == NULL || DataLength == NULL)
    {
        return E_INVALIDARG;
    }

    while (Text[TextLength] != L'\0')
    {
        TextLength++;
    }

    if ((TextLength & 1) != 0)
    {
        return E_UNEXPECTED;
    }

    Count = TextLength / 2;
    if (Data != NULL && Count <= *DataLength)
    {
        for (Index = 0; Index < Count; Index++)
        {
            int High = HexDigitValue(Text[2 * Index]);
            int Low = HexDigitValue(Text[2 * Index + 1]);

            if (High < 0 || Low < 0)
            {
                return E_FAIL;
            }

            Data[Forward ? Index : Count - 1 - Index] = (BYTE)(High << 4 | Low);
        }
    }

    *DataLength = Count;
    return S_OK;
}

HRESULT WINAPI
RecursiveCreateDirectory(const WCHAR *Path)
{
    WCHAR *Full = NULL;
    WCHAR *Next = NULL;
    HRESULT Result;
    DWORD Attributes;
    BOOL Last;

    Result = PathAllocCanonicalize(Path, PATHCCH_ALLOW_LONG_PATHS, &Full);
    if (FAILED(Result))
    {
        return Result;
    }

    Result = PathCchRemoveBackslash(Full, lstrlenW(Full) + 1);
    if (SUCCEEDED(Result))
    {
        Result = PathCchSkipRoot(Full, &Next);
    }

    if (SUCCEEDED(Result))
    {
        Result = S_OK;
        Last = *Next == L'\0';
        while (!Last)
        {
            while (*Next != L'\0' && *Next != L'\\')
            {
                Next++;
            }

            Last = *Next == L'\0';
            *Next = L'\0';
            Result = S_OK;
            if (!CreateDirectoryW(Full, NULL))
            {
                Result = LastErrorResult();
                if (Result == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS) || Result == E_ACCESSDENIED)
                {
                    //
                    // Fine if it is there already, or if it cannot be looked at.
                    //
                    Attributes = GetFileAttributesW(Full);
                    if (Attributes == INVALID_FILE_ATTRIBUTES ||
                        (Attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                    {
                        Result = S_OK;
                    }
                }
                else if (Result == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
                {
                    Result = HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
                }

                if (FAILED(Result))
                {
                    break;
                }
            }

            if (!Last)
            {
                *Next++ = L'\\';
            }
        }
    }

    LocalFree(Full);
    return Result;
}

static HRESULT
RemoveOne(const WCHAR *Path,
          DWORD Attributes,
          BOOL Directory,
          BOOL Root,
          DWORD Flags)
{
    HRESULT Result = S_OK;

    if (Attributes != INVALID_FILE_ATTRIBUTES && (Attributes & FILE_ATTRIBUTE_READONLY) != 0 &&
        (Flags & REMOVE_READ_ONLY) != 0 &&
        !SetFileAttributesW(Path, Attributes & ~(DWORD)FILE_ATTRIBUTE_READONLY))
    {
        Result = LastErrorResult();
    }

    if (!Directory)
    {
        if (!DeleteFileW(Path))
        {
            Result = LastErrorResult();
        }
    }
    else if (!Root || (Flags & REMOVE_KEEP_ROOT) == 0)
    {
        if (!RemoveDirectoryW(Path))
        {
            Result = LastErrorResult();
        }
    }

    return (Flags & REMOVE_IGNORE) != 0 ? S_OK : Result;
}

static HRESULT
RemoveTree(const WCHAR *Path,
           DWORD Flags,
           BOOL Root)
{
    WIN32_FIND_DATAW *Found;
    WCHAR *Full = NULL;
    WCHAR *Item = NULL;
    HANDLE Search = INVALID_HANDLE_VALUE;
    HRESULT Result;

    //
    // On the heap, so that deep trees do not use up the stack.
    //
    Found = (WIN32_FIND_DATAW *)LocalAlloc(LMEM_FIXED, sizeof(*Found));
    if (Found == NULL)
    {
        return E_OUTOFMEMORY;
    }

    Result = PathAllocCanonicalize(Path, PATHCCH_ALLOW_LONG_PATHS, &Full);
    if (SUCCEEDED(Result))
    {
        Result = PathAllocCombine(Full, L"*", PATHCCH_ALLOW_LONG_PATHS, &Item);
    }

    if (FAILED(Result))
    {
        goto Exit;
    }

    Search = FindFirstFileW(Item, Found);
    if (Search != INVALID_HANDLE_VALUE)
    {
        do
        {
            const WCHAR *Name = Found->cFileName;

            if (Name[0] == L'.' && (Name[1] == L'\0' || (Name[1] == L'.' && Name[2] == L'\0')))
            {
                continue;
            }

            LocalFree(Item);
            Item = NULL;
            Result = PathAllocCombine(Full, Name, PATHCCH_ALLOW_LONG_PATHS, &Item);
            if (FAILED(Result))
            {
                goto Exit;
            }

            //
            // A link to a directory is removed, never followed.
            //
            if ((Found->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
                (Found->dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
            {
                Result = RemoveTree(Item, Flags, FALSE);
            }
            else
            {
                Result = RemoveOne(Item, Found->dwFileAttributes,
                                   (Found->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, FALSE,
                                   Flags);
            }

            if (FAILED(Result))
            {
                goto Exit;
            }
        } while (FindNextFileW(Search, Found));

        if (GetLastError() != ERROR_NO_MORE_FILES)
        {
            Result = LastErrorResult();
            goto Exit;
        }

        FindClose(Search);
        Search = INVALID_HANDLE_VALUE;
    }

    Result = RemoveOne(Path, GetFileAttributesW(Path), TRUE, Root, Flags);

Exit:
    if (Search != INVALID_HANDLE_VALUE)
    {
        FindClose(Search);
    }

    LocalFree(Item);
    LocalFree(Full);
    LocalFree(Found);
    return Result;
}

HRESULT WINAPI
RecursiveRemoveDirectoryEx(const WCHAR *Path,
                           BOOL RemoveReadOnly)
{
    if (Path == NULL || Path[0] == L'\0')
    {
        return E_UNEXPECTED;
    }

    if (GetFileAttributesW(Path) == INVALID_FILE_ATTRIBUTES)
    {
        return S_OK;
    }

    return RemoveTree(Path, RemoveReadOnly ? REMOVE_READ_ONLY : 0, TRUE);
}
