/*++

Module Name:

    SettingsLibrary.cs

Abstract:

    Loads the setting DLLs and checks which settings they can provide.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;

namespace PhoneSettings;

/// <summary>
/// Loads the unmodified setting DLLs and the PhoneOm/PhoneUtil for them from the private "modules" folder.
/// </summary>
internal static unsafe partial class SettingsLibrary
{
    private const int AccessDenied = 5;
    private const int E_ACCESSDENIED = unchecked((int)0x80070005);
    public const int NotFound = unchecked((int)0x80070490); // ERROR_NOT_FOUND
    private const uint CellularLines = 128; // what CallsSettings.dll itself passes to PhoneGetLinesEx

    // Which DLL has a setting. The rest of a cellular setting comes from the database of its SIM, see SettingsDatabase.
    private static readonly (string Prefix, string Module)[] Modules =
    [
        ("SystemSettings_Calls_", "CallsSettings.dll"),
        (Messaging, "MessagingSettingsHandlers.dll"),
        ("SystemSettings_Mobile_Cellular_Connections", "NetworkMobileSettings.dll"),
        ("SystemSettings_WiFiCalling", "WiFiCallingHandlers.dll"),
        ("SystemSettings_DataUsage_", "DataUsageHandlers.dll"),
        ("SystemSettings_PCSystem_", "AboutSettingsHandlers.dll"),
    ];

    /// <summary>
    /// The apps that extend a page. The DLL for them is part of Windows and belongs to its own list of these apps, so it is
    /// not brought along. Where Windows doesn't have it, there is nothing to list.
    /// </summary>
    private const string Extensions = "SystemSettings_SettingsExtensibility_",
        ExtensionsModule = "SystemSettings.SettingsExtensibility.dll";

    /// <summary>
    /// Settings still on the 18362 page whose handlers are in 17763. The 18362
    /// module checks the SIM name for group visibility but no longer creates its
    /// setting. Request these entries only from the matching SIM in 17763.
    /// </summary>
    private static readonly string[] OnlyIn17763 =
    [
        "SystemSettings_Connections_MobileBroadband_SimNameDisplay",
        "SystemSettings_Connections_MobileBroadband_WiFiCallingPreference",
        "SystemSettings_Connections_Sim_Import_Contacts",
    ];
    private const string Connections = "SystemSettings_Mobile_Cellular_Connections";
    private const string Module17763 = "NetworkMobileSettings17763.dll";

    private static readonly Dictionary<string, nint> GetSettingFunctions = [];
    private static nint phoneOm,
        phoneUtil,
        messagingModel;
    private static int lines;

    public static bool AllowChanges { get; private set; }

    public static void Load(string folder, bool allowChanges)
    {
        AllowChanges = allowChanges;

        // Imports are bound by name to the module that came first. So these two go first, and then what belongs to the pair of
        // Windows is bound to that one again.
        phoneUtil = LoadPrivate(folder, "PhoneUtil.dll");
        phoneOm = LoadPrivate(folder, "PhoneOm.dll");
        // Must come before the first call: some settings write while they are only being read.
        PatchImports(phoneUtil);
        nint util = LoadPrivate(Environment.SystemDirectory, "PhoneUtil.dll"),
            phone = LoadPrivate(Environment.SystemDirectory, "PhoneOm.dll");
        PatchImports(util, texts: false);
        Bind(phone, "PhoneUtil.dll", util);
        messagingModel = LoadLibraryExW("MessagingDataModel2.dll", 0, 0x800);
        if (messagingModel != 0)
        {
            PatchImports(messagingModel, texts: false);
            Bind(messagingModel, "PhoneUtil.dll", util);
            Bind(messagingModel, "PhoneOm.dll", phone);
        }
        string standIn = Path.Combine(folder, ExtensionsModule); // only there to try the page
        nint extensions = File.Exists(standIn)
            ? LoadLibraryExW(standIn, 0, 0x8)
            : LoadLibraryExW(ExtensionsModule, 0, 0x800);
        if (
            extensions != 0
            && NativeLibrary.TryGetExport(extensions, "GetSetting", out nint getExtensions)
        )
        {
            GetSettingFunctions[Extensions] = getExtensions;
        }

        foreach ((string prefix, string name) in Modules.Append((Module17763, Module17763)))
        {
            nint module = LoadPrivate(folder, name);
            PatchImports(module);
            if (name == "MessagingSettingsHandlers.dll")
            {
                ReplaceAppNames(module);
            }
            GetSettingFunctions[prefix] = NativeLibrary.GetExport(module, "GetSetting");
        }
        if (GetLineCount(out lines) < 0)
        {
            lines = 0;
        }
    }

    /// <summary>The lines of the SIMs in their order. CallsSettings.dll numbers them the same way.</summary>
    public static Guid[] Lines { get; private set; } = [];

    /// <summary>The number of SIM lines, or an error code.</summary>
    private static int GetLineCount(out int count)
    {
        count = 0;
        var initialize = (delegate* unmanaged<int>)
            NativeLibrary.GetExport(phoneOm, "PhoneAPIInitialize");
        var uninitialize = (delegate* unmanaged<int>)
            NativeLibrary.GetExport(phoneOm, "PhoneAPIUninitialize");
        var getLines = (delegate* unmanaged<uint, Guid**, uint*, int>)
            NativeLibrary.GetExport(phoneOm, "PhoneGetLinesEx");
        int hr = initialize();
        if (hr < 0)
        {
            return hr;
        }
        Guid* lines = null;
        uint found = 0;
        hr = getLines(CellularLines, &lines, &found);
        if (lines != null)
        {
            if (hr >= 0)
            {
                Lines = new ReadOnlySpan<Guid>(lines, (int)found).ToArray();
            }
            LocalFree((nint)lines);
        }
        uninitialize();
        if (hr >= 0)
        {
            count = (int)found;
        }
        return hr;
    }

    /// <summary>Calls a function of the private PhoneOm.dll that CallsSettings.dll no longer uses.</summary>
    public static int CallPhoneOm(string name, Func<nint, int> call)
    {
        if (!NativeLibrary.TryGetExport(phoneOm, name, out nint function))
        {
            return NotFound;
        }
        int hr = (
            (delegate* unmanaged<int>)NativeLibrary.GetExport(phoneOm, "PhoneAPIInitialize")
        )();
        if (hr < 0)
        {
            return hr;
        }
        hr = call(function);
        ((delegate* unmanaged<int>)NativeLibrary.GetExport(phoneOm, "PhoneAPIUninitialize"))();
        return hr;
    }

    public static int GetSetting(string id, out SettingItem? item)
    {
        item = OwnSetting.Find(id);
        if (item != null)
        {
            return 0;
        }
        if (id.StartsWith(Extensions, StringComparison.Ordinal))
        {
            return GetSettingFunctions.ContainsKey(Extensions)
                ? GetSetting(Extensions, id, out item)
                : NotFound;
        }
        string? prefix = Modules
            .FirstOrDefault(module => id.StartsWith(module.Prefix, StringComparison.Ordinal))
            .Prefix;
        if (prefix == null)
        {
            return NotFound;
        }
        // For a SIM beyond the last one CallsSettings.dll reads past the end of its line list and crashes.
        int needed =
            prefix != "SystemSettings_Calls_" ? 0
            : id.Contains("_DualSim_") || id.EndsWith("_Sim2", StringComparison.Ordinal) ? 2
            : id.EndsWith("_Sim1", StringComparison.Ordinal) ? 1
            : 0;
        if (lines < needed)
        {
            return NotFound;
        }

        //
        // The messaging handlers share an adapter. Its registration can fail even when
        // the DLL returns the requested setting.
        //

        if (prefix == Messaging)
        {
            return GetMessagingSetting(id, out item);
        }

        int hr = GetSetting(prefix, id, out item);

        if (item != null && FailoverSetting.IsNeeded(id))
        {
            item = new FailoverSetting(item);
        }

        return hr;
    }

    private static int GetSetting(string module, string id, out SettingItem? item)
    {
        item = null;
        nint name = HString.Create(id),
            unknown = 0;
        int hr = ((delegate* unmanaged<nint, nint*, int>)GetSettingFunctions[module])(
            name,
            &unknown
        );
        HString.Delete(name);
        if (hr < 0 || unknown == 0)
        {
            return hr < 0 ? hr : NotFound;
        }
        hr = SettingItem.Create(unknown, out item);
        Marshal.Release(unknown);
        return hr;
    }

    /// <summary>
    /// Check that the services needed by MessagingSettingsHandlers.dll have answered. The handler
    /// still has to initialize its own adapter and register for notifications afterwards.
    /// </summary>
    private static int PrepareMessaging(out int sims)
    {
        sims = 0;

        if (messagingModel == 0)
        {
            return unchecked((int)0x8007007E); // ERROR_MOD_NOT_FOUND
        }

        nint api = 0,
            helper = 0;

        int hr = (
            (delegate* unmanaged<nint*, int>)
                NativeLibrary.GetExport(phoneUtil, "CellularApiHelper_CreateInstance")
        )(&api);

        if (hr >= 0 && api != 0)
        {
            hr = MakeMessagingHelper(api, 0, &helper);
        }

        //
        // Release both temporary objects before waiting for the SIM list.
        //

        if (helper != 0)
        {
            Marshal.Release(helper);
        }

        if (api != 0)
        {
            Marshal.Release(api);
        }

        if (hr < 0 || api == 0 || helper == 0)
        {
            return hr < 0 ? hr : NotFound;
        }

        return WaitForSimList(out sims);
    }

    /// <summary>
    /// The list of SIMs is ready when the phone service and, where present, the RCS service
    /// have answered.
    /// </summary>
    private static int WaitForSimList(out int sims)
    {
        sims = 0;

        if (
            !NativeLibrary.TryGetExport(
                messagingModel,
                "MessagingMultiSimConverter_CreateInstanceWithPhoneOM",
                out nint create
            )
        )
        {
            return NotFound;
        }

        nint converter = 0;
        int hr = ((delegate* unmanaged<nint*, int>)create)(&converter);

        if (hr < 0 || converter == 0)
        {
            return hr < 0 ? hr : NotFound;
        }

        nint* functions = *(nint**)converter;
        int slots = 0;

        hr = ((delegate* unmanaged<nint, int*, int>)functions[3])(converter, &slots); // waits for a second

        if (hr >= 0)
        {
            sims = slots;
        }

        ((delegate* unmanaged<nint, void>)functions[18])(converter);
        Marshal.Release(converter);

        return hr;
    }

    private static nint LoadPrivate(string folder, string name)
    {
        string path = Path.Combine(folder, name);
        nint module = LoadLibraryExW(path, 0, 0x8); // LOAD_WITH_ALTERED_SEARCH_PATH
        if (module == 0)
        {
            throw LoadError(path);
        }
        // The loader answers by name where it can, so make sure this is the private file.
        char* loaded = stackalloc char[1024];
        uint length = GetModuleFileNameW(module, loaded, 1024);
        if (
            !Path.GetFullPath(path)
                .Equals(new string(loaded, 0, (int)length), StringComparison.OrdinalIgnoreCase)
        )
        {
            throw new InvalidOperationException(
                $"{name} was taken from {new string(loaded, 0, (int)length)} instead of {folder}."
            );
        }
        return module;
    }

    private static Exception LoadError(string what)
    {
        int error = Marshal.GetLastWin32Error();
        return new InvalidOperationException(
            $"{what} does not load: {Marshal.GetPInvokeErrorMessage(error)} ({error})"
        );
    }
}
