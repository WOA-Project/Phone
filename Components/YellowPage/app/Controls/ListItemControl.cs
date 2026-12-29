/*++

Module Name:

    ListItemControl.cs

Abstract:

    Connect the original YellowPage result row to the page's call and
    detail handlers. The two visibility bindings read the dependency
    properties on the root UserControl.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Automation.Peers;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

public sealed partial class ListItemControl : UserControl
{
    public delegate void DetailTapped(object sender);
    public delegate void CallTapped(object sender);

    public event DetailTapped? OnDetailTapped;
    public event CallTapped? OnCallTapped;

    public static readonly DependencyProperty IsIconShownProperty = DependencyProperty.Register(
        nameof(IsIconShown),
        typeof(bool),
        typeof(ListItemControl),
        new PropertyMetadata(true)
    );

    public static readonly DependencyProperty IsDistanceShownProperty = DependencyProperty.Register(
        nameof(IsDistanceShown),
        typeof(bool),
        typeof(ListItemControl),
        new PropertyMetadata(true)
    );


    public ListItemControl()
    {
        InitializeComponent();
    }

    public bool IsIconShown
    {
        get => (bool)GetValue(IsIconShownProperty)!;
        set => SetValue(IsIconShownProperty, value);
    }

    public bool IsDistanceShown
    {
        get => (bool)GetValue(IsDistanceShownProperty)!;
        set => SetValue(IsDistanceShownProperty, value);
    }

    public Visibility IsIconVisible => IsIconShown ? Visibility.Visible : Visibility.Collapsed;

    public Visibility IsDistanceVisible => IsDistanceShown ? Visibility.Visible : Visibility.Collapsed;

    private void Call_Tapped(object sender, TappedRoutedEventArgs args)
    {
        OnCallTappedInternal();
    }

    private void DetailButton_Click(object sender, RoutedEventArgs args)
    {
        OnDetailTapped?.Invoke(this);
    }

    internal void OnCallTappedInternal()
    {
        OnCallTapped?.Invoke(this);
    }

    protected override AutomationPeer OnCreateAutomationPeer()
    {
        return new ListItemControlAutomationPeer(this);
    }

}
