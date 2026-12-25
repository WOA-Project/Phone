# Desktop shims

`apperso.dll` handles the SIM lock on Lumia phones. It was written for Windows Phone and needs two DLLs that don't exist on the desktop. These are small stand-ins for them, so the same `apperso.dll` works on both.

## Building

    .\Build.ps1

This needs the Enterprise WDK mentioned in the [main README](../../README.md). The results are in `build\ARM\Release` and `build\ARM64\Release`, and the DesktopShims driver package installs them.

Don't install these on a real Windows Phone. It already has the original DLLs.
