/*++

Module Name:

    DotProgressControl.cs

Abstract:

    Update the three ellipses from the original first-use progress control
    when the selected page changes.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Media;
using Windows.UI.Xaml.Shapes;

namespace YellowPageUAP.Controls;

public sealed partial class DotProgressControl : UserControl
{
    private readonly SolidColorBrush? _blackBrush =
        Application.Current.Resources["AccentBrush"] as SolidColorBrush;

    private readonly SolidColorBrush _grayBrush =
        new(Color.FromArgb(0xFF, 0xB4, 0xB4, 0xB4));

    private readonly Ellipse[] _es = new Ellipse[3];
    private int _active;


    public DotProgressControl()
    {
        InitializeComponent();

        _es[0] = e0;
        _es[1] = e1;
        _es[2] = e2;
    }

    public void SetActive(int idx)
    {
        _es[_active].Fill = _grayBrush;
        _active = idx;
        _es[_active].Fill = _blackBrush!;
    }

}
