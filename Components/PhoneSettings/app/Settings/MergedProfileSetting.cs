/*++

Module Name:

    MergedProfileSetting.cs

Abstract:

    One list with the eSIM profiles of both SIM slots.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

namespace PhoneSettings;

/// <summary>
/// The profiles of both SIM slots, with a button to use one of them. On the page of Windows it was a part of the modem, not
/// a setting of its own. Windows had it from 25163 to 29708, so NetworkMobileSettings.dll of 29708 is used from 29712 on. That
/// DLL also decides whether there is a list: the modem has to say that it can work on the eSIM of the slot not in use.
/// </summary>
internal sealed class MergedProfileSetting(SettingItem modems) : SettingItem
{
    public const string Id = "SystemSettings_MobileBroadband_MergedProfileListSetting";
    public const string Modems = "SystemSettings_MobileBroadband_Connections";
    public const int FirstBuildWithout = 29712;

    private const string Supported = "InactiveEsimSlotOperationsAllowed",
        List = "MergedProfileList",
        Value = "Value";

    private List<SettingItem>? all;
    private SettingItem? modem, // the one that has such a list
        profiles;
    private Action<string>? changed,
        listChanged;
    private bool reading;

    private SettingItem? Modem => modem ??= FindModem();

    private SettingItem? FindModem()
    {
        if (all == null)
        {
            reading = true;
            modems.Get(Value, out object? value);
            all = value is List<object> list ? list.OfType<SettingItem>().ToList() : [];
            foreach (SettingItem item in all)
            {
                if (changed != null)
                {
                    item.Subscribe(name => OnModemChanged(item, name), _ => { });
                }
            }
            reading = false;
        }
        return all.Find(IsSupported);
    }

    private static bool IsSupported(SettingItem modem) =>
        modem.Get(Supported, out object? value) >= 0 && value is true;

    private SettingItem? Profiles
    {
        get
        {
            if (
                profiles == null
                && Modem is { } found
                && found.Get(List, out object? value) >= 0
                && value is SettingItem list
            )
            {
                profiles = list;
                if (changed != null)
                {
                    profiles.Subscribe(_ => changed?.Invoke(Value), name => listChanged?.Invoke(name));
                }
            }
            return profiles;
        }
    }

    public override int GetId(out string value)
    {
        value = Id;
        return 0;
    }

    public override int GetType(out SettingType value)
    {
        value = SettingType.Collection;
        return 0;
    }

    public override int GetIsSetByGroupPolicy(out bool value)
    {
        value = false;
        return 0;
    }

    public override int GetIsEnabled(out bool value)
    {
        value = true;
        return 0;
    }

    public override int GetIsApplicable(out bool value)
    {
        value = Modem is { } found && IsSupported(found);
        return 0;
    }

    public override int GetDescription(out string value)
    {
        value = "";
        return 0;
    }

    public override int GetIsUpdating(out bool value)
    {
        value = false;
        return 0;
    }

    /// <summary>Everything but the list itself, such as the warnings and the databases of the slots, belongs to the modem.</summary>
    public override int Get(string name, out object? value)
    {
        SettingItem? source = name == Value ? Profiles : Modem;
        if (source == null)
        {
            value = null;
            return SettingsLibrary.NotFound;
        }
        return source.Get(name, out value);
    }

    public override object? ReadListAgain(string name) =>
        name == Value ? profiles?.ReadListAgain(name) : null;

    public override int Set(string name, object value) =>
        Modem is { } found ? found.Set(name, value) : SettingsLibrary.NotFound;

    public override int Invoke() => SettingsLibrary.NotFound;

    public override int Subscribe(Action<string> changed, Action<string> listChanged)
    {
        this.changed = changed;
        this.listChanged = listChanged;
        return modems.Subscribe(
            name =>
            {
                if (name == Value)
                {
                    OnModemsChanged();
                }
            },
            _ => OnModemsChanged()
        );
    }

    // Reports come on any thread, and settings are only used on their own one. Those that come from reading say nothing new.
    private void OnModemsChanged()
    {
        if (reading)
        {
            return;
        }
        SettingsThread.Post(() =>
        {
            if (changed != null)
            {
                CloseModems();
                changed("");
            }
        });
    }

    private void OnModemChanged(SettingItem item, string name)
    {
        if (reading)
        {
            return;
        }
        if (name == Supported)
        {
            SettingsThread.Post(() =>
            {
                CloseProfiles();
                changed?.Invoke("");
            });
        }
        else if (item == modem && name.Length != 0)
        {
            changed?.Invoke(name);
        }
    }

    private void CloseProfiles()
    {
        profiles?.Close();
        profiles = null;
        modem = null;
    }

    private void CloseModems()
    {
        CloseProfiles();
        all?.ForEach(item => item.Close());
        all = null;
    }

    public override void Close()
    {
        changed = null;
        listChanged = null;
        CloseModems();
        modems.Close();
    }
}
