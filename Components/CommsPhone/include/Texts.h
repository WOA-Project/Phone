/*++

Module Name:

    Texts.h

Abstract:

    The texts of the original app.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

//
// Texts of the original (CallsResources) and how it puts numbers and times.
//
namespace CallsApp
{
String ^
Text(wchar_t const *id);
//
// Fills %1$s, %2$s ... as well as %s and %u in turn.
//
std::wstring
Format(wchar_t const *id,
       std::vector<std::wstring> const &values);

std::wstring
FormatNumber(std::wstring const &number); // for reading
std::wstring
FormatPartial(std::wstring const &number); // while it is typed
std::wstring
OnlyDigits(std::wstring const &number); // 0-9 + * #
bool
SameNumber(std::wstring const &a,
           std::wstring const &b);

std::wstring
HistoryTime(long long time); // short: hour today, day this week, else the date
std::wstring
DetailsTime(long long time);
std::wstring
Duration(long long duration); // IDS_HOURS_DURATION, IDS_NO_HOURS_DURATION
long long
Now();
} // namespace CallsApp
