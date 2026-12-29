/*++

Module Name:

    Shell.xaml.cs

Abstract:

    What the window shows: its start, title bar, keyboard shortcuts and links.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Windows.ApplicationModel.Core;
using Windows.System;
using Windows.UI;
using Windows.UI.Core;
using Windows.UI.ViewManagement;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Automation;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Media;

namespace PhoneSettings;

public sealed partial class Shell : UserControl
{
    /// <summary>Up to here the original app has no pane. Its pages then open from the list of the category.</summary>
    private const double Narrow = 719;

    /// <summary>The same for the look of Windows 11, where the pane then opens over the page.</summary>
    private const double NarrowNew = 800;

    /// <summary>Of the search box in the title bar, and what the buttons at the right end of it take on both sides.</summary>
    private const double SearchWidth = 516,
        CaptionWidth = 188;

    private readonly Options options = App.Options;
    private readonly DispatcherQueue queue = DispatcherQueue.GetForCurrentThread();
    private readonly Stack<View> views = new();
    private readonly List<AutoSuggestBox> searchBoxes = [];
    private AutoSuggestBox? paneSearch;
    private Category? shownCategory;
    private bool updating,
        ready;

    public Shell()
    {
        PageActions.Shell = this;
        InitializeComponent();
        Window.Current.SetTitleBar(TitleBarArea);
        CoreApplication.GetCurrentView().TitleBar.ExtendViewIntoTitleBar = true;
        Root.ActualThemeChanged += (_, _) => PaintTitleBar();
        Root.Loaded += (_, _) => PaintTitleBar();
        if (Appearance.IsWindows11)
        {
            BackdropMaterial.SetApplyToRootOrPageBackground(this, true); // Mica where there is any
            Root.Background = null;
            UseNewFrame();
        }
        PageTitle.Style = Appearance.Style("PageTitle");
        SupportTitle.Style = FeedbackTitle.Style = Appearance.Style("GroupTitle");
        SupportTitle.Margin = FeedbackTitle.Margin = default;
        if (Appearance.IsWindows11)
        {
            SupportTitle.Visibility = FeedbackTitle.Visibility = Visibility.Collapsed;
        }
        if (Enum.TryParse(options.Theme, true, out ElementTheme theme))
        {
            RequestedTheme = theme;
        }
        ApplicationView.GetForCurrentView().SetPreferredMinSize(new(320, 320));
        Root.SizeChanged += (_, _) => Arrange();
        SystemNavigationManager.GetForCurrentView().BackRequested += (_, e) =>
        {
            e.Handled = views.Count > 1;
            GoBack();
        };
        AddShortcut(VirtualKey.E, VirtualKeyModifiers.Control, FocusSearch);
        AddShortcut(VirtualKey.Left, VirtualKeyModifiers.Menu, GoBack);
        _ = StartAsync();
    }

    /// <summary>
    /// The frame of the Settings app of Windows 11: the pane goes up to the top of the window, below the title bar with the
    /// search box, the title stays when the page is scrolled, and Help and Feedback are links with an icon.
    /// </summary>
    private void UseNewFrame()
    {
        Grid.SetRow(Navigation, 0);
        Grid.SetRowSpan(Navigation, 2);
        TopBar.VerticalAlignment = VerticalAlignment.Top;
        TopBar.Height = 48;
        Canvas.SetZIndex(TopBar, 1);
        foreach (Button button in new[] { BackButton, PaneButton })
        {
            button.Style = Appearance.Style("TitleButton");
            button.Width = 40;
            button.Height = 36;
            button.VerticalAlignment = VerticalAlignment.Top;
            button.Margin = new Thickness(button == BackButton ? 4 : 0, 6, 0, 0);
        }
        ((FontIcon)PaneButton.Content).FontSize = 16;
        WindowTitle.Margin = new Thickness(6, 0, 0, 0);
        SearchButton.Style = Appearance.Style("TitleButton");
        SearchButton.VerticalAlignment = SearchPlace.VerticalAlignment = VerticalAlignment.Top;
        SearchPlace.Margin = new Thickness(0, 8, 0, 0);
        Navigation.OpenPaneLength = 300;
        Navigation.IsTitleBarAutoPaddingEnabled = false;
        Frame.Children.Remove(TitlePanel);
        PageHost.Children.Insert(0, TitlePanel);
        PageContent.ContentTransitions =
        [
            new Windows.UI.Xaml.Media.Animation.EntranceThemeTransition
            {
                FromVerticalOffset = 28,
            },
        ];
        Links.Spacing = 12;
        Links.Margin = new Thickness(0, 3, 0, 0);
        foreach (
            (StackPanel link, FontIcon icon, HyperlinkButton button) in new[]
            {
                (SupportLink, SupportIcon, SupportButton),
                (FeedbackLink, FeedbackIcon, FeedbackButton),
            }
        )
        {
            link.Orientation = Orientation.Horizontal;
            link.Spacing = 16;
            icon.Visibility = Visibility.Visible;
            icon.Style = Appearance.Style("IconText");
            button.VerticalAlignment = VerticalAlignment.Center;
        }
    }

    /// <summary>The buttons of the window have no background of their own, and their colour follows the theme of the app.</summary>
    private void PaintTitleBar()
    {
        ApplicationViewTitleBar bar = ApplicationView.GetForCurrentView().TitleBar;
        bool dark = Root.ActualTheme == ElementTheme.Dark;
        Color ink = dark ? Colors.White : Colors.Black;
        Color Tint(byte alpha) => Color.FromArgb(alpha, ink.R, ink.G, ink.B);
        bar.ButtonBackgroundColor = bar.ButtonInactiveBackgroundColor = Colors.Transparent;
        bar.ButtonForegroundColor = bar.ButtonHoverForegroundColor = bar.ButtonPressedForegroundColor = ink;
        bar.ButtonInactiveForegroundColor = Tint(0x80);
        bar.ButtonHoverBackgroundColor = Tint(0x18);
        bar.ButtonPressedBackgroundColor = Tint(0x30);
    }

    private void AddShortcut(
        VirtualKey key,
        VirtualKeyModifiers modifiers,
        Action action
    )
    {
        var shortcut = new KeyboardAccelerator { Key = key, Modifiers = modifiers };
        shortcut.Invoked += (_, e) =>
        {
            action();
            e.Handled = true;
        };
        Root.KeyboardAccelerators.Add(shortcut);
        Root.KeyboardAcceleratorPlacementMode = KeyboardAcceleratorPlacementMode.Hidden;
    }

    private async Task StartAsync()
    {
        try
        {
            await Texts.LoadAsync(options.Modules);
            WindowTitle.Text = Texts.Find("SettingsExternalAppTitle") ?? "";
            Texts.SetUid(SupportTitle, "BonusBarSupportLinkHeader");
            Texts.SetUid(SupportButton, "BonusBarContactSupportLink");
            Texts.SetUid(FeedbackTitle, "BonusBarWindowsInsiderLinkLabel");
            Texts.SetUid(FeedbackButton, "BonusBarWindowsInsiderLink");
            await SettingsThread.Run(() =>
            {
                SettingsLibrary.Load(options.Modules, !options.ReadOnly);
                return 0;
            });
            Search.Load(options.Modules);
            MakePane();
            if (options.Dump != null)
            {
                await DumpAsync();
                return;
            }
            GoHome();
            ready = true;
            if (options.Search != null)
            {
                ShowResults(options.Search);
                return;
            }
            await OpenAddressAsync(options.Page);
        }
        catch (Exception e)
        {
            LoadError.Message = e.Message;
            LoadError.IsOpen = true;
            if (options.Dump != null)
            {
                File.WriteAllText(options.Dump, e.ToString());
                Application.Current.Exit();
            }
        }
    }

    /// <summary>Opens the page that an address or a name stands for, if there is one.</summary>
    internal async Task OpenAddressAsync(string? address)
    {
        if (!ready || (address != null ? PageCatalog.Find(address) : null) is not { } page)
        {
            return;
        }
        // A page below another one opens on top of it, so that Back leads there.
        string top =
            PageCatalog.CategoryOf(page.Name) != null
                ? page.Name
                : PageCatalog
                    .Navigation.SelectMany(category => category.Pages)
                    .Select(place => place.Name)
                    .FirstOrDefault(name =>
                        PageCatalog
                            .Get(name)
                            .Groups.Any(group =>
                                group.Entries.Any(entry => entry.Page == page.Name)
                            )
                    )
                    ?? (page.Name == "WiFiCallingConfig" ? "WiFiCalling" : "Cellular");
        OpenPage(top);
        // Those of a SIM, an access point and so on need the entry that leads to them.
        if (
            top == page.Name
            || page.Name is "CellularSim" or "ESim" or "Apn" or "Plmn" or "WiFiCallingConfig"
        )
        {
            return;
        }
        // The name of the page of a SIM comes from the setting that leads to it.
        if (
            PageCatalog.TitleOf(page) == null
            && (Top as PageView)?.Nodes.FirstOrDefault(node => node.Entry.Page == page.Name)
                is { } link
        )
        {
            for (int i = 0; i < 30; i++)
            {
                if (link["Value"] is string)
                {
                    if (Top.Title != "" && Top == MainPage)
                    {
                        PageActions.Open(link, null);
                    }
                    return;
                }
                await Task.Delay(100);
            }
        }
        Open(page.Name, Texts.Find(PageCatalog.TitleOf(page) ?? "") ?? "", null);
    }

    private async void OnSupportLink(object sender, RoutedEventArgs e)
    {
        string name = views
            .OfType<PageView>()
            .Select(page => PageCatalog.Get(page.Name).Title)
            .FirstOrDefault(title => title != null)
            ?? "";
        await Launcher.LaunchUriAsync(
            new Uri("ms-contact-support://settings/" + name.Split('/')[0])
        );
    }

    private async void OnFeedbackLink(object sender, RoutedEventArgs e) =>
        await Launcher.LaunchUriAsync(
            new Uri("feedback-hub://?contextid=" + PageCatalog.Get(((PageView)Top).Name).Feedback)
        );

    private static bool IsInstalled(string family)
    {
        uint count = 0,
            length = 0;
        return FindPackagesByPackageFamily(family, 0x10, ref count, 0, ref length, 0, 0) == 122; // 122: there are some, the buffer is too small
    }

    /// <summary>A text box is applied when it is left; Enter does the same. Backspace elsewhere goes back, as in the original.</summary>
    private void OnKeyDown(object sender, KeyRoutedEventArgs e)
    {
        if (e.Key == VirtualKey.Enter && e.OriginalSource is TextBox box)
        {
            box.GetBindingExpression(TextBox.TextProperty)?.UpdateSource();
        }
        else if (
            e.Key == VirtualKey.Back
            && e.OriginalSource is not (TextBox or PasswordBox)
        )
        {
            GoBack();
            e.Handled = true;
        }
    }

    [System.Runtime.InteropServices.DllImport(
        "kernel32",
        CharSet = System.Runtime.InteropServices.CharSet.Unicode
    )]
    private static extern int FindPackagesByPackageFamily(
        string family,
        uint filter,
        ref uint count,
        nint names,
        ref uint length,
        nint buffer,
        nint properties
    );
}
