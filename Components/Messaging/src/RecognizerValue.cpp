/*++

Module Name:

    RecognizerValue.cpp

Abstract:

    Turns what was found into its text or date. The rules of a model have templates for that, for
    example {fyear}-{0:1}-{2:1}: a key stands for a part of the entity (0), a constant of a part
    (0:1), an entity near it (E0), a date (today, fyear) or a sum of them (today+0W5).

Environment:

    Any program, plain C++

--*/

#include "RecognizerModel.h"

namespace Recognizer
{
namespace
{
constexpr wchar_t DateTime[] = L"DateTime";
constexpr long long Second = 10000000;
constexpr long long Day = 24 * 60 * 60 * Second;

int
DaysIn(int year,
       int month)
{
    static int const days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    auto leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return days[month - 1] + (month == 2 && leap);
}

bool
ToTicks(SYSTEMTIME const &time,
        long long &ticks)
{
    FILETIME file;
    if (!SystemTimeToFileTime(&time, &file))
    {
        return false;
    }
    ticks = static_cast<long long>(file.dwHighDateTime) << 32 | file.dwLowDateTime;
    return true;
}

int
Compare(SYSTEMTIME const &a,
        SYSTEMTIME const &b)
{
    long long first, second;
    auto one = ToTicks(a, first), two = ToTicks(b, second);
    if (!one || !two)
    {
        return one - two;
    }
    return first < second ? -1 : first > second;
}

SYSTEMTIME
Plus(SYSTEMTIME const &time,
     long long ticks)
{
    long long all;
    SYSTEMTIME sum = {};
    if (ToTicks(time, all))
    {
        all += ticks;
        FILETIME file = {static_cast<DWORD>(all), static_cast<DWORD>(all >> 32)};
        FileTimeToSystemTime(&file, &sum);
    }
    return sum;
}

SYSTEMTIME
PlusMonths(SYSTEMTIME time,
           int months)
{
    auto all = time.wYear * 12 + time.wMonth - 1 + months;
    time.wYear = static_cast<WORD>(all / 12);
    time.wMonth = static_cast<WORD>(all % 12 + 1);
    time.wDay = static_cast<WORD>((std::min)(int{time.wDay}, DaysIn(time.wYear, time.wMonth)));
    return Plus(time, 0);
}

SYSTEMTIME
DateOf(SYSTEMTIME const &time)
{
    SYSTEMTIME date = {};
    date.wYear = time.wYear;
    date.wMonth = time.wMonth;
    date.wDayOfWeek = time.wDayOfWeek;
    date.wDay = time.wDay;
    return date;
}

std::wstring
Digits(int number)
{
    wchar_t text[16];
    swprintf_s(text, L"%02d", number);
    return text;
}

std::wstring
ToText(SYSTEMTIME const &time,
       wchar_t form)
{
    auto date = std::to_wstring(time.wYear) + L"-" + Digits(time.wMonth) + L"-" + Digits(time.wDay);
    auto clock = Digits(time.wHour) + L":" + Digits(time.wMinute) + L":" + Digits(time.wSecond);
    return form == L'A' ? clock : form == L'B' ? date : date + L"T" + clock;
}

//
// Reads a text like a stream does: after a failure nothing more is read.
//
class Scanner
{
  public:
    Scanner(std::wstring const &text) : m_text(text)
    {
    }

    int
    Number()
    {
        Skip();
        auto from = m_at;
        int number = 0;
        while (good && m_at < m_text.size() && m_text[m_at] >= L'0' && m_text[m_at] <= L'9')
        {
            number = (std::min)(number * 10 + m_text[m_at++] - L'0', 0x10000);
        }
        good = good && m_at > from && number < 0x10000;
        return good ? number : 0;
    }

    wchar_t
    Letter()
    {
        Skip();
        good = good && m_at < m_text.size();
        if (good)
        {
            m_letter = m_text[m_at++];
        }
        return m_letter;
    }

    bool good = true;

  private:
    void
    Skip()
    {
        while (m_at < m_text.size() && iswspace(m_text[m_at]))
        {
            m_at++;
        }
    }

    std::wstring const &m_text;
    size_t m_at = 0;
    wchar_t m_letter = 0;
};

bool
ParseClock(std::wstring const &text,
           SYSTEMTIME &time)
{
    Scanner scan(text);
    int hour = scan.Number(), minute = 0, second = 0;
    if (hour != 24)
    {
        auto next = scan.Letter();
        if (next == L':')
        {
            minute = scan.Number();
            next = scan.Letter();
            if (next == L':')
            {
                second = scan.Number();
                next = scan.Letter();
            }
        }
        auto half = towupper(next);
        if (half == L'P' && hour < 12)
        {
            hour += 12;
        }
        else if (half == L'A' && hour == 12)
        {
            hour = 0;
        }
        if ((half == L'P' || half == L'A') && towupper(scan.Letter()) != L'M')
        {
            return false;
        }
    }
    hour = hour == 24 ? 0 : hour;
    if (hour > 24 || minute > 59 || second > 59)
    {
        return false;
    }
    time.wHour = static_cast<WORD>(hour);
    time.wMinute = static_cast<WORD>(minute);
    time.wSecond = static_cast<WORD>(second);
    return true;
}

bool
SetDate(int year,
        int month,
        int day,
        SYSTEMTIME &time)
{
    if (year < 1 || year > 9999 || month < 1 || month > 12 || day < 1 || day > DaysIn(year, month))
    {
        return false;
    }
    time.wYear = static_cast<WORD>(year);
    time.wMonth = static_cast<WORD>(month);
    time.wDay = static_cast<WORD>(day);
    static int const shift[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    year -= month < 3;
    time.wDayOfWeek =
        static_cast<WORD>((year + year / 4 - year / 100 + year / 400 + shift[month - 1] + day) % 7);
    return true;
}

bool
ParseDate(std::wstring const &text,
          SYSTEMTIME &time)
{
    Scanner scan(text);
    auto year = scan.Number();
    auto good = scan.Letter() == L'-';
    auto month = scan.Number();
    good = good && scan.Letter() == L'-';
    auto day = scan.Number();
    if (!good || !scan.good)
    {
        return false;
    }
    int hour = 0, minute = 0, second = 0;
    if (scan.Letter() == L'T')
    {
        static std::pair<wchar_t const *, int> const parts[] = {
            {L"MO", 8}, {L"MI", 12}, {L"AF", 14}, {L"EV", 18}, {L"NI", 20}};
        auto part = std::find_if(std::begin(parts), std::end(parts),
                                 [&](std::pair<wchar_t const *, int> const &each)
                                 { return text.compare(text.size() - 2, 2, each.first) == 0; });
        if (part != std::end(parts))
        {
            hour = part->second;
        }
        else
        {
            hour = scan.Number();
            if (scan.Letter() != L':')
            {
                return false;
            }
            minute = scan.Number();
            if (scan.Letter() != L':')
            {
                return false;
            }
            second = scan.Number();
        }
    }
    if (hour > 24 || minute > 59 || second > 59 || !SetDate(year, month, day, time))
    {
        return false;
    }
    time.wHour = static_cast<WORD>(hour);
    time.wMinute = static_cast<WORD>(minute);
    time.wSecond = static_cast<WORD>(second);
    return true;
}

bool
ParseAmericanDate(std::wstring const &text,
                  SYSTEMTIME &time)
{
    Scanner scan(text);
    auto month = scan.Number();
    auto good = scan.Letter() == L'/';
    auto day = scan.Number();
    good = good && scan.Letter() == L'/';
    auto year = scan.Number();
    return good && scan.good && SetDate(year, month, day, time);
}

int
Digit(std::wstring const &key,
      size_t at)
{
    return at < key.size() && key[at] >= L'0' && key[at] <= L'9' ? key[at] - L'0' : -1;
}

std::wstring
Trim(std::wstring const &text)
{
    auto from = text.find_first_not_of(L" \t\r\n\v\f");
    return from == std::wstring::npos
               ? L""
               : text.substr(from, text.find_last_not_of(L" \t\r\n\v\f") - from + 1);
}
} // namespace

Evaluator::Evaluator(Model const &model,
                     std::wstring const &text,
                     SYSTEMTIME const &now)
    : m_model(model),
      m_text(text),
      m_now(now)
{
    m_names[L"year"] = std::to_wstring(now.wYear);
    m_names[L"month"] = Digits(now.wMonth);
    m_names[L"day"] = Digits(now.wDay);
    m_names[L"today"] = ToText(now, L'B');
    m_names[L"tomorrow"] = ToText(Plus(now, Day), L'B');
    m_names[L"yesterday"] = ToText(Plus(now, -Day), L'B');
    m_names[L"now"] = ToText(now, L's');
    m_names[L"ReferenceTime"] = ToText(now, L's');
    m_names[L"LastDayOfMonth"] = Digits(DaysIn(now.wYear, now.wMonth));
}

bool
Evaluator::Parse(std::wstring const &text,
                 SYSTEMTIME &time)
{
    time = {};
    time.wYear = time.wMonth = time.wDayOfWeek = time.wDay = 1;
    if (text.size() < 4)
    {
        return false;
    }
    if (text[1] == L'/' || text[2] == L'/')
    {
        return ParseAmericanDate(text, time);
    }
    if (text[4 % text.size()] == L'-')
    {
        return ParseDate(text, time);
    }
    return (text[1] == L':' || text[2] == L':') && ParseClock(text, time);
}

std::wstring
Evaluator::TypeOf(Entity *entity) const
{
    auto type = m_model.types.find(entity->Of().type);
    return type == m_model.types.end() ? L"" : type->second.valueType;
}

/*++

Routine Description:

    The text an entity stands on.

--*/

std::wstring
Evaluator::Own(Entity *entity) const
{
    std::wstring text;
    auto add = [&text](Value const &value)
    {
        if (!text.empty() && (value.flags & 8))
        {
            text += L' ';
        }
        text += value.Text();
    };
    if (entity->Compound())
    {
        for (auto part : entity->parts)
        {
            if (part)
            {
                Value whole;
                std::function<void(Entity *)> collect = [&](Entity *from)
                {
                    for (auto inner : from->parts)
                    {
                        if (inner)
                        {
                            collect(inner);
                        }
                    }
                    for (auto &value : from->values)
                    {
                        if (value)
                        {
                            whole.tokens.insert(whole.tokens.end(), value->tokens.begin(),
                                                value->tokens.end());
                            whole.flags = value->flags;
                        }
                    }
                };
                collect(part);
                if (part->Compound() || part->values.size() != 1)
                {
                    whole.flags = (part->Of().flags & 0x80) ? 8 : 0;
                }
                add(whole);
            }
        }
    }
    else
    {
        for (auto &value : entity->values)
        {
            if (value)
            {
                add(*value);
            }
        }
    }
    return text;
}

bool
Evaluator::Get(Entity *entity,
               std::wstring const &with,
               std::wstring &value)
{
    std::set<Entity *> busy;
    std::swap(busy, m_busy);
    Part part;
    auto good = Evaluate(entity, with, part);
    std::swap(busy, m_busy);
    value = part.text;
    return good;
}

/*++

Routine Description:

    Fills in a template, or the one of the entity if with is empty.

--*/

bool
Evaluator::Evaluate(Entity *entity,
                    std::wstring const &with,
                    Part &part)
{
    auto const &all = with.empty() ? entity->Of().value : with;
    part.text.clear();
    part.type = TypeOf(entity);
    part.source = nullptr;
    if (all == L" ")
    {
        return true;
    }
    if (all.empty())
    {
        part.text = Own(entity);
        return true;
    }
    if (all.find(L'{') == std::wstring::npos)
    {
        part.text = all;
        return true;
    }
    std::wstring text;
    for (size_t at = 0; at < all.size();)
    {
        if (!Translate(entity, all, at, part))
        {
            return false;
        }
        text += part.text;
    }
    part.text = text;
    return true;
}

/*++

Routine Description:

    The next key of a template, or the text up to it.

--*/

bool
Evaluator::Translate(Entity *entity,
                     std::wstring const &with,
                     size_t &at,
                     Part &part)
{
    part.text.clear();
    if (with[at] != L'{')
    {
        auto end = (std::min)(with.find(L'{', at), with.size());
        part.text = with.substr(at, end - at);
        at = end;
        return true;
    }
    std::wstring key;
    auto from = ++at;
    while (at < with.size() && with[at] != L'}')
    {
        if (with[at] == L'{')
        {
            Part inner = part;
            if (Translate(entity, with, at, inner))
            {
                key += inner.text;
                part.type = inner.type;
            }
        }
        else
        {
            key += with[at++];
        }
    }
    at += at < with.size();
    return Key(entity, key, from, part);
}

bool
Evaluator::Key(Entity *entity,
               std::wstring const &key,
               size_t at,
               Part &part)
{
    auto colons = key.rfind(L"::");
    auto sign = key.find_first_of(L"+-");
    if (key.empty())
    {
        part.text = Own(entity);
        return true;
    }
    if (sign != std::wstring::npos)
    {
        if (colons != std::wstring::npos)
        {
            return Format(entity, key.substr(0, colons), part.type, key.substr(colons + 2),
                          part.text);
        }
        SYSTEMTIME time;
        if (part.type == DateTime && Parse(key, time))
        {
            part.text = key;
            return true;
        }
        return Calculate(entity, key, sign, part);
    }
    if (key.find_first_of(L"_*") != std::wstring::npos)
    {
        Range range;
        if (!GetRange(entity, key, range))
        {
            return false;
        }
        part.type = L"string";
        part.source = entity;
        part.text = Trim(m_text.substr(range.start, range.length));
        return true;
    }
    if (key.size() <= 2)
    {
        if (Simple(entity, key, true, part))
        {
            return true;
        }
    }
    else if (Digit(key, 0) >= 0 && key[1] == L':' && key.size() == 3 && Digit(key, 2) >= 0)
    {
        auto number = static_cast<size_t>(Digit(key, 0));
        auto of = !entity->Compound()                                      ? entity
                  : number < entity->parts.size() && entity->parts[number] ? entity->parts[number]
                                                                           : nullptr;
        if (of)
        {
            part.source = of;
            return Numbered(of, Digit(key, 2), part);
        }
    }
    else if (colons == 0)
    {
        std::wstring value;
        auto &own = entity->Of().value;
        return Get(entity, own.empty() || own.find(key) == at ? L"{}" : own, value) &&
               Format(entity, value, TypeOf(entity), key.substr(2), part.text);
    }
    else if (key[0] == L'E' && Digit(key, 1) >= 0 && key[2] == L':')
    {
        if (auto near_ = Nearest(entity, Digit(key, 1)))
        {
            auto constant = key.size() > 3 && Digit(key, 3) >= 0;
            if (constant && key.size() <= 5)
            {
                return Numbered(near_, Digit(key, 3), part);
            }
            if (colons == 2)
            {
                std::wstring value;
                return Get(near_, L"", value) &&
                       Format(entity, value, TypeOf(near_), key.substr(4), part.text);
            }
        }
    }
    else if (Digit(key, 0) >= 0 && colons == 1 && key.size() > 3)
    {
        auto number = static_cast<size_t>(Digit(key, 0));
        if (number < entity->parts.size() && entity->parts[number])
        {
            auto of = entity->parts[number];
            std::wstring value;
            return Get(of, L"", value) && Format(of, value, TypeOf(of), key.substr(3), part.text);
        }
    }

    auto name = m_names.find(Trim(key));
    if (name != m_names.end())
    {
        part.text = name->second;
        return true;
    }
    return Relative(entity, key, part.text);
}

/*++

Routine Description:

    A key of one or two letters: the part 0, the entity near it E0 or the score P0.

--*/

bool
Evaluator::Simple(Entity *entity,
                  std::wstring const &key,
                  bool value,
                  Part &part)
{
    if (!m_busy.insert(entity).second)
    {
        return false;
    }
    auto done = [&](bool good)
    {
        m_busy.erase(entity);
        return good;
    };
    auto whole = [&](Entity *of)
    {
        Part inner;
        auto good = !value || Evaluate(of, L"", inner);
        part = inner;
        part.source = of;
        return done(good);
    };

    if (key.size() == 2)
    {
        auto number = Digit(key, 1);
        if (number >= 0 && key[0] == L'E')
        {
            auto near_ = Nearest(entity, number);
            return near_ ? whole(near_) : done(value);
        }
        if (key[0] == L'P' && number >= 0 &&
            static_cast<size_t>(number) < entity->featureScores.size())
        {
            wchar_t text[32];
            swprintf_s(text, L"%.13g", entity->featureScores[number]);
            part.text = text;
            return done(true);
        }
        return done(false);
    }

    auto number = Digit(key, 0);
    if (number < 0)
    {
        return done(false);
    }
    if (entity->Compound())
    {
        if (static_cast<size_t>(number) >= entity->parts.size())
        {
            return done(false);
        }

        //
        // A part that is not there leaves its place empty.
        //
        auto of = entity->parts[number];
        return of ? whole(of) : done(value);
    }
    auto &constants = entity->Of().constants;
    part.source = entity;
    if (static_cast<size_t>(number) < entity->values.size())
    {
        if (!entity->values[number])
        {
            return done(false);
        }
        part.type = TypeOf(entity);
        part.text = entity->values[number]->Text();
        return done(true);
    }
    if (number == 0)
    {
        part.type = TypeOf(entity);
        part.text = Own(entity);
        return done(true);
    }
    if (static_cast<size_t>(number) <= constants.size())
    {
        part.type = L"string";
        part.text = constants[number - 1];
        return done(true);
    }
    return done(false);
}

/*++

Routine Description:

    The part of an entity after the colon of a key: 0 is all of it, then come its constants.

--*/

bool
Evaluator::Numbered(Entity *entity,
                    int number,
                    Part &part)
{
    auto index = static_cast<size_t>(number);
    if (entity->Compound())
    {
        if (index >= entity->parts.size() || !entity->parts[index])
        {
            return false;
        }
        auto of = entity->parts[index];
        auto good = Evaluate(of, L"", part);
        part.source = of;
        return good;
    }
    auto &constants = entity->Of().constants;
    part.source = entity;
    if (constants.empty() || index > constants.size())
    {
        if (index >= entity->values.size() || !entity->values[index])
        {
            return false;
        }
        part.type = L"string";
        part.text = entity->values[index]->Text();
        return true;
    }
    if (!index)
    {
        part.type = TypeOf(entity);
        return Get(entity, L"", part.text);
    }
    part.type = L"string";
    part.text = constants[index - 1];
    return true;
}

/*++

Routine Description:

    Adds to a number or a date. The letter behind the number is the unit; W is a day of the week.

--*/

bool
Evaluator::Calculate(Entity *entity,
                     std::wstring const &key,
                     size_t at,
                     Part &part)
{
    auto unit = at + 1;
    while (unit < key.size() && (iswdigit(key[unit]) || wcschr(L"+- ", key[unit])))
    {
        unit++;
    }
    auto sign = 1;
    auto from = at;
    for (; from < unit && !iswdigit(key[from]); from++)
    {
        sign = key[from] == L'-' ? -sign : sign;
    }
    if (from == unit)
    {
        return false;
    }
    auto number = sign * _wtoi(key.substr(from, unit - from).c_str());

    Part base = part;
    base.source = nullptr;
    if (!Key(entity, key.substr(0, at), std::wstring::npos, base))
    {
        return false;
    }
    auto source = base.source ? base.source : entity;
    auto type = TypeOf(source);
    part.source = base.source;
    if (type != DateTime)
    {
        if (!_wtoi(base.text.c_str()) && base.text != L"0")
        {
            return false;
        }
        part.type = type;
        part.text = std::to_wstring(_wtoi(base.text.c_str()) + number);
        return true;
    }

    SYSTEMTIME time;
    if (!Parse(base.text, time) || unit >= key.size())
    {
        return false;
    }
    auto today = time.wDayOfWeek ? time.wDayOfWeek : 7;
    switch (key[unit])
    {
    case L'y':
        time = PlusMonths(time, number * 12);
        break;
    case L'M':
        time = PlusMonths(time, number);
        break;
    case L'x':
        time = Plus(time, 7 * Day * number);
        break;
    case L'd':
        time = Plus(time, Day * number);
        break;
    case L'h':
        time = Plus(time, Day / 24 * number);
        break;
    case L'm':
        time = Plus(time, 60 * Second * number);
        break;
    case L's':
        time = Plus(time, Second * number);
        break;
    case L'b':
        for (auto left = abs(number); left;)
        {
            time = Plus(time, number < 0 ? -Day : Day);
            left -= time.wDayOfWeek != 0 && time.wDayOfWeek != 6;
        }
        break;
    case L'w':
        time = Plus(time, Day * (_wtoi(key.c_str() + unit + 1) - today));
        break;
    case L'W':
    {
        auto days = _wtoi(key.c_str() + unit + 1) - today;
        if (key[at] == L'+')
        {
            number += days < 0 && !number;
            time = Plus(time, Day * (days + 7 * number));
        }
        else
        {
            number += days > 0 && !number;
            time = Plus(time, Day * (-days - 7 * number));
        }
        break;
    }
    default:
        return false;
    }
    part.type = DateTime;
    part.text = ToText(time, L's');
    return true;
}

/*++

Routine Description:

    The year, day or time that makes the whole template the next (f) or last (p) such date.

--*/

bool
Evaluator::Relative(Entity *entity,
                    std::wstring const &name,
                    std::wstring &value)
{
    auto next = name[0] == L'f';
    auto what = name.substr(1);
    if ((!next && name[0] != L'p') || (what != L"year" && what != L"day" && what != L"time"))
    {
        return false;
    }
    SYSTEMTIME time;
    std::wstring text;
    if (what == L"time")
    {
        if (entity->parts.size() != 1 || !entity->parts[0] || !Get(entity->parts[0], L"", text) ||
            !Parse(text, time))
        {
            return false;
        }
        if (time.wHour <= 11)
        {
            auto clock = time;
            time = DateOf(m_now);
            time.wHour = clock.wHour;
            time.wMinute = clock.wMinute;
            time.wSecond = clock.wSecond;
            auto wrong = next ? -1 : 1;
            while (Compare(time, m_now) == wrong)
            {
                time = Plus(time, next ? Day / 2 : -Day / 2);
            }
        }
        value = ToText(time, L'A');
        return true;
    }

    auto all = entity->Of().value;
    auto at = all.find(name);
    if (at == std::wstring::npos)
    {
        return false;
    }
    if (what == L"day")
    {
        auto end = all.find(L'T', at);
        if (end == std::wstring::npos || end - 1 < at)
        {
            return false;
        }
        all.replace(at, end - 1 - at, L"today");
        if (!Get(entity, all, text))
        {
            return false;
        }
        value.clear();
        if (!Parse(text, time))
        {
            return true;
        }
        time.wYear = m_now.wYear;
        time.wMonth = m_now.wMonth;
        time.wDay = m_now.wDay;
        if (Compare(time, m_now) == (next ? -1 : 1))
        {
            time = Plus(time, next ? Day : -Day);
        }
        value = ToText(time, L'B');
        return true;
    }

    all.replace(at, name.size(), what);
    if (!Get(entity, all, text))
    {
        return false;
    }
    auto today = DateOf(m_now);
    if (!Parse(text, time))
    {
        //
        // February 29 of a year without it: the next or last one may have it.
        //
        auto year = m_now.wYear + (next ? 1 : -1);
        if (text.rfind(m_names[L"year"] + L"-02-29", 0) != 0 || DaysIn(year, 2) != 29)
        {
            return false;
        }
        time = {};
        SetDate(year, 2, 29, time);
        auto good = next ? Compare(PlusMonths(m_now, 12), time) != -1
                         : Compare(m_now, PlusMonths(time, 12)) != 1;
        value = std::to_wstring(year);
        return good;
    }
    int year = time.wYear;
    if (Compare(DateOf(time), today) == (next ? -1 : 1))
    {
        year += next ? 1 : -1;
    }
    value = std::to_wstring(year);
    return true;
}

bool
Evaluator::Format(Entity *entity,
                  std::wstring const &value,
                  std::wstring const &type,
                  std::wstring const &format,
                  std::wstring &result)
{
    result.clear();
    if (value.empty())
    {
        return true;
    }
    if (type != DateTime || format.empty())
    {
        result = value;
        return format.empty() || (type != L"Int32" && type != L"int") || _wtoi(value.c_str()) ||
               value == L"0";
    }

    //
    // One date a year, as for a moving holiday.
    //
    SYSTEMTIME time;
    if ((entity->Of().flags & 0x10) && (format == L"fyear" || format == L"pyear"))
    {
        auto &dates = entity->Of().constants;
        if (format == L"fyear")
        {
            for (auto &date : dates)
            {
                if (Parse(date, time) && Compare(time, m_now) == 1)
                {
                    result = ToText(time, L's');
                    return true;
                }
            }
        }
        else
        {
            for (auto date = dates.rbegin(); date != dates.rend(); date++)
            {
                if (Parse(*date, time) && Compare(time, m_now) != 1)
                {
                    result = ToText(time, L's');
                    return true;
                }
            }
        }
        return false;
    }
    if (format.size() > 2 || !Parse(value, time))
    {
        return false;
    }
    if (format == L"AP" && time.wHour < 12)
    {
        time.wHour += 12;
    }
    result = ToText(time, format[0]);
    return true;
}

/*++

Routine Description:

    The text from one entity to another: _ is without the entity on that side, * with it.

--*/

bool
Evaluator::GetRange(Entity *entity,
                    std::wstring const &key,
                    Range &range)
{
    if (entity->range)
    {
        range = *entity->range;
        return true;
    }
    auto at = key.find_first_of(L"_*");
    if (at == std::wstring::npos)
    {
        return false;
    }
    auto second = at + 1 < key.size() && wcschr(L"_*", key[at + 1]) ? at + 1 : at;
    Part from, to;
    if (!Simple(entity, key.substr(0, at), false, from) ||
        !Simple(entity, key.substr(second + 1), false, to) || !from.source || !to.source)
    {
        return false;
    }
    range.start = from.source->first->start;
    range.from = from.source->at;
    if (key[at] == L'_')
    {
        range.start += from.source->Length();
        range.from += from.source->Groups();
    }
    range.length = to.source->first->start - range.start;
    range.to = to.source->at - 1;
    if (key[second] == L'*')
    {
        range.length += to.source->Length();
        range.to += to.source->Groups();
    }
    if (range.length < 0)
    {
        return false;
    }
    entity->range = std::make_unique<Range>(range);
    return true;
}

/*++

Routine Description:

    Which of the entities that count for a feature is meant by E0, E1, ...

--*/

Entity *
Evaluator::Nearest(Entity *entity,
                   size_t which)
{
    if (which >= entity->near_.size() || entity->near_[which].empty())
    {
        return nullptr;
    }
    int way = 1;
    size_t index = 0;
    for (auto &feature : entity->Of().features)
    {
        for (auto &near_ : feature.neighbours)
        {
            if (index++ == which)
            {
                way = near_.flags & 0xF;
            }
        }
    }
    auto distance = [entity](Entity *other)
    {
        if (entity->first->start + entity->Length() > other->first->start &&
            other->first->start + other->Length() > entity->first->start)
        {
            return 0;
        }
        return (std::min)(abs(other->first->group - entity->last->group - 1),
                          abs(other->first->group + other->Groups() - entity->first->group));
    };
    auto better = [&](Entity *a, Entity *b)
    {
        double first = a->score, second = b->score;
        auto near1 = distance(a), near2 = distance(b);
        if (way == 4)
        {
            first *= 1 / sqrt(near1 + 10.0);
            second *= 1 / sqrt(near2 + 10.0);
        }
        else if (way != 2 && near1 != near2)
        {
            return way == 8 ? near1 > near2 : near1 < near2;
        }
        if (Above(first, second) || Above(second, first))
        {
            return first > second;
        }
        if (way == 2 && near1 != near2)
        {
            return near1 < near2;
        }
        return a->Length() > b->Length();
    };
    auto best = entity->near_[which][0];
    for (auto each : entity->near_[which])
    {
        if (better(each, best))
        {
            best = each;
        }
    }
    return best;
}
} // namespace Recognizer
