/*++

Module Name:

    App.xaml.cs

Abstract:

    The application: opens the window, and ends the process when it is closed.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;

namespace CallsSettingsApp;

public partial class App : Application
{
    private Window? window;

    public App() => InitializeComponent();

    internal static Options Options { get; } =
        Options.Parse(Environment.GetCommandLineArgs().Skip(1));

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        window = new MainWindow();
        window.Closed += (_, _) => End();
        if (Options.Background)
        {
            window.AppWindow.Move(new(-20000, 0));
            window.AppWindow.Show(false);
        }
        else
        {
            window.Activate();
        }
    }

    /// <summary>
    /// The setting DLLs let go of the objects of this app while they are being unloaded. By then the runtime has stopped and
    /// the first of these calls would crash, so the process ends without unloading anything.
    /// </summary>
    private static void End()
    {
        SettingsThread.Finish(TimeSpan.FromSeconds(3));
        TerminateProcess(GetCurrentProcess(), 0);
    }

    [System.Runtime.InteropServices.DllImport("kernel32")]
    private static extern nint GetCurrentProcess();

    [System.Runtime.InteropServices.DllImport("kernel32")]
    private static extern bool TerminateProcess(nint process, uint code);
}
