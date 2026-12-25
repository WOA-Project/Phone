/*++

Module Name:

    State.cpp

Abstract:

    What the app and the tasks of its package share: the settings and the lines.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "State.h"

using Windows::Storage::ApplicationData;

namespace Microsoft::Apps::Messaging
{
std::vector<Line> &
CurrentLines()
{
    return PerWindow<std::vector<Line>>();
}

Line const *
FindLine(std::wstring const &id)
{
    for (auto &line : CurrentLines())
    {
        if (line.id == id)
        {
            return &line;
        }
    }
    return nullptr;
}

Object ^
Setting(wchar_t const *name)
{
    return ApplicationData::Current->LocalSettings->Values->Lookup(ref new String(name));
}

void
SetSetting(wchar_t const *name,
           Object ^value)
{
    ApplicationData::Current->LocalSettings->Values->Insert(ref new String(name), value);
}

bool
IsSet(wchar_t const *name,
      bool otherwise)
{
    auto value = dynamic_cast<Platform::IBox<bool> ^>(Setting(name));
    return value ? value->Value : otherwise;
}
} // namespace Microsoft::Apps::Messaging
