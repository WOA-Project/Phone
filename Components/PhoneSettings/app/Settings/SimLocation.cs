/*++

Module Name:

    SimLocation.cs

Abstract:

    Checks the displayed SIM order before opening a setting from the older handler.
    See CellManager/research/notes/SIMIDENTITY.md for the two enumeration orders.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

namespace PhoneSettings;

/// <summary>
/// The glyph can come from the enumeration order. It identifies a position in the list
/// and cannot identify the card in that position.
/// </summary>
internal readonly record struct SimLocation(
    int Position,
    int Count,
    string? Icon,
    SimScope? Scope = null
)
{
    private const string First = "\uE884",
        Second = "\uE882";

    public static SimLocation Capture(
        SettingItem item,
        int position,
        int count,
        SimScope? scope = null
    ) => new(position, count, ReadIcon(item), scope);

    public bool Current => Scope?.Current != false;

    public bool Check() => Scope?.Check() != false;

    /// <summary>
    /// A single displayed row can belong to the second slot. Only use an unmarked
    /// row when exactly one slot has a menu.
    /// </summary>
    public bool HasMenu(Func<int, bool> present)
    {
        if (!Current)
        {
            return false;
        }

        bool found = (Count, Position, Icon) switch
        {
            (1, 0, First) or (2, 0, First) => present(0),
            (1, 0, Second) or (2, 1, Second) => present(1),
            (1, 0, "") => present(0) != present(1),
            _ => false,
        };

        return found && Current;
    }

    /// <summary>
    /// Manual activation of the supplied toolkit always opens slot zero. A failed
    /// query leaves the other slot's state unknown, so an unmarked row must wait.
    /// </summary>
    public bool CanLaunchMenu(Func<int, bool?> present)
    {
        if (!Current)
        {
            return false;
        }

        bool supported = (Count, Position, Icon) switch
        {
            (1, 0, First) or (2, 0, First) => present(0) == true,
            (1, 0, "") => present(0) == true && present(1) == false,
            _ => false,
        };

        return supported && Current;
    }

    private static string? ReadIcon(SettingItem item) =>
        item.Get("DualSIMIcon", out object? value) >= 0 ? value as string : null;

    public bool Matches(List<object> list)
    {
        if (
            !Current
            || !SettingValues.CompleteRows(list)
            || Count is < 1 or > 2
            || list.Count != Count
            || Position < 0
            || Position >= Count
        )
        {
            return false;
        }

        for (int i = 0; i < Count; ++i)
        {
            if (list[i] is not SettingItem item)
            {
                return false;
            }

            string? glyph = ReadIcon(item);

            if (
                (i == Position && glyph != Icon)
                || (Count == 1 && glyph is not ("" or First or Second))
                || (Count == 2 && glyph != (i == 0 ? First : Second))
            )
            {
                return false;
            }
        }

        return Current;
    }
}

internal static partial class SettingsLibrary
{
    public static int GetSimSetting(string id, SimLocation location, out SettingItem? item)
    {
        item = null;

        if (!OnlyIn17763.Contains(id))
        {
            return NotFound;
        }

        int result = GetSimDatabase(location, out SettingsDatabase? database);

        if (database == null)
        {
            return result < 0 ? result : NotFound;
        }

        try
        {
            if (!location.Current)
            {
                return NotFound;
            }

            result = database.GetSetting(id, out item);

            if (result < 0 || !location.Check())
            {
                item?.Close();
                item = null;

                return result < 0 ? result : NotFound;
            }

            return result;
        }
        finally
        {
            database.Close();
        }
    }

    /// <summary>
    /// Both handlers enumerate in ascending order. Read both lists again because their
    /// entries can change while the page is open, even when the counts stay the same.
    /// </summary>
    public static int GetSimDatabase(SimLocation location, out SettingsDatabase? database)
    {
        database = null;

        if (
            location.Icon == null
            || location.Count is < 1 or > 2
            || location.Position < 0
            || location.Position >= location.Count
            || !location.Check()
        )
        {
            return NotFound;
        }

        int hr = CheckList(Connections, location, false, out _);

        if (hr < 0 || !location.Current)
        {
            return hr < 0 ? hr : NotFound;
        }

        hr = CheckList(Module17763, location, true, out database);

        if (hr >= 0 && !location.Check())
        {
            database?.Close();
            database = null;

            return NotFound;
        }

        return hr;
    }

    private static int CheckList(
        string module,
        SimLocation location,
        bool open,
        out SettingsDatabase? database
    )
    {
        database = null;

        int hr = GetSetting(module, Connections, out SettingItem? connections);
        object? value = null;

        try
        {
            if (hr < 0 || connections == null || !location.Current)
            {
                return hr < 0 ? hr : NotFound;
            }

            hr = connections.Get("Value", out value);

            if (hr < 0 || value is not List<object> list || !location.Matches(list))
            {
                return hr < 0 ? hr : NotFound;
            }

            if (!open)
            {
                return 0;
            }

            var sim = (SettingItem)list[location.Position];
            hr = sim.Get("DynamicSettingsDatabaseValue", out object? found);

            if (hr < 0)
            {
                (found as SettingsDatabase)?.Close();

                return hr;
            }

            database = found as SettingsDatabase;

            return database != null ? hr : NotFound;
        }
        finally
        {
            if (value is List<object> entries)
            {
                SettingValues.ReleaseRows(entries);
            }

            connections?.Close();
        }
    }
}
