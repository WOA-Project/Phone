/*++

Module Name:

    Texts.cpp

Abstract:

    Texts of the original, times and phone numbers.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Texts.h"

namespace WG = Windows::Globalization;
using WG::DateTimeFormatting::DateTimeFormatter;
using Windows::ApplicationModel::Resources::ResourceLoader;

namespace Microsoft::Apps::Messaging
{
String ^
Text(wchar_t const *id)
{
    static auto loader = ResourceLoader::GetForViewIndependentUse(
        L"Microsoft.Apps.Messaging.Base/Messaging.Resources");
    return loader->GetString(ref new String(id));
}

String ^
PeopleText(wchar_t const *id)
{
    static auto loader =
        ResourceLoader::GetForViewIndependentUse(L"Microsoft.People.AutoSuggest/Resources");
    return loader->GetString(ref new String(id));
}

static String ^
CommonText(wchar_t const *id)
{
    static auto loader = ResourceLoader::GetForViewIndependentUse(
        L"Microsoft.Apps.Common.Utilities/CommonResources");
    return loader->GetString(ref new String(id));
}

std::wstring
Fill(String ^from,
     std::vector<std::wstring> const &values)
{
    auto format = Std(from);
    std::wstring result;
    size_t next = 0;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'{' && i + 2 < format.size() && iswdigit(format[i + 1]) &&
            format[i + 2] == L'}')
        {
            size_t index = format[i + 1] - L'0';
            result += index < values.size() ? values[index] : L"";
            i += 2;
            continue;
        }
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
        result += index < values.size() ? values[index] : L"";
        i = end;
    }
    return result;
}

std::wstring
Format(wchar_t const *id,
       std::vector<std::wstring> const &values)
{
    return Fill(Text(id), values);
}

/*++

Routine Description:

    The texts come in up to eight forms. This is how the original picks one, for all languages.

--*/

std::wstring
FormatCount(wchar_t const *id,
            unsigned count)
{
    auto last = count % 10;
    auto form = count == 1                 ? L"Singular"
                : count == 2               ? L"Plural7"
                : count == 3 || count == 4 ? L"Plural2"
                : count >= 5 && count < 11 ? L"Plural5"
                : count > 10 && count < 20 ? L"Plural6"
                : last == 1                ? L"Plural1"
                : last >= 2 && last <= 4   ? L"Plural3"
                                           : L"Plural4";
    return Format((std::wstring(id) + form).c_str(), {std::to_wstring(count)});
}

std::wstring
OnlyDigits(std::wstring const &number)
{
    std::wstring result;
    for (auto c : number)
    {
        if (c && wcschr(L"0123456789+*#", c))
        {
            result += c;
        }
    }
    return result;
}

bool
IsNumber(std::wstring const &text)
{
    return !OnlyDigits(text).empty() &&
           text.find_first_not_of(L"0123456789+*# ()-./\x00a0\x202a\x202c") == std::wstring::npos;
}

std::wstring
FormatNumber(std::wstring const &number)
{
    if (number.size() < 7 || !IsNumber(number) || number.find_first_of(L"*#") != std::wstring::npos)
    {
        return number; // also names of senders and short numbers
    }
    static auto formatter = ref new WG::PhoneNumberFormatting::PhoneNumberFormatter();
    auto text = Std(formatter->FormatString(Str(OnlyDigits(number))));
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
    if (!IsNumber(a) || !IsNumber(b))
    {
        return !_wcsicmp(a.c_str(), b.c_str());
    }
    auto x = OnlyDigits(a), y = OnlyDigits(b);
    if (x == y)
    {
        return true;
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
    return Std((ref new DateTimeFormatter(ref new String(format)))->Format(WF::DateTime{time}));
}

/*++

Routine Description:

    With a 12 hour clock the original writes "3:45p".

--*/

static std::wstring
Hour(long long time)
{
    static auto twelve =
        (ref new DateTimeFormatter(L"shorttime"))->Clock == WG::ClockIdentifiers::TwelveHour;
    if (!twelve)
    {
        return FormatTime(L"shorttime", time);
    }
    auto calendar = ref new WG::Calendar();
    calendar->ChangeClock(WG::ClockIdentifiers::TwelveHour);
    calendar->SetDateTime(WF::DateTime{time});
    auto result = Std(CommonText(L"Timestamp_VeryShortTimestamp12HrFormat"));
    auto put = [&](wchar_t const *what, std::wstring const &value)
    {
        auto at = result.find(what);
        if (at != std::wstring::npos)
        {
            result.replace(at, wcslen(what), value);
        }
    };
    put(L"h", Std(calendar->HourAsString()));
    put(L"mm", Std(calendar->MinuteAsPaddedString(2)));
    put(L"tt", Std(CommonText(calendar->Period == calendar->FirstPeriodInThisDay
                                  ? L"Timestamp_VeryShortTimestampAMDesignator"
                                  : L"Timestamp_VeryShortTimestampPMDesignator")));
    return result;
}

enum class Age
{
    Today,
    Week,
    Year,
    Older,
};

static Age
AgeOf(long long time)
{
    const auto hour = 36000000000ll;
    auto now = Now();
    if (time > now - 3 * hour)
    {
        return Age::Today;
    }
    auto calendar = ref new WG::Calendar();
    auto today = ref new WG::Calendar();
    calendar->SetDateTime(WF::DateTime{time});
    if (calendar->Year != today->Year)
    {
        return now - time < 6 * 24 * hour ? Age::Week : Age::Older;
    }
    if (calendar->Month == today->Month && calendar->Day == today->Day)
    {
        return Age::Today;
    }
    return now - time < 6 * 24 * hour ? Age::Week : Age::Year;
}

std::wstring
ListTime(long long time)
{
    if (!time)
    {
        return L"";
    }
    switch (AgeOf(time))
    {
    case Age::Today:
        return Hour(time);
    case Age::Week:
        return FormatTime(L"dayofweek.abbreviated", time);
    case Age::Year:
        return FormatTime(L"month.abbreviated day", time);
    default:
        return FormatTime(L"shortdate", time);
    }
}

std::wstring
MessageTime(long long time)
{
    if (!time)
    {
        return L"";
    }
    auto hour = Hour(time);
    if (AgeOf(time) == Age::Today)
    {
        return hour;
    }
    return Fill(CommonText(L"Timestamp_DateTimeWithDelimiterCommaFormat"), {ListTime(time), hour});
}

std::wstring
FormatSize(unsigned long long size)
{
    auto unit = L"MessageItem_Suffix_Kilobyte";
    auto value = size / 1024.0;
    if (value >= 1024)
    {
        value /= 1024;
        unit = L"MessageItem_Suffix_Megabyte";
    }
    if (value >= 1024)
    {
        value /= 1024;
        unit = L"MessageItem_Suffix_Gigabyte";
    }
    auto formatter = ref new WG::NumberFormatting::DecimalFormatter();
    formatter->FractionDigits = 0;
    auto rounder = ref new WG::NumberFormatting::IncrementNumberRounder();
    rounder->Increment = value < 10 && size >= 1024 * 1024 ? 0.1 : 1;
    formatter->NumberRounder = rounder;
    return Format(L"MessageItem_ContentsTransferContentSizeFormat",
                  {Std(formatter->FormatDouble((std::max)(value, 1.0))), Std(Text(unit))});
}

long long
Now()
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return static_cast<long long>(now.dwHighDateTime) << 32 | now.dwLowDateTime;
}

std::wstring
Trim(std::wstring const &text)
{
    auto from = text.find_first_not_of(L" \t\r\n");
    return from == std::wstring::npos
               ? L""
               : text.substr(from, text.find_last_not_of(L" \t\r\n") - from + 1);
}

/*++

Routine Description:

    The context of the view has no value yet when the program starts.

--*/

bool
IsRightToLeft()
{
    using Windows::ApplicationModel::Resources::Core::ResourceContext;
    return ResourceContext::GetForViewIndependentUse()->QualifierValues->Lookup(
               L"LayoutDirection") == L"RTL";
}
} // namespace Microsoft::Apps::Messaging
