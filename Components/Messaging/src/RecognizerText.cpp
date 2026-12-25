/*++

Module Name:

    RecognizerText.cpp

Abstract:

    Cuts a text into the tokens the models work with: the parts between spaces, the same without
    the signs around them, the words in them and every other sign.

Environment:

    Any program, plain C++

--*/

#include "RecognizerModel.h"
#include <cwctype>

namespace Recognizer
{
namespace
{
struct Piece
{
    int from;
    int to;
};

bool
IsWordLetter(wchar_t letter)
{
    return letter == L'_' || iswalnum(letter) || (letter > 0xFF && !iswpunct(letter));
}

//
// Letters above 0xFF stand alone, as in Chinese.
//
std::vector<Piece>
CutAtSpaces(std::wstring const &text)
{
    std::vector<Piece> pieces;
    int from = -1;
    auto finish = [&](int to)
    {
        if (from >= 0)
        {
            pieces.push_back({from, to});
            from = -1;
        }
    };
    for (int i = 0; i < static_cast<int>(text.size()); i++)
    {
        auto letter = text[i];
        if (iswspace(letter) || letter == 0xFEFF)
        {
            finish(i);
        }
        else if (letter <= 0xFF)
        {
            from = from < 0 ? i : from;
        }
        else
        {
            finish(i);
            auto pair = IS_HIGH_SURROGATE(letter) && i + 1 < static_cast<int>(text.size()) &&
                        IS_LOW_SURROGATE(text[i + 1]);
            pieces.push_back({i, i + (pair ? 2 : 1)});
            i += pair;
        }
    }
    finish(static_cast<int>(text.size()));
    return pieces;
}

class Cutter
{
  public:
    Cutter(Model const &model,
           std::wstring const &text)
        : m_model(model), m_text(text)
    {
    }

    std::vector<Token> Run();

  private:
    void Add(int from,
             int to,
             int type);
    void Cut(Piece piece,
             bool nested);
    std::vector<Token> Split(Token const &token,
                             bool nested,
                             bool &replaces) const;

    Model const &m_model;
    std::wstring const &m_text;
    std::vector<Token> m_tokens;
    size_t m_last = 0;
};

void
Cutter::Add(int from,
            int to,
            int type)
{
    if (!(m_model.tokenTypes & type))
    {
        return;
    }

    //
    // The same part as the one before is not a token of its own.
    //
    if (m_last < m_tokens.size() && m_tokens[m_last].start == from && m_tokens[m_last].End() == to)
    {
        m_tokens[m_last].types |= type;
        return;
    }
    m_last = m_tokens.size();
    m_tokens.push_back({from, 0, m_text.substr(from, to - from), type});
}

std::vector<Token>
Cutter::Split(Token const &token,
              bool nested,
              bool &replaces) const
{
    std::vector<Token> parts;
    for (auto &[type, splitter] : m_model.splitters)
    {
        auto length = static_cast<int>(token.text.size());
        if (!(token.types & type) || (m_model.tokenTypes & splitter.type) != splitter.type ||
            (nested && !splitter.nested) ||
            (token.types & splitter.baseType) != splitter.baseType || length < splitter.shortest ||
            (splitter.longest && length > splitter.longest) ||
            (!splitter.filter.text.empty() && !splitter.filter.Matches(token.text)))
        {
            continue;
        }
        replaces = replaces || splitter.replaces;
        std::wsmatch found;
        if (splitter.split.text.empty())
        {
            parts.push_back({token.start, 0, token.text, splitter.type});
        }
        else if (std::regex_search(token.text, found, splitter.split.Get()))
        {
            auto at = token.start;
            for (auto &part : {found.prefix().str(), found.str(), found.suffix().str()})
            {
                if (!part.empty())
                {
                    parts.push_back({at, 0, part, splitter.type});
                }
                at += static_cast<int>(part.size());
            }
        }
    }
    return parts;
}

void
Cutter::Cut(Piece piece,
            bool nested)
{
    auto [from, to] = piece;
    while (from < to && !IsWordLetter(m_text[from]))
    {
        from++;
    }
    while (to > from && !IsWordLetter(m_text[to - 1]))
    {
        to--;
    }
    Add(piece.from, piece.to, TokenRaw);
    if (from < to)
    {
        Add(from, to, TokenTrimmed);
    }
    for (int i = from; i < to;)
    {
        auto end = i;
        while (end < to && IsWordLetter(m_text[end]))
        {
            end++;
        }
        if (end > i)
        {
            Add(i, end, TokenSplit);
        }
        i = end + (end == i);
    }
    for (int i = piece.from; i < piece.to; i++)
    {
        if (!IsWordLetter(m_text[i]))
        {
            Add(i, i + 1, TokenPunctuation);
        }
    }
    if (nested || from >= to)
    {
        return;
    }
    for (size_t i = 0, count = m_tokens.size(); i < count; i++)
    {
        auto replaces = false;
        auto token = m_tokens[i];
        for (auto &part : Split(token, nested, replaces))
        {
            if (part.start == token.start && part.text.size() == token.text.size())
            {
                replaces = false;
                m_tokens[i].types |= part.types;
            }
            else if (replaces)
            {
                replaces = false;
                m_tokens[i] = part;
                m_last = i;
            }
            else
            {
                m_last = m_tokens.size();
                m_tokens.push_back(part);
            }
            Cut({part.start, part.End()}, true);
        }
    }
}

std::vector<Token>
Cutter::Run()
{
    std::vector<Token> all;
    int group = 0;
    for (auto piece : CutAtSpaces(m_text))
    {
        m_tokens.clear();
        Cut(piece, false);
        std::stable_sort(m_tokens.begin(), m_tokens.end(),
                         [](Token const &a, Token const &b)
                         {
                             return a.start != b.start ? a.start < b.start
                                                       : a.text.size() < b.text.size();
                         });
        auto first = all.size();
        for (auto &token : m_tokens)
        {
            if (all.size() > first && all.back().start == token.start)
            {
                if (all.back().text.size() == token.text.size())
                {
                    all.back().types |= token.types;
                    continue;
                }
            }
            else if (all.size() > first)
            {
                group++;
            }
            token.group = group;
            all.push_back(std::move(token));
        }
        group++;

        //
        // Only spaces up to the end of the line?
        //
        if (all.size() > first && (m_model.tokenTypes & TokenEndOfLine))
        {
            for (auto i = static_cast<size_t>(all.back().End());
                 i < m_text.size() && iswspace(m_text[i]); i++)
            {
                if (m_text[i] == L'\r' || m_text[i] == L'\n')
                {
                    all.back().types |= TokenEndOfLine;
                    break;
                }
            }
        }
    }
    return all;
}
} // namespace

std::vector<Token>
Tokenize(Model const &model,
         std::wstring const &text)
{
    return Cutter(model, text).Run();
}

std::wstring
Value::Text() const
{
    std::wstring text;
    for (auto token : tokens)
    {
        if (!text.empty() && (flags & 8))
        {
            text += L' ';
        }
        text += token->text;
    }
    return text;
}
} // namespace Recognizer
