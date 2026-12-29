/*++

Module Name:

    FirstTimeUsePage.cs

Abstract:

    Connect the packaged first-use page to its local data source,
    progress indicator and completion link.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataSource;

namespace YellowPageUAP.Views;

public sealed partial class FirstTimeUsePage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();
    private LocalFtuDS? _ds;


    public FirstTimeUsePage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    private void navigationHelper_LoadState(object sender, LoadStateEventArgs args)
    {
        LoadData();
    }

    private void navigationHelper_SaveState(object sender, SaveStateEventArgs args)
    {
    }

    protected override void OnNavigatedTo(NavigationEventArgs args)
    {
        navigationHelper.OnNavigatedTo(args);
    }

    protected override void OnNavigatedFrom(NavigationEventArgs args)
    {
        navigationHelper.OnNavigatedFrom(args);
    }

    private void LoadData()
    {
        _ds = new LocalFtuDS();

        if (_ds.LoadData())
        {
            fv.ItemsSource = _ds.FTU_Datas;
        }
    }

    private void fv_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        ctrl_Dot.SetActive(fv.SelectedIndex);

        if (fv.SelectedIndex == 2)
        {
            ctrl_Dot.Visibility = Visibility.Collapsed;
            hb.Visibility = Visibility.Visible;
        }
        else
        {
            ctrl_Dot.Visibility = Visibility.Visible;
            hb.Visibility = Visibility.Collapsed;
        }
    }

    private void fv_Loaded(object sender, RoutedEventArgs args)
    {
        fv.SelectionChanged += fv_SelectionChanged;
    }

    private void hb_Click(object sender, RoutedEventArgs args)
    {
        Frame.GoBack();
    }

}
