/*++

Module Name:

    MainPage.Layout.cs

Abstract:

    Size the Nearby Numbers category groups and update the city header
    in Views/MainPage.xaml. The original ScrollViewer is in the ListView
    template and can be found only after the template has been applied.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Linq;
using Windows.Graphics.Display;
using Windows.UI.ViewManagement;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Media;
using YellowPageUAP.Common;

namespace YellowPageUAP
{
    public sealed partial class MainPage
    {
        private const int headerMaxHeight = 200;
        private const int headerMinHeight = 72;
        private const int cityNameMaxFontSize = 66;
        private const int cityNameMinFontSize = 21;

        private void OnOrientationChanged(DisplayInformation sender, object args)
        {
            SetGridViewItemSize();
        }

        public static void InitializeGridResources()
        {
            ApplicationView.GetForCurrentView().SetDesiredBoundsMode(
                ApplicationViewBoundsMode.UseVisible
            );

            //
            // Truncate each window dimension before computing the cell size.
            // The original uses the height for the five-column landscape grid.
            //

            double width = Math.Truncate(Window.Current.Bounds.Width);
            double height = Math.Truncate(Window.Current.Bounds.Height);

            Application.Current.Resources["GridViewItemPortrait"] = Math.Round(width / 3 - 13);
            Application.Current.Resources["GridViewItemLandscape"] = Math.Round(height / 5 - 13);
        }

        private void ResetHeader()
        {
            var scrollViewer = grdHomePage.FindDescendantByName<ScrollViewer>("svContent");
            scrollViewer?.ChangeView(null, 0, null);

            grdHeader.Height = headerMaxHeight;
            grdHeaderText.Height = headerMaxHeight;
            vbHeaderText.Stretch = Stretch.Uniform;
            txtCityNameMedium.FontSize = cityNameMaxFontSize;
            txtCityNameSmall.Opacity = 0;
            _isHeaderMinimized = false;
        }

        private void SizeCityName()
        {
            string cityName = txtCityNameMedium.Text.ToString();

            if (!string.IsNullOrEmpty(cityName))
            {
                double bottom = cityName.Length <= 4 ? 11 : cityName.Length + 10;

                grdHeaderText.Margin = new Thickness(12, 0, 0, bottom);
            }
        }

        private void PopulateHeader()
        {
            btnLocation.Content = '\uEB38';
            txtCityNameMedium.DataContext = Settings.Current;
            grdHeaderText.Width = Window.Current.Bounds.Width - 24;
        }

        private void ArrangeHeaderBackgroundCharacters()
        {
            string cityName = Settings.Current.CityName;

            if (string.IsNullOrEmpty(cityName))
            {
                return;
            }

            if (cityName.Length < 4)
            {
                txtCityNameLarge.Visibility = Visibility.Visible;
                txtCityNameLarge1.Visibility = Visibility.Collapsed;
                txtCityNameLarge2.Visibility = Visibility.Collapsed;
                txtCityNameLarge3.Visibility = Visibility.Collapsed;
                txtCityNameLarge4.Visibility = Visibility.Collapsed;
                txtCityNameLarge.Text = cityName;
                return;
            }

            txtCityNameLarge.Visibility = Visibility.Collapsed;
            txtCityNameLarge1.Visibility = Visibility.Visible;
            txtCityNameLarge2.Visibility = Visibility.Visible;
            txtCityNameLarge3.Visibility = Visibility.Visible;
            txtCityNameLarge4.Visibility = Visibility.Visible;

            //
            // The four background TextBlocks receive individual UTF-16
            // code units, even for names longer than four characters.
            //

            char[] characters = cityName.ToCharArray();

            txtCityNameLarge1.Text = characters[0].ToString();
            txtCityNameLarge2.Text = characters[1].ToString();
            txtCityNameLarge3.Text = characters[2].ToString();
            txtCityNameLarge4.Text = characters[3].ToString();
        }

        public void Measure(double size)
        {
            if (firstLevelDS == null)
            {
                return;
            }

            foreach (var group in firstLevelDS.Groups)
            {
                foreach (var item in group.Items)
                {
                    item.Size = size;
                }
            }

            cvsGroups.Source = firstLevelDS.Groups;
        }

        private void SetGridViewItemSize()
        {
            DisplayOrientations orientation = DisplayInformation.GetForCurrentView().CurrentOrientation;

            string resource = orientation == DisplayOrientations.Portrait
                ? "GridViewItemPortrait"
                : "GridViewItemLandscape";

            Measure((double)Application.Current.Resources[resource]);
        }
    }
}

namespace YellowPageUAP.Common
{
    public static class DependencyObjectExtensions
    {
        public static T? FindDescendantByName<T>(
            this DependencyObject dependencyObject,
            string controlName
        )
            where T : FrameworkElement
        {
            return dependencyObject.FindDescendants<T>()
                .FirstOrDefault(item => item.Name.Equals(controlName));
        }

        public static IEnumerable<T> FindDescendants<T>(this DependencyObject dependencyObject)
            where T : DependencyObject
        {
            ArgumentNullException.ThrowIfNull(dependencyObject);

            if (dependencyObject is T item)
            {
                yield return item;
            }

            int count = VisualTreeHelper.GetChildrenCount(dependencyObject);

            for (int index = 0; index < count; ++index)
            {
                DependencyObject child = VisualTreeHelper.GetChild(dependencyObject, index);

                if (child != null)
                {
                    foreach (T descendant in child.FindDescendants<T>())
                    {
                        yield return descendant;
                    }
                }
            }
        }
    }
}
