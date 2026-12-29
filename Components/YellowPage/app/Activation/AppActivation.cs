/*++

Module Name:

    AppActivation.cs

Abstract:

    Dispatch Nearby Numbers launch and protocol activations to the original
    XAML pages. Use the original managed destination type handles.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using Windows.ApplicationModel;
using Windows.ApplicationModel.Activation;
using Windows.Globalization;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Views;

namespace YellowPageUAP.Activation;

internal sealed class AppActivation
{
    private readonly Action<string, string, string> _appInvoked;

    internal AppActivation(Action<string, string, string> appInvoked)
    {
        _appInvoked = appInvoked;
    }

    internal void OnLaunched(LaunchActivatedEventArgs args)
    {
        _appInvoked(nameof(OnLaunched), args.PreviousExecutionState.ToString(), string.Empty);

        Frame frame = CreateRootFrame(args);

        //
        // A running instance treats null and an empty string differently.
        // A non-null argument starts another navigation to the main page.
        //

        if (frame.Content == null)
        {
            frame.Navigate(typeof(MainPage), args.Arguments);
        }
        else if (args.Arguments != null)
        {
            frame = CreateRootFrame();
            frame.Navigate(typeof(MainPage), args.Arguments);
        }

        Window.Current.Activate();
    }

    internal void OnActivated(IActivatedEventArgs args)
    {
        var activation = args as ProtocolActivatedEventArgs;

        //
        // The original checks the URI before reading it for AppInvoked.
        // Navigation reads it again after the activation notification.
        //

        string uri = activation!.Uri != null ? activation.Uri.AbsoluteUri : string.Empty;

        _appInvoked(nameof(OnActivated), activation.PreviousExecutionState.ToString(), uri);

        if (args.Kind == ActivationKind.Protocol)
        {
            Frame frame = CreateRootFrame();
            Type page = frame.Content is MainPage ? typeof(SearchResultPage) : typeof(MainPage);

            //
            // Pass the Uri itself. A new MainPage forwards it on Loaded.
            //

            frame.Navigate(page, activation.Uri);
            Window.Current.Activate();
        }
    }

    private Frame CreateRootFrame(LaunchActivatedEventArgs? launch = null)
    {
        if (Window.Current.Content is Frame frame)
        {
            return frame;
        }

        frame = new Frame { Language = ApplicationLanguages.Languages[0] };
        frame.NavigationFailed += OnNavigationFailed;

        if (launch != null)
        {
            _ = launch.PreviousExecutionState;
        }

        Window.Current.Content = frame;
        return frame;
    }

    private void OnNavigationFailed(object sender, NavigationFailedEventArgs args)
    {
        throw new Exception("Failed to load Page " + args.SourcePageType.FullName);
    }

    internal static void OnSuspending(object sender, SuspendingEventArgs args)
    {
        args.SuspendingOperation.GetDeferral().Complete();
    }
}
