# Caller ID manager

On a phone you can pick an app that looks up who is calling. It gets the number of the caller, and can answer with a name, a picture, a place and a category that show up on the call screen.

Windows still has the setting for it, but no longer asks the app, and throws its answer away. The [line adapter](../CellularLineAdapter/README.md) asks the app again, and this small DLL takes its answer. Apps don't need any changes: they use the same Windows API as before.

You choose the app in the phone settings, under default apps. It is only asked if you let it see your phone calls.

## Building

    .\Build.ps1

You get two files: `build\ARM64\Release\CallerIdManager.dll` for ARM64 and x64 apps, and `build\Win32\Release\CallerIdManager32.dll` for x86 apps. [Phone setup](../PhoneSetup/README.md) registers them.
