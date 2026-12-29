/*++

Module Name:

    Accumulator.h

Abstract:

    The two input paths of CallsPresenters. Restoring a dial string scans a
    fixed number of input characters. Pasting inserts each character at the
    cursor until the destination fills.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

#include <string>

namespace CallsApp
{
namespace Accumulator
{
//
// The last element of the original 256-character buffer holds the terminator.
//
constexpr size_t MaxLength = 255;

inline bool
Accepts(wchar_t key,
        std::wstring const &number,
        size_t cursor)
{
    if (cursor > number.size())
    {
        return false;
    }

    if (key == L'+')
    {
        return !cursor || number[cursor - 1] == L'#' || number[cursor - 1] == L'*';
    }

    return (key >= L'0' && key <= L'9') || key == L'*' || key == L'#';
}

//
// The hold handler tests '+' before passing the key to the ordinary handler.
// A hold in the middle of a number can therefore insert a literal zero.
//
inline bool
UsePlus(std::wstring const &key,
        std::wstring const &number,
        size_t cursor)
{
    return key == L"0" && Accepts(L'+', number, cursor);
}

inline bool
Insert(std::wstring &number,
       size_t &cursor,
       std::wstring const &text)
{
    size_t start = cursor;

    for (auto key : text)
    {
        if (!key || number.size() >= MaxLength)
        {
            break;
        }

        if (Accepts(key, number, cursor))
        {
            number.insert(cursor, 1, key);
            ++cursor;
        }
    }

    return cursor != start;
}

inline std::wstring
Restore(std::wstring const &text)
{
    std::wstring number;
    size_t cursor = 0;

    Insert(number, cursor, text.substr(0, MaxLength));
    return number;
}

//
// CallsCore offers Paste only on an empty dial pad. The presenter checks
// the first 255 source characters for any valid key, then processes the
// complete string on Paste. Retain only the part that would be inserted.
//
inline std::wstring
PasteNumber(std::wstring const &text)
{
    std::wstring number;

    for (size_t i = 0; i < MaxLength && i < text.size() && text[i]; ++i)
    {
        if (Accepts(text[i], number, 0))
        {
            size_t cursor = 0;
            Insert(number, cursor, text);
            return number;
        }
    }

    return {};
}

} // namespace Accumulator
} // namespace CallsApp
