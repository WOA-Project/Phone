/*++

Module Name:

    Prompt.cpp

Abstract:

    The question before a call changes to video: "Start video call?", or whether to accept the
    video of the other side. What it shows and does is in the original DLLs
    (CallProgressDialogViewModel), and so are its texts and styles. Only the few lines of layout
    were in the shell of the phone, so they are here.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <unknwn.h>
#include <inspectable.h>
#undef GetCurrentTime
#include <winrt/Windows.ApplicationModel.Resources.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include "Prompt.h"

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using Object = Windows::Foundation::IInspectable;

#define CALLING L"WindowsInternal.ComposableShell.Experiences.Calling"

namespace
{
struct __declspec(uuid("1daaf9fd-51f6-3e34-b486-af27a7fc18bc")) DialogModel : ::IInspectable
{
    virtual HRESULT __stdcall
    get_IsViewVisible(boolean *) = 0; // 6 to 10. Read by name below.
    virtual HRESULT __stdcall
    Slot7(void *) = 0;
    virtual HRESULT __stdcall
    Slot8(void *) = 0;
    virtual HRESULT __stdcall
    Slot9(void *) = 0;
    virtual HRESULT __stdcall
    Slot10(void *) = 0;
    virtual HRESULT __stdcall
    Cancel() = 0;
    virtual HRESULT __stdcall
    Confirm() = 0;
};

const wchar_t layout[] = LR"(
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Visibility="Collapsed">
  <Border x:Name="Mask" Background="{ThemeResource ApplicationPageBackgroundThemeBrush}" Opacity="0.7"/>
  <StackPanel VerticalAlignment="Bottom" Padding="16,12,16,24" Background="{ThemeResource SystemControlBackgroundChromeMediumBrush}">
    <StackPanel x:Name="Texts" Margin="0,0,0,16">
      <TextBlock x:Name="Title" TextWrapping="Wrap"/>
      <TextBlock x:Name="Body" TextWrapping="Wrap" Margin="0,8,0,0"/>
    </StackPanel>
    <Button x:Name="Confirm" HorizontalAlignment="Stretch" Margin="0,0,0,8"/>
    <Button x:Name="Cancel" HorizontalAlignment="Stretch"/>
  </StackPanel>
</Grid>)";

hstring
Text(const wchar_t *name)
{
    using namespace Windows::ApplicationModel::Resources::Core;
    const auto context = ResourceContext::GetForViewIndependentUse();
    const auto map = ResourceManager::Current().MainResourceMap();
    for (const wchar_t *property : {L"/Text", L"/Content", L""})
    {
        const hstring key = hstring(CALLING L"/resources/") + name + property;
        if (map.HasKey(key))
        {
            if (const auto value = map.GetValue(key, context))
            {
                return value.ValueAsString();
            }
        }
    }
    return {};
}
} // namespace

void
AddPrompt(Grid const &grid,
          Object const &callModel,
          Markup::IXamlMetadataProvider const &types)
{
    const auto get = [types](Object const &object, const wchar_t *type, const wchar_t *member)
    { return types.GetXamlType(hstring(CALLING L".") + type).GetMember(member).GetValue(object); };
    const Object model = get(callModel, L"CallProgressViewModel", L"CallProgressDialogViewModel");
    if (!model)
    {
        return;
    }
    com_ptr<DialogModel> actions;
    check_hresult(reinterpret_cast<::IUnknown *>(get_abi(model))
                      ->QueryInterface(__uuidof(DialogModel), actions.put_void()));

    const auto prompt = Markup::XamlReader::Load(layout).as<Grid>();
    const auto part = [prompt](const wchar_t *name)
    { return prompt.FindName(name).as<FrameworkElement>(); };
    const auto resources = grid.Children().GetAt(0).as<FrameworkElement>().Resources();
    const auto style = [&](const wchar_t *name, const wchar_t *key)
    {
        if (const auto found = resources.TryLookup(box_value(key)))
        {
            part(name).Style(found.as<Style>());
        }
    };
    style(L"Title", L"CallProgressDialogTitleTextBlockStyle");
    style(L"Body", L"CallProgressDialogBodyTextBlockStyle");
    style(L"Confirm", L"CallProgressDialogConfirmButtonBlockStyle");
    style(L"Cancel", L"CallProgressDialogCancelButtonBlockStyle");
    part(L"Title").as<TextBlock>().Text(Text(L"CallProgressDialogTitle"));
    part(L"Body").as<TextBlock>().Text(Text(L"CallProgressDialogBody"));
    part(L"Confirm").as<Button>().Content(box_value(Text(L"CallProgressDialogConfirm")));
    part(L"Confirm").as<Button>().Click([actions](auto &&, auto &&) { actions->Confirm(); });
    part(L"Cancel").as<Button>().Click([actions](auto &&, auto &&) { actions->Cancel(); });
    grid.Children().Append(prompt);

    const auto update = [get, model, part, prompt]
    {
        const auto shown = [&](const wchar_t *member)
        {
            return unbox_value_or<bool>(get(model, L"CallProgressDialogViewModel", member), false)
                       ? Visibility::Visible
                       : Visibility::Collapsed;
        };
        part(L"Mask").Visibility(shown(L"ButtonMaskVisible"));
        part(L"Texts").Visibility(shown(L"DialogTextVisible"));
        part(L"Confirm").Visibility(shown(L"ConfirmButtonVisible"));
        part(L"Cancel").as<Button>().Content(
            get(model, L"CallProgressDialogViewModel", L"CancelButtonText"));
        prompt.Visibility(shown(L"IsViewVisible"));
    };
    model.as<Data::INotifyPropertyChanged>().PropertyChanged([update](auto &&, auto &&)
                                                             { update(); });
    update();
}
