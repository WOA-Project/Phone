/*++

Module Name:

    App.cs

Abstract:

    Host the Nearby Numbers application and its original XAML type
    provider. XAML loads the application resources from the package PRI.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Threading.Tasks;
using CommonLibrary;
using Windows.ApplicationModel.Activation;
using Windows.Devices.Geolocation;
using Windows.Storage;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Markup;
using YellowPageUAP.Activation;
using YellowPageUAP.DataSource;

namespace YellowPageUAP;

public sealed partial class App : Application
{
    private readonly AppActivation _activation;

    public App()
    {
        InitializeComponent();
        Suspending += AppActivation.OnSuspending;
        _activation = new AppActivation(OnAppInvoked);
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        _activation.OnLaunched(args);
    }

    protected override void OnActivated(IActivatedEventArgs args)
    {
        _activation.OnActivated(args);
    }

    internal SearchHistoryService SearchHistory { get; } = new(
        name => ApplicationData.Current.LocalSettings.Values.TryGetValue(name, out object? value)
            ? (string?)value
            : null,
        (name, value) => ApplicationData.Current.LocalSettings.Values[name] = value
    );

    internal event Action<string, string, string>? AppInvoked;
    internal event Action<Type, string>? PageNavigated;

    internal HY114ListService? ListService { get; set; }

    internal Func<string, RequestParameterList, bool, Task<string?>>? GetListResponse =>
        ListService is { } service ? service.PostRequest : null;

    internal Func<Task<BasicGeoposition>>? GetShiftedPosition { get; set; }

    private void OnAppInvoked(string source, string previousState, string uri)
    {
        AppInvoked?.Invoke(source, previousState, uri);
    }

    internal void NavigatedToPage(Type page, string mode)
    {
        PageNavigated?.Invoke(page, mode);
    }




}
