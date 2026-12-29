/*++

Module Name:

    Text.h

Abstract:

    A string and a list of strings that say when memory runs out instead of throwing. The original
    used the ones of its shell library.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <stdarg.h>
#include <hstring.h>

class Text
{
public:
    Text();
    ~Text();
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;

    bool Assign(PCWSTR text);
    bool Assign(PCWSTR text, size_t length);
    bool Assign(const Text &other);
    bool Append(PCWSTR text);
    bool Append(PCWSTR text, size_t length);
    void Clear();
    void Swap(Text &other);

    //
    // Room for that many characters. The text in it stays.
    //
    bool Reserve(size_t length);

    //
    // For functions that fill a buffer of Capacity() + 1 characters. ReleaseBuffer finds the new end.
    //
    PWSTR Buffer();
    size_t Capacity() const;
    void ReleaseBuffer();

    HRESULT Format(PCWSTR format, ...);
    HRESULT FormatV(PCWSTR format, va_list arguments);
    HRESULT CopyTo(HSTRING *text) const;

    PCWSTR Get() const { return m_text; }
    size_t Length() const { return m_length; }
    bool IsEmpty() const { return m_length == 0; }

private:
    static const size_t InlineLength = 7;

    PWSTR m_text;
    size_t m_length;
    size_t m_capacity;
    WCHAR m_inline[InlineLength + 1];
};

class TextList
{
public:
    struct Node
    {
        Node *Next;
        Node *Previous;
        Text Value;
    };

    TextList();
    ~TextList();
    TextList(const TextList&) = delete;
    TextList& operator=(const TextList&) = delete;

    bool Append(const Text &text);

    //
    // Leaves the list as it was if memory runs out
    //
    bool Assign(const TextList &other);
    void Clear();

    const Node *First() const { return m_first; }
    size_t Count() const { return m_count; }

private:
    Node *m_first;
    Node *m_last;
    size_t m_count;
};
