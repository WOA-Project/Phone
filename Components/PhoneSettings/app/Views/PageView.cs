/*++

Module Name:

    PageView.cs

Abstract:

    A page with its groups of settings.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Windows.System;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;

namespace PhoneSettings;

/// <summary>One open page: its settings, and the groups with their titles.</summary>
internal sealed class PageView : View
{
    private sealed record Section(
        Group Group,
        StackPanel Panel,
        List<(SettingNode Node, ContentPresenter View)> Rows
    );

    private readonly SettingsDatabase? database;
    private readonly SimScope? scope;
    private readonly DispatcherQueue dispatcher;
    internal bool Current => scope?.Current != false;
    private readonly List<Section> sections = [];
    private readonly HashSet<SettingNode> made = [];
    private readonly Dictionary<SettingNode, FrameworkElement> texts = [];
    private readonly Dictionary<FrameworkElement, SettingRow> cards = []; // the texts that are in a card
    private readonly bool showAll;
    private readonly ProgressRing loading = new()
    {
        Width = 40,
        Height = 40,
        HorizontalAlignment = HorizontalAlignment.Left,
    };

    public PageView(
        string name,
        string title,
        SettingsDatabase? database,
        DispatcherQueue dispatcher,
        bool showAll,
        SimScope? origin = null
    )
        : base(title)
    {
        Name = name;
        this.database = database;
        this.dispatcher = dispatcher;
        scope = origin ?? database?.Scope;
        this.showAll = showAll;
        var content = new StackPanel
        {
            Margin = new Thickness(0, 0, 0, Appearance.IsWindows11 ? 0 : 24),
            MaxWidth = 1000,
            HorizontalAlignment = Appearance.IsWindows11
                ? HorizontalAlignment.Stretch
                : HorizontalAlignment.Left,
        };
        content.Children.Add(loading); // until there is something to show, as in the original
        Page page = PageCatalog.Get(name);
        foreach (Group group in page.Groups)
        {
            StackPanel panel = Appearance.IsWindows11
                ? new GroupPanel { Padding = new Thickness(0, 0, 0, 29) }
                : new StackPanel { Margin = new Thickness(0, 0, 0, 20) };
            panel.Visibility = Visibility.Collapsed;
            string? uid = Appearance.IsWindows11 ? group.NewUid ?? group.Uid : group.Uid,
                header = uid == null ? null : Texts.Find(uid + "/DisplayName");
            if (header != null)
            {
                panel.Children.Add(
                    new TextBlock { Text = header, Style = Appearance.Style("GroupTitle") }
                );
            }
            var rows = new List<(SettingNode, ContentPresenter)>();
            foreach (Entry entry in group.Entries)
            {
                var node = new SettingNode(entry, dispatcher, scope);
                var view = new ContentPresenter
                {
                    Visibility = Visibility.Collapsed,
                    HorizontalContentAlignment = HorizontalAlignment.Stretch,
                };
                panel.Children.Add(view);
                rows.Add((node, view));
                node.Loaded += () =>
                {
                    if (!Appearance.IsWindows11)
                    {
                        view.Content = node;
                        view.ContentTemplate = SettingTemplates.Find(node);
                    }
                    Arrange();
                };
                node.PropertyChanged += (_, e) =>
                {
                    if (e.PropertyName is "Item[IsApplicable]" or "Item[IsSettingsGroupApplicable]")
                    {
                        Arrange();
                    }
                };
            }
            sections.Add(new Section(group, panel, rows));
            content.Children.Add(panel);
        }
        Content = content;
        if (scope != null)
        {
            scope.Version.Retired += Retire;
            if (!Current)
            {
                Retire();
            }
        }
        foreach (SettingNode node in Nodes)
        {
            SettingsThread.Post(() =>
            {
                if (App.Options.Dump != null) // names the culprit if a DLL crashes
                {
                    try
                    {
                        File.AppendAllText(App.Options.Dump + ".log", node.Entry.Id + "\n");
                    }
                    catch (IOException) { } // is being read
                }
                node.Load(database, page.Addresses);
            });
        }
    }

    public string Name { get; }
    public override UIElement Content { get; }
    public IEnumerable<SettingNode> Nodes =>
        sections.SelectMany(section => section.Rows).Select(row => row.Node);

    private void Retire() =>
        dispatcher.TryEnqueue(() => PageActions.Shell.CloseRetiredSimPages());

    public override void Close()
    {
        if (scope != null)
        {
            scope.Version.Retired -= Retire;
        }
        SettingsThread.Post(() =>
        {
            foreach (SettingNode node in Nodes)
            {
                node.Close();
            }
            database?.Close();
        });
    }

    /// <summary>Scrolls to a setting and puts the focus on it, once it is there. Without the setting it is the first one of its group that is shown.</summary>
    public async void Reveal(string? id, string? group)
    {
        if (id == null && group == null)
        {
            return;
        }
        for (int i = 0; i < 50; i++)
        {
            Section? section = sections.FirstOrDefault(section =>
                id != null && section.Rows.Any(row => row.Node.Entry.Id == id)
            ) ?? sections.FirstOrDefault(section => section.Group.Uid == group);
            if (section == null)
            {
                return;
            }
            bool ready = section.Rows.All(row => row.Node.IsLoaded);
            if (ready)
            {
                await Task.Delay(150); // the pages above get their height
                ContentPresenter? view = section
                    .Rows.FirstOrDefault(row =>
                        row.Node.Entry.Id == id && row.View.Visibility == Visibility.Visible
                    )
                    .View
                    ?? section
                        .Rows.FirstOrDefault(row => row.View.Visibility == Visibility.Visible)
                        .View;
                if (section.Panel.Visibility == Visibility.Collapsed || view == null)
                {
                    return;
                }
                (id == null ? section.Panel : (FrameworkElement)view).StartBringIntoView(
                    new BringIntoViewOptions
                    {
                        VerticalAlignmentRatio = 0.2,
                        AnimationDesired = false,
                    }
                );
                if (
                    Windows.UI.Xaml.Input.FocusManager.FindFirstFocusableElement(view)
                    is Control control
                )
                {
                    control.Focus(FocusState.Keyboard);
                }
                return;
            }
            await Task.Delay(100);
        }
    }

    private bool IsShown(SettingNode node)
    {
        if (!node.IsLoaded)
        {
            return false;
        }
        if (node.Entry.Template == "MessagingEnterpriseControlledTemplate")
        {
            return Nodes.Any(other => other.IsManaged);
        }
        // The list of SIMs also has the switches for all of them, and hides its parts itself.
        return !node.Entry.HandlerRequired
            || node.Error >= 0
                && (node["IsApplicable"] is true || node.Entry.Template == "CellularListTemplate");
    }

    /// <summary>A text of the page alone doesn't make a group worth showing.</summary>
    private static bool IsOnlyText(SettingNode node) =>
        node.Entry.Template != "MessagingEnterpriseControlledTemplate"
        && !node.Entry.HandlerRequired
        && node.Entry.Page == null
        && node.Entry.Address == null;

    /// <summary>
    /// Makes the controls of a setting. Only for one that is shown: they read its values at once, and some setting DLLs crash
    /// when a value of a setting is read that isn't available.
    /// </summary>
    private void Make(SettingNode node, ContentPresenter view)
    {
        if (SettingTemplates.Find(node)?.LoadContent() is not FrameworkElement element)
        {
            return;
        }
        element.DataContext = node;
        Icons.Put(node, element);
        if (node.Entry.Under != null)
        {
            texts[node] = element;
        }
        view.Content = element;
    }

    /// <summary>
    /// Puts a text into the card of the setting that it is about, or in its own place while there is no such card. Where it was is
    /// remembered here: FrameworkElement.Parent is null while another page covers this one.
    /// </summary>
    private void PutText(
        Section section,
        SettingNode node,
        ContentPresenter view,
        FrameworkElement text,
        bool shown
    )
    {
        SettingRow? card = !shown
            ? null
            : section
                .Rows.TakeWhile(row => row.Node != node)
                .LastOrDefault(row =>
                    row.Node.Entry.Under == null
                    && row.View.Visibility == Visibility.Visible
                    && row.View.Content is SettingRow
                    && row.Node.Entry.Id.Contains(node.Entry.Under!)
                )
                .View?.Content as SettingRow;
        cards.TryGetValue(text, out SettingRow? old);
        if (card == null ? ReferenceEquals(view.Content, text) : card == old)
        {
            return;
        }
        old?.Children.Remove(text);
        cards.Remove(text);
        view.Content = null;
        if (card == null)
        {
            view.Content = text;
        }
        else
        {
            card.Children.Add(text);
            cards[text] = card;
        }
    }

    private void Arrange()
    {
        bool found = false;
        foreach (Section section in sections)
        {
            bool any = false;
            foreach ((SettingNode node, ContentPresenter view) in section.Rows)
            {
                bool shown = showAll && node.IsLoaded || IsShown(node);
                if (shown && Appearance.IsWindows11 && made.Add(node))
                {
                    Make(node, view);
                }
                if (texts.TryGetValue(node, out FrameworkElement? text))
                {
                    PutText(section, node, view, text, shown);
                }
                view.Visibility =
                    shown && view.Content != null ? Visibility.Visible : Visibility.Collapsed;
                any |= shown && !IsOnlyText(node);
            }
            (SettingNode first, ContentPresenter firstView) = section.Rows[0];
            bool open =
                showAll
                || section.Group.Collapse switch
                {
                    Collapse.First => firstView.Visibility == Visibility.Visible,
                    Collapse.Flag => first["IsSettingsGroupApplicable"] is true,
                    _ => true,
                };
            section.Panel.Visibility = any && open ? Visibility.Visible : Visibility.Collapsed;
            found |= any && open;
        }
        loading.IsActive = !found && Nodes.Any(node => !node.IsLoaded);
        loading.Visibility = loading.IsActive ? Visibility.Visible : Visibility.Collapsed;
    }
}
