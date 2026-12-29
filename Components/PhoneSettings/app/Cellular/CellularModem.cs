/*++

Module Name:

    CellularModem.cs

Abstract:

    Stands in for the Cellular object of Windows Phone: the object itself and the modem.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using Microsoft.Win32;

namespace CallsSettingsApp;

/// <summary>
/// The "Cellular" object that NetworkMobileSettings.dll asks whether the modem and the radio of each SIM are on.
/// CellularAPI.dll only passes on what the cell manager of Windows Phone published. Desktop editions have no cell manager,
/// so with it the modem and every SIM stay "off", whatever the modem does. This one answers from mobile broadband instead.
/// It has no more than the functions that the DLL calls; all others return E_NOTIMPL.
/// </summary>
internal static unsafe partial class CellularModem
{
    public static readonly Guid ClassId = new("3f9a55b0-8355-4ce4-b6d6-a65cac63db67");

    /// <summary>
    /// CCellularExternalEventHelper of MbaeApi.dll. Current editions still register it, but the DLL no longer has it. Without
    /// it NetworkMobileSettings.dll has no settings for a SIM at all, though it only wants to be told about two states
    /// that other parts of a phone report. Nothing reports them here, so the stand-in takes the listener and stays silent.
    /// </summary>
    public static readonly Guid StatusClassId = new("002eb8c6-3d34-4848-9a6d-58e388d55908");
    private static readonly Guid StatusHelper = new("9665c3e4-1f79-4e9c-aa4a-33979835a0ed");
    private static readonly Guid Unknown = new("00000000-0000-0000-c000-000000000046"),
        Cellular = new("bc5d649c-7dd5-4fee-bbc2-b80d73abed98");
    private const int E_NOINTERFACE = unchecked((int)0x80004002),
        E_ACCESSDENIED = unchecked((int)0x80070005),
        E_FAIL = unchecked((int)0x80004005);

    // What the DLL expects. A state between on and off would not let the user change it.
    private const int PowerOff = 1,
        PowerOn = 3;
    private const int SimOn = 1,
        SimOff = 6;

    // Slots of the listeners
    private const int Added = 3,
        Done = 5,
        Changed = 3;

    private const int Slots = 64;
    private static readonly object Lock = new();
    private static readonly nint cellular,
        modem,
        statusHelper;
    private static readonly List<Sim> Sims = [];
    private static readonly List<nint> PowerListeners = [];
    private static int power = PowerOff;
    private static RadioEvents? events;

    /// <summary>One interface of the modem. The DLL finds the one of a SIM by its id.</summary>
    private sealed class Sim(string name, Guid id, uint index)
    {
        public readonly string Name = name;
        public readonly Guid Id = id;
        public readonly uint Index = index;
        public readonly List<nint> Listeners = [];
        public nint Object;
        public int State = SimOff;

        // What the network says: the state as mobile broadband numbers it, and the name
        public readonly List<nint> RegistrationListeners = [];
        public nint Status;
        public int Registration;
        public string Network = "";
    }

    static CellularModem()
    {
        statusHelper = Create(
            new()
            {
                [3] = (nint)(delegate* unmanaged<int>)&Succeed, // register and unregister the listener
                [4] = (nint)(delegate* unmanaged<int>)&Succeed,
            }
        );
        cellular = Create(
            new()
            {
                [3] = (nint)(delegate* unmanaged<nint, nint, int>)&RegisterForModems,
                [4] = (nint)(delegate* unmanaged<int>)&Succeed,
            }
        );
        modem = Create(
            new()
            {
                [5] = (nint)(delegate* unmanaged<nint, nint, int>)&RegisterForSims,
                [6] = (nint)(delegate* unmanaged<int>)&Succeed,
                [7] = (nint)(delegate* unmanaged<nint, nint, nint, int>)&RegisterForPower,
                [8] = (nint)(delegate* unmanaged<nint, nint, int>)&UnregisterForPower,
                [9] = (nint)(delegate* unmanaged<nint, int, nint, int>)&SetPower,
            }
        );
    }

    /// <summary>Whether a cell manager has published the power state, so that CellularAPI.dll can tell it.</summary>
    public static bool IsPublished()
    {
        ulong name = 0x0D8A0B2EA3BC0875; // WNF_CELL_POWER_STATE_MODEM0
        int value;
        uint stamp,
            size = sizeof(int);
        return NtQueryWnfStateData(&name, null, null, &stamp, &value, &size) == 0
            && size == sizeof(int);
    }

    public static int CreateInstance(Guid* id, nint* result)
    {
        *result = 0;
        if (*id != Cellular && *id != Unknown)
        {
            return E_NOINTERFACE;
        }
        *result = cellular;
        return 0;
    }

    public static int CreateStatusInstance(Guid* id, nint* result)
    {
        *result = 0;
        if (*id != StatusHelper && *id != Unknown)
        {
            return E_NOINTERFACE;
        }
        *result = statusHelper;
        return 0;
    }

    // ---- The objects live as long as the process, so they don't count references. ----

    private static nint Create(Dictionary<int, nint> functions)
    {
        nint* memory = (nint*)NativeMemory.Alloc(1 + Slots, (nuint)sizeof(nint));
        memory[0] = (nint)(memory + 1);
        for (int slot = 0; slot < Slots; slot++)
        {
            memory[1 + slot] = functions.GetValueOrDefault(
                slot,
                (nint)(delegate* unmanaged<int>)&NotImplemented
            );
        }
        memory[1] = (nint)(delegate* unmanaged<nint, Guid*, nint*, int>)&QueryInterface;
        memory[2] = memory[3] = (nint)(delegate* unmanaged<uint>)&Reference;
        return (nint)memory;
    }

    [UnmanagedCallersOnly]
    private static int QueryInterface(nint self, Guid* id, nint* result)
    {
        bool known =
            *id == Unknown
            || (*id == Cellular && self == cellular)
            || (*id == StatusHelper && self == statusHelper);
        *result = known ? self : 0;
        return known ? 0 : E_NOINTERFACE;
    }

    [UnmanagedCallersOnly]
    private static uint Reference() => 1;

    [UnmanagedCallersOnly]
    private static int Succeed() => 0;

    [UnmanagedCallersOnly]
    private static int NotImplemented() => unchecked((int)0x80004001);

    // Like the original, the listeners are called on another thread, after the registration has returned.
    private static void Later(nint listener, Action action)
    {
        Marshal.AddRef(listener);
        ThreadPool.QueueUserWorkItem(_ =>
        {
            try
            {
                action();
            }
            finally
            {
                Marshal.Release(listener);
            }
        });
    }

    private static nint Function(nint target, int slot) => (*(nint**)target)[slot];

    private static void Tell(nint listener, int state) =>
        ((delegate* unmanaged<nint, int, int>)Function(listener, Changed))(listener, state);

    private static void Add(List<nint> listeners, nint listener)
    {
        Marshal.AddRef(listener);
        lock (Lock)
        {
            listeners.Add(listener);
        }
    }

    private static int Remove(List<nint>? listeners, nint listener)
    {
        lock (Lock)
        {
            if (listeners == null || !listeners.Remove(listener))
            {
                return SettingsLibrary.NotFound;
            }
        }
        Marshal.Release(listener);
        return 0;
    }

    // ---- Cellular ----

    [UnmanagedCallersOnly]
    private static int RegisterForModems(nint self, nint listener)
    {
        Later(listener, () =>
        {
            Refresh();
            ((delegate* unmanaged<nint, nint, int>)Function(listener, Added))(listener, modem);
            ((delegate* unmanaged<nint, int>)Function(listener, Done))(listener);
        });
        return 0;
    }

    // ---- The modem ----

    [UnmanagedCallersOnly]
    private static int RegisterForSims(nint self, nint listener)
    {
        Later(listener, () =>
        {
            Refresh();
            Sim[] sims;
            lock (Lock)
            {
                sims = [.. Sims];
            }
            foreach (Sim sim in sims)
            {
                ((delegate* unmanaged<nint, nint, nint, int>)Function(listener, Added))(
                    listener,
                    sim.Object,
                    modem
                );
            }
            ((delegate* unmanaged<nint, nint, int>)Function(listener, Done))(listener, modem);
        });
        return 0;
    }

    [UnmanagedCallersOnly]
    private static int RegisterForPower(nint self, nint listener, nint reserved)
    {
        Add(PowerListeners, listener);
        Later(listener, () =>
        {
            Refresh();
            Tell(listener, power);
        });
        return 0;
    }

    [UnmanagedCallersOnly]
    private static int UnregisterForPower(nint self, nint listener) =>
        Remove(PowerListeners, listener);

    [UnmanagedCallersOnly]
    private static int SetPower(nint self, int state, nint reserved) =>
        SetRadio(null, state != PowerOff);
}
