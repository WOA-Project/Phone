/*++

Module Name:

    CallReminder.h

Abstract:

    Reminders to call back, which the user can ask for instead of answering a call. The reminder itself
    is made by the assistant (ms-cortana:).

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "Text.h"

struct CallReminder
{
    Text Number;                        // 0x00
    Text NumberLabel;                   // 0x20
    Text Name;                          // 0x40    empty, or between two left-to-right marks
    GUID Line;                          // 0x60
    BOOL HasTime;                       // 0x70    FALSE: the user picks a time in the assistant
    SYSTEMTIME Time;                    // 0x74    local time
};

//
// The choices of the user, the last one is to pick a time. 1800621d0
//
HRESULT GetReminderTimes(TextList *times);

//
// choice is one of these texts, any other leaves the reminder as it is. 1800623b0
//
HRESULT SetReminderTime(PCWSTR choice, CallReminder *reminder);

//
// The number must not be empty. 180061cd0
//
HRESULT GetReminderUri(const CallReminder *reminder, Text *uri);
