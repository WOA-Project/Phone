/*++

Module Name:

    RethreadingRules.h

Abstract:

    Selects contact changes for message rethreading.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#pragma once

#include "ContactStore.h"

namespace Rethreading
{

//
// The DWORD selects allocation on the supplied heap. The following WORD
// counts the properties. Both arguments precede the output buffer.
//
template <size_t Count>
HRESULT
ReadProperties(ContactItem *item,
               const DWORD (&ids)[Count],
               ContactProperty **properties,
               DWORD *size)
{
    static_assert(Count <= MAXWORD, "Contact property count");
    const DWORD useHeap = 1;

    return item->GetProps(ids, useHeap, static_cast<WORD>(Count), properties, size, GetProcessHeap());
}

struct Notifications
{
    bool Stores;
    bool Contacts;
};

template <size_t Count>
Notifications
SelectNotifications(DWORD flags,
                    UINT count,
                    const ContactEvent *events,
                    const DWORD (&fields)[Count])
{
    if (flags & EventsLost)
    {
        return {true, true};
    }

    Notifications result = {};

    for (UINT i = 0; i < count && !(result.Stores && result.Contacts); i++)
    {
        const ContactEvent& event = events[i];

        if (event.ObjectType == ObjectTypeStore)
        {
            if (event.Change == ChangeAdded || event.Change == ChangeRemoved)
            {
                result.Stores = true;
            }
        }
        else if (event.ObjectType == ObjectTypeContact)
        {
            if (event.Change != ChangeModified)
            {
                result.Contacts = true;
            }
            else if (event.PropertyCount != 0)
            {
                //
                // A nonempty modification supplies a new decision. An empty
                // property list leaves the preceding decision in effect.
                //
                result.Contacts = false;

                for (DWORD j = 0; j < event.PropertyCount && !result.Contacts; j++)
                {
                    for (DWORD field : fields)
                    {
                        if (field == event.Properties[j])
                        {
                            result.Contacts = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    return result;
}

//
// Only S_OK requests another row. S_FALSE and failed calls end enumeration
// without a row. Other success codes can carry a final change.
//
struct ChangeResult
{
    bool Process;
    bool Continue;
};

inline ChangeResult
ClassifyChange(HRESULT result, bool hasObject)
{
    const bool process = hasObject && SUCCEEDED(result) && result != S_FALSE;

    return {process, result == S_OK};
}

} // namespace Rethreading
