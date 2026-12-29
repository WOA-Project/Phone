/*++

Module Name:

    MyLocationOnMapControl.cs

Abstract:

    Size the location marker in the original map control according to
    the integer zoom level.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

public sealed partial class MyLocationOnMapControl : UserControl
{
    private static int[] _level2Pixel =
    {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 5,
        10, 20, 30, 40, 50, 60, 70, 80, 90, 100
    };


    public MyLocationOnMapControl()
    {
        InitializeComponent();
    }

    public void SetMapLevel(int level)
    {
        grid.Width = grid.Height = _level2Pixel[level];
    }

}
