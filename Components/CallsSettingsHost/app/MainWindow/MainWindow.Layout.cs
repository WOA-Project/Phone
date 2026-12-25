/*++

Module Name:

    MainWindow.Layout.cs

Abstract:

    The pane, the title and the frame of the window, and how they follow its width.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace CallsSettingsApp;

public sealed partial class MainWindow
{
    private bool IsNarrow => Root.ActualWidth <= (Appearance.IsWindows11 ? NarrowNew : Narrow);

    /// <summary>The original has the home button, the search box and the pages of the category in the pane, Windows 11 all categories.</summary>
    private void MakePane()
    {
        paneSearch = MakeSearchBox();
        if (Appearance.IsWindows11)
        {
            PlaceSearch();
        }
        else
        {
            Navigation.AutoSuggestBox = paneSearch;
        }
        string home = Texts.Find("HomeLabel/Text") ?? "";
        AutomationProperties.SetName(HomeButton, home);
        // The names that the WinUI pane has for its own buttons.
        var names =
            new Microsoft.Windows.ApplicationModel.Resources.ResourceManager().MainResourceMap;
        AutomationProperties.SetName(
            BackButton,
            names.TryGetValue("Microsoft.UI.Xaml/Resources/NavigationBackButtonName")?.ValueAsString
                ?? ""
        );
        AutomationProperties.SetName(
            PaneButton,
            names
                .TryGetValue("Microsoft.UI.Xaml/Resources/NavigationButtonClosedName")
                ?.ValueAsString
                ?? ""
        );
        if (Appearance.IsWindows11)
        {
            void Add(string title, string glyph, string icon, Category? category)
            {
                var item = new NavigationViewItem
                {
                    Tag = category,
                    Content = title,
                    Icon = new FontIcon { Glyph = glyph, Style = Appearance.Style("IconText") },
                    Margin = new Thickness(12, 0, 0, 0),
                };
                Navigation.MenuItems.Add(item);
                ShowIcon(item, icon);
            }
            Add(home, "\uE80F", "Home", null);
            foreach (Category category in PageCatalog.Navigation)
            {
                Add(category.Title, category.Glyph, category.Icon, category);
            }
            Navigation.PaneHeader = MakeUser();
            PagePath.ItemTemplate = (DataTemplate)Application.Current.Resources["PathPart"];
            PagePath.Visibility = Visibility.Visible;
            PageTitle.Visibility = Visibility.Collapsed;
            return;
        }
        var row = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = 16,
            Children =
            {
                new FontIcon
                {
                    Glyph = "\uE80F",
                    Style = Appearance.Style("IconText"),
                    FontSize = 16,
                },
                new TextBlock { Text = home },
            },
        };
        var button = new Button
        {
            Content = row,
            Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent),
            BorderThickness = default,
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Left,
            Height = 40,
            Margin = new Thickness(4, 0, 4, 0),
            Padding = new Thickness(12, 0, 12, 0),
        };
        AutomationProperties.SetName(button, home);
        AutomationProperties.SetAutomationId(button, "HomeButton");
        button.Click += OnHome;
        Navigation.PaneHeader = button;
    }

    private static async void ShowIcon(NavigationViewItem item, string name)
    {
        if (await WindowsAssets.IconAsync(name) is { } image)
        {
            item.Icon = new ImageIcon { Source = image };
        }
    }

    /// <summary>The user above the categories. Leads to the accounts in the Settings app.</summary>
    private static Button MakeUser()
    {
        string name = WindowsAssets.UserName();
        string? address = WindowsAssets.UserAddress();
        var picture = new PersonPicture
        {
            Width = 60,
            Height = 60,
            DisplayName = name,
        };
        async void Show() => picture.ProfilePicture = await WindowsAssets.PictureAsync();
        Show();
        var text = new StackPanel
        {
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(12, 0, 0, 0),
            Children =
            {
                new TextBlock
                {
                    Text = name,
                    FontWeight = Microsoft.UI.Text.FontWeights.SemiBold,
                    TextTrimming = TextTrimming.CharacterEllipsis,
                },
            },
        };
        if (address != null)
        {
            text.Children.Add(
                new TextBlock
                {
                    Text = address,
                    FontSize = 12,
                    TextTrimming = TextTrimming.CharacterEllipsis,
                }
            );
        }
        Grid.SetColumn(text, 1);
        var button = new Button
        {
            Content = new Grid
            {
                ColumnDefinitions =
                {
                    new ColumnDefinition { Width = GridLength.Auto },
                    new ColumnDefinition(),
                },
                Children = { picture, text },
            },
            Style = Appearance.Style("UserButton"),
        };
        AutomationProperties.SetName(button, address == null ? name : name + " " + address);
        AutomationProperties.SetAutomationId(button, "UserButton");
        button.Click += async (_, _) =>
            await Windows.System.Launcher.LaunchUriAsync(new Uri("ms-settings:yourinfo"));
        return button;
    }

    private void ShowTop()
    {
        View view = Top;
        PageContent.Content = view.Content;
        Arrange();
        if (Top != view)
        {
            return; // the first page of the category instead
        }
        Scroller.ChangeView(null, 0, null, true);
        var page = view as PageView;
        BackButton.IsEnabled = views.Count > 1;
        PageTitle.Text = view.Title;
        ShowPath();
        SupportLink.Visibility =
            page != null && IsInstalled("Microsoft.GetHelp_8wekyb3d8bbwe")
                ? Visibility.Visible
                : Visibility.Collapsed;
        FeedbackLink.Visibility =
            page != null
            && PageCatalog.Get(page.Name).Feedback != 0
            && IsInstalled("Microsoft.WindowsFeedbackHub_8wekyb3d8bbwe")
                ? Visibility.Visible
                : Visibility.Collapsed;
        Links.Visibility = page != null ? Visibility.Visible : Visibility.Collapsed;
        SelectInPane();
    }

    /// <summary>The way to the shown view: category, page, page below it.</summary>
    private List<(string Title, Action Open)> Path()
    {
        if (Top is not PageView)
        {
            return [(Top.Title, () => { })];
        }
        var path = new List<(string, Action)>();
        foreach (PageView page in views.OfType<PageView>())
        {
            path.Insert(0, (page.Title, () =>
                {
                    while (Top != page)
                    {
                        views.Pop().Close();
                    }
                    ShowTop();
                }));
            if (page == MainPage)
            {
                break;
            }
        }
        if (CurrentCategory is { } category)
        {
            path.Insert(0, (category.Title, () => OpenCategory(category)));
        }
        return path;
    }

    private void ShowPath()
    {
        if (!Appearance.IsWindows11)
        {
            return;
        }
        double width = Math.Max(
            120,
            Root.ActualWidth
                - (IsNarrow ? 0 : Navigation.OpenPaneLength)
                - TitlePanel.Margin.Left
                - 24
                - 72
        ); // 72: "..." and the arrow
        var path = Path();
        // Only the last part gets a second line: the others go behind the "...", where they would still count for the height.
        var parts = path.Select(
                (part, i) =>
                    new PathPart(part.Title, i == path.Count - 1 ? width : double.PositiveInfinity)
            )
            .ToList();
        if (PagePath.ItemsSource is not List<PathPart> shown || !shown.SequenceEqual(parts))
        {
            PagePath.ItemsSource = parts;
        }
    }

    private void SelectInPane()
    {
        updating = true;
        if (!Appearance.IsWindows11 && CurrentCategory is { } category && category != shownCategory)
        {
            shownCategory = category;
            Navigation.MenuItems.Clear();
            Navigation.MenuItems.Add(new NavigationViewItemHeader { Content = category.Title });
            foreach ((string name, string glyph) in category.Pages)
            {
                Navigation.MenuItems.Add(
                    new NavigationViewItem
                    {
                        Tag = name,
                        Content = Texts.Find(PageCatalog.Get(name).Title!),
                        Icon = new FontIcon { Glyph = glyph, Style = Appearance.Style("IconText") },
                    }
                );
            }
        }
        object? tag = Appearance.IsWindows11 ? CurrentCategory : MainPage?.Name;
        var last = Navigation.SelectedItem as NavigationViewItem;
        Navigation.SelectedItem =
            Top is SearchView
                ? null
                : Navigation
                    .MenuItems.OfType<NavigationViewItem>()
                    .FirstOrDefault(item => Equals(item.Tag, tag));
        if (last != null && Navigation.SelectedItem == null)
        {
            HideMark(last);
        }
        updating = false;
    }

    /// <summary>NavigationView leaves the mark of the last item when nothing is selected any more. It shows it again itself.</summary>
    private static void HideMark(DependencyObject parent)
    {
        for (int i = 0; i < VisualTreeHelper.GetChildrenCount(parent); i++)
        {
            DependencyObject child = VisualTreeHelper.GetChild(parent, i);
            if (child is FrameworkElement { Name: "SelectionIndicator" } mark)
            {
                mark.Opacity = 0;
            }
            else
            {
                HideMark(child);
            }
        }
    }

    private bool showPane = true;

    /// <summary>
    /// Later and only once: opening a page passes the home page, and a pane that is closed and opened again right away stays
    /// as narrow as a closed one.
    /// </summary>
    private void ShowPane()
    {
        if (Navigation.IsPaneVisible != showPane)
        {
            Navigation.IsPaneVisible = showPane;
        }
        if (Navigation.IsPaneOpen != showPane)
        {
            Navigation.IsPaneOpen = showPane;
        }
    }

    /// <summary>Fits the pane, the title and the links to the width of the window.</summary>
    private void Arrange()
    {
        if (views.Count == 0 || Root.ActualWidth == 0)
        {
            return;
        }
        bool narrow = IsNarrow;
        if (Appearance.IsWindows11)
        {
            var mode = narrow
                ? NavigationViewPaneDisplayMode.LeftMinimal
                : NavigationViewPaneDisplayMode.Left;
            if (Navigation.PaneDisplayMode != mode)
            {
                Navigation.PaneDisplayMode = mode;
                Navigation.IsPaneOpen = !narrow;
            }
            PaneButton.Visibility = narrow ? Visibility.Visible : Visibility.Collapsed;
            HomeButton.Visibility = Visibility.Collapsed;
            // Pages with settings are 2 pixels further to the right than the lists of pages.
            double side = Root.ActualWidth - (narrow ? 0 : Navigation.OpenPaneLength),
                left = side > 400 ? 24 : 16,
                more = Top is PageView ? 2 : 0;
            Frame.Padding = new Thickness(left + more, 5, left, 0);
            Frame.MaxWidth = 1000 + 2 * left + more;
            // The title doesn't scroll. In a narrow window it moves up, because nothing but buttons is above it.
            TitlePanel.Margin = new Thickness(
                Math.Max(left, (side - 1000) / 2),
                narrow ? 40 : 51,
                left,
                11
            );
            PlaceSearchFor(narrow);
            ShowPath();
            Grid.SetColumnSpan(PageContent, 2);
            return;
        }
        if (!narrow && Top is CategoryView list)
        {
            Push(
                new PageView(
                    list.Category.Pages[0].Name,
                    Texts.Find(PageCatalog.Get(list.Category.Pages[0].Name).Title!) ?? "",
                    null,
                    DispatcherQueue,
                    options.ShowAll
                )
            );
            return;
        }
        // Only the pages of a category have the pane; the others have a button to the home page before their title.
        bool pane = !narrow && Top == MainPage;
        showPane = pane;
        DispatcherQueue.TryEnqueue(ShowPane);
        TitlePanel.Visibility = Top is HomeView or CategoryView
            ? Visibility.Collapsed
            : Visibility.Visible;
        HomeButton.Visibility = pane ? Visibility.Collapsed : Visibility.Visible;
        bool beside = Root.ActualWidth - (pane ? Navigation.OpenPaneLength : 0) >= Narrow;
        Grid.SetColumn(Links, beside ? 1 : 0);
        Grid.SetRow(Links, beside ? 1 : 2);
        Grid.SetColumnSpan(PageContent, beside && Top is PageView ? 1 : 2);
    }

    private void OnBack(object sender, RoutedEventArgs e) => GoBack();

    private void OnHome(object sender, RoutedEventArgs e) => GoHome();

    private void OnSearchButton(object sender, RoutedEventArgs e) => FocusSearch();

    private void OnPaneButton(object sender, RoutedEventArgs e) =>
        Navigation.IsPaneOpen = !Navigation.IsPaneOpen;

    private void OnPathClicked(BreadcrumbBar sender, BreadcrumbBarItemClickedEventArgs e) =>
        Path()[e.Index].Open();

    private void OnPaneSelection(NavigationView sender, NavigationViewSelectionChangedEventArgs e)
    {
        if (!updating && e.SelectedItem is NavigationViewItem item)
        {
            Follow(item);
        }
    }

    private void OnPaneInvoked(NavigationView sender, NavigationViewItemInvokedEventArgs e)
    {
        // The selected category leads back to its pages.
        if (
            e.InvokedItemContainer is NavigationViewItem item
            && ReferenceEquals(item, Navigation.SelectedItem)
            && (Appearance.IsWindows11 ? Top is PageView : Top != MainPage)
        )
        {
            Follow(item);
        }
    }

    private void Follow(NavigationViewItem item)
    {
        if (item.Tag is string page)
        {
            OpenPage(page);
        }
        else if (item.Tag is Category category)
        {
            OpenCategory(category);
        }
        else
        {
            GoHome();
        }
        if (Appearance.IsWindows11 && IsNarrow)
        {
            Navigation.IsPaneOpen = false;
        }
    }
}
