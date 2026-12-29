/*++

Module Name:

    NavigationHelper.cs

Abstract:

    Dispatch the original page state callbacks and handle the back
    button, keyboard accelerators and mouse navigation buttons.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using Windows.Foundation.Metadata;
using Windows.System;
using Windows.UI.Core;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Navigation;

namespace YellowPageUAP.Common;

public class NavigationHelper : DependencyObject
{
    private static readonly bool isHWBtnAPIPresent =
        ApiInformation.IsTypePresent("Windows.Phone.UI.Input.HardwareButtons");

    private readonly Stack<long> _backTokens = new();

    private RelayCommand? _goBackCommand;
    private RelayCommand? _goForwardCommand;
    private string? _pageKey;

    private Page Page { get; set; }
    private Frame Frame => Page.Frame;

    public event LoadStateEventHandler? LoadState;
    public event SaveStateEventHandler? SaveState;

    public NavigationHelper(Page page)
    {
        Page = page;
        Page.Loaded += Page_Loaded;
        Page.Unloaded += Page_Unloaded;
    }

    public RelayCommand GoBackCommand
    {
        get => _goBackCommand ??= new RelayCommand(() => GoBack(), () => CanGoBack());
        set => _goBackCommand = value;
    }

    public RelayCommand GoForwardCommand =>
        _goForwardCommand ??= new RelayCommand(() => GoForward(), () => CanGoForward());

    public virtual bool CanGoBack() => Frame != null && Frame.CanGoBack;

    public virtual bool CanGoForward() => Frame != null && Frame.CanGoForward;

    public virtual void GoBack()
    {
        if (Frame != null && Frame.CanGoBack)
        {
            Frame.GoBack();
        }
    }

    public virtual void GoForward()
    {
        if (Frame != null && Frame.CanGoForward)
        {
            Frame.GoForward();
        }
    }

    public void OnNavigatedTo(NavigationEventArgs e)
    {
        Dictionary<string, object> state = SuspensionManager.SessionStateForFrame(Frame);
        _pageKey = "Page-" + Frame.BackStackDepth;

        if (e.NavigationMode == NavigationMode.New)
        {
            //
            // Discard the old forward branch up to the first gap.
            //

            string key = _pageKey;
            int depth = Frame.BackStackDepth;

            while (state.Remove(key))
            {
                key = "Page-" + ++depth;
            }

            LoadState?.Invoke(this, new LoadStateEventArgs(e.Parameter, null));
        }
        else
        {
            //
            // Returning to a page requires the corresponding saved state.
            // The original only performs this lookup if a handler exists.
            //

            LoadState?.Invoke(
                this,
                new LoadStateEventArgs(e.Parameter, (Dictionary<string, object>)state[_pageKey])
            );
        }
    }

    public void OnNavigatedFrom(NavigationEventArgs e)
    {
        Dictionary<string, object> state = SuspensionManager.SessionStateForFrame(Frame);
        var pageState = new Dictionary<string, object>();

        SaveState?.Invoke(this, new SaveStateEventArgs(pageState));
        state[_pageKey!] = pageState;
    }

    private void Page_Loaded(object sender, RoutedEventArgs e)
    {
        if (isHWBtnAPIPresent)
        {
            _backTokens.Push(HardwareButtons.AddBackPressed(HardwareButtons_BackPressed));
        }

        if (Page.ActualHeight == Window.Current.Bounds.Height &&
            Page.ActualWidth == Window.Current.Bounds.Width)
        {
            Window.Current.CoreWindow.Dispatcher.AcceleratorKeyActivated +=
                CoreDispatcher_AcceleratorKeyActivated;

            Window.Current.CoreWindow.PointerPressed += CoreWindow_PointerPressed;
        }
    }

    private void Page_Unloaded(object sender, RoutedEventArgs e)
    {
        if (isHWBtnAPIPresent && _backTokens.TryPop(out long token))
        {
            HardwareButtons.RemoveBackPressed(token);
        }

        Window.Current.CoreWindow.Dispatcher.AcceleratorKeyActivated -=
            CoreDispatcher_AcceleratorKeyActivated;

        Window.Current.CoreWindow.PointerPressed -= CoreWindow_PointerPressed;
    }

    private void HardwareButtons_BackPressed(BackPressedEventArgs e)
    {
        if (GoBackCommand.CanExecute(null))
        {
            e.Handled = true;
            GoBackCommand.Execute(null);
        }
    }

    private void CoreDispatcher_AcceleratorKeyActivated(
        CoreDispatcher sender,
        AcceleratorKeyEventArgs e
    )
    {
        VirtualKey key = e.VirtualKey;
        if (e.EventType != CoreAcceleratorKeyEventType.SystemKeyDown &&
            e.EventType != CoreAcceleratorKeyEventType.KeyDown)
        {
            return;
        }

        if (key != VirtualKey.Left && key != VirtualKey.Right &&
            key != VirtualKey.GoBack && key != VirtualKey.GoForward)
        {
            return;
        }

        CoreWindow window = Window.Current.CoreWindow;
        bool alt = (window.GetKeyState(VirtualKey.Menu) & CoreVirtualKeyStates.Down) != 0;
        bool control = (window.GetKeyState(VirtualKey.Control) & CoreVirtualKeyStates.Down) != 0;
        bool shift = (window.GetKeyState(VirtualKey.Shift) & CoreVirtualKeyStates.Down) != 0;
        bool noModifiers = !alt && !control && !shift;
        bool onlyAlt = alt && !control && !shift;

        if ((noModifiers && key == VirtualKey.GoBack) || (onlyAlt && key == VirtualKey.Left))
        {
            e.Handled = true;
            GoBackCommand.Execute(null);
        }
        else if ((noModifiers && key == VirtualKey.GoForward) || (onlyAlt && key == VirtualKey.Right))
        {
            e.Handled = true;
            GoForwardCommand.Execute(null);
        }
    }

    private void CoreWindow_PointerPressed(CoreWindow sender, PointerEventArgs e)
    {
        var properties = e.CurrentPoint.Properties;
        if (properties.IsLeftButtonPressed ||
            properties.IsRightButtonPressed ||
            properties.IsMiddleButtonPressed)
        {
            return;
        }

        bool back = properties.IsXButton1Pressed;
        bool forward = properties.IsXButton2Pressed;

        if (back != forward)
        {
            e.Handled = true;
            (back ? GoBackCommand : GoForwardCommand).Execute(null);
        }
    }
}
