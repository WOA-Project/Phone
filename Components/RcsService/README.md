# RCS service

RCS is the modern replacement for SMS, with chat features like typing indicators and read receipts. Windows 10 had a service for it, and this brings it back.

The service itself is the original one from Microsoft, in the `native` folder, so there is nothing to build here. The Rcs driver package installs it, and [Phone setup](../PhoneSetup/README.md) registers it with Windows.

Your operator has to support RCS on your phone for chat to work.
