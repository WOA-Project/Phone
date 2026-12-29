/*++

Module Name:

    FeedbackPage.cs

Abstract:

    Connect the packaged Nearby Numbers correction form, supply the
    selected listing and confirm submission through the system dialog.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using CommonLibrary;
using Windows.UI.Popups;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataModel;

namespace YellowPageUAP.Views;

public sealed partial class FeedbackPage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();
    private HY114BasicInfo _basicInfo = null!;


    public FeedbackPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    private void navigationHelper_LoadState(object sender, LoadStateEventArgs e)
    {
        if (e.NavigationParameter is HY114BasicInfo info)
        {
            _basicInfo = info;
            defaultViewModel["BasicInfo"] = _basicInfo;
        }
    }

    private void navigationHelper_SaveState(object sender, SaveStateEventArgs e)
    {
    }

    protected override void OnNavigatedTo(NavigationEventArgs e)
    {
        navigationHelper.OnNavigatedTo(e);
        ((App)Application.Current).NavigatedToPage(GetType(), e.NavigationMode.ToString());
    }

    protected override void OnNavigatedFrom(NavigationEventArgs e)
    {
        navigationHelper.OnNavigatedFrom(e);
    }

    private async void btn_Submit_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new MessageDialog(HelpFunctions.LoadResourceString("YPform_confirm"));

        dialog.Commands.Add(new UICommand(
            HelpFunctions.LoadResourceString("YPcommand_ok"),
            CommandHandler,
            0
        ));

        dialog.Commands.Add(new UICommand(
            HelpFunctions.LoadResourceString("YPcommand_cancel"),
            CommandHandler,
            1
        ));

        dialog.DefaultCommandIndex = 0;
        dialog.CancelCommandIndex = 1;
        await dialog.ShowAsync();
    }

    private void CommandHandler(IUICommand command)
    {
        if ((int)command.Id == 0)
        {
            Submit();
        }
    }

    private void btn_Cancel_Click(object sender, RoutedEventArgs e)
    {
        navigationHelper.GoBack();
    }

}
