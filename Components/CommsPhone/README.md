# Phone

The Windows 10 Phone app, now for ARM64.

<img src="../../Screenshots/phone-app.png" alt="The Phone app">

It has your call history, speed dial, a dial pad that finds your contacts as you type, and visual voicemail. It works with two SIMs, opens phone number links from other apps, and tells you about missed calls and new voicemail.

## How it works

Microsoft never released this app for ARM64, so the code is rewritten from scratch. The pages, pictures and translations (65 languages) are the original ones.

Once you are in a call, the [call window](../InCallHost/README.md) takes over.

## Building

    .\Build.ps1

To make an installable package:

    .\Package.ps1 -Certificate <your certificate.pfx> -Version 1.0.0.0

The package ends up in `build\package`.
