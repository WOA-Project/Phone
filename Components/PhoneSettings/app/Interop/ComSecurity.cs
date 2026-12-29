/*++

Module Name:

    ComSecurity.cs

Abstract:

    Lets the phone services call back into this process.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace CallsSettingsApp;

/// <summary>
/// Lets the services that the setting DLLs use call back. By default only the user, administrators and SYSTEM may call into a
/// process, but the RCS chat service runs as LocalService. The messaging components wait for its answer and give up without it.
/// </summary>
internal static unsafe class ComSecurity
{
    // Local access for SYSTEM, administrators, the user of the process, LocalService and NetworkService.
    private const string Access =
        "O:BAG:BAD:(A;;3;;;SY)(A;;3;;;BA)(A;;3;;;PS)(A;;3;;;LS)(A;;3;;;NS)";

    /// <summary>The result, for the log of --dump.</summary>
    public static int Result { get; private set; }

    // Has to come before the first call to another process, which would fix the default for good.
    [ModuleInitializer]
    internal static void Set()
    {
        int initialized = CoInitializeEx(0, 2); // the apartment of Main, which is kept
        nint relative = 0;
        uint size = 0;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(Access, 1, &relative, &size))
        {
            Result = Marshal.GetHRForLastWin32Error();
            return;
        }
        uint descriptor = 0,
            access = 0,
            system = 0,
            owner = 0,
            group = 0;
        MakeAbsoluteSD(relative, 0, &descriptor, 0, &access, 0, &system, 0, &owner, 0, &group);
        // Kept: COM uses the descriptor itself.
        byte* memory = (byte*)
            NativeMemory.AllocZeroed(descriptor + access + system + owner + group + 64);
        byte* accessList = Next(memory, descriptor),
            systemList = Next(accessList, access),
            ownerId = Next(systemList, system),
            groupId = Next(ownerId, owner);
        Result = MakeAbsoluteSD(
            relative,
            (nint)memory,
            &descriptor,
            (nint)accessList,
            &access,
            (nint)systemList,
            &system,
            (nint)ownerId,
            &owner,
            (nint)groupId,
            &group
        )
            // The levels are the ones that Windows uses without this call: connect and identify.
            ? CoInitializeSecurity((nint)memory, -1, 0, 0, 2, 2, 0, 0, 0)
            : Marshal.GetHRForLastWin32Error();
        LocalFree(relative);
        if (initialized == 1)
        {
            CoUninitialize(); // was initialized already
        }
    }

    private static byte* Next(byte* start, uint size) => start + ((size + 7) & ~7u);

    [DllImport("ole32")]
    private static extern int CoInitializeEx(nint reserved, uint apartment);

    [DllImport("ole32")]
    private static extern void CoUninitialize();

    [DllImport("ole32")]
    private static extern int CoInitializeSecurity(
        nint descriptor,
        int count,
        nint services,
        nint reserved,
        uint authentication,
        uint impersonation,
        nint list,
        uint capabilities,
        nint reserved3
    );

    [DllImport("kernel32")]
    private static extern nint LocalFree(nint memory);

    [DllImport("advapi32", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
    private static extern bool ConvertStringSecurityDescriptorToSecurityDescriptorW(
        string text,
        uint revision,
        nint* descriptor,
        uint* size
    );

    [DllImport("advapi32", SetLastError = true)]
    private static extern bool MakeAbsoluteSD(
        nint relative,
        nint descriptor,
        uint* descriptorSize,
        nint access,
        uint* accessSize,
        nint system,
        uint* systemSize,
        nint owner,
        uint* ownerSize,
        nint group,
        uint* groupSize
    );
}
