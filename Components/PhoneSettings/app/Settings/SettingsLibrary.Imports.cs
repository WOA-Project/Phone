/*++

Module Name:

    SettingsLibrary.Imports.cs

Abstract:

    Replaces functions that the setting DLLs import, in the memory of this process only.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;

namespace PhoneSettings;

internal static unsafe partial class SettingsLibrary
{
    /// <summary>Puts our own functions in the place of some that a module imports.</summary>
    private static void PatchImports(nint module, bool texts = true) =>
        PatchImports(module, (_, function) => Replacement(function, texts));

    /// <summary>Binds what a module imports from a DLL to one certain copy of it.</summary>
    private static void Bind(nint module, string dll, nint target) =>
        PatchImports(
            module,
            (name, function) =>
                dll.Equals(name, StringComparison.OrdinalIgnoreCase)
                && NativeLibrary.TryGetExport(target, function, out nint address)
                    ? address
                    : 0
        );

    private static void PatchImports(nint module, Func<string, string, nint> find)
    {
        byte* image = (byte*)module;
        byte* headers = image + *(int*)(image + 0x3C);
        for (int directory = 1; directory <= 13; directory += 12) // imports, delayed imports
        {
            uint rva = *(uint*)(headers + 24 + 112 + directory * 8);
            if (rva == 0)
            {
                continue;
            }
            for (byte* entry = image + rva; ; entry += directory == 1 ? 20 : 32)
            {
                uint names = *(uint*)(entry + (directory == 1 ? 0 : 16)),
                    slots = *(uint*)(entry + (directory == 1 ? 16 : 12));
                if (names == 0 || slots == 0)
                {
                    break;
                }
                string dll = Marshal.PtrToStringAnsi(
                    (nint)(image + *(uint*)(entry + (directory == 1 ? 12 : 4)))
                )!;
                ulong* name = (ulong*)(image + names);
                nint* slot = (nint*)(image + slots);
                for (; *name != 0; name++, slot++)
                {
                    if ((long)*name < 0)
                    {
                        continue; // by ordinal
                    }
                    nint target = find(
                        dll,
                        Marshal.PtrToStringAnsi((nint)(image + (uint)*name + 2))!
                    );
                    if (target == 0)
                    {
                        continue;
                    }
                    if (!VirtualProtect(slot, (nuint)sizeof(nint), 4, out uint old))
                    {
                        throw LoadError("the import table");
                    }
                    *slot = target;
                    VirtualProtect(slot, (nuint)sizeof(nint), old, out _);
                }
            }
        }
    }

    private static nint Replacement(string function, bool texts)
    {
        if (function == "CellMessagingHelper_CreateInstance")
        {
            return (nint)(delegate* unmanaged<nint, nint, nint*, int>)&CreateMessagingHelper;
        }
        if (texts && function == "RoGetActivationFactory")
        {
            return (nint)(delegate* unmanaged<nint, Guid*, nint*, int>)&GetFactory;
        }
        if (
            texts
            && function == "CoCreateInstance"
            && Environment.OSVersion.Version.Build >= FirstBuildWithEsimSlots
        )
        {
            return (nint)(delegate* unmanaged<Guid*, nint, uint, Guid*, nint*, int>)&CreateInstance;
        }
        if (AllowChanges)
        {
            return 0;
        }
        // Read-only mode.
        switch (function)
        {
            case "RegCreateKeyExW":
                return (nint)
                    (delegate* unmanaged<
                        nint,
                        char*,
                        uint,
                        char*,
                        uint,
                        uint,
                        nint,
                        nint*,
                        uint*,
                        int>)
                        &OpenInsteadOfCreate;
            case "RegSetValueExW":
            case "RegSetKeyValueW":
            case "RegDeleteValueW":
            case "RegDeleteKeyExW":
            case "RegDeleteTreeW":
                return (nint)(delegate* unmanaged<int>)&RefuseWin32;
        }
        return
            function.StartsWith("PhoneSet")
            || function.StartsWith("PhoneModify")
            || function.StartsWith("PhoneMark")
            || function.StartsWith("PhoneActivate")
            || function.StartsWith("PhoneDeactivate")
            || function == "PhoneCallVoicemail"
            ? (nint)(delegate* unmanaged<int>)&Refuse
            : 0;
    }

    /// <summary>
    /// The eSIM server of Windows (MbaeApi.dll). Its reports got a SIM slot between 22499 and 22518 under the same interface
    /// ids, so NetworkMobileSettings.dll would take the slot for a text and crash. In all builds looked at (18908 to 29728) the
    /// eSIM service only lets the apps of Windows in, so this gives the answer that it would give. The SIM is then shown
    /// without the link to its eSIM.
    /// </summary>
    private static readonly Guid EsimServer = new("25D7BAFF-F559-4D0E-9EA4-B48F936956AA");
    private const int FirstBuildWithEsimSlots = 22500;

    [UnmanagedCallersOnly]
    private static int CreateInstance(Guid* type, nint outer, uint context, Guid* id, nint* result)
    {
        if (*type != EsimServer)
        {
            return CoCreateInstance(type, outer, context, id, result);
        }
        *result = 0;
        return E_ACCESSDENIED;
    }

    [UnmanagedCallersOnly]
    private static int Refuse() => E_ACCESSDENIED;

    [UnmanagedCallersOnly]
    private static int RefuseWin32() => AccessDenied;

    // A missing key is not created: the closest existing parent stands in for it, so that the defaults are shown.
    [UnmanagedCallersOnly]
    private static int OpenInsteadOfCreate(
        nint root,
        char* path,
        uint reserved,
        char* type,
        uint options,
        uint access,
        nint security,
        nint* key,
        uint* disposition
    )
    {
        if (disposition != null)
        {
            *disposition = 2; // REG_OPENED_EXISTING_KEY
        }
        access &= ~0x6u; // KEY_SET_VALUE, KEY_CREATE_SUB_KEY
        string name = path == null ? "" : new string(path);
        while (true)
        {
            int error = RegOpenKeyExW(root, name, options & 4, access, key);
            if (error != 2 || name.Length == 0)
            {
                return error;
            }
            name = name.Contains('\\') ? name[..name.LastIndexOf('\\')] : "";
        }
    }
}
