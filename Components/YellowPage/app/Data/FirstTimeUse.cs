/*++

Module Name:

    FirstTimeUse.cs

Abstract:

    Supply the two strings and the control bound by each item in the
    FirstTimeUsePage FlipView.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml.Controls;

namespace YellowPageUAP.DataModel;

internal class FirstTimeUse
{
    public string[] Lines { get; set; } = new string[2];

    public UserControl? FirstTimeUseControl { get; set; }
}
