/*++

Module Name:

    PageText.cpp

Abstract:

    Texts the pages and other apps want: durations, the id of a contact, the address of a picture, times

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <strsafe.h>
#include "Launcher.h"

extern "C"
{
//
// PhoneUtil.dll. Gives the length of the text, 0 if it failed. What the last value means is not known.
//
int STDAPICALLTYPE GetTimeDeltaFormat(PWSTR text, UINT length, const ULONGLONG *time, DWORD format);

//
// UserDataTypeHelperUtil.dll. size is in bytes.
//
PhoneContactId STDAPICALLTYPE UsOidToContactUdmId(const PhoneContactId *contact);
HRESULT STDAPICALLTYPE FormatPoomIdToString(const PhoneContactId *id, UINT size, PWSTR text);
}

namespace
{
const size_t DurationLength = 30;
const DWORD DurationFormat = 3;

const ULONGLONG TicksPerSecond = 10000000;

//
// The second number of an id that UserDataTypeHelperUtil.dll formats. What it stands for is not known.
//
const DWORD PoomContactType = 0x70002;
const size_t ContactIdLength = 29;

ULONGLONG ToTicks(const FILETIME &time)
{
    return static_cast<ULONGLONG>(time.dwHighDateTime) << 32 | time.dwLowDateTime;
}

HRESULT FormatContactId(const PhoneContactId &id, PWSTR text)
{
    if (id.Values[0] == 0 && id.Values[1] == 0 && id.Values[2] == 0)
    {
        return E_INVALIDARG;
    }
    HRESULT hr;
    if (id.Values[1] == PoomContactType)
    {
        hr = FormatPoomIdToString(&id, ContactIdLength * sizeof(WCHAR), text);
    }
    else
    {
        hr = StringCchPrintfW(text, ContactIdLength, L"%lx,%lx,%lx", id.Values[1], id.Values[0], id.Values[2]);
    }
    return FAILED(hr) ? hr : S_OK;
}
}

HRESULT FormatDuration(const FILETIME *start, const FILETIME *end, Text *text)
{
    text->Clear();
    ULONGLONG from = ToTicks(*start);
    if (from == 0)
    {
        return S_OK;
    }

    FILETIME now;
    if (end == nullptr || ToTicks(*end) == 0)
    {
        GetSystemTimeAsFileTime(&now);
        end = &now;
    }
    ULONGLONG duration = ToTicks(*end) - from;
    if (!text->Reserve(DurationLength))
    {
        return E_OUTOFMEMORY;
    }
    int length = GetTimeDeltaFormat(text->Buffer(), static_cast<UINT>(text->Capacity()), &duration, DurationFormat);
    text->ReleaseBuffer();
    return length != 0 ? S_OK : E_FAIL;
}

HRESULT GetLocalTimeLater(DWORD seconds, SYSTEMTIME *time)
{
    *time = {};
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    FILETIME fileTime;
    if (!SystemTimeToFileTime(&now, &fileTime))
    {
        return E_FAIL;
    }
    ULONGLONG later = ToTicks(fileTime) + seconds * TicksPerSecond;
    fileTime.dwLowDateTime = static_cast<DWORD>(later);
    fileTime.dwHighDateTime = static_cast<DWORD>(later >> 32);
    return FileTimeToSystemTime(&fileTime, time) ? S_OK : E_FAIL;
}

HRESULT GetContactUdmId(const PhoneContactId *contact, Text *id)
{
    WCHAR text[ContactIdLength];
    HRESULT hr = FormatContactId(UsOidToContactUdmId(contact), text);
    if (FAILED(hr))
    {
        return hr;
    }
    id->Assign(text);
    return S_OK;
}

//
// The original looks for the first of the characters, not for the scheme. A path that begins with one of
// "file:/" or "res:/" gets no scheme therefore; the phone's paths begin with a drive letter.
//
HRESULT GetImageUri(const Text *path, Text *uri)
{
    if (path->IsEmpty())
    {
        uri->Clear();
        return S_OK;
    }

    Text text;
    WCHAR first = path->Get()[0];
    bool hasScheme = first != L'\0' && (wcschr(L"file://", first) != nullptr || wcschr(L"res://", first) != nullptr);
    if ((!hasScheme && !text.Assign(L"file://")) || !text.Append(path->Get(), path->Length()))
    {
        return E_OUTOFMEMORY;
    }
    uri->Swap(text);
    return S_OK;
}
