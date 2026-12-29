/*++

Module Name:

    App.xaml.cs

Abstract:

    The application object with the resources of all pages.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml.Controls;
using Windows.ApplicationModel;
using Windows.ApplicationModel.Activation;
using Windows.UI.Xaml;

namespace PhoneSettings;

public sealed partial class App : Application
{
    public App()
    {
        InitializeComponent();
        Suspending += OnSuspending;
    }

    /// <summary>Depends on the options, so it isn't done in App.xaml.</summary>
    private void LoadResources()
    {
        // The templates name the styles of the controls, so those come first.
        Resources.MergedDictionaries.Add(
            new XamlControlsResources
            {
                ControlsResourcesVersion = Appearance.IsWindows11
                    ? ControlsResourcesVersion.Version2
                    : ControlsResourcesVersion.Version1,
            }
        );
        Resources.MergedDictionaries.Add(new Templates());
    }

    internal static Options Options { get; set; } = Options.Parse([]);

    protected override void OnLaunched(LaunchActivatedEventArgs args) =>
        Open(Options.Split(args.Arguments));

    protected override void OnActivated(IActivatedEventArgs args)
    {
        if (args is ProtocolActivatedEventArgs link)
        {
            Open([link.Uri.OriginalString]);
        }
    }

    private void Open(IEnumerable<string> arguments)
    {
        if (Window.Current.Content is not Shell shell)
        {
            Options = Options.Parse(arguments);
            LoadResources();
            Window.Current.Content = new Shell();
        }
        else
        {
            _ = shell.OpenAddressAsync(Options.Parse(arguments).Page); // is open already
        }
        Window.Current.Activate();
    }

    /// <summary>Closing the window ends in this too. A setting that has just been changed is still finished.</summary>
    private static async void OnSuspending(object sender, SuspendingEventArgs args)
    {
        SuspendingDeferral deferral = args.SuspendingOperation.GetDeferral();
        await Task.Run(() => SettingsThread.Finish(TimeSpan.FromSeconds(3)));
        deferral.Complete();
    }
}
