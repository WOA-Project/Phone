/*++

Module Name:

    HardwareButtons.cs

Abstract:

    Project HardwareButtons.BackPressed from the Windows Phone contract.
    This event is absent from the desktop .NET 9 SDK projection. The
    application tests for its runtime class before using the adapter.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Runtime.InteropServices;
using WinRT;

namespace YellowPageUAP.Common;

//
// Windows.Foundation.EventHandler<Windows.Phone.UI.Input.BackPressedEventArgs>
// derives directly from IUnknown. Marshal.GetComInterfaceForObject requires
// a publicly visible interface for the callback.
//

[ComVisible(true)]
[Guid("CB5BC6B5-EEE7-57A8-9563-EB0B2B8EB11F")]
[InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IBackPressedHandler
{
    void Invoke(nint sender, nint args);
}

internal static class HardwareButtons
{
    private const string ClassName = "Windows.Phone.UI.Input.HardwareButtons";
    private static readonly Guid Statics = new("594B8780-DA66-4FD8-A776-7506BD0CBFA7");

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int AddHandler(nint factory, nint handler, out long token);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int RemoveHandler(nint factory, long token);

    [ComVisible(true)]
    [ClassInterface(ClassInterfaceType.None)]
    private sealed class BackPressedHandler : IBackPressedHandler
    {
        private readonly Action<BackPressedEventArgs> _callback;

        internal BackPressedHandler(Action<BackPressedEventArgs> callback)
        {
            _callback = callback;
        }

        public void Invoke(nint sender, nint args)
        {
            _callback(new BackPressedEventArgs(args));
        }
    }

    internal static long AddBackPressed(Action<BackPressedEventArgs> callback)
    {
        using var factory = ActivationFactory.Get(ClassName, Statics);
        var handler = new BackPressedHandler(callback);
        nint pointer = Marshal.GetComInterfaceForObject(handler, typeof(IBackPressedHandler));

        try
        {
            var add = Method<AddHandler>(factory.ThisPtr, 6);
            Marshal.ThrowExceptionForHR(add(factory.ThisPtr, pointer, out long token));
            return token;
        }
        finally
        {
            //
            // The event source retains its own reference until removal.
            //

            Marshal.Release(pointer);
        }
    }

    internal static void RemoveBackPressed(long token)
    {
        using var factory = ActivationFactory.Get(ClassName, Statics);
        var remove = Method<RemoveHandler>(factory.ThisPtr, 7);
        Marshal.ThrowExceptionForHR(remove(factory.ThisPtr, token));
    }

    internal static T Method<T>(nint instance, int slot) where T : Delegate
    {
        nint table = Marshal.ReadIntPtr(instance);
        return Marshal.GetDelegateForFunctionPointer<T>(Marshal.ReadIntPtr(table, slot * nint.Size));
    }
}

internal readonly struct BackPressedEventArgs
{
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int SetHandled(nint args, byte value);

    private readonly nint _args;

    internal BackPressedEventArgs(nint args)
    {
        _args = args;
    }

    internal bool Handled
    {
        set
        {
            var put = HardwareButtons.Method<SetHandled>(_args, 7);
            Marshal.ThrowExceptionForHR(put(_args, value ? (byte)1 : (byte)0));
        }
    }
}
