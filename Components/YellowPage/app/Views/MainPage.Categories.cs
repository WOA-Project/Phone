/*++

Module Name:

    MainPage.Categories.cs

Abstract:

    Load the packaged category groups, apply the current grid size and
    pass the clicked category to the original second-level page.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using Windows.Foundation.Metadata;
using Windows.UI;
using Windows.UI.Xaml.Controls;
using WinRT;
using YellowPageUAP.DataModel;
using YellowPageUAP.DataSource;
using YellowPageUAP.Views;

namespace YellowPageUAP;

public sealed partial class MainPage
{
    private LocalCategoryDS? firstLevelDS;

    //
    // The host supplies LocationHelper.Initialize when the original
    // location service is available. The category load does not depend
    // on a location result.
    //

    internal static Func<Task<bool>>? InitializeLocation { get; set; }

    private async void PostInitialize()
    {
        SetStatusBarForeground();

        var source = new LocalCategoryDS();
        if (await source.GetLocalData())
        {
            firstLevelDS = source;
            SetGridViewItemSize();
            cvsGroups.Source = firstLevelDS.Groups;
        }

        if (InitializeLocation is { } initialize)
        {
            await initialize();
        }
    }

    private void grdHomePage_ItemClick(object sender, ItemClickEventArgs e)
    {
        CategoryGroup? group = e.ClickedItem as CategoryGroup;
        Frame.Navigate(typeof(NearbyPOI_2_ListPage), group);
    }

    //
    // StatusBar belongs to Windows.Phone.PhoneContract. The desktop
    // projection omits its interfaces. The phone exposes them through
    // IStatusBarStatics.GetForCurrentView and IStatusBar.ForegroundColor.
    //

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int GetStatusBarForCurrentView(nint factory, out nint statusBar);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int SetForegroundColor(nint statusBar, nint color);

    private static void SetStatusBarForeground()
    {
        const string ClassName = "Windows.UI.ViewManagement.StatusBar";

        if (!ApiInformation.IsTypePresent(ClassName))
        {
            return;
        }

        Guid statusBarStatics = new("8b463fdf-422f-4561-8806-fb1289cadfb7");
        Guid colorReference = new("ab8e5d11-b0c1-5a21-95ae-f16bf3a37624");

        using IObjectReference factory = ActivationFactory.Get(ClassName, statusBarStatics);
        nint table = Marshal.ReadIntPtr(factory.ThisPtr);
        var getCurrent = Marshal.GetDelegateForFunctionPointer<GetStatusBarForCurrentView>(
            Marshal.ReadIntPtr(table, 6 * IntPtr.Size)
        );

        ExceptionHelpers.ThrowExceptionForHR(getCurrent(factory.ThisPtr, out nint statusBar));

        try
        {
            table = Marshal.ReadIntPtr(statusBar);
            var setForeground = Marshal.GetDelegateForFunctionPointer<SetForegroundColor>(
                Marshal.ReadIntPtr(table, 11 * IntPtr.Size)
            );

            var black = MarshalInterface<Color?>.CreateMarshaler2(Colors.Black, colorReference);

            try
            {
                ExceptionHelpers.ThrowExceptionForHR(setForeground(statusBar, black.GetAbi()));
            }
            finally
            {
                black.Dispose();
            }
        }
        finally
        {
            Marshal.Release(statusBar);
        }
    }
}
