/*++

Module Name:

    CellularModem.Sim.cs

Abstract:

    The radio of a SIM.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using Microsoft.Win32;

namespace CallsSettingsApp;

internal static unsafe partial class CellularModem
{
    private static Sim? Find(nint self)
    {
        lock (Lock)
        {
            return Sims.Find(sim => sim.Object == self);
        }
    }

    private static readonly Dictionary<int, nint> SimFunctions = new()
    {
        [3] = (nint)(delegate* unmanaged<nint, Guid*, int>)&GetId,
        [7] = (nint)(delegate* unmanaged<nint, nint, int>)&RegisterForRegistration,
        [8] = (nint)(delegate* unmanaged<nint, nint, int>)&UnregisterForRegistration,
        [9] = (nint)(delegate* unmanaged<int>)&Succeed, // changes of the registration preferences
        [10] = (nint)(delegate* unmanaged<int>)&Succeed,
        [13] = (nint)(delegate* unmanaged<nint, nint, int>)&RegisterForState,
        [14] = (nint)(delegate* unmanaged<nint, nint, int>)&UnregisterForState,
        [35] = (nint)(delegate* unmanaged<nint, uint*, int>)&GetIndex,
        [36] = (nint)(delegate* unmanaged<nint, byte, nint, int>)&SetState,
    };

    [UnmanagedCallersOnly]
    private static int GetId(nint self, Guid* id)
    {
        *id = Find(self)!.Id;
        return 0;
    }

    [UnmanagedCallersOnly]
    private static int GetIndex(nint self, uint* index)
    {
        *index = Find(self)!.Index;
        return 0;
    }

    [UnmanagedCallersOnly]
    private static int RegisterForState(nint self, nint listener)
    {
        Sim sim = Find(self)!;
        Add(sim.Listeners, listener);
        Later(listener, () => Tell(listener, sim.State));
        return 0;
    }

    [UnmanagedCallersOnly]
    private static int UnregisterForState(nint self, nint listener) =>
        Remove(Find(self)?.Listeners, listener);

    [UnmanagedCallersOnly]
    private static int SetState(nint self, byte on, nint reserved) => SetRadio(Find(self), on != 0);
}
