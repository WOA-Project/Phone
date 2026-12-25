/*++

Module Name:

    SettingChangedHandler.cs

Abstract:

    The COM object that settings and lists call when something changes.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace CallsSettingsApp;

/// <summary>
/// A TypedEventHandler&lt;IInspectable, HSTRING&gt; for ISettingItem.SettingChanged, or a VectorChangedEventHandler. Both get the
/// sender and one argument.
/// </summary>
internal sealed unsafe class SettingChangedHandler
{
    [StructLayout(LayoutKind.Sequential)]
    private struct Instance
    {
        public nint* Table;
        public int References;
        public int Key;
        public bool IsVector;
    }

    private static readonly Guid Unknown = new("00000000-0000-0000-C000-000000000046");
    private static readonly Guid Agile = new("94EA2B94-E9CC-49E0-C0FF-EE64CA8F5B90");
    private static readonly Guid Handler = WinRT.GuidGenerator.CreateIID(
        typeof(Windows.Foundation.TypedEventHandler<object, string>)
    );

    // For the interfaces of WatchedList, in the same order.
    private static readonly Guid[] VectorHandlers =
    [
        new("8D898F19-2A9E-5F0F-A13E-0FB5E9FF7C76"),
        new("B423A801-D35E-56B9-813B-00889536CB98"),
        new("CB6C396F-4861-5296-B14B-BD90B941A3E0"),
    ];
    private static readonly ConcurrentDictionary<int, Action<string>> Callbacks = new();
    private static readonly nint* Methods = CreateMethods();
    private static int lastKey;

    private readonly Instance* instance;

    public SettingChangedHandler(Action<string> changed)
        : this(changed, false) { }

    /// <summary>For a vector.</summary>
    public SettingChangedHandler(Action changed)
        : this(_ => changed(), true) { }

    private SettingChangedHandler(Action<string> changed, bool isVector)
    {
        instance = (Instance*)NativeMemory.Alloc((nuint)sizeof(Instance));
        *instance = new Instance
        {
            Table = Methods,
            References = 1,
            Key = Interlocked.Increment(ref lastKey),
            IsVector = isVector,
        };
        Callbacks[instance->Key] = changed;
    }

    public nint Pointer => (nint)instance;

    public void Close()
    {
        Callbacks.TryRemove(instance->Key, out _);
        ReleaseReference(instance);
    }

    private static nint* CreateMethods()
    {
        nint* table = (nint*)
            RuntimeHelpers.AllocateTypeAssociatedMemory(
                typeof(SettingChangedHandler),
                4 * sizeof(nint)
            );
        table[0] = (nint)(delegate* unmanaged<Instance*, Guid*, nint*, int>)&QueryInterface;
        table[1] = (nint)(delegate* unmanaged<Instance*, uint>)&AddRef;
        table[2] = (nint)(delegate* unmanaged<Instance*, uint>)&Release;
        table[3] = (nint)(delegate* unmanaged<Instance*, nint, nint, int>)&Invoke;
        return table;
    }

    [UnmanagedCallersOnly]
    private static int QueryInterface(Instance* self, Guid* id, nint* result)
    {
        bool known =
            *id == Unknown
            || *id == Agile
            || (self->IsVector ? VectorHandlers.Contains(*id) : *id == Handler);
        *result = known ? (nint)self : 0;
        if (known)
        {
            Interlocked.Increment(ref self->References);
        }
        return known ? 0 : unchecked((int)0x80004002);
    }

    [UnmanagedCallersOnly]
    private static uint AddRef(Instance* self) => (uint)Interlocked.Increment(ref self->References);

    [UnmanagedCallersOnly]
    private static uint Release(Instance* self) => ReleaseReference(self);

    private static uint ReleaseReference(Instance* self)
    {
        int left = Interlocked.Decrement(ref self->References);
        if (left == 0)
        {
            NativeMemory.Free(self);
        }
        return (uint)left;
    }

    [UnmanagedCallersOnly]
    private static int Invoke(Instance* self, nint sender, nint name)
    {
        try
        {
            if (Callbacks.TryGetValue(self->Key, out Action<string>? changed))
            {
                changed(self->IsVector ? "" : HString.Read(name));
            }
        }
        catch (Exception e)
        {
            return e.HResult;
        }
        return 0;
    }
}
