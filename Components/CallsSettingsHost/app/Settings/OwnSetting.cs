/*++

Module Name:

    OwnSetting.cs

Abstract:

    The settings that this app has itself.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace CallsSettingsApp;

/// <summary>
/// The settings that no DLL of a build brings along. Which app manages the recorded calls was once a setting of
/// CallsSettings.dll; the last DLL with it needs four DLLs that Windows no longer has, so its few calls are made here. Two
/// say why something isn't there. The last one opens the app that sets up visual voicemail, if it is installed: no page of
/// the builds leads to it. Its texts are those of that app.
/// </summary>
internal sealed unsafe class OwnSetting : SettingItem
{
    public const string Prefix = "CallsSettingsApp_";
    public const string RecordingApplication =
        "SystemSettings_Calls_Other_RecordingApplicationPicker";
    public const string RecordingNotice = Prefix + "RecordingNotAvailable",
        ChatNotice = Prefix + "ChatNotAvailable";
    public const string VoicemailSetup = Prefix + "VoicemailSetup"; // _Sim1 or _Sim2
    private const string Wizard = "VisualVoicemailWizard";

    private const string NoApps = "SystemSettings_Calls_CallRecordingNoApps",
        Off = "ToggleSwitchOffContent"; // texts of the builds
    private const int FamilySize = 65; // PACKAGE_FAMILY_NAME_MAX_LENGTH + 1

    private readonly string id;
    private bool supported;
    private string chosen = "";
    private (string Family, string Name)[] apps = [];
    private string? wizard; // full name of its package
    private SettingItem? visualVoicemail; // the switch for the same SIM

    private OwnSetting(string id) => this.id = id;

    /// <summary>Null for a setting that isn't one of these.</summary>
    public static OwnSetting? Find(string id)
    {
        if (id != RecordingApplication && !id.StartsWith(Prefix, StringComparison.Ordinal))
        {
            return null;
        }
        var setting = new OwnSetting(id);
        if (setting.IsSetup)
        {
            setting.FindWizard();
        }
        else if (id != ChatNotice)
        {
            setting.ReadApps();
        }
        return setting;
    }

    private bool IsSetup => id.StartsWith(VoicemailSetup, StringComparison.Ordinal);

    public override int GetId(out string value)
    {
        value = id;
        return 0;
    }

    public override int GetType(out SettingType value)
    {
        value =
            id == RecordingApplication ? SettingType.List
            : IsSetup ? SettingType.Action
            : SettingType.DisplayString;
        return 0;
    }

    public override int GetIsSetByGroupPolicy(out bool value)
    {
        value = false;
        return 0;
    }

    public override int GetIsEnabled(out bool value)
    {
        value = id != RecordingApplication || apps.Length > 0;
        return 0;
    }

    public override int GetIsApplicable(out bool value)
    {
        value = id switch
        {
            RecordingNotice => !supported,
            ChatNotice => !HasChat(),
            RecordingApplication => true,
            _ => CanSetUp(),
        };
        return 0;
    }

    public override int GetDescription(out string value)
    {
        value = IsSetup ? WizardText("SetupCommand/Content") : "";
        return 0;
    } // the page has the other texts

    public override int GetIsUpdating(out bool value)
    {
        value = false;
        return 0;
    }

    public override int Get(string name, out object? value)
    {
        value = null;
        if (IsSetup)
        {
            value = name switch
            {
                "Title" => WizardText("IDS_VVMWIZ_SETUP_TITLE_FORMAT")
                    .Replace("%s", WizardText("IDS_VVM")),
                "ActionDescription" => WizardText("SetupInstructions/Text"),
                "Address" => "ms-vvmwizard:?DefaultPhoneLineId="
                    + SettingsLibrary.Lines[id[^1] - '1'].ToString("B"),
                _ => null,
            };
            return value == null ? SettingsLibrary.NotFound : 0;
        }
        if (id != RecordingApplication)
        {
            return SettingsLibrary.NotFound;
        }
        switch (name)
        {
            case "PossibleValues":
                value = (
                    apps.Length == 0 ? [NoApps] : apps.Select(app => app.Name).Prepend(Off)
                ).ToList<object>();
                return 0;
            case "Value":
                value =
                    apps.Length == 0
                        ? NoApps
                        : apps.FirstOrDefault(app => app.Family == chosen).Name ?? Off;
                return 0;
        }
        return SettingsLibrary.NotFound;
    }

    public override int Set(string name, object value)
    {
        if (id != RecordingApplication || name != "Value" || value is not string text)
        {
            return SettingsLibrary.NotFound;
        }
        string? family = null;
        if (text != Off && (family = apps.FirstOrDefault(app => app.Name == text).Family) == null)
        {
            return SettingsLibrary.NotFound;
        }
        int hr = SettingsLibrary.CallPhoneOm("PhoneSetRecordingApplication", function =>
        {
            fixed (char* buffer = family)
            {
                return ((delegate* unmanaged<char*, int>)function)(buffer); // null for none
            }
        });
        ReadApps();
        return hr;
    }

    public override int Invoke() => SettingsLibrary.NotFound;

    public override int Subscribe(Action<string> changed, Action<string> listChanged) =>
        visualVoicemail?.Subscribe(changed, listChanged) ?? 0; // the others are read again whenever the page is opened

    public override void Close()
    {
        visualVoicemail?.Close();
        visualVoicemail = null;
    }

    private void FindWizard()
    {
        try
        {
            // The family name depends on the certificate, so the address finds the package.
            string? family = Windows
                .System.Launcher.FindUriSchemeHandlersAsync("ms-vvmwizard")
                .AsTask()
                .Result.Select(app => app.PackageFamilyName)
                .FirstOrDefault(name => name.StartsWith(Wizard + "_", StringComparison.Ordinal));
            if (family == null)
            {
                return;
            }
            uint count = 1,
                length = 256;
            nint name;
            char* buffer = stackalloc char[(int)length];
            if (
                GetPackagesByPackageFamily(family, &count, &name, &length, buffer) == 0
                && count == 1
            )
            {
                wizard = new string((char*)name);
            }
        }
        catch (Exception e) when (e is AggregateException or COMException)
        {
            return;
        }
        if (wizard != null)
        {
            SettingsLibrary.GetSetting(
                "SystemSettings_Calls_Voicemail_ToggleVisualVoicemail" + id[^5..],
                out visualVoicemail
            );
        }
    }

    /// <summary>With visual voicemail from the carrier, as long as it isn't set up.</summary>
    private bool CanSetUp() =>
        wizard != null
        && visualVoicemail != null
        && visualVoicemail.GetIsApplicable(out bool there) >= 0
        && there
        && visualVoicemail.Get("Value", out object? on) >= 0
        && on is false;

    private string WizardText(string name)
    {
        char* text = stackalloc char[1024];
        return
            wizard != null
            && SHLoadIndirectString(
                $"@{{{wizard}?ms-resource://{Wizard}/resources/{name}}}",
                text,
                1024,
                0
            ) >= 0
            ? new string(text)
            : "";
    }

    [DllImport("kernel32", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern int GetPackagesByPackageFamily(
        string family,
        uint* count,
        nint* names,
        uint* length,
        char* buffer
    );

    [DllImport("shlwapi", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern int SHLoadIndirectString(
        string source,
        char* text,
        uint size,
        nint reserved
    );

    [StructLayout(LayoutKind.Sequential)]
    private struct AppEntry
    {
        public char* Family,
            Name;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct AppList
    {
        public uint Count;
        public AppEntry* Entries;
    }

    /// <summary>Whatever goes wrong here means that there is no recording: the phone service, or its adapter, isn't there.</summary>
    private void ReadApps()
    {
        int isSupported = 0,
            isChosen = 0;
        string family = "";
        var found = new List<(string, string)>();
        int hr = SettingsLibrary.CallPhoneOm("PhoneGetRecordingApplications", function =>
        {
            int first = 0,
                second = 0;
            char* preferred = stackalloc char[FamilySize];
            preferred[0] = '\0';
            AppList list = default;
            int result = ((delegate* unmanaged<int*, int*, char*, uint, AppList*, int>)function)(
                &first,
                &second,
                preferred,
                FamilySize,
                &list
            );
            if (result < 0)
            {
                return result;
            }
            for (uint i = 0; i < list.Count; i++)
            {
                found.Add((new string(list.Entries[i].Family), new string(list.Entries[i].Name)));
            }
            (isSupported, isChosen, family) = (first, second, new string(preferred));
            nint memory = (nint)(&list);
            SettingsLibrary.CallPhoneOm("PhoneFreeRecordingApplicationList", free =>
            {
                ((delegate* unmanaged<nint, void>)free)(memory);
                return 0;
            });
            return result;
        });
        supported = hr >= 0 && isSupported != 0;
        apps = supported ? [.. found] : [];
        chosen = isChosen != 0 ? family : "";
    }

    /// <summary>
    /// Whether there is anything to set up for chat, or at least the service that could offer it. Only looks whether the
    /// class of the service is registered: asking for an object would start the service.
    /// </summary>
    private static bool HasChat()
    {
        using (
            RegistryKey? key = Registry.LocalMachine.OpenSubKey(
                @"SOFTWARE\Microsoft\WindowsRuntime\ActivatableClassId\Windows.Phone.Restricted.Cellular.Rcs.ImsClientWatcher"
            )
        )
        {
            if (key != null)
            {
                return true;
            }
        }
        if (
            SettingsLibrary.GetSetting(
                "SystemSettings_Messaging_RcsEnabled1",
                out SettingItem? setting
            ) < 0
            || setting == null
        )
        {
            return false;
        }
        bool there = setting.GetIsApplicable(out bool applicable) >= 0 && applicable;
        setting.Close();
        return there;
    }
}
