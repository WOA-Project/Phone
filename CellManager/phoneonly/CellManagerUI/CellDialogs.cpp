/*++

Module Name:

    CellDialogs.cpp

Abstract:

    Presentation model for CCellManagerUiFactory, CCellARD, CellUxARD and
    EmergencyARD in Phone build 18362. The original resource assignments
    are documented in research/notes/ARDRESOURCES.md.

--*/

#include "CellDialogs.h"
#include <objbase.h>
#include <strsafe.h>
#include <algorithm>
#include <utility>

namespace PhoneDialogs
{
namespace
{
struct Resources
{
    UINT Title;
    UINT Body;
    UINT First;
    UINT Second;
};

//
// The resource IDs for each CellManagerArdType in order, starting at one.
// A zero in the last column denotes a single button.
//
constexpr Resources Texts[] =
{
    {101, 104, 105,   0}, {101, 102, 105,   0}, {101, 103, 105,   0},
    {106, 107, 108, 109}, {168, 169, 170,   0}, {171, 172, 173,   0},
    {150, 151, 152,   0}, {153, 154, 155,   0}, {156, 157, 158,   0},
    {159, 160, 161,   0}, {162, 163, 164,   0}, {165, 166, 167,   0},
    {111, 112, 113, 114}, {115, 116, 108, 109}, {120, 121, 122, 123},
    {175, 174, 114,   0}, {176, 177, 178, 179}, {180, 181, 182, 183},
    {190, 191, 192, 193}
};

constexpr size_t MaxText = 511;

//
// Some prompts share the type stored in the activation arguments even
// though the displayed text differs.
//
DWORD StoredType(DWORD type)
{
    return type == 15 ? 4 :
           type == 8  ? 7 :
                        type;
}

Action Kind(DWORD type, unsigned index)
{
    if (!index && (type == 4 || type == 13 || type == 15))
    {
        return Action::CellularSettings;
    }
    if (!index && (type == 7 || type == 8))
    {
        return Action::EmergencyDialer;
    }

    return Action::Reply;
}

//
// The three formatted resources have only %s inserts in source order.
// Copy the values as text. A friendly name may contain a percent sign.
//
HRESULT LoadText(
    HMODULE resources,
    UINT id,
    std::wstring& result,
    PCWSTR first = nullptr,
    PCWSTR second = nullptr)
{
    PCWSTR text = nullptr;
    const int count = LoadStringW(resources, id, reinterpret_cast<PWSTR>(&text), 0);
    if (!count || !text)
    {
        return HRESULT_FROM_WIN32(ERROR_RESOURCE_NAME_NOT_FOUND);
    }
    if (count > static_cast<int>(MaxText))
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    const std::wstring source(text, count);
    size_t position = 0;
    for (PCWSTR insert : {first, second})
    {
        if (!insert)
        {
            break;
        }

        const size_t marker = source.find(L"%s", position);
        if (marker == std::wstring::npos)
        {
            return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        }

        const size_t length = wcsnlen(insert, MaxText + 1);
        if (length > MaxText)
        {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        result.append(source, position, marker - position);
        result.append(insert, length);
        position = marker + 2;
    }

    result.append(source, position, std::wstring::npos);
    return result.size() <= MaxText ? S_OK : HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
}
}

HRESULT CreateCellDialog(
    HMODULE resources,
    DWORD type,
    PCWSTR first,
    PCWSTR second,
    REFGUID modem,
    Dialog& output)
try
{
    if (!resources || type < 1 || type > ARRAYSIZE(Texts))
    {
        return E_INVALIDARG;
    }

    const auto& row = Texts[type - 1];
    Dialog dialog;
    dialog.Modem = modem;
    dialog.Requested = type;
    dialog.Stored = StoredType(type);
    dialog.Count = row.Second ? 2 : 1;

    //
    // Use the slot-specific title only when both inserts are available.
    //
    const bool withSlot = (type == 4 || type == 15) && first && second;
    HRESULT hr = withSlot ?
        LoadText(resources, type == 4 ? 110 : 124, dialog.Title, first, second) :
        LoadText(resources, row.Title, dialog.Title);
    if (FAILED(hr))
    {
        return hr;
    }

    hr = LoadText(resources, row.Body, dialog.Body, type == 16 ? first : nullptr);
    if (FAILED(hr))
    {
        return hr;
    }

    WCHAR guid[39] = {};
    if (!StringFromGUID2(modem, guid, ARRAYSIZE(guid)))
    {
        return E_UNEXPECTED;
    }

    for (unsigned index = 0; index < dialog.Count; ++index)
    {
        auto& button = dialog.Buttons[index];
        hr = LoadText(resources, index ? row.Second : row.First, button.Text);
        if (FAILED(hr))
        {
            return hr;
        }

        button.Kind = Kind(type, index);
        if (button.Kind == Action::CellularSettings)
        {
            button.Arguments = L"ms-settings:network-cellular:";
        }
        else if (button.Kind == Action::EmergencyDialer)
        {
            button.Arguments = L"app://5B04B775-356B-4AA0-AAF8-6491FFEA5611/Dialer?Mode=1";
        }
        else
        {
            WCHAR argument[64];
            hr = StringCchPrintfW(
                argument, ARRAYSIZE(argument), L"%s;%lu;%u", guid, dialog.Stored, index);
            if (FAILED(hr))
            {
                return hr;
            }

            button.Arguments = argument;
        }
    }

    output = std::move(dialog);
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

DialogOwner::~DialogOwner()
{
    Stop();
}

DialogOwner::Entries::iterator DialogOwner::Find(ULONGLONG id)
{
    return std::find_if(m_pending.begin(), m_pending.end(), [id](const Pending& p)
    {
        return p.Id == id;
    });
}

HRESULT DialogOwner::Present(Entries::iterator it)
{
    //
    // Show may call Closed synchronously. Take a copy before the display
    // can remove the pending entry and invalidate its strings.
    //
    const ULONGLONG id = it->Id;
    HRESULT hr;

    try
    {
        const Dialog local = it->Item;
        it->Visible = true;
        hr = m_display.Show(id, local);
    }
    catch (const std::bad_alloc&)
    {
        hr = E_OUTOFMEMORY;
    }

    if (hr != S_OK)
    {
        Closed(id);
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    return S_OK;
}

HRESULT DialogOwner::Launch(const Dialog& dialog, LONG64 context, ULONGLONG& id)
{
    id = 0;
    if (m_stopped || m_last == MAXULONGLONG)
    {
        return E_UNEXPECTED;
    }

    if (dialog.Requested < 1 || dialog.Requested > ARRAYSIZE(Texts) ||
        dialog.Stored != StoredType(dialog.Requested) ||
        dialog.Count != (Texts[dialog.Requested - 1].Second ? 2u : 1u))
    {
        return E_INVALIDARG;
    }

    for (unsigned index = 0; index < dialog.Count; ++index)
    {
        if (dialog.Buttons[index].Kind != Kind(dialog.Requested, index))
        {
            return E_INVALIDARG;
        }
    }

    try
    {
        m_pending.push_back({++m_last, context, false, dialog});
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }

    id = m_last;
    if (!m_ready)
    {
        return S_OK;
    }

    const HRESULT hr = Present(std::prev(m_pending.end()));
    if (FAILED(hr))
    {
        id = 0;
    }
    return hr;
}

HRESULT DialogOwner::ShellReady(bool ready)
{
    if (m_stopped)
    {
        return E_UNEXPECTED;
    }

    m_ready = ready;
    HRESULT result = S_OK;
    while (m_ready)
    {
        auto it = std::find_if(m_pending.begin(), m_pending.end(), [](const Pending& p)
        {
            return !p.Visible;
        });
        if (it == m_pending.end())
        {
            break;
        }

        const HRESULT hr = Present(it);
        if (FAILED(hr) && SUCCEEDED(result))
        {
            result = hr;
        }
    }
    return result;
}

HRESULT DialogOwner::Dismiss(ULONGLONG id)
{
    auto it = Find(id);
    if (it == m_pending.end())
    {
        return S_FALSE;
    }

    const bool visible = it->Visible;
    m_pending.erase(it);
    return visible ? m_display.Dismiss(id) : S_OK;
}

HRESULT DialogOwner::Closed(ULONGLONG id)
{
    auto it = Find(id);
    if (it == m_pending.end())
    {
        return S_FALSE;
    }

    m_pending.erase(it);
    return S_OK;
}

HRESULT DialogOwner::Select(ULONGLONG id, unsigned index, Selection& result)
{
    auto it = Find(id);
    if (it == m_pending.end() || !it->Visible || m_stopped)
    {
        return S_FALSE;
    }

    const auto& item = it->Item;
    if (index >= item.Count)
    {
        return E_INVALIDARG;
    }

    result = {item.Modem, item.Requested, item.Stored, it->Context, index,
              item.Buttons[index].Kind};
    m_pending.erase(it);
    return S_OK;
}

void DialogOwner::Stop()
{
    if (m_stopped)
    {
        return;
    }

    m_stopped = true;
    m_ready = false;

    while (!m_pending.empty())
    {
        Dismiss(m_pending.front().Id);
    }
}
}
