/*++

Module Name:

    HelpFunctions.Progress.cs

Abstract:

    Show and hide the indeterminate progress bar on the original
    Nearby Numbers pages.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;

namespace CommonLibrary;

public partial class HelpFunctions
{
    public static void ShowProgressBar(ProgressBar pb)
    {
        pb.IsIndeterminate = true;
        pb.Visibility = Visibility.Visible;
    }

    public static void HideProgressBar(ProgressBar pb)
    {
        pb.IsIndeterminate = false;
        pb.Visibility = Visibility.Collapsed;
    }
}
