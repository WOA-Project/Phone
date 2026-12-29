/*++

Module Name:

    TileSettings.h

Abstract:

    Read and maintain the original tile mapping under the app's local
    settings container. The caller owns the line snapshot and decides
    when the notification manager would refresh it.

Environment:

    Windows Runtime app, ARM64 (C++/CX).

--*/

#pragma once

#include <collection.h>
#include <functional>
#include "TileMapping.h"

namespace CallsApp
{
namespace Tiles
{

using Windows::Data::Json::JsonArray;
using Windows::Data::Json::JsonValue;
using Windows::Storage::ApplicationDataContainer;
using Windows::Storage::ApplicationDataCreateDisposition;

inline bool
ReadLineIds(ApplicationDataContainer ^tiles,
            Platform::String ^tile,
            Lines &ids)
{
    auto key = ref new Platform::String(LineIds);
    auto children = tiles->Containers;
    if (!children->HasKey(tile))
    {
        return true;
    }

    auto values = children->Lookup(tile)->Values;
    if (!values->HasKey(key))
    {
        return true;
    }

    auto text = safe_cast<Platform::String ^>(values->Lookup(key));
    if (!text || text->IsEmpty())
    {
        return true;
    }

    auto array = JsonArray::Parse(text);
    for (unsigned index = 0; index < array->Size; ++index)
    {
        auto item = array->GetStringAt(index);
        GUID id{};

        if (!item || !DecodeLineId(std::wstring(item->Data(), item->Length()), id))
        {
            return false;
        }

        ids.push_back(id);
    }

    return true;
}

/*++

Routine Description:

    Read the primary and secondary lists before publishing either one.
    A missing container is a first launch. A malformed stored value is
    reported to the caller without replacing an earlier mapping.

--*/

inline bool
ReadMapping(ApplicationDataContainer ^local,
            Mapping &mapping)
{
    if (!local)
    {
        return false;
    }

    try
    {
        Mapping result;
        auto key = ref new Platform::String(Containers);
        auto children = local->Containers;

        if (children->HasKey(key))
        {
            auto tiles = children->Lookup(key);
            if (!ReadLineIds(tiles, ref new Platform::String(Primary), result.primary) ||
                !ReadLineIds(tiles, ref new Platform::String(Secondary), result.secondary))
            {
                return false;
            }
        }

        mapping = std::move(result);
        return true;
    }
    catch (Platform::Exception ^)
    {
        return false;
    }
}

inline Platform::String ^
EncodeLineIds(Lines const &ids)
{
    auto array = ref new JsonArray();
    for (auto const &id : ids)
    {
        std::wstring text;
        if (!EncodeLineId(id, text))
        {
            return nullptr;
        }

        auto value = ref new Platform::String(text.c_str());
        array->Append(JsonValue::CreateStringValue(value));
    }

    return array->Stringify();
}

class LineIdsChange
{
  public:
    LineIdsChange(ApplicationDataContainer ^tile,
                  Platform::String ^next) :
        m_tile(tile), m_key(ref new Platform::String(LineIds)), m_next(next)
    {
        auto values = m_tile->Values;
        m_present = values->HasKey(m_key);
        if (m_present)
        {
            m_previous = safe_cast<Platform::String ^>(values->Lookup(m_key));
        }
    }

    bool
    Write()
    {
        try
        {
            auto values = m_tile->Values;
            if (values->HasKey(m_key) != m_present ||
                (m_present && safe_cast<Platform::String ^>(values->Lookup(m_key)) != m_previous))
            {
                return false;
            }

            if (!m_present || m_previous != m_next)
            {
                values->Insert(m_key, m_next);
                m_changed = true;
            }

            return true;
        }
        catch (Platform::Exception ^)
        {
            return false;
        }
    }

    void
    Restore()
    {
        if (!m_changed)
        {
            return;
        }

        try
        {
            auto values = m_tile->Values;
            if (!values->HasKey(m_key) ||
                safe_cast<Platform::String ^>(values->Lookup(m_key)) != m_next)
            {
                return;
            }

            if (m_present)
            {
                values->Insert(m_key, m_previous);
            }
            else
            {
                values->Remove(m_key);
            }
        }
        catch (Platform::Exception ^)
        {
            //
            // The mapping remains unpublished. Retry from a fresh read.
            //
        }
    }

  private:
    ApplicationDataContainer ^m_tile;
    Platform::String ^m_key;
    Platform::String ^m_next;
    Platform::String ^m_previous;
    bool m_present = false;
    bool m_changed = false;
};

/*++

Routine Description:

    Initialize an empty primary mapping or refresh both mappings after
    a link or line change. Only the two LineIds values belong to this
    operation. Leave the caller's mapping untouched on failure.

--*/

template <typename LineType>
bool
RefreshMapping(ApplicationDataContainer ^local,
               std::vector<LineType> const &lines,
               bool linked,
               Update reason,
               std::function<bool()> const &stable,
               Mapping &mapping)
{
    Mapping current;
    if (!stable() || !ReadMapping(local, current))
    {
        return false;
    }

    auto result = BuildMapping(lines, linked);
    if (SameMapping(current, result))
    {
        mapping = std::move(current);
        return true;
    }

    if (!ShouldRebuild(current, reason))
    {
        return false;
    }

    try
    {
        auto first = EncodeLineIds(result.primary);
        auto second = EncodeLineIds(result.secondary);
        if (!first || !second || !stable())
        {
            return false;
        }

        auto disposition = ApplicationDataCreateDisposition::Always;
        auto tiles = local->CreateContainer(ref new Platform::String(Containers), disposition);
        auto primary = tiles->CreateContainer(ref new Platform::String(Primary), disposition);
        auto secondary = tiles->CreateContainer(ref new Platform::String(Secondary), disposition);

        LineIdsChange primaryChange(primary, first);
        LineIdsChange secondaryChange(secondary, second);
        Mapping observed;
        if (!ReadMapping(local, observed) || !SameMapping(current, observed) ||
            !SavePair(primaryChange, secondaryChange, stable))
        {
            return false;
        }

        mapping = std::move(result);
        return true;
    }
    catch (Platform::Exception ^)
    {
        return false;
    }
}

} // namespace Tiles
} // namespace CallsApp
