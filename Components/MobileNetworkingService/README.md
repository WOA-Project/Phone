# Mobile networking service

A Windows service that starts the phone's modem and keeps Windows up to date about it.

Windows used to do this by itself. It doesn't anymore, and without it there is no signal, no network name, and Settings says cellular is off.

The service:

- starts the modem
- tells Windows which SIM cards are in the phone, which network they are on and how good the signal is
- sets up mobile data
- does what settings and apps ask for: search for networks, pick one, rename a SIM card, or switch Wi-Fi calling on
- makes sure you can hear your calls
- lets you know when something needs your attention, for example when the network you picked is gone, or when you put in another SIM card while mobile data is off

The texts of these messages come from `CellManagerUI.dll`, a file of Windows 10 in the `native` folder. They are only available in English.

## Building

    .\Build.ps1

The result is `build\ARM64\Release\MobileNetworkingService.exe`. The MobileNetworking driver package installs it on the phone.
