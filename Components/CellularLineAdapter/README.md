# Cellular line adapter

This is what makes calls work.

Windows still has a phone service, but Microsoft removed the part that makes calls over a SIM card. This DLL takes the last version of that part and connects it to the phone service in current Windows.

It handles normal and emergency calls, conferences, call forwarding, voicemail, service codes like `*#21#`, call audio, call recording and real-time text.

## How it works

The phone service loads this DLL, and the DLL loads the old Microsoft component. The two were never made for each other, so the adapter translates between them. It detects which version of Windows it is running on and adjusts.

Some features no longer have a place in the phone service at all. For those, the apps talk to the adapter directly, through [PhoneOm](../../Shared/PhoneOm/README.md).

## Building

    .\Build.ps1

The result is `build\ARM64\Release\CellularLineAdapter.dll`. The PhoneLines driver package installs it on the phone.

The adapter and PhoneOm speak the same private language, so always update them together.
