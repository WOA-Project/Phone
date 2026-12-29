/*++

Module Name:

    SettingsLibrary.Messaging.cs

Abstract:

    Tracks the messaging helper, handles the absence of a phone line and finds the names
    of the apps for text messages.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using Windows.Management.Deployment;

namespace PhoneSettings;

internal static unsafe partial class SettingsLibrary
{
    //
    // The adapter asks about the SMS center number before registering for changes.
    // ShutDown marks the end of registration, including a failed attempt.
    //

    private const int HelperSlots = 17,
        ShutDown = 5,
        HasSmsCenterNumber = 14;

    private static nint* helperFunctions;
    private static delegate* unmanaged<nint, void> shutDownHelper;
    private static delegate* unmanaged<nint, uint, int*, int> hasSmsCenterNumber;

    private static int MakeMessagingHelper(nint api, nint reserved, nint* helper)
    {
        if (
            !NativeLibrary.TryGetExport(
                messagingModel,
                "CellMessagingHelper_CreateInstance",
                out nint create
            )
        )
        {
            return NotFound;
        }

        int hr = ((delegate* unmanaged<nint, nint, nint*, int>)create)(api, reserved, helper);

        if (hr < 0 || *helper == 0)
        {
            return hr < 0 ? hr : NotFound;
        }

        if (helperFunctions == null)
        {
            var functions = (nint*)NativeMemory.Alloc(HelperSlots, (nuint)sizeof(nint));

            new ReadOnlySpan<nint>(*(nint**)*helper, HelperSlots).CopyTo(
                new Span<nint>(functions, HelperSlots)
            );

            shutDownHelper = (delegate* unmanaged<nint, void>)functions[ShutDown];
            functions[ShutDown] = (nint)(delegate* unmanaged<nint, void>)&ShutDownMessagingHelper;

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
    private static int CreateMessagingHelper(nint api, nint reserved, nint* helper)
    {
        int hr = MakeMessagingHelper(api, reserved, helper);

        if (hr >= 0)
        {
            MessagingHelperCreated(*helper);
        }

        return hr;
    }

    [UnmanagedCallersOnly]
    private static void ShutDownMessagingHelper(nint self)
    {
        MessagingHelperStopped(self);
        shutDownHelper(self);
    }

    [UnmanagedCallersOnly]
    private static int GetHasSmsCenterNumber(nint self, uint provider, int* result)
    {
        //
        // Without a phone line the service cannot report SMS center number support.
        // Return "unavailable" so the DLL can still initialize the other settings.
        //

        if (hasSmsCenterNumber(self, provider, result) < 0)
        {
            *result = 0;
        }

        MessagingHelperStarting(self, provider);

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
