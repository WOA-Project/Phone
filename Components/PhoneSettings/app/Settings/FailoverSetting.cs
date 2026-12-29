/*++

Module Name:

    FailoverSetting.cs

Abstract:

    When to use mobile data instead of Wi-Fi.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace PhoneSettings;

/// <summary>
/// The setting of DataUsageHandlers.dll, which writes the choice for the connection manager: never, when Wi-Fi is poor, or
/// always. From 25346 on Windows writes the number for "always" too, but means something else with it. So a second value says
/// that the user chose it here. The PreferCellular service looks for both.
/// </summary>
internal sealed class FailoverSetting(SettingItem original) : ExtendedSetting(original)
{
    private const string Id = "SystemSettings_DataUsage_WifiFailOver";
    private const string Key = @"SOFTWARE\Microsoft\WcmSvc\CellularFailover",
        Name = "PreferCellular";
    private const string Index = "SelectedIndex";
    private const int WhenPoor = 1,
        Always = 2;
    private const int FirstBuildWithoutAlways = 25346;

    public static bool IsNeeded(string id) =>
        id == Id && Environment.OSVersion.Version.Build >= FirstBuildWithoutAlways;

    public override int Get(string name, out object? value)
    {
        int hr = base.Get(name, out value);
        if (hr >= 0 && name == Index && value != null && Convert.ToInt32(value) == Always)
        {
            using RegistryKey? key = Registry.LocalMachine.OpenSubKey(Key);
            if (key?.GetValue(Name) is not 1)
            {
                value = Convert.ChangeType(WhenPoor, value.GetType());
            }
        }
        return hr;
    }

    public override int Set(string name, object value)
    {
        if (name == Index && SettingsLibrary.AllowChanges)
        {
            try
            {
                using RegistryKey? key = Registry.LocalMachine.OpenSubKey(Key, true);
                key?.SetValue(
                    Name,
                    Convert.ToInt32(value) == Always ? 1 : 0,
                    RegistryValueKind.DWord
                );
            }
            catch (Exception e)
                when (e is UnauthorizedAccessException or System.Security.SecurityException)
            {
                return Marshal.GetHRForException(e);
            }
        }
        return base.Set(name, value);
    }
}
