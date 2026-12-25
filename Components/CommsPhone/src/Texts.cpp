/*++

Module Name:

    Texts.cpp

Abstract:

    The texts of the original app, and dates and numbers as it writes them.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Texts.h"
#include "Phone.h"

namespace WG = Windows::Globalization;

namespace CallsApp
{
String ^
Text(wchar_t const *id)
{
    static auto loader =
        Windows::ApplicationModel::Resources::ResourceLoader::GetForViewIndependentUse(
            L"CallsResources/Resources");
    return loader->GetString(ref new String(id));
}

std::wstring
Format(wchar_t const *id,
       std::vector<std::wstring> const &values)
{
    auto format = Std(Text(id));
    std::wstring result;
    size_t next = 0;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] != L'%' || i + 1 == format.size())
        {
            result += format[i];
            continue;
        }
        size_t index = next;
        auto end = i + 1;
        if (iswdigit(format[end]) && end + 1 < format.size() && format[end + 1] == L'$')
        {
            index = format[end] - L'1';
            end += 2;
        }
        else
        {
            next++;
        }
        if (format[i + 1] != L'%' && index < values.size())
        {
            result += values[index];
        }
        i = end;
    }
    return result;
}

static WG::PhoneNumberFormatting::PhoneNumberFormatter ^
Formatter()
{
    static auto formatter = ref new WG::PhoneNumberFormatting::PhoneNumberFormatter();
    return formatter;
}

std::wstring
OnlyDigits(std::wstring const &number)
{
    std::wstring result;
    for (auto c : number)
    {
        if (wcschr(L"0123456789+*#", c) && c)
        {
            result += c;
        }
    }
    return result;
}

static bool
IsPlain(std::wstring const &number)
{
    return number.find_first_of(L"*#") == std::wstring::npos;
}

std::wstring
FormatPartial(std::wstring const &number)
{
    if (number.empty() || !IsPlain(number))
    {
        return number;
    }
    return Std(Formatter()->FormatPartialString(Str(number)));
}

std::wstring
FormatNumber(std::wstring const &number)
{
    auto digits = OnlyDigits(number);
    if (digits.size() < 3 || !IsPlain(digits))
    {
        return number; // also names of senders
    }
    auto text = Std(Formatter()->FormatString(Str(digits)));
    return text.empty() ? number : text;
}

/*++

Routine Description:

    The end is enough, one of the two may have a country code.

--*/

bool
SameNumber(std::wstring const &a,
           std::wstring const &b)
{
    auto x = OnlyDigits(a), y = OnlyDigits(b);
    if (x == y)
    {
        return !x.empty();
    }
    if (x.size() < 7 || y.size() < 7)
    {
        return false;
    }
    while (!x.empty() && (x[0] == L'+' || x[0] == L'0'))
    {
        x.erase(0, 1);
    }
    while (!y.empty() && (y[0] == L'+' || y[0] == L'0'))
    {
        y.erase(0, 1);
    }
    auto &longer = x.size() > y.size() ? x : y;
    auto &shorter = x.size() > y.size() ? y : x;
    return shorter.size() >= 7 && longer.size() - shorter.size() <= 3 &&
           longer.compare(longer.size() - shorter.size(), shorter.size(), shorter) == 0;
}

static std::wstring
FormatTime(wchar_t const *format,
           long long time)
{
    auto formatter = ref new WG::DateTimeFormatting::DateTimeFormatter(ref new String(format));
    return Std(formatter->Format(WF::DateTime{time}));
}

static bool
IsToday(long long time)
{
    auto calendar = ref new WG::Calendar();
    calendar->SetToNow();
    calendar->Period = calendar->FirstPeriodInThisDay;
    calendar->Hour = calendar->FirstHourInThisPeriod;
    calendar->Minute = 0;
    calendar->Second = 0;
    calendar->Nanosecond = 0;
    auto start = calendar->GetDateTime().UniversalTime;
    calendar->AddDays(1);
    return time >= start && time < calendar->GetDateTime().UniversalTime;
}

std::wstring
HistoryTime(long long time)
{
    return FormatTime(IsToday(time) ? L"shorttime" : L"shortdate", time);
}

std::wstring
DetailsTime(long long time)
{
    return FormatTime(IsToday(time) ? L"shorttime" : L"shortdate shorttime", time);
}

static std::wstring
TwoDigits(unsigned value)
{
    return (value < 10 ? L"0" : L"") + std::to_wstring(value);
}

std::wstring
Duration(long long duration)
{
    auto seconds = static_cast<unsigned>(duration / 10000000);
    auto hours = seconds / 3600, minutes = seconds / 60 % 60;
    seconds %= 60;
    if (hours > 9)
    {
        return Format(L"IDS_NO_SECS_DURATION", {std::to_wstring(hours), TwoDigits(minutes)});
    }
    if (hours)
    {
        return Format(L"IDS_HOURS_DURATION",
                      {std::to_wstring(hours), TwoDigits(minutes), TwoDigits(seconds)});
    }
    return Format(L"IDS_NO_HOURS_DURATION", {TwoDigits(minutes), TwoDigits(seconds)});
}

long long
Now()
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return static_cast<long long>(now.dwHighDateTime) << 32 | now.dwLowDateTime;
}
} // namespace CallsApp
