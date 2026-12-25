# Phone setup

Some phone features have to be registered in places that a driver package isn't allowed to touch. This small program does it for them, and the driver packages run it on their own when they are installed.

It has five parts:

- `rcs` for the [RCS service](../RcsService/README.md)
- `provisioning` for settings that your operator can send to the phone
- `messaging` for picture messages and emergency alerts
- `voicemail` so that apps are told about new voicemail
- `callerid` for the [caller ID manager](../CallerIdManager/README.md)

## Building

    .\Build.ps1

The result is `build\ARM64\Release\PhoneSetup.exe`.

To undo a part, run it as administrator with `/remove`, for example `PhoneSetup.exe rcs /remove`.
