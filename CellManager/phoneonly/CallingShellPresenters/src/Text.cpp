/*++

Module Name:

    Text.cpp

Abstract:

    A string and a list of strings that say when memory runs out instead of throwing

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <winstring.h>
#include <new>
#include <utility>
#include "Text.h"

Text::Text() : m_text(m_inline), m_length(0), m_capacity(InlineLength), m_inline()
{
}

Text::~Text()
{
    if (m_text != m_inline)
    {
        free(m_text);
    }
}

bool Text::Reserve(size_t length)
{
    if (length <= m_capacity)
    {
        return true;
    }
    if (length > SIZE_MAX / sizeof(WCHAR) / 2)
    {
        return false;
    }

    size_t capacity = max(length, m_capacity * 2);
    PWSTR text = static_cast<PWSTR>(malloc((capacity + 1) * sizeof(WCHAR)));
    if (text == nullptr)
    {
        return false;
    }
    memcpy(text, m_text, (m_length + 1) * sizeof(WCHAR));
    if (m_text != m_inline)
    {
        free(m_text);
    }
    m_text = text;
    m_capacity = capacity;
    return true;
}

bool Text::Assign(PCWSTR text)
{
    return Assign(text, text != nullptr ? wcslen(text) : 0);
}

//
// text may be a part of this one
//
bool Text::Assign(PCWSTR text, size_t length)
{
    if (length > m_capacity)
    {
        Text other;
        if (!other.Reserve(length))
        {
            return false;
        }
        memcpy(other.m_text, text, length * sizeof(WCHAR));
        other.m_text[length] = L'\0';
        other.m_length = length;
        Swap(other);
        return true;
    }
    if (length != 0)
    {
        memmove(m_text, text, length * sizeof(WCHAR));
    }
    m_text[length] = L'\0';
    m_length = length;
    return true;
}

bool Text::Assign(const Text &other)
{
    return Assign(other.m_text, other.m_length);
}

bool Text::Append(PCWSTR text)
{
    return Append(text, text != nullptr ? wcslen(text) : 0);
}

bool Text::Append(PCWSTR text, size_t length)
{
    if (length == 0)
    {
        return true;
    }

    //
    // The text to append may be in the buffer that Reserve gives back
    //
    bool isOwn = text >= m_text && text <= m_text + m_length;
    size_t offset = isOwn ? static_cast<size_t>(text - m_text) : 0;
    if (length > SIZE_MAX - m_length || !Reserve(m_length + length))
    {
        return false;
    }
    memmove(m_text + m_length, isOwn ? m_text + offset : text, length * sizeof(WCHAR));
    m_length += length;
    m_text[m_length] = L'\0';
    return true;
}

void Text::Clear()
{
    m_text[0] = L'\0';
    m_length = 0;
}

void Text::Swap(Text &other)
{
    bool isInline = m_text == m_inline;
    bool isOtherInline = other.m_text == other.m_inline;
    std::swap(m_text, other.m_text);
    std::swap(m_length, other.m_length);
    std::swap(m_capacity, other.m_capacity);
    std::swap(m_inline, other.m_inline);
    if (isInline)
    {
        other.m_text = other.m_inline;
    }
    if (isOtherInline)
    {
        m_text = m_inline;
    }
}

PWSTR Text::Buffer()
{
    return m_text;
}

size_t Text::Capacity() const
{
    return m_capacity;
}

void Text::ReleaseBuffer()
{
    m_text[m_capacity] = L'\0';
    m_length = wcslen(m_text);
}

HRESULT Text::Format(PCWSTR format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    HRESULT hr = FormatV(format, arguments);
    va_end(arguments);
    return hr;
}

//
// The buffer grows until the text fits. The arguments must not be a part of this text.
//
HRESULT Text::FormatV(PCWSTR format, va_list arguments)
{
    Clear();
    for (;;)
    {
        va_list copy;
        va_copy(copy, arguments);
        errno = 0;
        int length = _vsnwprintf_s(m_text, m_capacity + 1, _TRUNCATE, format, copy);
        int error = errno;
        va_end(copy);
        if (length >= 0)
        {
            m_length = static_cast<size_t>(length);
            return S_OK;
        }
        Clear();
        if (error != 0 && error != ERANGE)
        {
            return E_INVALIDARG;
        }
        if (!Reserve(m_capacity * 2))
        {
            return E_OUTOFMEMORY;
        }
    }
}

HRESULT Text::CopyTo(HSTRING *text) const
{
    if (m_length > UINT32_MAX)
    {
        return E_INVALIDARG;
    }
    return WindowsCreateString(m_text, static_cast<UINT32>(m_length), text);
}

TextList::TextList() : m_first(nullptr), m_last(nullptr), m_count(0)
{
}

TextList::~TextList()
{
    Clear();
}

bool TextList::Append(const Text &text)
{
    Node *node = new (std::nothrow) Node();
    if (node == nullptr)
    {
        return false;
    }
    if (!node->Value.Assign(text))
    {
        delete node;
        return false;
    }
    node->Previous = m_last;
    if (m_last != nullptr)
    {
        m_last->Next = node;
    }
    else
    {
        m_first = node;
    }
    m_last = node;
    m_count++;
    return true;
}

bool TextList::Assign(const TextList &other)
{
    TextList copy;
    for (const Node *node = other.m_first; node != nullptr; node = node->Next)
    {
        if (!copy.Append(node->Value))
        {
            return false;
        }
    }
    std::swap(m_first, copy.m_first);
    std::swap(m_last, copy.m_last);
    std::swap(m_count, copy.m_count);
    return true;
}

void TextList::Clear()
{
    while (m_first != nullptr)
    {
        Node *next = m_first->Next;
        delete m_first;
        m_first = next;
    }
    m_last = nullptr;
    m_count = 0;
}
