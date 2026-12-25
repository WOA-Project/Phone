/*++

Module Name:

    CellularModem.Interfaces.cs

Abstract:

    The interfaces of the mobile broadband API.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using Microsoft.Win32;

namespace CallsSettingsApp;

internal static unsafe partial class CellularModem
{
    [
        ComImport,
        Guid("DCBBBAB6-2009-4BBB-AAEE-338E368AF6FA"),
        InterfaceType(ComInterfaceType.InterfaceIsIUnknown)
    ]
    private interface IMbnRegistration
    {
        int GetRegisterState();
        int GetRegisterMode();

        [return: MarshalAs(UnmanagedType.BStr)]
        string? GetProviderID();

        [return: MarshalAs(UnmanagedType.BStr)]
        string? GetProviderName();
    }

    [
        ComImport,
        Guid("DCBBBAB6-200A-4BBB-AAEE-338E368AF6FA"),
        InterfaceType(ComInterfaceType.InterfaceIsIUnknown)
    ]
    private interface IMbnRegistrationEvents
    {
        void OnRegisterModeAvailable(IMbnRegistration registration);
        void OnRegisterStateChange(IMbnRegistration registration);
        void OnPacketServiceStateChange(IMbnRegistration registration);
        void OnSetRegisterModeComplete(IMbnRegistration registration, uint request, int status);
    }

    [
        ComImport,
        Guid("DCBBBAB6-201B-4BBB-AAEE-338E368AF6FA"),
        InterfaceType(ComInterfaceType.InterfaceIsIUnknown)
    ]
    private interface IMbnInterfaceManager
    {
        IMbnInterface GetInterface([MarshalAs(UnmanagedType.LPWStr)] string id);

        [return: MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN)]
        object[] GetInterfaces();
    }

    [
        ComImport,
        Guid("DCBBBAB6-2001-4BBB-AAEE-338E368AF6FA"),
        InterfaceType(ComInterfaceType.InterfaceIsIUnknown)
    ]
    private interface IMbnInterface
    {
        string InterfaceID
        {
            [return: MarshalAs(UnmanagedType.BStr)]
            get;
        }
    }

    [
        ComImport,
        Guid("DCCCCAB6-201F-4BBB-AAEE-338E368AF6FA"),
        InterfaceType(ComInterfaceType.InterfaceIsIUnknown)
    ]
    private interface IMbnRadio
    {
        int SoftwareRadioState { get; }
        int HardwareRadioState { get; }
        void SetSoftwareRadioState(int state, out uint request);
    }

    [
        ComImport,
        Guid("DCDDDAB6-201F-4BBB-AAEE-338E368AF6FA"),
        InterfaceType(ComInterfaceType.InterfaceIsIUnknown)
    ]
    private interface IMbnRadioEvents
    {
        void OnRadioStateChange(IMbnRadio radio);
        void OnSetSoftwareRadioStateComplete(IMbnRadio radio, uint request, int status);
    }
}
