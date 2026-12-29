# Mobile networking service

A Windows service that sets up mobile data and calls once the modem is there. [Cell Manager](../../../CellManager/README.md) starts the modem and looks after it.

The service:

- sets up mobile data
- makes sure you can hear your calls

## Building

    .\Build.ps1

The result is `build\ARM64\Release\MobileNetworkingService.exe`. The MobileNetworking driver package installs it on the phone.
