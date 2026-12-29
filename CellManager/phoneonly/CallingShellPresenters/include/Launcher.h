/*++

Module Name:

    Launcher.h

Abstract:

    Functions the presenters share: other apps, text messages, durations, texts for the page

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "ListPicker.h"
#include "PhoneApi.h"
#include "Text.h"

//
// The time from start to end as a text, up to now if end is null. Empty if start is 0.
//
HRESULT FormatDuration(const FILETIME *start, const FILETIME *end, Text *text);         // 18004fc38

//
// The local time that many seconds from now
//
HRESULT GetLocalTimeLater(DWORD seconds, SYSTEMTIME *time);                             // 1800506d8

HRESULT SendTextMessage(const GUID *line, PCWSTR number, PCWSTR text);                  // 18004fdb0
HRESULT ComposeTextMessage(const GUID *line, PCWSTR number);                            // 1800501a8

//
// None of them waits until the app is there. LaunchApplication does not even say if it failed.
//
HRESULT LaunchUri(PCWSTR uri);                                                          // 18004ff08
HRESULT LaunchApplication(PCWSTR application, PCWSTR arguments);                        // 1800507f0
HRESULT LaunchApplicationAboveLock(PCWSTR application, PCWSTR arguments);               // 180050998

HRESULT DismissLockScreen();                                                            // 1800501e8

//
// Plays the short sound for an answered or rejected call
//
HRESULT Vibrate();                                                                      // 180050500

//
// Texts for the page. The sequence has a copy of the texts.
//
HRESULT GetContactUdmId(const PhoneContactId *contact, Text *id);                       // 180050e98
HRESULT GetImageUri(const Text *path, Text *uri);                                       // 1800503a0
HRESULT CreateTextSequence(const TextList *texts, ITextSequence **sequence);            // 18004bf08
