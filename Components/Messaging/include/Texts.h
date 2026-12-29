/*++

Module Name:

    Texts.h

Abstract:

    Texts of the original, times and phone numbers.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

namespace Microsoft::Apps::Messaging
{
String ^
Text(wchar_t const *id);
String ^
CommonText(wchar_t const *id);
String ^
PeopleText(wchar_t const *id); // of the box for recipients

//
// Fills {0}, {1} ... as well as %1$s, %2$s ... and %s, %u in turn.
//
std::wstring
Fill(String ^format,
     std::vector<std::wstring> const &values);
std::wstring
Format(wchar_t const *id,
       std::vector<std::wstring> const &values);
std::wstring
FormatCount(wchar_t const *id,
            unsigned count); // id + Singular, Plural1 ... Plural7

std::wstring
FormatNumber(std::wstring const &number);
std::wstring
OnlyDigits(std::wstring const &number); // 0-9 + * #
bool
IsNumber(std::wstring const &text); // something a message can be sent to
bool
SameNumber(std::wstring const &a,
           std::wstring const &b);

std::wstring
ListTime(long long time); // the hour, the weekday or the date
std::wstring
MessageTime(long long time); // always with the hour
std::wstring
FormatSize(unsigned long long size);
long long
Now();
std::wstring
Trim(std::wstring const &text);
bool
IsRightToLeft();
} // namespace Microsoft::Apps::Messaging
