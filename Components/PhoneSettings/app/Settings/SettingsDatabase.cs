/*++

Module Name:

    SettingsDatabase.cs

Abstract:

    The settings that belong to one SIM, access point or other entry.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace PhoneSettings;

/// <summary>The settings of one SIM, one access point or one other entry.</summary>
internal sealed unsafe class SettingsDatabase
{
    private static readonly Guid Interface = new("D68A97B7-4F47-4CB6-9E1F-A01C1232F755");
    private readonly nint database;

    /// <summary>Where the SIM appeared in the original connections list.</summary>
    public SimLocation? Sim { get; set; }
    public SimScope? Scope { get; set; }

    private SettingsDatabase(nint database) => this.database = database;

    public static SettingsDatabase? Create(nint unknown) =>
        Marshal.QueryInterface(unknown, in Interface, out nint database) < 0
            ? null
            : new SettingsDatabase(database);

    public int GetSetting(string id, out SettingItem? item)
    {
        item = null;
        if (Scope?.Current == false)
        {
            return SettingsLibrary.NotFound;
        }
        nint name = HString.Create(id),
            unknown = 0;
        int hr = ((delegate* unmanaged<nint, nint, nint*, int>)(*(void***)database)[6])(
            database,
            name,
            &unknown
        );
        HString.Delete(name);
        if (hr < 0 || unknown == 0)
        {
            if (
                Scope?.Current != false && Sim is { } sim
                && SettingsLibrary.GetSimSetting(id, sim, out item) is var other
                && other != SettingsLibrary.NotFound
            )
            {
                return other;
            }
            return hr < 0 ? hr : unchecked((int)0x80004005);
        }
        hr = SettingItem.Create(unknown, out item);
        Marshal.Release(unknown);
        if (item != null && Sim is { } menu && SimMenuSetting.IsNeeded(id))
        {
            item = new SimMenuSetting(item, menu);
        }
        return hr;
    }

    public void Close() => Marshal.Release(database);
}
