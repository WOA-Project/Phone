/*++

Module Name:

    SettingItem.cs

Abstract:

    A setting of one of the setting DLLs.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace PhoneSettings;

/// <summary>
/// ISettingItem of SystemSettings.DataModel. The method order was read from the tables in CallsSettings.dll 19041; the DLLs of 18362 use the same.
/// Every method returns an HRESULT; nothing here throws for a setting that cannot be read.
/// </summary>
internal unsafe class SettingItem
{
    private static readonly Guid Interface = new("40C037CC-D8BF-489E-8697-D66BAA3221BF");
    private static readonly Guid PropertyValue = new("4BD682DD-7554-40E9-9A9B-82654EDE7E62");

    private static readonly Guid RandomAccessStream = new("905A0FE1-BC53-11DF-8C49-001E4FC686DA");

    private readonly nint item;
    private long token;
    private SettingChangedHandler? handler;
    private Action<string>? listChanged;
    private readonly Dictionary<string, WatchedList> lists = [];

    private SettingItem(nint item) => this.item = item;

    /// <summary>For the settings that the app has itself, which override everything.</summary>
    protected SettingItem() { }

    public static int Create(nint unknown, out SettingItem? result)
    {
        int hr = Marshal.QueryInterface(unknown, in Interface, out nint item);
        result = hr < 0 ? null : new SettingItem(item);
        return hr;
    }

    private void** Table => *(void***)item;

    private static void** TableOf(nint pointer) => *(void***)pointer;

    public virtual int GetId(out string value) => GetText(6, out value);

    public virtual int GetType(out SettingType value)
    {
        int type = 0;
        int hr = ((delegate* unmanaged<nint, int*, int>)Table[7])(item, &type);
        value = (SettingType)type;
        return hr;
    }

    public virtual int GetIsSetByGroupPolicy(out bool value) => GetFlag(8, out value);

    public virtual int GetIsEnabled(out bool value) => GetFlag(9, out value);

    public virtual int GetIsApplicable(out bool value) => GetFlag(10, out value);

    public virtual int GetDescription(out string value) => GetText(11, out value);

    public virtual int GetIsUpdating(out bool value) => GetFlag(12, out value);

    /// <summary>
    /// Reads a named value. Older handlers name them values, the cellular ones properties; pages use both the same way.
    /// The result is a bool, a number, a string, a list, another setting, a database of settings, or null.
    /// </summary>
    public virtual int Get(string name, out object? value)
    {
        value = null;
        int hr = GetObject(13, name, out nint result);
        if (hr < 0)
        {
            int other = GetObject(15, name, out result);
            if (other >= 0)
            {
                hr = other;
            }
        }
        if (hr < 0 || result == 0)
        {
            return hr;
        }
        // Before it is read, so that nothing can come in between.
        Watch(name, result);
        value = ReadObject(name, result);
        Marshal.Release(result);
        return hr;
    }

    // The list of a collection setting doesn't say what it is.
    private object? ReadObject(string name, nint inspectable) =>
        Unbox(inspectable)
        ?? (
            name == "Value" && GetType(out SettingType type) >= 0 && type == SettingType.Collection
                ? ReadList(inspectable, false)
                : null
        );

    /// <summary>
    /// The list that Get returned last, as it is now. Asking the setting again could make it fill the list again, which would
    /// be the next change.
    /// </summary>
    public virtual object? ReadListAgain(string name) =>
        lists.TryGetValue(name, out WatchedList? list) ? ReadObject(name, list.Object) : null;

    // Both wrappers must come from the same live list on the settings thread.
    // Other handlers and new GetSetting calls can produce unrelated objects.
    internal bool SameRow(SettingItem other)
    {
        Guid unknown = new("00000000-0000-0000-C000-000000000046");
        if (item == 0 || other.item == 0 || Marshal.QueryInterface(item, in unknown, out nint left) < 0)
        {
            return false;
        }
        try
        {
            if (Marshal.QueryInterface(other.item, in unknown, out nint right) < 0)
            {
                return false;
            }
            try
            {
                return left == right;
            }
            finally
            {
                Marshal.Release(right);
            }
        }
        finally
        {
            Marshal.Release(left);
        }
    }

    // Settings fill some lists after they have given them out, and then only the list reports a change. The original pages
    // are bound to the list itself.
    private void Watch(string name, nint inspectable)
    {
        if (listChanged == null)
        {
            return;
        }
        WatchedList? list = WatchedList.Create(inspectable, () => listChanged(name));
        lists.TryGetValue(name, out WatchedList? old);
        if (list == null && old == null)
        {
            return;
        }
        if (list != null && old != null && list.IsSame(old))
        {
            list.Close();
            return;
        }
        old?.Close();
        if (list == null)
        {
            lists.Remove(name);
            return;
        }
        lists[name] = list;
        list.Start();
    }

    public virtual int Set(string name, object value)
    {
        object boxed = value switch
        {
            bool flag => Windows.Foundation.PropertyValue.CreateBoolean(flag),
            int number => Windows.Foundation.PropertyValue.CreateInt32(number),
            uint number => Windows.Foundation.PropertyValue.CreateUInt32(number),
            string[] list => list.ToList(), // as a collection of texts
            _ => Windows.Foundation.PropertyValue.CreateString((string)value),
        };
        nint pointer = WinRT.MarshalInspectable<object>.FromManaged(boxed),
            id = HString.Create(name);
        int hr = ((delegate* unmanaged<nint, nint, nint, int>)Table[14])(item, id, pointer);
        if (hr < 0)
        {
            int other = ((delegate* unmanaged<nint, nint, nint, int>)Table[16])(item, id, pointer);
            if (other >= 0)
            {
                hr = other;
            }
        }
        HString.Delete(id);
        Marshal.Release(pointer);
        return hr;
    }

    /// <summary>Runs an action. The first argument is a CoreWindow in the Settings app; none is needed here.</summary>
    public virtual int Invoke() =>
        ((delegate* unmanaged<nint, nint, float, float, float, float, int>)Table[17])(
            item,
            0,
            0,
            0,
            0,
            0
        );

    /// <summary>The callbacks get the name of the value, or of the list whose entries changed, on any thread.</summary>
    public virtual int Subscribe(Action<string> changed, Action<string> listChanged)
    {
        this.listChanged = listChanged;
        handler = new SettingChangedHandler(changed);
        long result = 0;
        int hr = ((delegate* unmanaged<nint, nint, long*, int>)Table[18])(
            item,
            handler.Pointer,
            &result
        );
        token = hr < 0 ? 0 : result;
        return hr;
    }

    public virtual void Close()
    {
        if (token != 0)
        {
            ((delegate* unmanaged<nint, long, int>)Table[19])(item, token);
        }
        handler?.Close();
        foreach (WatchedList list in lists.Values)
        {
            list.Close();
        }
        lists.Clear();
        Marshal.Release(item);
    }

    private int GetFlag(int slot, out bool value)
    {
        byte result = 0;
        int hr = ((delegate* unmanaged<nint, byte*, int>)Table[slot])(item, &result);
        value = hr >= 0 && result != 0;
        return hr;
    }

    private int GetText(int slot, out string value)
    {
        nint text = 0;
        int hr = ((delegate* unmanaged<nint, nint*, int>)Table[slot])(item, &text);
        value = hr < 0 ? "" : HString.Take(text);
        return hr;
    }

    private int GetObject(int slot, string name, out nint result)
    {
        nint id = HString.Create(name),
            value = 0;
        int hr = ((delegate* unmanaged<nint, nint, nint*, int>)Table[slot])(item, id, &value);
        HString.Delete(id);
        result = hr < 0 ? 0 : value;
        return hr;
    }

    // IVector and IVectorView. The ids for ISettingItem were computed as the Windows Runtime does; the setting DLLs contain them.
    // The pointer to an observable list may be the one for its events, so the list is always asked for.
    private static readonly (Guid Id, bool IsText)[] Lists =
    [
        (WinRT.GuidGenerator.CreateIID(typeof(IList<string>)), true),
        (WinRT.GuidGenerator.CreateIID(typeof(IReadOnlyList<string>)), true),
        (new("CA56DE18-3714-5673-982E-3EA0322179BC"), false),
        (new("2748819E-B5B7-5F54-A337-C04593B19E74"), false),
        (WinRT.GuidGenerator.CreateIID(typeof(IList<object>)), false),
        (WinRT.GuidGenerator.CreateIID(typeof(IReadOnlyList<object>)), false),
    ];

    private static object? Unbox(nint inspectable)
    {
        if (Marshal.QueryInterface(inspectable, in PropertyValue, out nint value) >= 0)
        {
            object? result = ReadPropertyValue(value);
            Marshal.Release(value);
            return result;
        }
        if (Create(inspectable, out SettingItem? setting) >= 0)
        {
            return setting;
        }
        if (SettingsDatabase.Create(inspectable) is { } database)
        {
            return database;
        }

        if (Marshal.QueryInterface(inspectable, in RandomAccessStream, out nint stream) >= 0)
        {
            Marshal.Release(stream);
            return WinRT.MarshalInspectable<object>.FromAbi(inspectable);
        }

        nint text = 0;
        string type =
            ((delegate* unmanaged<nint, nint*, int>)TableOf(inspectable)[4])(inspectable, &text) < 0
                ? ""
                : HString.Take(text);
        foreach ((Guid id, bool isText) in Lists)
        {
            if (Marshal.QueryInterface(inspectable, in id, out nint list) < 0)
            {
                continue;
            }
            object result = ReadList(list, isText);
            Marshal.Release(list);
            return result;
        }
        return type.Contains("Vector", StringComparison.Ordinal)
            ? ReadList(inspectable, type.Contains("<String>", StringComparison.Ordinal))
            : null;
    }

    // GetAt and get_Size come first in both IVector and IVectorView.
    private static object ReadList(nint list, bool isText)
    {
        SettingValues values = new();
        uint count = 0;
        if (((delegate* unmanaged<nint, uint*, int>)TableOf(list)[7])(list, &count) < 0)
        {
            return values;
        }
        for (uint i = 0; i < count; i++)
        {
            nint element = 0;
            if (
                ((delegate* unmanaged<nint, uint, nint*, int>)TableOf(list)[6])(list, i, &element)
                < 0
            )
            {
                continue;
            }
            if (isText)
            {
                values.Add(HString.Take(element));
                continue;
            }
            if (element == 0)
            {
                continue;
            }
            if (Unbox(element) is { } value)
            {
                values.Add(value);
            }
            Marshal.Release(element);
        }
        if (!isText && values.Count > 0 && values[0] is SettingItem)
        {
            uint after = 0;
            int hr = ((delegate* unmanaged<nint, uint*, int>)TableOf(list)[7])(list, &after);
            values.Finish(count, after, hr >= 0);
        }
        return values;
    }

    private static object? ReadPropertyValue(nint value)
    {
        int type = 0;
        ((delegate* unmanaged<nint, int*, int>)TableOf(value)[6])(value, &type);
        if (type == 1025) // UInt8Array
        {
            uint size = 0;
            byte* data = null;
            if (
                ((delegate* unmanaged<nint, uint*, byte**, int>)TableOf(value)[26])(
                    value,
                    &size,
                    &data
                ) < 0
            )
            {
                return null;
            }
            byte[] bytes = new ReadOnlySpan<byte>(data, (int)size).ToArray();
            Marshal.FreeCoTaskMem((nint)data);
            return bytes;
        }
        ulong bits = 0; // little endian, so smaller types fit as well
        int hr = type is >= 1 and <= 12
            ? ((delegate* unmanaged<nint, ulong*, int>)TableOf(value)[7 + type])(value, &bits)
            : -1;
        if (hr < 0)
        {
            return null;
        }
        return type switch
        {
            1 or 2 or 3 or 4 => (int)bits,
            5 => (uint)bits,
            6 or 7 => (long)bits,
            8 => BitConverter.UInt32BitsToSingle((uint)bits),
            9 => BitConverter.UInt64BitsToDouble(bits),
            11 => (byte)bits != 0,
            12 => HString.Take((nint)bits),
            _ => null,
        };
    }
}
