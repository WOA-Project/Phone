/*++

Module Name:

    HString.cs

Abstract:

    Strings of the Windows Runtime.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace CallsSettingsApp;

internal static unsafe class HString
{
    public static nint Create(string text)
    {
        fixed (char* buffer = text)
        {
            nint handle;
            Marshal.ThrowExceptionForHR(WindowsCreateString(buffer, text.Length, &handle));
            return handle;
        }
    }

    public static string Read(nint handle)
    {
        uint length;
        char* buffer = WindowsGetStringRawBuffer(handle, &length);
        return new string(buffer, 0, (int)length);
    }

    public static string Take(nint handle)
    {
        string text = Read(handle);
        Delete(handle);
        return text;
    }

    public static void Delete(nint handle) => WindowsDeleteString(handle);

    [DllImport("combase")]
    private static extern int WindowsCreateString(char* text, int length, nint* handle);

    [DllImport("combase")]
    private static extern char* WindowsGetStringRawBuffer(nint handle, uint* length);

    [DllImport("combase")]
    private static extern int WindowsDeleteString(nint handle);
}
