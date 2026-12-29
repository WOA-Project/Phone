/*++

Module Name:

    SimMenuSetting.cs

Abstract:

    The link to the apps of the SIM.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace PhoneSettings;

/// <summary>
/// The setting of NetworkMobileSettings.dll, which is only there while the SIM has a menu. Windows itself (MbaeApi.dll) told
/// it about the menu until 22000. From 22463 on nothing does, so the menu is looked up here in the same way.
/// </summary>
internal sealed class SimMenuSetting(SettingItem original, SimLocation location)
    : ExtendedSetting(original)
{
    private const string Id = "SystemSettings_Connections_MobileBroadband_LaunchSTKUX";
    private const int FirstBuildWithoutNotice = 22463;

    private Action? menuChanged;

    public static bool IsNeeded(string id) => id == Id;

    /// <summary>Use the captured slot marker even if the connections page shows a single SIM.</summary>
    public override int GetIsApplicable(out bool value)
    {
        if (Environment.OSVersion.Version.Build < FirstBuildWithoutNotice)
        {
            return base.GetIsApplicable(out value);
        }
        value = location.HasMenu(SimMenu.IsPresent);
        return 0;
    }

    public override int GetIsEnabled(out bool value)
    {
        int hr = base.GetIsEnabled(out value);
        value = hr >= 0 && value && location.CanLaunchMenu(SimMenu.Read);
        return hr;
    }

    // A notification or a queued action can overtake a change to the menu.
    public override int Invoke() =>
        location.Check()
        && GetIsApplicable(out bool applicable) >= 0 && applicable
        && GetIsEnabled(out bool enabled) >= 0 && enabled && location.Check()
            ? base.Invoke()
            : SettingsLibrary.NotFound;

    public override int Subscribe(Action<string> changed, Action<string> listChanged)
    {
        menuChanged = () =>
        {
            changed("IsApplicable");
            changed("IsEnabled");
        };
        SimMenu.Changed += menuChanged;
        return base.Subscribe(changed, listChanged);
    }

    public override void Close()
    {
        SimMenu.Changed -= menuChanged;
        base.Close();
    }
}

/// <summary>The last menu that each SIM has set up (SET UP MENU of ETSI TS 102 223).</summary>
internal static unsafe class SimMenu
{
    // WNF_CELL_UTK_SETUP_MENU_SLOT0 and SLOT1
    private static readonly ulong[] Names = [0x0D8A0B2EA3BCE875, 0x0D8A0B2EA3BDD075];
    private const int BufferSize = 4096;

    // The notice: a header, then the command for the modem (RILUICCTOOLKITCMD) with its length and its data
    private const int SmallestNotice = 0x28,
        LengthOffset = 24 + 12,
        DataOffset = 24 + 16,
        LongestCommand = 256;
    private const byte CommandDetails = 0x01,
        Item = 0x0F,
        TagMask = 0x7F, // the other bit is "comprehension required"
        LongLength = 0x81;
    private const byte SelectItem = 0x24,
        SetUpMenu = 0x25;

    private static Action? changed;
    private static bool watching;

    public static event Action Changed
    {
        add
        {
            lock (Names)
            {
                changed += value;
                if (!watching)
                {
                    watching = true;
                    foreach (ulong name in Names)
                    {
                        nint subscription; // for as long as the app runs
                        _ = RtlSubscribeWnfStateChangeNotification(
                            &subscription,
                            name,
                            0,
                            &OnNotice,
                            0,
                            0,
                            0,
                            0
                        );
                    }
                }
            }
        }
        remove
        {
            lock (Names)
            {
                changed -= value;
            }
        }
    }

    public static bool IsPresent(int slot) => Read(slot) == true;

    public static bool? Read(int slot)
    {
        ulong name = Names[slot];
        uint stamp,
            size = BufferSize;
        byte* notice = stackalloc byte[BufferSize];
        if (NtQueryWnfStateData(&name, 0, 0, &stamp, notice, &size) < 0 || size > BufferSize)
        {
            return null;
        }
        return HasItems(new ReadOnlySpan<byte>(notice, (int)size));
    }

    /// <summary>A SIM takes its menu back with one that has a single empty item.</summary>
    public static bool HasItems(ReadOnlySpan<byte> notice)
    {
        if (notice.Length < SmallestNotice)
        {
            return false;
        }
        uint length = BitConverter.ToUInt32(notice[LengthOffset..]);
        if (length is < 3 or > LongestCommand || length > notice.Length - DataOffset)
        {
            return false;
        }

        ReadOnlySpan<byte> data = notice.Slice(DataOffset, (int)length);
        byte command = 0;
        while (data.Length >= 2)
        {
            int header = data[1] == LongLength ? 3 : 2;
            if (data.Length < header)
            {
                break;
            }
            int tag = data[0] & TagMask,
                size = data[header - 1];
            if (size > data.Length - header)
            {
                break;
            }
            if (tag == CommandDetails && size >= 2)
            {
                command = data[header + 1];
            }
            else if (tag == Item && size > 1 && command is SelectItem or SetUpMenu)
            {
                return true;
            }
            data = data[(header + size)..];
        }
        return false;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvStdcall)])]
    private static int OnNotice(
        ulong name,
        uint stamp,
        nint type,
        nint context,
        nint buffer,
        uint size
    )
    {
        changed?.Invoke();
        return 0;
    }

    [DllImport("ntdll")]
    private static extern int NtQueryWnfStateData(
        ulong* name,
        nint type,
        nint scope,
        uint* stamp,
        byte* buffer,
        uint* size
    );

    [DllImport("ntdll")]
    private static extern int RtlSubscribeWnfStateChangeNotification(
        nint* subscription,
        ulong name,
        uint stamp,
        delegate* unmanaged[Stdcall]<ulong, uint, nint, nint, nint, uint, int> callback,
        nint context,
        nint type,
        uint group,
        uint unknown
    );
}
