/*++

Module Name:

    SettingsLibrary.Resources.cs

Abstract:

    Gives the setting DLLs the texts of this process instead of those of Windows.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;

namespace CallsSettingsApp;

internal static unsafe partial class SettingsLibrary
{
    // The DLL takes its text from the resource manager of the system profile, which only has the files of Windows, and
    // those have no text for calls any more. It gets there through a private interface of the ResourceManager factory.
    // That interface and the public one both return a resource manager from slot 6, so the public one is handed out
    // instead: the DLL then sees the resources of this process, where Texts adds the original ones.

    private static readonly Guid ResourceManagerStatics = new(
        "1cc0fdfc-69ee-4e43-9901-47f12687baf7"
    );
    private static readonly Guid SystemProfileStatics = new("4a8eac58-b652-459d-8de1-239471e8b22b");
    private static nint factory,
        factoryObject;

    [UnmanagedCallersOnly]
    private static int GetFactory(nint name, Guid* id, nint* result)
    {
        int hr = RoGetActivationFactory(name, id, result);
        if (
            hr < 0
            || *id != ResourceManagerStatics
            || HString.Read(name) != "Windows.ApplicationModel.Resources.Core.ResourceManager"
        )
        {
            return hr;
        }
        if (factoryObject == 0) // only the settings thread gets here
        {
            factory = *result; // kept for good
            nint* memory = (nint*)NativeMemory.AllocZeroed(9, (nuint)sizeof(nint));
            memory[0] = (nint)(memory + 1);
            memory[1] = (nint)(delegate* unmanaged<nint, Guid*, nint*, int>)&FactoryQueryInterface;
            memory[2] = memory[3] = (nint)(delegate* unmanaged<nint, uint>)&FactoryReference;
            memory[4] =
                memory[5] =
                memory[6] =
                memory[8] =
                    (nint)(delegate* unmanaged<int>)&NotImplemented;
            memory[7] = (nint)(delegate* unmanaged<nint, nint*, int>)&FactoryGetCurrent;
            factoryObject = (nint)memory;
        }
        else
        {
            Marshal.Release(*result);
        }
        *result = factoryObject;
        return hr;
    }

    [UnmanagedCallersOnly]
    private static int FactoryQueryInterface(nint self, Guid* id, nint* result) =>
        Marshal.QueryInterface(
            factory,
            *id == SystemProfileStatics ? ResourceManagerStatics : *id,
            out *result
        );

    [UnmanagedCallersOnly]
    private static int FactoryGetCurrent(nint self, nint* result) =>
        ((delegate* unmanaged<nint, nint*, int>)(*(nint**)factory)[6])(factory, result);

    [UnmanagedCallersOnly]
    private static uint FactoryReference(nint self) => 1;

    [UnmanagedCallersOnly]
    private static int NotImplemented() => unchecked((int)0x80004001);
}
