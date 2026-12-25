# SIM PIN, SIM Toolkit, emergency dialer and voicemail setup

Four small phone apps that Windows on the desktop doesn't have.

<img src="../../Screenshots/phone-experiences.png" alt="The four apps">

- **SIM PIN** unlocks your SIM card with its PIN or PUK.
- **SIM Toolkit** shows the menus that some operators put on their SIM cards.
- **Emergency dialer** calls emergency numbers.
- **Voicemail setup** gets visual voicemail ready.

## How it works

These are the original apps from Microsoft's cancelled Andromeda phone. The packaging script makes a few small changes so they install and work on the desktop.

## Building

    .\Build.ps1
    .\Package.ps1 -Certificate <your certificate.pfx>

The packages end up in `build\package`. If you haven't built [PhoneOm](../../Shared/PhoneOm/README.md) yet, do that first.
