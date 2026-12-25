# Messaging

The Windows 10 Messaging app, now for ARM64.

<img src="../../Screenshots/messaging.png" alt="The Messaging app">

It has your conversations, group messages, pictures, videos, voice notes, contacts and drawings. You can search, forward and mute, and answer straight from a notification. Dates, addresses, phone numbers and links in a message can be tapped. It works with two SIMs, and other apps can share to it or open a new message with an `sms:` link.

If your operator offers RCS chat, the app uses it by itself: you see when somebody is typing and when your message was read, and you can send bigger files and write in groups. For everybody else it sends normal texts. To choose yourself, hold down the send button.

You can also start a video call from a conversation, share a place with a small map, pick a skin tone for emoji and have a tile for each SIM.

The settings for syncing messages between your devices are there as well, with your Microsoft account. Microsoft has turned off the servers behind it though, so nothing gets synced.

## How it works

Microsoft never released this app for ARM64, so the code is rewritten from scratch. The pages, pictures and translations (65 languages) are the original ones.

Messages go through the SIM card of your device, so the [mobile networking service](../MobileNetworkingService/README.md) and the messaging drivers need to be installed too. The first time you open the app, Windows asks if it may read your messages and contacts.

## Building

    .\Build.ps1

To make an installable package:

    .\Package.ps1 -Certificate <your certificate.pfx> -Version 1.3.0.1

The package ends up in `build\package`.
