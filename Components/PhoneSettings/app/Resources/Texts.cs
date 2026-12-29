/*++

Module Name:

    Texts.cs

Abstract:

    The texts of the original Settings app.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Windows.ApplicationModel.Resources.Core;
using Windows.Storage;

namespace CallsSettingsApp;

/// <summary>
/// The texts of the original Settings app, in the language of Windows. SettingsText.dll has their names and
/// &lt;language&gt;\SettingsText.dll.mui the texts, so the loader of Windows picks the language and the fallbacks.
/// </summary>
public static class Texts
{
    private const string HandlerMap = "Windows.UI.SettingsHandlers-nt";
    private static readonly Dictionary<string, uint> Names = new(StringComparer.OrdinalIgnoreCase);
    private static nint module;
    private static ResourceMap? handlerTexts;

    public static async Task LoadAsync(string folder)
    {
        module = LoadLibraryExW(Path.Combine(folder, "SettingsText.dll"), 0, 0x22); // as data and image resource
        nint resource = FindResourceW(module, 1, 10);
        if (resource == 0)
        {
            throw new System.ComponentModel.Win32Exception();
        }
        string all = Marshal.PtrToStringUni(
            LockResource(LoadResource(module, resource)),
            (int)SizeofResource(module, resource) / 2
        );
        uint number = 0;
        foreach (string name in all.Split('\0'))
        {
            Names[name] = ++number;
        }

        // The setting DLLs look their texts up in this map of the process, see SettingsLibrary.
        ResourceManager.Current.LoadPriFiles([
            await StorageFile.GetFileFromPathAsync(Path.Combine(folder, "Handlers.pri")),
        ]);
        handlerTexts = ResourceManager.Current.AllResourceMaps[HandlerMap].GetSubtree("Resources");
    }

    public static string? Find(string name)
    {
        if (!Names.TryGetValue(name, out uint id))
        {
            return null;
        }
        int length = LoadStringW(module, id, out nint text, 0); // 0: a pointer to the text itself
        return length <= 0 ? null : Marshal.PtrToStringUni(text, length);
    }

    /// <summary>Settings often answer with the name of a text. Anything else is returned as it is, without the "$" that marks a text as not being a name.</summary>
    public static string Resolve(string text)
    {
        if (text.StartsWith('$'))
        {
            return text[1..];
        }
        if (text.Length == 0 || text.Contains(' '))
        {
            return text;
        }
        string name = text.Replace('.', '/');
        if ((Find(name) ?? Find(name + "/DisplayName") ?? Find(name + "/Text")) is { } found)
        {
            return found;
        }
        try
        {
            if (handlerTexts?.ContainsKey(name) == true)
            {
                return handlerTexts
                    .GetValue(name, ResourceContext.GetForViewIndependentUse())
                    .ValueAsString;
            }
        }
        catch (Exception e) when (e is COMException or KeyNotFoundException) { }
        return text;
    }

    /// <summary>What x:Uid does in the original pages.</summary>
    public static readonly DependencyProperty UidProperty = DependencyProperty.RegisterAttached(
        "Uid",
        typeof(string),
        typeof(Texts),
        new PropertyMetadata(null, OnUidChanged)
    );

    public static string GetUid(DependencyObject target) => (string)target.GetValue(UidProperty);

    public static void SetUid(DependencyObject target, string value) =>
        target.SetValue(UidProperty, value);

    private static void OnUidChanged(DependencyObject target, DependencyPropertyChangedEventArgs e)
    {
        string uid = (string)e.NewValue;
        string text = Find(uid + "/Text")
            ?? Find(uid + "/Content")
            ?? Find(uid + "/Header")
            ?? Find(uid + "/DisplayName")
            ?? Find(uid)
            ?? "";
        switch (target)
        {
            case TextBlock block:
                block.Text = text;
                break;
            case ToggleSwitch toggle:
                toggle.Header = text;
                break;
            case ContentControl control:
                control.Content = text;
                break;
        }
    }

    /// <summary>The text of a label as the name of its box, for screen readers.</summary>
    public static readonly DependencyProperty NameUidProperty = DependencyProperty.RegisterAttached(
        "NameUid",
        typeof(string),
        typeof(Texts),
        new PropertyMetadata(null, (target, e) =>
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(
                target,
                Find((string)e.NewValue + "/Text") ?? ""
            )
        )
    );

    public static string GetNameUid(DependencyObject target) =>
        (string)target.GetValue(NameUidProperty);

    public static void SetNameUid(DependencyObject target, string value) =>
        target.SetValue(NameUidProperty, value);

    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
    private static extern nint LoadLibraryExW(string name, nint file, uint flags);

    [DllImport("kernel32", SetLastError = true, ExactSpelling = true)]
    private static extern nint FindResourceW(nint module, nint name, nint type);

    [DllImport("kernel32", ExactSpelling = true)]
    private static extern nint LoadResource(nint module, nint resource);

    [DllImport("kernel32", ExactSpelling = true)]
    private static extern nint LockResource(nint data);

    [DllImport("kernel32", ExactSpelling = true)]
    private static extern uint SizeofResource(nint module, nint resource);

    [DllImport("user32", ExactSpelling = true)]
    private static extern int LoadStringW(nint module, uint id, out nint text, int size);
}
