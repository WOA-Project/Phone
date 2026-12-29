/*++

Module Name:

    LocationSelectorPage.Commands.cs

Abstract:

    Handle the two secondary app bar commands on the original Nearby
    Numbers location selector. Refresh the grouped city source when
    location initialization completes.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using CommonLibrary;
using Windows.UI.Xaml;
using YellowPageUAP.Location;

namespace YellowPageUAP.Views;

public sealed partial class LocationSelectorPage
{
    private async void btn_ChangeSetting_Click(object sender, RoutedEventArgs args)
    {
        await LocationHelper.LaunchLocationSettingPage();
    }

    private async void btn_LocateMe_Click(object sender, RoutedEventArgs args)
    {
        if (MainPage.InitializeLocation is not { } initialize)
        {
            return;
        }

        HelpFunctions.ShowProgressBar(pb);

        //
        // The helper may remove a previous GPS group on failure.
        // Rebind the collection for either result.
        //

        await initialize();
        cvs_Pinyin.Source = ds.ocPinyin;

        HelpFunctions.HideProgressBar(pb);
    }
}
