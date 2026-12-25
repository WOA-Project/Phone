# Call window

The window that appears when someone calls you, and stays there while you talk.

<img src="../../Screenshots/in-call.png" alt="The call window">

You can answer, ignore or reply with a text. During a call you can mute, switch to speaker or Bluetooth, use the dial pad, put the call on hold, or add more people. Swipe up from the two lines at the bottom, or open another app over it, and the call moves to a small bar at the top of the screen. Tap the bar to get it back.

<img src="../../Screenshots/in-call-desktop.png" alt="An incoming call, with another call in the bar at the top" width="640">

It shows the messages of your operator as well, such as the answer to a code like `*#21#`.

The windows have the size and place they had on Andromeda: an incoming call at the top of the right screen, the call itself along the right edge, the bar at the top. They move like they did there too, and with two displays they use both.

It also asks for your SIM PIN when you sign in, and opens SIM Toolkit when your SIM card needs it. If you turn on the backup of your call history in the phone settings, it takes care of that too. Until you do, nothing leaves your device.

## How it works

The pages are the original ones from Microsoft's cancelled Andromeda phone. They expect to run inside a phone's shell, so this program pretends to be one and gives them normal desktop windows.

## Building

    .\Build.ps1

The result is in `build\ARM64\Release`. On a phone, the CallWindow driver package installs it and starts it when you sign in.
