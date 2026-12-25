/*++

Module Name:

    Search.cpp

Abstract:

    Finds people by digits, names and pinyin.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"

namespace CallsApp
{
static wchar_t
Lower(wchar_t c)
{
    return static_cast<wchar_t>(towlower(c));
}

/*++

Routine Description:

    Position of the digits in a formatted number, whatever stands between them.

--*/

bool
FindDigits(std::wstring const &number,
           std::wstring const &digits,
           size_t &begin,
           size_t &end)
{
    if (digits.empty())
    {
        return false;
    }
    for (begin = 0; begin < number.size(); begin++)
    {
        if (number[begin] != digits[0])
        {
            continue;
        }
        size_t found = 0;
        for (end = begin; end < number.size() && found < digits.size(); end++)
        {
            if (number[end] == digits[found])
            {
                found++;
            }
            else if (wcschr(L"0123456789+*#", number[end]))
            {
                break;
            }
        }
        if (found == digits.size())
        {
            return true;
        }
    }
    return false;
}

static wchar_t
KeyOf(wchar_t c)
{
    //
    // Letters with marks count as their base letter.
    //
    wchar_t parts[8];
    if (FoldStringW(MAP_COMPOSITE, &c, 1, parts, 8) > 0)
    {
        c = parts[0];
    }
    c = Lower(c);
    if (iswdigit(c))
    {
        return c;
    }
    return c >= L'a' && c <= L'z' ? L"22233344455566677778889999"[c - L'a'] : 0;
}

/*++

Routine Description:

    Every digit is the next letter of a word, or the first one of a later word.

--*/

static bool
FindNameFrom(std::wstring const &name,
             std::wstring const &digits,
             size_t at,
             size_t digit,
             std::vector<bool> &found)
{
    if (digit == digits.size())
    {
        return true;
    }
    auto starts = [&](size_t i) { return KeyOf(name[i]) && (i == 0 || !iswalnum(name[i - 1])); };
    if (digit && at < name.size() && KeyOf(name[at]) == digits[digit])
    {
        found[at] = true;
        if (FindNameFrom(name, digits, at + 1, digit + 1, found))
        {
            return true;
        }
        found[at] = false;
    }
    for (auto i = at; i < name.size(); i++)
    {
        if ((digit && i == at) || !starts(i) || KeyOf(name[i]) != digits[digit])
        {
            continue;
        }
        found[i] = true;
        if (FindNameFrom(name, digits, i + 1, digit + 1, found))
        {
            return true;
        }
        found[i] = false;
    }
    return false;
}

//
// How Chinese characters are read: the table of Windows that UserDataLanguageUtil.dll uses, sorted
// by character.
//
struct Reading
{
    wchar_t character;
    char letters[6];
};

static std::vector<Reading>
LoadReadings()
{
    std::vector<Reading> all;
    wchar_t folder[MAX_PATH];
    if (!GetSystemDirectoryW(folder, MAX_PATH))
    {
        return all;
    }
    auto file = CreateFile2((std::wstring(folder) + L"\\CHS_Singlechar_PinYin.dat").c_str(),
                            GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return all;
    }
    LARGE_INTEGER size;
    DWORD read = 0;
    if (GetFileSizeEx(file, &size) && size.QuadPart < 0x1000000)
    {
        all.resize(static_cast<size_t>(size.QuadPart) / sizeof(Reading));
        if (!ReadFile(file, all.data(), static_cast<DWORD>(all.size() * sizeof(Reading)), &read,
                      nullptr))
        {
            read = 0;
        }
        all.resize(read / sizeof(Reading));
    }
    CloseHandle(file);
    return all;
}

/*++

Routine Description:

    Matches the name as it is read. Like the original, only the first three characters with
    several readings are varied.

--*/

static bool
FindPinyin(std::wstring const &name,
           std::wstring const &digits,
           std::vector<bool> &found)
{
    if (std::none_of(name.begin(), name.end(), [](wchar_t c) { return c >= 0x3007; }))
    {
        return false;
    }
    static auto const readings = LoadReadings();
    typedef std::vector<Reading>::const_iterator Place;
    std::vector<std::pair<Place, Place>> of;
    size_t varied = 0, variants = 1;
    for (auto c : name)
    {
        auto range = std::equal_range(readings.begin(), readings.end(), Reading{c},
                                      [](Reading const &a, Reading const &b)
                                      { return a.character < b.character; });
        auto count = static_cast<size_t>(range.second - range.first);
        if (count > 1 && varied++ < 3)
        {
            variants *= count;
        }
        else if (count > 1)
        {
            range.second = range.first + 1;
        }
        of.push_back(range);
    }
    for (size_t variant = 0; variant < variants; variant++)
    {
        std::wstring text;
        std::vector<size_t> from; // the character each letter stands for
        auto add = [&](wchar_t c, size_t i)
        {
            text.push_back(c);
            from.push_back(i);
        };
        auto rest = variant;
        for (size_t i = 0; i < name.size(); i++)
        {
            auto count = static_cast<size_t>(of[i].second - of[i].first);
            if (!count)
            {
                add(name[i], i);
                continue;
            }
            auto &reading = of[i].first[rest % count];
            rest /= count;
            add(L' ', i);
            for (auto letter : reading.letters)
            {
                if (letter)
                {
                    add(letter, i);
                }
            }
            add(L' ', i);
        }
        std::vector<bool> inText(text.size(), false);
        if (!FindNameFrom(text, digits, 0, 0, inText))
        {
            continue;
        }
        for (size_t i = 0; i < text.size(); i++)
        {
            if (inText[i])
            {
                found[from[i]] = true;
            }
        }
        return true;
    }
    return false;
}

bool
FindName(std::wstring const &name,
         std::wstring const &digits,
         std::vector<bool> &found)
{
    found.assign(name.size(), false);
    if (digits.empty() || digits.find_first_of(L"+*#") != std::wstring::npos)
    {
        return false;
    }
    return FindNameFrom(name, digits, 0, 0, found) || FindPinyin(name, digits, found);
}

RichText ^
Marked(std::wstring const &text,
       std::vector<bool> const &found)
{
    std::vector<TextSection> parts;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (parts.empty() || parts.back().highlighted != found[i])
        {
            parts.push_back({L"", found[i]});
        }
        parts.back().text += text[i];
    }
    return ref new RichText(parts);
}

bool
FindText(std::wstring const &text,
         std::wstring const &filter,
         size_t &begin,
         size_t &end)
{
    if (filter.empty())
    {
        return false;
    }
    for (begin = 0; begin + filter.size() <= text.size(); begin++)
    {
        if (begin && iswalnum(text[begin - 1]))
        {
            continue;
        }
        size_t i = 0;
        while (i < filter.size() && Lower(text[begin + i]) == Lower(filter[i]))
        {
            i++;
        }
        if (i == filter.size())
        {
            end = begin + i;
            return true;
        }
    }
    return FindDigits(text, OnlyDigits(filter), begin, end) &&
           OnlyDigits(filter).size() * 2 > filter.size();
}

RichText ^
Highlight(std::wstring const &text,
          std::wstring const &filter)
{
    std::vector<bool> found(text.size(), false);
    size_t begin, end;
    if (FindText(text, filter, begin, end))
    {
        std::fill(found.begin() + begin, found.begin() + end, true);
    }
    return Marked(text, found);
}

} // namespace CallsApp
