/*++

Module Name:

    Shell.Navigation.cs

Abstract:

    The way through the pages: opening one, and going back.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Automation;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Media;

namespace PhoneSettings;

public sealed partial class Shell
{
    private View Top => views.Peek();
    internal long NavigationVersion { get; private set; }

    /// <summary>The page of the category that the shown one belongs to, for example Phone for its advanced settings.</summary>
    private PageView? MainPage =>
        views.OfType<PageView>().FirstOrDefault(page => PageCatalog.CategoryOf(page.Name) != null);

    private Category? CurrentCategory =>
        views
            .Select(view =>
                view is CategoryView category ? category.Category
                : view is PageView page ? PageCatalog.CategoryOf(page.Name)
                : null
            )
            .FirstOrDefault(category => category != null);

    private void Push(View view)
    {
        if (views.TryPeek(out View? below))
        {
            below.Offset = Scroller.VerticalOffset;
        }
        views.Push(view);
        ShowTop();
    }

    /// <summary>Back to the home page, or to the results if one of them is being opened.</summary>
    private void Reset(bool keepResults = false)
    {
        while (views.Count > 1 && !(keepResults && Top is SearchView))
        {
            views.Pop().Close();
        }
    }

    private void GoHome()
    {
        Reset();
        if (views.Count == 0)
        {
            views.Push(new HomeView(OpenCategory, Appearance.IsWindows11 ? null : MakeSearchBox()));
        }
        ShowTop();
    }

    private void OpenCategory(Category category)
    {
        Reset();
        Push(new CategoryView(category, OpenPage, Appearance.IsWindows11 ? null : MakeSearchBox()));
    }

    /// <summary>Opens a page of a category.</summary>
    private void OpenPage(string name)
    {
        Reset(keepResults: true);
        if (Top is HomeView)
        {
            views.Push(
                new CategoryView(
                    PageCatalog.CategoryOf(name)!,
                    OpenPage,
                    Appearance.IsWindows11 ? null : MakeSearchBox()
                )
            );
        }
        Push(
            new PageView(
                name,
                Texts.Find(PageCatalog.Get(name).Title!) ?? "",
                null,
                queue,
                options.ShowAll
            )
        );
    }

    private void OpenResult(SearchResult result)
    {
        foreach (AutoSuggestBox box in searchBoxes)
        {
            box.Text = "";
        }
        OpenPage(result.Page.Name);
        if (result.Below is { } below)
        {
            Open(below.Name, Texts.Find(PageCatalog.TitleOf(below) ?? "") ?? "", null);
        }
        (Top as PageView)?.Reveal(result.Setting, result.Group);
    }

    /// <summary>Opens a page on top of the one with the link to it.</summary>
    internal void Open(string name, string title, SettingsDatabase? database, SimScope? scope = null) =>
        Push(new PageView(name, title, database, queue, options.ShowAll, scope));

    internal void CloseRetiredSimPages()
    {
        while (views.Count > 1 && Top is PageView { Current: false })
        {
            GoBack();
        }
    }

    internal void GoBack()
    {
        if (views.Count < 2)
        {
            return;
        }
        views.Pop().Close();
        if (Top is CategoryView && !Appearance.IsWindows11 && !IsNarrow)
        {
            views.Pop().Close(); // is in the pane
        }
        ShowTop();
        double offset = Top.Offset;
        Scroller.UpdateLayout();
        Scroller.ChangeView(null, offset, null, true);
    }
}
