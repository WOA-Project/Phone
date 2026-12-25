/*++

Module Name:

    Prompt.cpp

Abstract:

    The question before a call changes to video: "Start video call?", or whether to accept the
    video of the other side. What it shows and does is in the original DLLs
    (CallProgressDialogViewModel), and so are its texts and styles. The page of 19041 has lost the
    layout, though. This is the one that 17134 still had: the texts at the bottom of the part with
    the caller, and a row of two buttons in place of those of the call, which the page hides itself.

Environment:

    User mode, ARM64

--*/

#include "Host.h"
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include "Prompt.h"

using namespace Windows::UI::Xaml::Controls;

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
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
  <StackPanel x:Name="Texts" VerticalAlignment="Bottom" Visibility="Collapsed"
              Background="{ThemeResource ApplicationPageBackgroundThemeBrush}"
              AutomationProperties.AutomationId="CallProgressDialogText">
    <TextBlock x:Name="Title" Margin="12" TextWrapping="Wrap" AutomationProperties.AutomationId="Title"/>
    <TextBlock x:Name="Body" Margin="12,0,12,12" TextWrapping="Wrap" AutomationProperties.AutomationId="Body"/>
  </StackPanel>
  <Button x:Name="Confirm" AutomationProperties.AutomationId="ConfirmButton"/>
  <Button x:Name="Cancel" AutomationProperties.AutomationId="CancelButton"/>
</Grid>)";

hstring
Text(const wchar_t *name)
{
    using namespace Windows::ApplicationModel::Resources::Core;
    const auto context = ResourceContext::GetForViewIndependentUse();
    const auto map = ResourceManager::Current().MainResourceMap();
    for (const wchar_t *property : {L"/Text", L"/Content", L""})
    {
        const hstring key = hstring(L"WindowsInternal.ComposableShell.Experiences.Calling/resources/") + name + property;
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
AddPrompt(UIElement const &callPage,
          Object const &callModel,
          Markup::IXamlMetadataProvider const &types)
{
    const auto get = [types](Object const &object, const wchar_t *type, const wchar_t *member)
    { return types.GetXamlType(hstring(CALLING) + type).GetMember(member).GetValue(object); };
    const Object model = get(callModel, L"CallProgressViewModel", L"CallProgressDialogViewModel");
    const auto page = callPage.as<FrameworkElement>();
    const auto rows = page.FindName(L"ExpandedCallProgress").try_as<Grid>();
    const auto callButtons = page.FindName(L"ButtonGrid").try_as<Grid>();
    if (!model || !rows || !callButtons)
    {
        return;
    }
    com_ptr<DialogModel> actions;
    check_hresult(reinterpret_cast<::IUnknown *>(get_abi(model))
                      ->QueryInterface(__uuidof(DialogModel), actions.put_void()));

    const auto prompt = Markup::XamlReader::Load(layout).as<Grid>();
    const auto part = [prompt](const wchar_t *name)
    { return prompt.FindName(name).as<FrameworkElement>(); };
    const auto texts = part(L"Texts"), title = part(L"Title"), body = part(L"Body"),
               confirm = part(L"Confirm"), cancel = part(L"Cancel");
    const auto buttons = Create(L"StretchedRow").as<Panel>();
    buttons.Margin(callButtons.Margin());
    buttons.Visibility(Visibility::Collapsed);
    Automation::AutomationProperties::SetAutomationId(buttons, L"CallProgressDialogButtonGrid");
    const auto resources = page.Resources();
    const auto style = [&](FrameworkElement const &element, const wchar_t *key)
    {
        if (const auto found = resources.TryLookup(box_value(key)))
        {
            element.Style(found.as<Style>());
        }
    };
    style(title, L"CallProgressDialogTitleTextBlockStyle");
    style(body, L"CallProgressDialogBodyTextBlockStyle");
    style(confirm, L"CallProgressDialogConfirmButtonBlockStyle");
    style(cancel, L"CallProgressDialogCancelButtonBlockStyle");
    title.as<TextBlock>().Text(Text(L"CallProgressDialogTitle"));
    body.as<TextBlock>().Text(Text(L"CallProgressDialogBody"));
    confirm.as<Button>().Content(box_value(Text(L"CallProgressDialogConfirm")));
    confirm.as<Button>().Click([actions](auto &&, auto &&) { actions->Confirm(); });
    cancel.as<Button>().Click([actions](auto &&, auto &&) { actions->Cancel(); });

    //
    // In the rows of the page itself: the texts end where the buttons of the call begin.
    //
    prompt.Children().Clear();
    buttons.Children().Append(confirm);
    buttons.Children().Append(cancel);
    const int row = Grid::GetRow(callButtons), columns = static_cast<int>(rows.ColumnDefinitions().Size());
    Grid::SetRow(texts, row - 1);
    Grid::SetColumnSpan(texts, max(columns, 1));
    Grid::SetRow(buttons, row);
    Grid::SetColumnSpan(buttons, max(columns, 1));
    rows.Children().Append(texts);
    rows.Children().Append(buttons);

    const auto update = [get, model, texts, buttons, confirm, cancel]
    {
        const auto shown = [&](const wchar_t *member)
        {
            return unbox_value_or<bool>(get(model, L"CallProgressDialogViewModel", member), false)
                       ? Visibility::Visible
                       : Visibility::Collapsed;
        };
        texts.Visibility(shown(L"DialogTextVisible"));
        confirm.Visibility(shown(L"ConfirmButtonVisible"));
        cancel.as<Button>().Content(
            get(model, L"CallProgressDialogViewModel", L"CancelButtonText"));
        buttons.Visibility(shown(L"IsViewVisible"));
    };
    model.as<Data::INotifyPropertyChanged>().PropertyChanged([update](auto &&, auto &&)
                                                             { update(); });
    update();
}
