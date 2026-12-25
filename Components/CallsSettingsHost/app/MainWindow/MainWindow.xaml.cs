/*++

Module Name:

    MainWindow.xaml.cs

Abstract:

    The window: its start, title bar, keyboard shortcuts and links.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace CallsSettingsApp;

public sealed partial class MainWindow : Window
{
    /// <summary>Up to here the original app has no pane. Its pages then open from the list of the category.</summary>
    private const double Narrow = 719;

    /// <summary>The same for the look of Windows 11, where the pane then opens over the page.</summary>
    private const double NarrowNew = 800;

    /// <summary>Of the search box in the title bar, and what the buttons at the right end of it take on both sides.</summary>
    private const double SearchWidth = 516,
        CaptionWidth = 188;

    private readonly Options options = App.Options;
    private readonly Stack<View> views = new();
    private readonly List<AutoSuggestBox> searchBoxes = [];
    private AutoSuggestBox? paneSearch;
    private Category? shownCategory;
    private bool updating;

    public MainWindow()
    {
        PageActions.Window = this;
        InitializeComponent();
        if (Microsoft.UI.Windowing.AppWindowTitleBar.IsCustomizationSupported())
        {
            ExtendsContentIntoTitleBar = true;
            SetTitleBar(TitleBarArea);
            if (Appearance.IsWindows11)
            {
                Root.SizeChanged += (_, _) => KeepClickable();
                SearchPlace.SizeChanged += (_, _) => KeepClickable();
                SearchButton.SizeChanged += (_, _) => KeepClickable();
            }
            void Follow() =>
                AppWindow.TitleBar.PreferredTheme =
                    Root.ActualTheme == ElementTheme.Dark
                        ? Microsoft.UI.Windowing.TitleBarTheme.Dark
                        : Microsoft.UI.Windowing.TitleBarTheme.Light;
            Root.ActualThemeChanged += (_, _) => Follow();
            Root.Loaded += (_, _) => Follow();
        }
        else
        {
            // Windows 10 keeps its own title bar, which has to be told about the theme. Only the back button is below it.
            TitleBarArea.Visibility = Visibility.Collapsed;
            Root.ActualThemeChanged += (_, _) => DarkenTitleBar();
            Root.Loaded += (_, _) => DarkenTitleBar();
        }
        if (
            Appearance.IsWindows11
            && Microsoft.UI.Composition.SystemBackdrops.MicaController.IsSupported()
        )
        {
            SystemBackdrop = new MicaBackdrop();
            Root.Background = null;
        }
        if (Appearance.IsWindows11)
        {
            UseNewFrame();
        }
        PageTitle.Style = Appearance.Style("PageTitle");
        SupportTitle.Style = FeedbackTitle.Style = Appearance.Style("GroupTitle");
        SupportTitle.Margin = FeedbackTitle.Margin = default;
        if (Appearance.IsWindows11)
        {
            SupportTitle.Visibility = FeedbackTitle.Visibility = Visibility.Collapsed;
        }
        double scale = GetDpiForWindow(WinRT.Interop.WindowNative.GetWindowHandle(this)) / 96.0;
        AppWindow.Resize(new((int)(1100 * scale), (int)(820 * scale)));
        if (Enum.TryParse(options.Theme, true, out ElementTheme theme))
        {
            Root.RequestedTheme = theme;
        }
        Root.SizeChanged += (_, _) => Arrange();
        AddShortcut(
            Windows.System.VirtualKey.E,
            Windows.System.VirtualKeyModifiers.Control,
            FocusSearch
        );
        AddShortcut(
            Windows.System.VirtualKey.Left,
            Windows.System.VirtualKeyModifiers.Menu,
            GoBack
        );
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
        TitleBarArea.Padding = new Thickness(6, 0, 0, 0);
        SearchButton.Style = Appearance.Style("TitleButton");
        SearchButton.VerticalAlignment = SearchPlace.VerticalAlignment = VerticalAlignment.Top;
        SearchPlace.Margin = new Thickness(0, 8, 0, 0);
        Navigation.OpenPaneLength = 300;
        Navigation.IsTitleBarAutoPaddingEnabled = false;
        Frame.Children.Remove(TitlePanel);
        PageHost.Children.Insert(0, TitlePanel);
        PageContent.ContentTransitions =
        [
            new Microsoft.UI.Xaml.Media.Animation.EntranceThemeTransition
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

    /// <summary>The whole title bar moves the window, except for the search in it.</summary>
    private void KeepClickable()
    {
        if (Root.XamlRoot == null)
        {
            return;
        }
        double scale = Root.XamlRoot.RasterizationScale;
        var places = new List<Windows.Graphics.RectInt32>();
        foreach (FrameworkElement part in new FrameworkElement[] { SearchPlace, SearchButton })
        {
            if (part.Visibility == Visibility.Collapsed || part.ActualWidth == 0)
            {
                continue;
            }
            Windows.Foundation.Rect place = part.TransformToVisual(null)
                .TransformBounds(new(0, 0, part.ActualWidth, part.ActualHeight));
            places.Add(
                new(
                    (int)(place.X * scale),
                    (int)(place.Y * scale),
                    (int)(place.Width * scale),
                    (int)(place.Height * scale)
                )
            );
        }
        Microsoft
            .UI.Input.InputNonClientPointerSource.GetForWindowId(AppWindow.Id)
            .SetRegionRects(Microsoft.UI.Input.NonClientRegionKind.Passthrough, [.. places]);
    }

    private void AddShortcut(
        Windows.System.VirtualKey key,
        Windows.System.VirtualKeyModifiers modifiers,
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

    private void DarkenTitleBar()
    {
        int dark = Root.ActualTheme == ElementTheme.Dark ? 1 : 0;
        _ = DwmSetWindowAttribute(WinRT.Interop.WindowNative.GetWindowHandle(this), 20, dark, 4); // from 19041 on, ignored before
    }

    private async Task StartAsync()
    {
        try
        {
            await Texts.LoadAsync(options.Modules);
            Title = WindowTitle.Text = Texts.Find("SettingsExternalAppTitle") ?? "";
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
            if (options.Search != null)
            {
                ShowResults(options.Search);
                return;
            }
            if ((options.Page != null ? PageCatalog.Find(options.Page) : null) is not { } page)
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
        catch (Exception e)
        {
            LoadError.Message = e.Message;
            LoadError.IsOpen = true;
            if (options.Dump != null)
            {
                File.WriteAllText(options.Dump, e.ToString());
                Close();
            }
        }
    }

    private async void OnSupportLink(object sender, RoutedEventArgs e)
    {
        string name = views
            .OfType<PageView>()
            .Select(page => PageCatalog.Get(page.Name).Title)
            .FirstOrDefault(title => title != null)
            ?? "";
        await Windows.System.Launcher.LaunchUriAsync(
            new Uri("ms-contact-support://settings/" + name.Split('/')[0])
        );
    }

    private async void OnFeedbackLink(object sender, RoutedEventArgs e) =>
        await Windows.System.Launcher.LaunchUriAsync(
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
        if (e.Key == Windows.System.VirtualKey.Enter && e.OriginalSource is TextBox box)
        {
            box.GetBindingExpression(TextBox.TextProperty)?.UpdateSource();
        }
        else if (
            e.Key == Windows.System.VirtualKey.Back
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

    [System.Runtime.InteropServices.DllImport("dwmapi")]
    private static extern int DwmSetWindowAttribute(
        nint window,
        int attribute,
        in int value,
        int size
    );

    [System.Runtime.InteropServices.DllImport("user32")]
    private static extern uint GetDpiForWindow(nint window);
}
