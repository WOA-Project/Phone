/*++

Module Name:

    SettingsLibrary.cs

Abstract:

    Loads the setting DLLs and gets settings from them.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;

namespace CallsSettingsApp;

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
        ("SystemSettings_Messaging_", "MessagingSettingsHandlers.dll"),
        ("SystemSettings_Mobile_Cellular_Connections", "NetworkMobileSettings.dll"),
        ("SystemSettings_WiFiCalling", "WiFiCallingHandlers.dll"),
        ("SystemSettings_DataUsage_", "DataUsageHandlers.dll"),
    ];

    /// <summary>
    /// The apps that extend a page. The DLL for them is part of Windows and belongs to its own list of these apps, so it is
    /// not brought along. Where Windows doesn't have it, there is nothing to list.
    /// </summary>
    private const string Extensions = "SystemSettings_SettingsExtensibility_",
        ExtensionsModule = "SystemSettings.SettingsExtensibility.dll";

    /// <summary>
    /// The settings of a SIM that 18362 still has on its page, but no longer in its DLL. 17763 is the last build with both.
    /// Nothing else is taken from its DLL.
    /// </summary>
    private static readonly string[] OnlyIn17763 =
    [
        "SystemSettings_Connections_MobileBroadband_WiFiCallingPreference",
        "SystemSettings_Connections_Sim_Import_Contacts",
    ];
    private const string Connections = "SystemSettings_Mobile_Cellular_Connections";
    private const string Module17763 = "NetworkMobileSettings17763.dll";

    private static readonly Dictionary<string, nint> GetSettingFunctions = [];
    private static List<object>? sims17763;
    private static nint phoneOm,
        phoneUtil,
        messagingModel;
    private static int lines,
        messagingState = 1,
        messagingSims = 2;
    private static long messagingRetry;

    public static bool AllowChanges { get; private set; }

    public static void Load(string folder, bool allowChanges)
    {
        AllowChanges = allowChanges;

        // The inbox pair goes first, so that the inbox PhoneOm is bound to the inbox PhoneUtil.
        nint inbox = LoadLibraryExW(
            Path.Combine(Environment.SystemDirectory, "PhoneOm.dll"),
            0,
            0x800
        );
        if (inbox == 0)
        {
            throw LoadError("the PhoneOm.dll of Windows");
        }
        // The same goes for the messaging components: they belong to that pair.
        messagingModel = LoadLibraryExW("MessagingDataModel2.dll", 0, 0x800);
        if (messagingModel != 0)
        {
            PatchImports(messagingModel, texts: false, phone: inbox);
        }
        nint inboxUtil = LoadLibraryExW("PhoneUtil.dll", 0, 0x800);
        if (inboxUtil != 0)
        {
            PatchImports(inboxUtil, texts: false);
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

        var context = new ActCtx
        {
            Size = (uint)sizeof(ActCtx),
            Flags = 0x4, // ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID
        };
        nint handle;
        fixed (
            char* source = Path.Combine(folder, "modules.manifest"),
                directory = folder
        )
        {
            context.Source = source;
            context.AssemblyDirectory = directory;
            handle = CreateActCtxW(&context);
        }
        if (handle == -1 || !ActivateActCtx(handle, out nint cookie))
        {
            throw LoadError("modules.manifest");
        }
        try
        {
            phoneOm = LoadPrivate(folder, "PhoneOm.dll");
            phoneUtil = LoadPrivate(folder, "PhoneUtil.dll");
            // Must come before the first call: some settings write while they are only being read.
            PatchImports(phoneUtil);
            foreach ((string prefix, string name) in Modules.Append((Module17763, Module17763)))
            {
                nint module = LoadPrivate(folder, name);
                PatchImports(module, modem: name == "NetworkMobileSettings.dll");
                if (name == "MessagingSettingsHandlers.dll")
                {
                    ReplaceAppNames(module);
                }
                GetSettingFunctions[prefix] = NativeLibrary.GetExport(module, "GetSetting");
            }
            LoadCellularApi(folder);
        }
        finally
        {
            DeactivateActCtx(0, cookie);
        }
        if (GetLineCount(out lines) < 0)
        {
            lines = 0;
        }
    }

    /// <summary>
    /// The messaging components of Windows are there on every edition, but the CellularAPI.dll they work with is gone from
    /// current ones. The private copy stands in where none is registered, see <see cref="CreateInstance"/>.
    /// </summary>
    private static void LoadCellularApi(string folder)
    {
        // CellularAPI.dll loads these two by name when it needs them, and then gets the ones that are already there.
        foreach (string name in (string[])["rilproxy.dll", "wsplib.dll"])
        {
            if (LoadLibraryExW(name, 0, 0x800) == 0)
            {
                LoadPrivate(folder, name);
            }
        }
        nint cellularApi = LoadPrivate(folder, "CellularAPI.dll");
        PatchImports(cellularApi);
        cellularApiClass = NativeLibrary.GetExport(cellularApi, "DllGetClassObject");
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
        if (
            prefix.EndsWith("Messaging_", StringComparison.Ordinal)
            && PrepareMessaging() is < 0 and int error
        )
        {
            return error;
        }
        // The same goes for MessagingSettingsHandlers.dll, which has no object for the second SIM then.
        if (
            prefix.EndsWith("Messaging_", StringComparison.Ordinal)
            && id.EndsWith('2')
            && messagingSims < 2
        )
        {
            return NotFound;
        }
        return GetSetting(prefix, id, out item);
    }

    /// <summary>
    /// A setting of a SIM from the DLL of 17763. Both DLLs list the SIMs by their index, so the position finds the same one;
    /// with a different number of SIMs, for example while one is being switched, there is no answer.
    /// </summary>
    public static int GetSimSetting(string id, int position, int count, out SettingItem? item)
    {
        item = null;
        if (!OnlyIn17763.Contains(id))
        {
            return NotFound;
        }
        int result = GetSimDatabase(position, count, out SettingsDatabase? database);
        if (database == null)
        {
            return result < 0 ? result : NotFound;
        }
        result = database.GetSetting(id, out item);
        database.Close();
        return result;
    }

    /// <summary>
    /// All settings of a SIM from the DLL of 17763. The one of 18362 has them too, but its SIMs no longer lead there: they
    /// always answer that they have none.
    /// </summary>
    public static int GetSimDatabase(int position, int count, out SettingsDatabase? database)
    {
        database = null;
        if (sims17763?.Count != count)
        {
            // The list stays: its entries follow the state of the modem on their own.
            int hr = GetSetting(Module17763, Connections, out SettingItem? connections);
            if (hr < 0)
            {
                return hr;
            }
            hr = connections!.Get("Value", out object? value);
            sims17763 = value as List<object>;
            if (hr < 0)
            {
                return hr;
            }
        }
        if (sims17763?.Count != count || sims17763[position] is not SettingItem sim)
        {
            return NotFound;
        }
        int result = sim.Get("DynamicSettingsDatabaseValue", out object? found);
        database = found as SettingsDatabase;
        return result < 0 || database != null ? result : NotFound;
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
    /// MessagingSettingsHandlers.dll keeps going when it can't reach the messaging components, and then crashes. So the
    /// objects that it asks for at the start are made here first. A component that is not ready yet gets another chance later.
    /// </summary>
    private static int PrepareMessaging()
    {
        if (messagingState == 0 || messagingState < 0 && Environment.TickCount64 < messagingRetry)
        {
            return messagingState;
        }
        nint api = 0,
            helper = 0;
        int hr = (
            (delegate* unmanaged<nint*, int>)
                NativeLibrary.GetExport(phoneUtil, "CellularApiHelper_CreateInstance")
        )(&api);
        if (hr >= 0 && api != 0)
        {
            if (messagingModel == 0)
            {
                hr = unchecked((int)0x8007007E); // ERROR_MOD_NOT_FOUND
            }
            else
            {
                hr = MakeMessagingHelper(api, 0, &helper);
            }
        }
        if (helper != 0)
        {
            Marshal.Release(helper);
        }
        if (api != 0)
        {
            Marshal.Release(api);
        }
        if (hr >= 0 && api != 0)
        {
            hr = WaitForSimList();
        }
        messagingRetry = Environment.TickCount64 + 10000;
        return messagingState = Math.Min(hr, 0);
    }

    /// <summary>The list of SIMs is only there when the phone service and, where there is one, the RCS service have answered.</summary>
    private static int WaitForSimList()
    {
        if (
            !NativeLibrary.TryGetExport(
                messagingModel,
                "MessagingMultiSimConverter_CreateInstanceWithPhoneOM",
                out nint create
            )
        )
        {
            return 0;
        }
        nint converter = 0;
        int hr = ((delegate* unmanaged<nint*, int>)create)(&converter);
        if (hr < 0 || converter == 0)
        {
            return hr;
        }
        nint* functions = *(nint**)converter;
        int slots = 0;
        hr = ((delegate* unmanaged<nint, int*, int>)functions[3])(converter, &slots); // waits for a second
        if (hr >= 0)
        {
            messagingSims = slots;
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
