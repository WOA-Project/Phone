/*++

Module Name:

    SettingType.cs

Abstract:

    The types of settings.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace PhoneSettings;

/// <summary>SystemSettings.DataModel.SettingType, as far as the setting DLLs use it.</summary>
internal enum SettingType
{
    DisplayString = 1,
    LabeledString = 2,
    Boolean = 3,
    String = 5,
    List = 6,
    Action = 7,
    Collection = 8,
}
