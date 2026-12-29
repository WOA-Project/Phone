/*++

Module Name:

    ExtendedSetting.cs

Abstract:

    A setting of a DLL to which this app adds something.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

namespace PhoneSettings;

/// <summary>Passes everything on to the original. Each kind overrides what it adds.</summary>
internal abstract class ExtendedSetting(SettingItem original) : SettingItem
{
    public override int GetId(out string value) => original.GetId(out value);

    public override int GetType(out SettingType value) => original.GetType(out value);

    public override int GetIsSetByGroupPolicy(out bool value) =>
        original.GetIsSetByGroupPolicy(out value);

    public override int GetIsEnabled(out bool value) => original.GetIsEnabled(out value);

    public override int GetIsApplicable(out bool value) => original.GetIsApplicable(out value);

    public override int GetDescription(out string value) => original.GetDescription(out value);

    public override int GetIsUpdating(out bool value) => original.GetIsUpdating(out value);

    public override int Get(string name, out object? value) => original.Get(name, out value);

    public override int Set(string name, object value) => original.Set(name, value);

    public override int Invoke() => original.Invoke();

    public override int Subscribe(Action<string> changed, Action<string> listChanged) =>
        original.Subscribe(changed, listChanged);

    public override void Close() => original.Close();
}
