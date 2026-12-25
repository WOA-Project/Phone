/*++

Module Name:

    CellularModem.Broadband.cs

Abstract:

    Reads and switches the radios through mobile broadband.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using Microsoft.Win32;

namespace CallsSettingsApp;

internal static unsafe partial class CellularModem
{
    private static IMbnInterface[] Interfaces()
    {
        try
        {
            var manager = (IMbnInterfaceManager)
                Activator.CreateInstance(
                    Type.GetTypeFromCLSID(new("bdfee05b-4418-11dd-90ed-001c257ccff1"))!
                )!;
            return [.. manager.GetInterfaces().Cast<IMbnInterface>()];
        }
        catch (Exception e)
            when (e is COMException or InvalidCastException or NullReferenceException)
        {
            return [];
        } // no modem
    }

    private static int SetRadio(Sim? only, bool on)
    {
        if (!SettingsLibrary.AllowChanges)
        {
            return E_ACCESSDENIED;
        }
        try
        {
            foreach (IMbnInterface item in Interfaces())
            {
                if (only == null || item.InterfaceID == only.Name)
                {
                    ((IMbnRadio)item).SetSoftwareRadioState(on ? 1 : 0, out _);
                }
            }
            return 0;
        }
        catch (Exception e)
            when (e is COMException or InvalidCastException or UnauthorizedAccessException)
        {
            return e.HResult < 0 ? e.HResult : E_FAIL;
        }
    }

    /// <summary>Reads the state of the radios and tells the listeners what has changed.</summary>
    private static void Refresh()
    {
        Watch();
        var found = new List<(string Name, bool On, int Registration, string Network)>();
        bool hardware = false;
        foreach (IMbnInterface item in Interfaces())
        {
            try
            {
                var radio = (IMbnRadio)item;
                bool available = radio.HardwareRadioState != 0;
                hardware |= available;
                (int registration, string network) = ReadRegistration(item);
                found.Add(
                    (
                        item.InterfaceID,
                        available && radio.SoftwareRadioState != 0,
                        registration,
                        network
                    )
                );
            }
            catch (Exception e) when (e is COMException or InvalidCastException) { }
        }
        // The modem is off in airplane mode. With only the radio of a SIM off, it stays on, so that the SIM can come back.
        bool airplane =
            Registry.GetValue(
                @"HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\RadioManagement\SystemRadioState",
                "",
                0
            )
                is int state
            && state != 0;
        var news = new List<(nint Listener, int State)>();
        var registrations = new List<(nint Listener, Sim Sim)>();
        lock (Lock)
        {
            int now = hardware && !airplane ? PowerOn : PowerOff;
            if (now != power)
            {
                news.AddRange(PowerListeners.Select(listener => (listener, now)));
            }
            power = now;
            foreach ((string name, bool on, int registration, string network) in found)
            {
                Sim? sim = Sims.Find(sim => sim.Name == name);
                if (sim == null)
                {
                    Sims.Add(
                        sim = new(name, GetVoiceId(name), (uint)Sims.Count)
                        {
                            Object = Create(SimFunctions),
                            Status = Create(StatusFunctions),
                        }
                    );
                }
                int next = on && !airplane ? SimOn : SimOff;
                if (next != sim.State)
                {
                    news.AddRange(sim.Listeners.Select(listener => (listener, next)));
                }
                sim.State = next;
                if (registration != sim.Registration || network != sim.Network)
                {
                    registrations.AddRange(
                        sim.RegistrationListeners.Select(listener => (listener, sim))
                    );
                }
                sim.Registration = registration;
                sim.Network = network;
            }
            foreach ((nint listener, _) in news)
            {
                Marshal.AddRef(listener);
            }
            foreach ((nint listener, _) in registrations)
            {
                Marshal.AddRef(listener);
            }
        }
        foreach ((nint listener, int next) in news)
        {
            Tell(listener, next);
            Marshal.Release(listener);
        }
        foreach ((nint listener, Sim sim) in registrations)
        {
            TellRegistration(listener, sim);
            Marshal.Release(listener);
        }
    }

    private static (int State, string Network) ReadRegistration(IMbnInterface item)
    {
        try
        {
            var registration = (IMbnRegistration)item;
            int state = registration.GetRegisterState();
            string? network = null;
            try
            {
                network = registration.GetProviderName();
            }
            catch (COMException) { } // the DLL has a text for a network without a name
            return (state, network ?? "");
        }
        catch (Exception e) when (e is COMException or InvalidCastException)
        {
            return (0, "");
        } // for example no SIM
    }

    /// <summary>The id that NetworkMobileSettings.dll reads for its SIM, from the same place.</summary>
    private static Guid GetVoiceId(string name)
    {
        const int InterfaceObject = 7,
            CellularVoiceGuid = 0x794;
        if (!Guid.TryParse(name, out Guid id) || WwanOpenHandle(1, 0, out _, out nint client) != 0)
        {
            return default;
        }
        Guid found = default;
        if (
            WwanQueryInterface(client, &id, InterfaceObject, 0, out uint size, out nint data, 0, 0)
            == 0
        )
        {
            if (size >= CellularVoiceGuid + sizeof(Guid))
            {
                found = *(Guid*)(data + CellularVoiceGuid);
            }
            WwanFreeMemory(data);
        }
        _ = WwanCloseHandle(client, 0);
        return found;
    }

    private static void Watch()
    {
        lock (Lock)
        {
            if (events != null)
            {
                return;
            }
            events = new();
        }
        try
        {
            var manager = (IConnectionPointContainer)
                Activator.CreateInstance(
                    Type.GetTypeFromCLSID(new("bdfee05b-4418-11dd-90ed-001c257ccff1"))!
                )!;
            Guid id = typeof(IMbnRadioEvents).GUID;
            manager.FindConnectionPoint(ref id, out IConnectionPoint? point);
            point!.Advise(events, out _);
            events.Source = point;
            id = typeof(IMbnRegistrationEvents).GUID;
            manager.FindConnectionPoint(ref id, out point);
            point!.Advise(events, out _);
            events.RegistrationSource = point;
        }
        catch (Exception e)
            when (e is COMException or InvalidCastException or NullReferenceException)
        {
            // Without a modem there is nothing to watch; the next listener tries again.
            lock (Lock)
            {
                if (events?.Source == null)
                {
                    events = null;
                }
            }
        }
    }

    [ComVisible(true), ClassInterface(ClassInterfaceType.None)]
    private sealed class RadioEvents : IMbnRadioEvents, IMbnRegistrationEvents
    {
        public object? Source,
            RegistrationSource; // keep the connections
        private readonly Timer timer = new(_ => Refresh());

        // Airplane mode is written around the time that the radio changes, so look a second time.
        public void OnRadioStateChange(IMbnRadio radio)
        {
            ThreadPool.QueueUserWorkItem(_ => Refresh());
            timer.Change(1000, Timeout.Infinite);
        }

        public void OnSetSoftwareRadioStateComplete(IMbnRadio radio, uint request, int status) =>
            OnRadioStateChange(radio);

        public void OnRegisterModeAvailable(IMbnRegistration registration) =>
            ThreadPool.QueueUserWorkItem(_ => Refresh());

        public void OnRegisterStateChange(IMbnRegistration registration) =>
            ThreadPool.QueueUserWorkItem(_ => Refresh());

        public void OnPacketServiceStateChange(IMbnRegistration registration) { }

        public void OnSetRegisterModeComplete(
            IMbnRegistration registration,
            uint request,
            int status
        ) { }
    }

    [DllImport("ntdll", ExactSpelling = true)]
    private static extern int NtQueryWnfStateData(
        ulong* name,
        Guid* type,
        void* scope,
        uint* stamp,
        void* data,
        uint* size
    );

    [DllImport("wwapi", ExactSpelling = true)]
    private static extern uint WwanOpenHandle(
        uint version,
        nint reserved,
        out uint current,
        out nint client
    );

    [DllImport("wwapi", ExactSpelling = true)]
    private static extern uint WwanCloseHandle(nint client, nint reserved);

    [DllImport("wwapi", ExactSpelling = true)]
    private static extern uint WwanQueryInterface(
        nint client,
        Guid* id,
        int code,
        nint reserved,
        out uint size,
        out nint data,
        nint type,
        nint more
    );

    [DllImport("wwapi", ExactSpelling = true)]
    private static extern void WwanFreeMemory(nint data);
}
