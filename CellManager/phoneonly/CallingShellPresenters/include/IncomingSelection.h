/*++

Module Name:

    IncomingSelection.h

Abstract:

    Associates a text reply or a reminder with the incoming call for which
    the user opened the picker.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <cstring>
#include <utility>
#include "Text.h"

namespace Calling
{
enum class Reply
{
    None,
    Text,
    Custom,
    Reminder
};

//
// A provider can update a call in place. Save the number, line and caller
// status when the picker opens so a later callback cannot redirect a reply.
//
struct ReplyTarget
{
    Text number;
    GUID line = {};
    bool available = false;
    bool blocked = false;

    template<class Call>
    bool Read(Call *call, bool forText)
    {
        if (!call || FAILED(call->GetNumber(&number)))
        {
            return false;
        }

        line = call->GetLine();
        available = call->IsCallerIdAvailable() != FALSE;
        blocked = call->IsBlocked() != FALSE;

        return !forText || (available && !blocked && !number.IsEmpty());
    }

    bool Address(const GUID& id, const Text& other) const
    {
        return line == id &&
               number.Length() == other.Length() &&
               !std::memcmp(number.Get(), other.Get(), number.Length() * sizeof(WCHAR));
    }

    template<class Call>
    bool Matches(Call *call, bool forText) const
    {
        ReplyTarget current;

        return current.Read(call, forText) &&
               available == current.available &&
               blocked == current.blocked &&
               Address(current.line, current.number);
    }

    void Swap(ReplyTarget& other)
    {
        number.Swap(other.number);
        std::swap(line, other.line);
        std::swap(available, other.available);
        std::swap(blocked, other.blocked);
    }

    void Reset()
    {
        ReplyTarget empty;
        Swap(empty);
    }
};

//
// The two lists share an event sink. Accept a selection only when the owner
// and the visible list identify a single picker.
//
inline Reply Selection(
    bool custom,
    const void *shown,
    const void *textOwner,
    const void *timeOwner,
    bool textVisible,
    bool timeVisible)
{
    if (shown && textOwner == shown && !timeOwner && !timeVisible)
    {
        //
        // With no presets the text presenter calls OnCustom without showing
        // the list.
        //
        if (custom)
        {
            return Reply::Custom;
        }

        if (textVisible)
        {
            return Reply::Text;
        }
    }

    if (shown && timeOwner == shown && !textOwner && timeVisible && !textVisible && !custom)
    {
        return Reply::Reminder;
    }

    return Reply::None;
}

inline bool InRoster(
    const void *call,
    const void *first,
    const void *second,
    bool incoming,
    bool stopped)
{
    return !stopped && call && incoming && (call == first || call == second);
}

//
// Opening the composer or showing a status message can dispatch another
// incoming call. Check the original call again before dismissing it.
//
template<class Valid, class Act, class Ignore>
HRESULT FinishSelection(Reply reply, Valid valid, Act act, Ignore ignore)
{
    if (reply == Reply::None || !valid())
    {
        return S_FALSE;
    }

    HRESULT hr = act(reply);
    if (hr != S_OK || !valid())
    {
        return hr;
    }

    hr = ignore();
    return FAILED(hr) ? hr : S_OK;
}
}
