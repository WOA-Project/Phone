/*++

Module Name:

    WindowsProfile.h

Abstract:

    Prepares a foreground RFCOMM provider for phonebook access. The caller
    owns activation, listening and advertising.

--*/

#pragma once

#include <windows.h>
#include <windows.storage.streams.h>
#include <windows.devices.bluetooth.rfcomm.h>
#include <wrl/client.h>

namespace phonebook
{
//
// Supply an exclusively owned, unadvertised provider. Only S_OK returns the
// prepared provider. A failed candidate is discarded, even if rollback fails.
//
HRESULT ConfigureProfile(
    Microsoft::WRL::ComPtr<ABI::Windows::Devices::Bluetooth::Rfcomm::IRfcommServiceProvider>& candidate,
    ABI::Windows::Storage::Streams::IBufferFactory *buffers) noexcept;
}
