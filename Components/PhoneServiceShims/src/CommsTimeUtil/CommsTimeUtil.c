/*++

Module Name:

    CommsTimeUtil.c

Abstract:

    Writes the time of a text message.

    MessagingSmsTransport needs this one function, for the messages that are shown right away. The
    original brings its own texts and the phone's time formats along. This one uses the formats
    that are chosen in Windows.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include "..\PhoneString.h"

#define SEPARATOR L", "
#define DAY (24 * 60 * 60 * 10000000LL)

/*++

Routine Description:

    A message of today has the time only. This week adds the day of the week, and anything else
    the date.

--*/

HRESULT WINAPI
GetLongFormatDateTimeStringForSmsMessage(const FILETIME *Time,
                                         PHONE_STRING *Text)
{
    WCHAR Buffer[256];
    SYSTEMTIME Utc;
    SYSTEMTIME Local;
    SYSTEMTIME Now;
    FILETIME LocalDay;
    FILETIME ThisDay;
    LONGLONG Age;
    int Length = 0;

    if (Time == NULL || Text == NULL)
    {
        return E_INVALIDARG;
    }

    if (!FileTimeToSystemTime(Time, &Utc) || !SystemTimeToTzSpecificLocalTime(NULL, &Utc, &Local))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    GetLocalTime(&Now);
    Utc = Local;
    Utc.wHour = Utc.wMinute = Utc.wSecond = Utc.wMilliseconds = 0;
    Now.wHour = Now.wMinute = Now.wSecond = Now.wMilliseconds = 0;
    if (!SystemTimeToFileTime(&Utc, &LocalDay) || !SystemTimeToFileTime(&Now, &ThisDay))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    Age = ((LONGLONG)(((ULONGLONG)ThisDay.dwHighDateTime << 32) | ThisDay.dwLowDateTime) -
           (LONGLONG)(((ULONGLONG)LocalDay.dwHighDateTime << 32) | LocalDay.dwLowDateTime));
    if (Age != 0)
    {
        BOOL ThisWeek = Age > 0 && Age < 7 * DAY;

        Length = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, ThisWeek ? 0 : DATE_SHORTDATE, &Local,
                                 ThisWeek ? L"ddd" : NULL, Buffer,
                                 ARRAYSIZE(Buffer) - ARRAYSIZE(SEPARATOR), NULL);
        if (Length == 0)
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }

        Length--;
        Buffer[Length++] = SEPARATOR[0];
        Buffer[Length++] = SEPARATOR[1];
    }

    if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &Local, NULL, &Buffer[Length],
                        ARRAYSIZE(Buffer) - Length) == 0)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    return SetPhoneString(Text, Buffer, lstrlenW(Buffer));
}
