/*++

Module Name:

    MapZoomButtonControl.cs

Abstract:

    Bind the original map zoom button template and switch its two
    glyphs when the pointer is released.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;

namespace YellowPageUAP.Controls;

public sealed partial class MapZoomButtonControl : Button
{
    private Grid? _grid;
    private bool _bind;
    private bool _isSmallMap;
    private FontIcon? _fiZoomIn;
    private FontIcon? _fiZoomOut;

    public MapZoomButtonControl()
    {
        DefaultStyleKey = typeof(MapZoomButtonControl);
    }

    protected override void OnApplyTemplate()
    {
        base.OnApplyTemplate();
        BindingEvent();
    }

    private void BindingEvent()
    {
        if (_grid == null)
        {
            _grid = GetTemplateChild("grid") as Grid;
            _fiZoomIn = GetTemplateChild("fi_ZoomIn") as FontIcon;
            _fiZoomOut = GetTemplateChild("fi_ZoomOut") as FontIcon;
        }

        if (_grid != null && !_bind)
        {
            _grid.PointerPressed += _grid_PointerPressed;
            _grid.PointerReleased += _grid_PointerReleased;
            _grid.PointerCaptureLost += _grid_PointerCaptureLost;
            _bind = true;
        }
    }

    private void _grid_PointerCaptureLost(object sender, PointerRoutedEventArgs args)
    {
        VisualStateManager.GoToState(this, "Normal", false);
    }

    private void _grid_PointerReleased(object sender, PointerRoutedEventArgs args)
    {
        VisualStateManager.GoToState(this, "Normal", false);
        _isSmallMap = !_isSmallMap;

        if (_isSmallMap)
        {
            _fiZoomIn!.Visibility = Visibility.Collapsed;
            _fiZoomOut!.Visibility = Visibility.Visible;
        }
        else
        {
            _fiZoomIn!.Visibility = Visibility.Visible;
            _fiZoomOut!.Visibility = Visibility.Collapsed;
        }
    }

    private void _grid_PointerPressed(object sender, PointerRoutedEventArgs args)
    {
        VisualStateManager.GoToState(this, "Pressed", false);
    }
}
