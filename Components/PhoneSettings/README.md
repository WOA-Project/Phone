# Phone settings

The phone pages that used to be in Windows Settings, back as their own app.

<img src="../../Screenshots/settings-light.png" alt="Phone settings on Windows 11">

You can change your mobile data, network, SIM and eSIM settings, Wi-Fi calling, voicemail, call forwarding, caller ID, text replies, emergency alerts and more. It supports two SIMs, and you can search for a setting.

It looks like Windows 11 Settings on Windows 11, and like Windows 10 Settings on older versions.

<img src="../../Screenshots/settings-dark.png" alt="Dark theme" width="420">
<img src="../../Screenshots/settings-windows10.png" alt="On Windows 10" width="420">

## How it works

The app draws the pages itself, using WinUI 3. To read and change the settings, it uses the original DLLs from Windows 10, which are in the `native` folder. They talk to the phone through [PhoneOm](../../Shared/PhoneOm/README.md).

## Building

    .\Build.ps1

You can run the app straight from `build\ARM64\Release\CallsSettingsApp.exe`.

To make an installable package:

    .\Package.ps1 -Certificate <your certificate.pfx> -Version 1.0.0.0
