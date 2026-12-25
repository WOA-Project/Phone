# Phone service shims

The phone and messaging services from Windows Phone need some DLLs that don't exist on the desktop. These are small stand-ins for them, so the services can start and do their job.

Most of them do real work, like turning on the screen, playing sounds, checking permissions or reading the name of the phone. The rest just answer that a feature isn't available.

## Building

    .\Build.ps1

This needs the Enterprise WDK mentioned in the [main README](../../README.md). The results are in `build\ARM\Release` and `build\ARM64\Release`, and the driver packages for messaging and SIM contacts install them.

Don't install these on a real Windows Phone. It already has the original DLLs.
