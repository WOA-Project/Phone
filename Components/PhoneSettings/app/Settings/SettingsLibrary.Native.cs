/*++

Module Name:

    SettingsLibrary.Native.cs

Abstract:

    The functions of Windows that SettingsLibrary calls.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;

namespace PhoneSettings;

internal static unsafe partial class SettingsLibrary
{
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
    private static extern nint LoadLibraryExW(string name, nint file, uint flags);

    [DllImport("kernel32", SetLastError = true, ExactSpelling = true)]
    private static extern uint GetModuleFileNameW(nint module, char* name, uint size);

    [DllImport("kernel32", SetLastError = true, ExactSpelling = true)]
    private static extern bool VirtualProtect(
        void* address,
        nuint size,
        uint protection,
        out uint old
    );

    [DllImport("kernel32", ExactSpelling = true)]
    private static extern bool FlushInstructionCache(nint process, void* address, nuint size);

    [DllImport("kernel32", ExactSpelling = true)]
    private static extern nint LocalFree(nint memory);

    [DllImport("combase", ExactSpelling = true)]
    private static extern int RoGetActivationFactory(nint name, Guid* id, nint* result);

    [DllImport("combase", ExactSpelling = true)]
    private static extern int CoCreateInstance(
        Guid* type,
        nint outer,
        uint context,
        Guid* id,
        nint* result
    );

    [DllImport("advapi32", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern int RegOpenKeyExW(
        nint root,
        string path,
        uint options,
        uint access,
        nint* key
    );
}
