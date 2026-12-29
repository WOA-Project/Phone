/*++

Module Name:

    Program.cs

Abstract:

    Start the UWP XAML application with the same dispatcher context used
    by the PhoneSettings managed host.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Threading;
using Windows.System;
using Windows.UI.Xaml;

namespace YellowPageUAP;

public static class Program
{
    private static void Main(string[] args)
    {
        Application.Start(parameters =>
        {
            var context = new DispatcherQueueSynchronizationContext(
                DispatcherQueue.GetForCurrentThread()
            );

            SynchronizationContext.SetSynchronizationContext(context);
            _ = new App();
        });
    }
}
