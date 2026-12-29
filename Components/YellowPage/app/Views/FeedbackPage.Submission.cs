/*++

Module Name:

    FeedbackPage.Submission.cs

Abstract:

    Assemble the original correction fields and interpret the response.
    The host supplies the feedback transport when available.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using CommonLibrary;
using Windows.Data.Json;

namespace YellowPageUAP.Views;

public sealed partial class FeedbackPage
{
    internal static Func<IReadOnlyDictionary<string, string?>, Task<string>>? SubmitFeedback
    {
        get;
        set;
    }

    private async void Submit()
    {
        if (SubmitFeedback is not { } submit)
        {
            return;
        }

        HelpFunctions.ShowProgressBar(pb);

        bool submitted = await LoadRemoteData(
            submit,
            _basicInfo.Name,
            tb_Name.Text,
            _basicInfo.Address,
            tb_Address.Text,
            _basicInfo.Tel,
            tb_Number.Text,
            tb_Others.Text,
            tb_Reporter.Text
        );

        if (submitted)
        {
            HelpFunctions.ShowMessage(HelpFunctions.LoadResourceString("YPform_submitted"));
            navigationHelper.GoBack();
        }
        else
        {
            HelpFunctions.ShowMessage(HelpFunctions.LoadResourceString("YPform_error"));
        }

        HelpFunctions.HideProgressBar(pb);
    }

    private static async Task<bool> LoadRemoteData(
        Func<IReadOnlyDictionary<string, string?>, Task<string>> submit,
        string? oldName,
        string newName,
        string? oldAddr,
        string newAddr,
        string? oldTel,
        string newTel,
        string other,
        string reporter
    )
    {
        //
        // HY114FeedbackDS puts the two addresses before the two names.
        // Retain the supplied strings, including null and empty values.
        //

        var fields = new Dictionary<string, string?>(StringComparer.OrdinalIgnoreCase)
        {
            { "channelno", "100" },
            { "oldaddr", oldAddr },
            { "newaddr", newAddr },
            { "oldname", oldName },
            { "newname", newName },
            { "oldtel", oldTel },
            { "newtel", newTel },
            { "problem", other },
            { "mytel", reporter }
        };

        string result = await submit(fields);
        var response = JsonValue.Parse(result).GetObject();
        return response.GetNamedString("success", string.Empty) == "000000";
    }
}
