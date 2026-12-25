# PhoneOm

The library that phone apps use to work with calls, SIM cards, voicemail and phone settings.

Windows still comes with a `PhoneOm.dll`, but a lot of its functions are gone. This version has them again. Every app here brings its own copy, so the one in Windows stays untouched.

When Windows can still do something, this library simply passes the request on. For everything else, it asks the [cellular line adapter](../../Components/CellularLineAdapter/README.md).

## Building

    .\Build.ps1

The result is `build\ARM64\Release\PhoneOm.dll`. The main build script builds it before everything else.
