/*++

Module Name:

    Command.h

Abstract:

    Select a shell surface before starting the XAML apartment. Each
    process has one application, one metadata provider and one PRI map.

--*/

#pragma once

#include <wchar.h>

namespace CallWindow
{
int Run(bool logon);
}

namespace ShellHost
{
enum class Command
{
    Invalid,
    Calls,
    Logon,
    Volume
};

inline Command ParseCommand(PCWSTR argument)
{
    if (!argument || !*argument || _wcsicmp(argument, L"/calls") == 0)
    {
        return Command::Calls;
    }

    if (_wcsicmp(argument, L"/logon") == 0)
    {
        return Command::Logon;
    }

    if (_wcsicmp(argument, L"/volume") == 0)
    {
        return Command::Volume;
    }

    return Command::Invalid;
}
}
