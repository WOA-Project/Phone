/*++

Module Name:

    CellularModem.Registration.cs

Abstract:

    The registration of a SIM in a network.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using Microsoft.Win32;

namespace CallsSettingsApp;

internal static unsafe partial class CellularModem
{
    private static readonly Dictionary<int, nint> StatusFunctions = new()
    {
        [5] = (nint)(delegate* unmanaged<nint, uint*, int>)&GetRejectReason,
        [6] = (nint)(delegate* unmanaged<nint, byte*, int>)&GetOperator,
        [7] = (nint)(delegate* unmanaged<nint, int*, int>)&GetRegistration,
        [8] = (nint)(delegate* unmanaged<nint, byte*, int>)&GetNetworkCode,
    };

    private static Sim? FindStatus(nint self)
    {
        lock (Lock)
        {
            return Sims.Find(sim => sim.Status == self);
        }
    }

    private static void TellRegistration(nint listener, Sim sim)
    {
        nint status = sim.Status;
        ((delegate* unmanaged<nint, nint*, uint, nint, int>)Function(listener, Changed))(
            listener,
            &status,
            1,
            sim.Object
        );
    }

    [UnmanagedCallersOnly]
    private static int RegisterForRegistration(nint self, nint listener)
    {
        Sim sim = Find(self)!;
        Add(sim.RegistrationListeners, listener);
        Later(listener, () => TellRegistration(listener, sim));
        return 0;
    }

    [UnmanagedCallersOnly]
    private static int UnregisterForRegistration(nint self, nint listener) =>
        Remove(Find(self)?.RegistrationListeners, listener);

    [UnmanagedCallersOnly]
    private static int GetRejectReason(nint self, uint* reason)
    {
        *reason = 0; // mobile broadband has other numbers for it
        return 0;
    }

    /// <summary>RILOPERATORNAMES: size, which names follow, a number, then the long name of 32 characters and three others.</summary>
    [UnmanagedCallersOnly]
    private static int GetOperator(nint self, byte* names)
    {
        const int Size = 156,
            LongName = 12,
            Length = 32;
        new Span<byte>(names, Size).Clear();
        *(int*)names = Size;
        string network = FindStatus(self)!.Network;
        if (network.Length == 0)
        {
            return 0;
        }
        *(int*)(names + 4) = 1;
        network
            .AsSpan(0, Math.Min(network.Length, Length - 1))
            .CopyTo(new Span<char>(names + LongName, Length));
        return 0;
    }

    /// <summary>RILREGSTAT, which has another order than the states of mobile broadband.</summary>
    [UnmanagedCallersOnly]
    private static int GetRegistration(nint self, int* state)
    {
        *state = FindStatus(self)!.Registration switch
        {
            1 => 1, // not registered
            2 => 3, // searching
            3 => 2, // home
            4 => 5, // roaming
            5 => 6, // partner
            6 => 4, // denied
            _ => 0,
        };
        return 0;
    }

    [UnmanagedCallersOnly]
    private static int GetNetworkCode(nint self, byte* code)
    {
        new Span<byte>(code, 32).Clear(); // only for the trace of the DLL
        return 0;
    }
}
