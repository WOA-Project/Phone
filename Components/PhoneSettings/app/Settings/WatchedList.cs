/*++

Module Name:

    WatchedList.cs

Abstract:

    A list of a setting that reports when its entries change.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace CallsSettingsApp;

/// <summary>An IObservableVector that a setting gave out.</summary>
internal sealed unsafe class WatchedList
{
    // Of ISettingItem, IInspectable and HSTRING. The first is made of the id of ISettingItem in the way of the Windows Runtime;
    // CallsSettings.dll and NetworkMobileSettings.dll contain it.
    private static readonly Guid[] Interfaces =
    [
        new("C5267A7C-640E-5CFC-A7CC-401CCF426E36"),
        new("7B81C56A-0985-518D-BAA9-0DA9AE009F65"),
        new("37500595-DCF0-5D27-B8C4-CF388E374DE8"),
    ];

    private readonly nint vector;
    private readonly SettingChangedHandler handler;
    private long token;

    /// <summary>The list as the setting gave it out.</summary>
    public nint Object { get; }

    private WatchedList(nint inspectable, nint vector, Action changed)
    {
        Marshal.AddRef(inspectable);
        Object = inspectable;
        this.vector = vector;
        handler = new SettingChangedHandler(changed);
    }

    public static WatchedList? Create(nint inspectable, Action changed)
    {
        foreach (Guid id in Interfaces)
        {
            if (Marshal.QueryInterface(inspectable, in id, out nint vector) >= 0)
            {
                return new WatchedList(inspectable, vector, changed);
            }
        }
        return null;
    }

    public bool IsSame(WatchedList other) => vector == other.vector;

    public void Start()
    {
        long result = 0;
        if (
            ((delegate* unmanaged<nint, nint, long*, int>)(*(void***)vector)[6])(
                vector,
                handler.Pointer,
                &result
            ) >= 0
        )
        {
            token = result;
        }
    }

    public void Close()
    {
        if (token != 0)
        {
            ((delegate* unmanaged<nint, long, int>)(*(void***)vector)[7])(vector, token);
        }
        handler.Close();
        Marshal.Release(vector);
        Marshal.Release(Object);
    }
}
