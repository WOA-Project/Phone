/*++

Module Name:

    SimScope.cs

Abstract:

    Tracks SIM rows on the open connections page. A change to the list, a replaced
    row or a reinitialized SIM retires the settings that depended on the old row.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Threading;

namespace PhoneSettings;

/// <summary>
/// The list view can show partial results. SIM lookup needs a complete list from
/// a single read of the native vector.
/// </summary>
internal sealed class SettingValues : List<object>
{
    public bool Complete { get; private set; }

    internal void Finish(uint before, uint after, bool readSize) =>
        Complete = readSize && Count == before && before == after;

    public static bool CompleteRows(List<object> list) =>
        list is not SettingValues { Complete: false } && list.All(row => row is SettingItem);

    public static void ReleaseRows(List<object> list)
    {
        foreach (object row in list)
        {
            if (row is SettingItem item)
            {
                item.Close();
            }
            else if (row is SettingsDatabase database)
            {
                database.Close();
            }
        }
    }
}

/// <summary>
/// Shares a version among the rows of one list. This avoids persisting a SIM
/// identifier or comparing COM objects from different handlers.
/// </summary>
internal sealed class SimSource
{
    internal sealed class Version(SimSource owner)
    {
        public bool Current => ReferenceEquals(owner.Active, this);

        public event Action? Retired;

        internal bool Retire()
        {
            if (
                !ReferenceEquals(
                    Interlocked.CompareExchange(ref owner.active, new Version(owner), this),
                    this
                )
            )
            {
                return false;
            }

            Retired?.Invoke();

            return true;
        }
    }

    private Version active;

    public SimSource() => active = new Version(this);

    public Version Active => Volatile.Read(ref active);

    /// <summary>
    /// Only changes to the list retire its rows. Reading IsApplicable can itself
    /// raise an IsEnabled notification.
    /// </summary>
    public void Changed(string name)
    {
        if (name is "" or "Value")
        {
            Active.Retire();
        }
    }
}

/// <summary>
/// Tracks one row. Only the settings thread calls Check, which can read the original
/// vector. Notification threads may invalidate the row without querying the vector.
/// </summary>
internal sealed class SimScope(SimSource.Version version, Func<bool> sameRow, Action reload)
{
    internal SimSource.Version Version => version;

    internal bool Current => version.Current;

    public bool Check()
    {
        if (!Current)
        {
            return false;
        }

        if (sameRow())
        {
            return Current;
        }

        Retire();

        return false;
    }

    public void Changed(string name)
    {
        if (name is "" or "DynamicSettingsDatabaseValue" or "DualSIMIcon")
        {
            Retire();
        }
    }

    private void Retire()
    {
        if (version.Retire())
        {
            reload();
        }
    }
}
