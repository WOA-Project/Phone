/*++

Module Name:

    FeedbackPage.Notifications.cs

Abstract:

    Display the result of a Nearby Numbers correction with the
    original text-only system toast template.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Notifications;

namespace CommonLibrary;

public partial class HelpFunctions
{
    public static void ShowMessage(string msg)
    {
        if (string.IsNullOrWhiteSpace(msg))
        {
            return;
        }

        var template = ToastNotificationManager.GetTemplateContent(ToastTemplateType.ToastText03);
        template.GetElementsByTagName("text")[0].InnerText = msg;

        var toast = new ToastNotification(template);
        ToastNotificationManager.CreateToastNotifier().Show(toast);
    }
}
