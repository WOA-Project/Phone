/*++

Module Name:

    SettingsLibrary.Imports.cs

Abstract:

    Replaces functions that the setting DLLs import, in the memory of this process only.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;

namespace CallsSettingsApp;

internal static unsafe partial class SettingsLibrary
{
    // phone: the PhoneOm.dll for a module that would only look for it by name later, when there are two of that name.
    // modem: the module shows the state of the modem, see CellularModem.
    private static void PatchImports(
        nint module,
        bool texts = true,
        nint phone = 0,
        bool modem = false
    )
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
                ulong* name = (ulong*)(image + names);
                bool bind =
                    phone != 0
                    && "PhoneOm.dll".Equals(
                        Marshal.PtrToStringAnsi(
                            (nint)(image + *(uint*)(entry + (directory == 1 ? 12 : 4)))
                        ),
                        StringComparison.OrdinalIgnoreCase
                    );
                nint* slot = (nint*)(image + slots);
                for (; *name != 0; name++, slot++)
                {
                    if ((long)*name < 0)
                    {
                        continue; // by ordinal
                    }
                    string function = Marshal.PtrToStringAnsi((nint)(image + (uint)*name + 2))!;
                    nint target =
                        modem && function == "CoCreateInstance"
                            ? (nint)
                                (delegate* unmanaged<Guid*, nint, uint, Guid*, nint*, int>)
                                    &CreateModemInstance
                            : Replacement(function, texts);
                    if (target == 0 && bind)
                    {
                        NativeLibrary.TryGetExport(phone, function, out target);
                    }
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
        if (function == "CoCreateInstance")
        {
            return (nint)(delegate* unmanaged<Guid*, nint, uint, Guid*, nint*, int>)&CreateInstance;
        }
        if (function == "CellMessagingHelper_CreateInstance")
        {
            return (nint)(delegate* unmanaged<nint, nint, nint*, int>)&CreateMessagingHelper;
        }
        if (texts && function == "RoGetActivationFactory")
        {
            return (nint)(delegate* unmanaged<nint, Guid*, nint*, int>)&GetFactory;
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

    [UnmanagedCallersOnly]
    private static int Refuse() => E_ACCESSDENIED;

    [UnmanagedCallersOnly]
    private static int RefuseWin32() => AccessDenied;

    private static readonly Guid CellularApi = new("3f9a55b0-8355-4ce4-b6d6-a65cac63db67"),
        CellularApiOem = new("9d27b916-4f17-4ee8-a71c-d84222993d64");
    private static readonly Guid ClassFactory = new("00000001-0000-0000-c000-000000000046");
    private static nint cellularApiClass;

    // A registered CellularAPI.dll comes first: it belongs to the modem driver of this machine.
    [UnmanagedCallersOnly]
    private static int CreateInstance(
        Guid* type,
        nint outer,
        uint context,
        Guid* id,
        nint* result
    ) => Create(type, outer, context, id, result);

    [UnmanagedCallersOnly]
    private static int CreateModemInstance(
        Guid* type,
        nint outer,
        uint context,
        Guid* id,
        nint* result
    )
    {
        if (*type == CellularModem.ClassId && !CellularModem.IsPublished())
        {
            return CellularModem.CreateInstance(id, result);
        }
        return Create(type, outer, context, id, result);
    }

    private static int Create(Guid* type, nint outer, uint context, Guid* id, nint* result)
    {
        int hr = CoCreateInstance(type, outer, context, id, result);
        if (hr < 0 && *type == CellularModem.StatusClassId)
        {
            return CellularModem.CreateStatusInstance(id, result);
        }
        if (hr >= 0 || cellularApiClass == 0 || (*type != CellularApi && *type != CellularApiOem))
        {
            return hr;
        }
        Guid factoryId = ClassFactory;
        nint factory = 0;
        hr = ((delegate* unmanaged<Guid*, Guid*, nint*, int>)cellularApiClass)(
            type,
            &factoryId,
            &factory
        );
        if (hr < 0)
        {
            return hr;
        }
        hr = ((delegate* unmanaged<nint, nint, Guid*, nint*, int>)(*(nint**)factory)[3])(
            factory,
            outer,
            id,
            result
        );
        Marshal.Release(factory);
        return hr;
    }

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
