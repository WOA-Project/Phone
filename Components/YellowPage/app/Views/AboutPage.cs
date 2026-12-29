/*++

Module Name:

    AboutPage.cs

Abstract:

    Connect the original Nearby Numbers About page and supply the
    package version and terms link when the navigation helper loads it.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Globalization;
using Windows.ApplicationModel;
using Windows.Globalization;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Documents;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;

namespace YellowPageUAP.Views;

public sealed partial class AboutPage : Page
{
    //
    // The two language constants in the original package share a URL.
    //

    private const string TermOfUseUrl_Enus = "http://go.microsoft.com/fwlink/?linkid=246338";
    private const string TermOfUseUrl_Zhcn = "http://go.microsoft.com/fwlink/?linkid=246338";

    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();


    public AboutPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    private void navigationHelper_LoadState(object sender, LoadStateEventArgs args)
    {
        tb_Version.Text = GetVersionString();

        var languages = ApplicationLanguages.Languages;
        string? language = languages.Count > 0 ? languages[0] : null;

        hl.NavigateUri = new Uri(
            string.Equals(language, "zh-Hans-CN", StringComparison.OrdinalIgnoreCase)
                ? TermOfUseUrl_Zhcn
                : TermOfUseUrl_Enus
        );
    }

    private static string GetVersionString()
    {
        return string.Format(
            CultureInfo.CurrentCulture,
            "{0}.{1}.{2}.{3}",
            Package.Current.Id.Version.Major,
            Package.Current.Id.Version.Minor,
            Package.Current.Id.Version.Build,
            Package.Current.Id.Version.Revision
        );
    }

    private void navigationHelper_SaveState(object sender, SaveStateEventArgs args)
    {
    }

    protected override void OnNavigatedTo(NavigationEventArgs args)
    {
        navigationHelper.OnNavigatedTo(args);
    }

    protected override void OnNavigatedFrom(NavigationEventArgs args)
    {
        navigationHelper.OnNavigatedFrom(args);
    }

}
