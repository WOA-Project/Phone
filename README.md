# Phone

Everything you need to use a Windows on ARM phone as a phone again: calls, SIM cards, mobile data, voicemail and the apps that go with them.

Windows used to have all of this, but Microsoft removed it bit by bit. This repository brings it back on current versions of Windows, without replacing any system files.

| | |
|---|---|
| <img src="Screenshots/settings-light.png" alt="Phone settings"> | <img src="Screenshots/phone-app.png" alt="Phone app"> |
| <img src="Screenshots/in-call.png" alt="Call window"> | <img src="Screenshots/phone-experiences.png" alt="SIM PIN, SIM Toolkit, emergency dialer and voicemail setup"> |

## What's inside

**Apps**

- [Phone](Components/CommsPhone/README.md): call history, speed dial, dial pad and voicemail
- [Messaging](Components/Messaging/README.md): text and picture messages
- [Phone settings](Components/CallsSettingsHost/README.md): the cellular, phone and messaging settings
- [Call window](Components/InCallHost/README.md): what you see when someone calls
- [SIM PIN, SIM Toolkit, emergency dialer and voicemail setup](Components/PhoneExperiences/README.md)

**Behind the scenes**

- [Cellular line adapter](Components/CellularLineAdapter/README.md): makes calls work again
- [Mobile networking service](Components/MobileNetworkingService/README.md): starts the modem and keeps Windows up to date about it
- [RCS service](Components/RcsService/README.md): chat features for messaging
- [Caller ID manager](Components/CallerIdManager/README.md): lets an app tell you who is calling
- [Phone setup](Components/PhoneSetup/README.md): registers what a driver package cannot
- [PhoneOm](Shared/PhoneOm/README.md): the library the apps use to talk to the phone service
- [Phone service shims](Components/PhoneServiceShims/README.md) and [desktop shims](Components/DesktopShims/README.md): small stand-ins for missing Windows Phone DLLs
- [PhoneCommon](Shared/PhoneCommon/README.md): build settings and headers shared by everything here

## Building

You need:

- Visual Studio 2026 with the C++ ARM64 tools and the Windows 11 SDK (10.0.26100)
- The .NET 9 SDK or newer
- PowerShell 7
- Python 3, to package the Phone app
- The Enterprise WDK for Windows 10 1709 (16299), mounted as a drive, for the adapter and the shims

Then build everything:

    .\Build.ps1

Or just one part:

    .\Build.ps1 -Component CommsPhone

You can also open the solution of any component in Visual Studio. The results are in the `build` folder of each component.

The apps have a `Package.ps1` that turns them into installable packages. You need your own signing certificate for that.

## About the native folders

The `native` folders contain original Microsoft files that these components need. They belong to Microsoft and are not covered by any license here.
