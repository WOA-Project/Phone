/*++

Module Name:

    HelpFunctions.cs

Abstract:

    Show the two-command system dialog used by the Nearby Numbers
    location prompts. The caller supplies the localized command labels.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Threading.Tasks;
using Windows.UI.Popups;
using YellowPageUAP.Common;

namespace CommonLibrary;

public partial class HelpFunctions
{
    public static string LoadResourceString(string resourceName)
    {
        return PackageStrings.GetString(resourceName);
    }

    public static async Task<int> ShowDialogAsync(
        string messageBoxText,
        string okCaption,
        string cancelCaption
    )
    {
        if (string.IsNullOrEmpty(messageBoxText) ||
            string.IsNullOrEmpty(okCaption) ||
            string.IsNullOrEmpty(cancelCaption))
        {
            throw new ArgumentNullException("messageBoxText is null");
        }

        var dialog = new MessageDialog(messageBoxText);
        dialog.Commands.Add(new UICommand(okCaption, null, 0));
        dialog.Commands.Add(new UICommand(cancelCaption, null, 1));
        dialog.DefaultCommandIndex = 0;
        dialog.CancelCommandIndex = 1;

        IUICommand command = await dialog.ShowAsync();
        return command.Id == null ? 1 : (int)command.Id;
    }
}
