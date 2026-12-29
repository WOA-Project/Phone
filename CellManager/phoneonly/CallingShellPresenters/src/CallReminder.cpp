/*++

Module Name:

    CallReminder.cpp

Abstract:

    Reminders to call back: the times to choose from and the address that opens the assistant

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <shlwapi.h>
#include "CallReminder.h"
#include "EventSinks.h"
#include "MonitorNeeds.h"
#include "ResourceText.h"

namespace
{
const PCWSTR HalfAnHour = L"IDS_CALL_REMINDER_FLYOUT_OPTION1";
const PCWSTR AnHour = L"IDS_CALL_REMINDER_FLYOUT_OPTION2";
const PCWSTR Tomorrow = L"IDS_CALL_REMINDER_FLYOUT_OPTION3";
const PCWSTR CustomTime = L"IDS_CALL_REMINDER_FLYOUT_CUSTOM_TIME";

const DWORD SecondsOfHour = 3600;
const WORD HourOfTomorrow = 9;
const size_t LongestUri = 2084;
const WCHAR LeftToRightMark = 0x200e;

//
// Adds "&name=value"
//
HRESULT AppendArgument(PCWSTR name, PCWSTR value, Text *uri)
{
    Expect(!uri->IsEmpty());

    Text escaped;
    if (!escaped.Reserve(LongestUri))
    {
        return E_OUTOFMEMORY;
    }
    DWORD length = static_cast<DWORD>(escaped.Capacity());
    HRESULT hr = UrlEscapeW(value, escaped.Buffer(), &length, URL_ESCAPE_SEGMENT_ONLY);
    escaped.ReleaseBuffer();
    if (FAILED(hr))
    {
        return hr;
    }

    if (uri->Get()[uri->Length() - 1] != L'?' && !uri->Append(L"&"))
    {
        return E_OUTOFMEMORY;
    }
    return uri->Append(name) && uri->Append(L"=") && uri->Append(escaped.Get()) ? S_OK : E_OUTOFMEMORY;
}

//
// The display name of a number has a mark at both ends, which the reminder does not need
//
HRESULT AppendName(const Text &name, Text *uri)
{
    PCWSTR text = name.Get();
    size_t length = name.Length();
    if (text[0] == LeftToRightMark)
    {
        Expect(length >= 2 && text[length - 1] == LeftToRightMark);
        text++;
        length = length >= 2 ? length - 2 : 0;
    }
    Text plain;
    if (!plain.Assign(text, length))
    {
        return E_OUTOFMEMORY;
    }
    return AppendArgument(L"Link.Title", plain.Get(), uri);
}

//
// The time is a local one although the text says UTC
//
HRESULT AppendTime(const SYSTEMTIME &time, Text *uri)
{
    HRESULT hr = AppendArgument(L"Condition", L"Time", uri);
    if (FAILED(hr))
    {
        return hr;
    }
    Text text;
    hr = text.Format(L"%04d-%02d-%02dT%02d:%02d:%02dZ", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute,
                     time.wSecond);
    if (FAILED(hr))
    {
        return hr;
    }
    return AppendArgument(L"DateTime", text.Get(), uri);
}

HRESULT AppendArguments(const CallReminder *reminder, PCWSTR line, Text *uri)
{
    Text title;
    HRESULT hr = LoadResourceText(L"IDS_CALL_REMINDER_TITLE", &title);
    if (FAILED(hr))
    {
        return hr;
    }

    const struct
    {
        PCWSTR Name;
        PCWSTR Value;
    } arguments[] = {
        { L"toastaction", L"Call" },
        { L"Text", title.Get() },
        { L"call.number", reminder->Number.Get() },
        { L"call.lineId", line },
        { L"App.Id", L"Phone" },
    };
    for (const auto &argument : arguments)
    {
        hr = AppendArgument(argument.Name, argument.Value, uri);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    if (!reminder->Name.IsEmpty())
    {
        hr = AppendName(reminder->Name, uri);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!reminder->NumberLabel.IsEmpty())
    {
        hr = AppendArgument(L"Link.Desc", reminder->NumberLabel.Get(), uri);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return reminder->HasTime ? AppendTime(reminder->Time, uri) : S_OK;
}
}

HRESULT GetReminderUri(const CallReminder *reminder, Text *uri)
{
    Expect(!reminder->Number.IsEmpty());
    if (!uri->Reserve(LongestUri) || !uri->Assign(L"ms-cortana://reminders/create?"))
    {
        return E_OUTOFMEMORY;
    }
    PWSTR line = nullptr;
    HRESULT hr = PhoneLineIdToString(&reminder->Line, &line);
    if (SUCCEEDED(hr))
    {
        hr = AppendArguments(reminder, line, uri);
    }
    if (line != nullptr)
    {
        LocalFree(line);
    }
    return hr;
}

HRESULT GetReminderTimes(TextList *times)
{
    for (PCWSTR name : { Tomorrow, AnHour, HalfAnHour, CustomTime })
    {
        Text text;
        HRESULT hr = LoadResourceText(name, &text);
        if (FAILED(hr))
        {
            return hr;
        }
        if (!times->Append(text))
        {
            return E_OUTOFMEMORY;
        }
    }
    return S_OK;
}

HRESULT SetReminderTime(PCWSTR choice, CallReminder *reminder)
{
    const PCWSTR names[] = { CustomTime, HalfAnHour, AnHour, Tomorrow };
    Text texts[ARRAYSIZE(names)];
    for (size_t i = 0; i < ARRAYSIZE(names); i++)
    {
        HRESULT hr = LoadResourceText(names[i], &texts[i]);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    size_t chosen = 0;
    while (chosen < ARRAYSIZE(names) && wcscmp(choice, texts[chosen].Get()) != 0)
    {
        chosen++;
    }
    if (chosen == ARRAYSIZE(names))
    {
        Expect(false);
        return S_OK;
    }
    if (names[chosen] == CustomTime)
    {
        reminder->HasTime = FALSE;
        return S_OK;
    }

    DWORD seconds = names[chosen] == HalfAnHour ? SecondsOfHour / 2
                                                : names[chosen] == AnHour ? SecondsOfHour : 24 * SecondsOfHour;
    HRESULT hr = GetLocalTimeLater(seconds, &reminder->Time);
    if (FAILED(hr))
    {
        return hr;
    }
    reminder->HasTime = TRUE;
    if (names[chosen] == Tomorrow)
    {
        reminder->Time.wHour = HourOfTomorrow;
        reminder->Time.wMinute = 0;
        reminder->Time.wSecond = 0;
        reminder->Time.wMilliseconds = 0;
    }
    return S_OK;
}
