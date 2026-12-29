/*++

Module Name:

    SettingsLibrary.Messaging.cs

Abstract:

    Stands in for the messaging helper while there is no phone line, and finds the names of the apps
    for text messages.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using Windows.Management.Deployment;

namespace CallsSettingsApp;

internal static unsafe partial class SettingsLibrary
{
    // While there is no phone line, for example without a modem, the messaging components can't tell whether it has an SMS
    // center number, and MessagingSettingsHandlers.dll gives up everything because of that. No line has none.
    private const int HelperSlots = 17,
        HasSmsCenterNumber = 14;
    private static nint* helperFunctions;
    private static delegate* unmanaged<nint, uint, int*, int> hasSmsCenterNumber;

    private static int MakeMessagingHelper(nint api, nint reserved, nint* helper)
    {
        int hr = (
            (delegate* unmanaged<nint, nint, nint*, int>)
                NativeLibrary.GetExport(messagingModel, "CellMessagingHelper_CreateInstance")
        )(api, reserved, helper);
        if (hr < 0 || *helper == 0)
        {
            return hr;
        }
        if (helperFunctions == null)
        {
            var functions = (nint*)NativeMemory.Alloc(HelperSlots, (nuint)sizeof(nint));
            new ReadOnlySpan<nint>(*(nint**)*helper, HelperSlots).CopyTo(
                new Span<nint>(functions, HelperSlots)
            );
            hasSmsCenterNumber = (delegate* unmanaged<nint, uint, int*, int>)
                functions[HasSmsCenterNumber];
            functions[HasSmsCenterNumber] = (nint)
                (delegate* unmanaged<nint, uint, int*, int>)&GetHasSmsCenterNumber;
            helperFunctions = functions;
        }
        *(nint**)*helper = helperFunctions;
        return hr;
    }

    [UnmanagedCallersOnly]
    private static int CreateMessagingHelper(nint api, nint reserved, nint* helper) =>
        MakeMessagingHelper(api, reserved, helper);

    [UnmanagedCallersOnly]
    private static int GetHasSmsCenterNumber(nint self, uint provider, int* result)
    {
        if (hasSmsCenterNumber(self, provider, result) < 0)
        {
            *result = 0;
        }
        return 0;
    }

    // MessagingSettingsHandlers.dll asks the package database of Windows for the names of the apps that can have the text
    // messages. That is an internal interface, and current builds have other functions in the places that this DLL of 19041
    // knows, so it crashed as soon as there was such an app.
    private const int AppNameFunction = 0x1EC28;
    private static ReadOnlySpan<byte> AppNameStart =>
        [0xFD, 0x7B, 0xBC, 0xA9, 0xF3, 0x53, 0x01, 0xA9, 0xF5, 0x5B, 0x02, 0xA9, 0xF7, 0x63, 0x03, 0xA9];

    private static void ReplaceAppNames(nint module)
    {
        byte* function = (byte*)module + AppNameFunction;
        if (!new ReadOnlySpan<byte>(function, AppNameStart.Length).SequenceEqual(AppNameStart))
        {
            throw new InvalidOperationException("MessagingSettingsHandlers.dll is not that of 19041.");
        }
        if (!VirtualProtect(function, 16, 0x40, out uint old)) // PAGE_EXECUTE_READWRITE
        {
            throw LoadError("the app names");
        }
        ((uint*)function)[0] = 0x58000050; // ldr x16, the address below
        ((uint*)function)[1] = 0xD61F0200; // br  x16
        *(nint*)(function + 8) = (nint)(delegate* unmanaged<char*, nint*, int>)&GetAppName;
        VirtualProtect(function, 16, old, out _);
        FlushInstructionCache(-1, function, 16);
    }

    // The caller frees the name with LocalFree. An app without a name gets that of its package.
    [UnmanagedCallersOnly]
    private static int GetAppName(char* family, nint* result)
    {
        string name = new(family);
        try
        {
            string? found = new PackageManager()
                .FindPackagesForUser("", name)
                .FirstOrDefault()
                ?.DisplayName;
            if (!string.IsNullOrEmpty(found))
            {
                name = found;
            }
        }
        catch (Exception) { }
        *result = Marshal.StringToHGlobalUni(name);
        return 0;
    }
}
