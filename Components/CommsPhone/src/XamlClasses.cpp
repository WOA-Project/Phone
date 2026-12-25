/*++

Module Name:

    XamlClasses.cpp

Abstract:

    The classes that the compiled pages name, for the type table of XAML.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "AppInternal.h"

namespace CallsApp
{
#define MAKE(Type) []() -> Object ^ { return ref new Type(); }

#define DEPENDENCY(Class, Name, Type)                                                              \
    Member                                                                                         \
    {                                                                                              \
        L#Name, Type,                                                                              \
            [](Object ^o) -> Object ^                                                              \
        { return safe_cast<Class ^>(o)->GetValue(Class::Name##Property); },                        \
            [](Object ^o, Object ^value)                                                           \
        { safe_cast<Class ^>(o)->SetValue(Class::Name##Property, value); },                        \
            []() -> WUX::DependencyProperty ^ { return Class::Name##Property; }                    \
    }

#define FIELD(Class, Name, Type, Field, Cast)                                                      \
    Member                                                                                         \
    {                                                                                              \
        Name, Type, [](Object ^o) -> Object ^ { return safe_cast<Class ^>(o)->Field; },            \
            [](Object ^o, Object ^value) { safe_cast<Class ^>(o)->Field = Cast(value); },          \
            nullptr                                                                                \
    }

#define CHOICE(Class, Suffix, Type)                                                                \
    {                                                                                              \
        L"CallsApp.ViewsUtils." L#Class, L"Object", MAKE(ViewsUtils::Class),                       \
        {                                                                                          \
            FIELD(ViewsUtils::BoolChoice, Suffix L"True", Type, whenTrue, ),                       \
                FIELD(ViewsUtils::BoolChoice, Suffix L"False", Type, whenFalse, )                  \
        }                                                                                          \
    }

static double
AsDouble(Object ^value)
{
    return safe_cast<Platform::IBox<double> ^>(value)->Value;
}

std::vector<Class> const &
Classes()
{
    using namespace Controls;
    using namespace ViewsUtils;
    static wchar_t const control[] = L"Windows.UI.Xaml.Controls.Control",
                         user[] = L"Windows.UI.Xaml.Controls.UserControl",
                         page[] = L"CallsApp.Common.PageBase", style[] = L"Windows.UI.Xaml.Style",
                         string[] = L"String", object[] = L"Object";
    static std::vector<Class> const all = {
        {L"CallsApp.App", L"Windows.UI.Xaml.Application"},
        {page,
         L"Windows.UI.Xaml.Controls.Page",
         MAKE(Common::PageBase),
         {FIELD(Common::PageBase, L"IsTransient", L"Boolean", transient, AsBool)}},
        {L"CallsApp.Views.MainPage", page, MAKE(Views::MainPage)},
        {L"CallsApp.Views.CallDetailsPage", page, MAKE(Views::CallDetailsPage)},
        {L"CallsApp.Views.LinePickerPage", page, MAKE(Views::LinePickerPage)},
        {L"CallsApp.Views.LinkLinesPage", page, MAKE(Views::LinkLinesPage)},
        {L"CallsApp.Views.PromptBeforeCall", page, MAKE(Views::PromptBeforeCall)},
        {L"CallsApp.Views.RealTimeTextChatCardPage", page, MAKE(Views::RealTimeTextChatCardPage)},
        {L"CallsApp.Views.SettingsPage", page, MAKE(Views::SettingsPage)},
        {L"CallsApp.Views.CallHistoryPanel", user, MAKE(Views::CallHistoryPanel)},
        {L"CallsApp.Views.FavoritesPanel", user, MAKE(Views::FavoritesPanel)},
        {L"CallsApp.Views.DialerPanel", user},
        {L"CallsApp.Views.VisualVoicemailPanel", user, MAKE(Views::VisualVoicemailPanel)},
        {L"CallsApp.Views.VisualVoicemailContentDialog", L"CallsApp.ViewsUtils.CallsContentDialog"},
        {L"CallsApp.Views.CallDetailsPanel", user, MAKE(Views::CallDetailsPanel)},
        {L"CallsApp.Views.LinePickerPanel", user, MAKE(Views::LinePickerPanel)},
        {L"CallsApp.Views.SettingsPanel", user, MAKE(Views::SettingsPanel)},
        {L"CallsApp.Controls.Keypad", user, MAKE(Keypad)},
        {L"CallsApp.Controls.LinePickerDropdown",
         user,
         MAKE(LinePickerDropdown),
         {DEPENDENCY(LinePickerDropdown, SelectedPhoneLineId, object)}},
        {L"CallsApp.Controls.AutomationListView", L"Windows.UI.Xaml.Controls.ListView",
         MAKE(AutomationListView)},
        {L"CallsApp.Controls.KeypadButton",
         L"Windows.UI.Xaml.Controls.Button",
         MAKE(KeypadButton),
         {DEPENDENCY(KeypadButton, PrimaryContentStyle, style),
          DEPENDENCY(KeypadButton, SecondaryContent, string),
          DEPENDENCY(KeypadButton, SecondaryContentStyle, style)}},
        {L"CallsApp.Controls.TabHeaderTemplate",
         control,
         MAKE(TabHeaderTemplate),
         {DEPENDENCY(TabHeaderTemplate, Glyph, string),
          DEPENDENCY(TabHeaderTemplate, BadgeText, string),
          DEPENDENCY(TabHeaderTemplate, BadgeVisibility, L"Windows.UI.Xaml.Visibility"),
          FIELD(TabHeaderTemplate, L"Label", string, label, As<String>)}},
        {L"CallsApp.ViewsUtils.CallsContentDialog", L"Windows.UI.Xaml.Controls.ContentDialog",
         MAKE(CallsContentDialog)},
        {L"CallsApp.ViewsUtils.BoolToVisibilityConverter",
         object,
         MAKE(BoolToVisibilityConverter),
         {FIELD(BoolToVisibilityConverter, L"InvertBool", L"Boolean", invert, AsBool)}},
        CHOICE(BoolToVisualStateConverter, L"State", string),
        CHOICE(BoolToGlyphConverter, L"Glyph", string),
        CHOICE(BoolToStyleConverter, L"Style", style),
        {L"CallsApp.ViewsUtils.InverseBoolConverter", object, MAKE(InverseBoolConverter)},
        {L"CallsApp.ViewsUtils.CallHistoryItemStyleConverter",
         object,
         MAKE(CallHistoryItemStyleConverter),
         {FIELD(CallHistoryItemStyleConverter, L"NormalStyle", style, normal, As<WUX::Style>),
          FIELD(CallHistoryItemStyleConverter, L"MissedStyle", style, missed, As<WUX::Style>),
          FIELD(CallHistoryItemStyleConverter, L"DisabledStyle", style, disabled, As<WUX::Style>)}},
        {L"CallsApp.ViewsUtils.CallHistoryItemTemplateSelector",
         L"Windows.UI.Xaml.Controls.DataTemplateSelector",
         MAKE(CallHistoryItemTemplateSelector),
         {FIELD(CallHistoryItemTemplateSelector, L"NormalTemplate", L"Windows.UI.Xaml.DataTemplate",
                normal, As<WUX::DataTemplate>),
          FIELD(CallHistoryItemTemplateSelector, L"FilterTemplate", L"Windows.UI.Xaml.DataTemplate",
                filter, As<WUX::DataTemplate>)}},
        {L"CallsApp.ViewsUtils.ColorToBrushConverter", object, MAKE(ColorToBrushConverter)},
        {L"CallsApp.ViewsUtils.IntToBadgeTextConverter", object, MAKE(IntToBadgeTextConverter)},
        {L"CallsApp.ViewsUtils.IntToBadgeVisibilityConverter", object,
         MAKE(IntToBadgeVisibilityConverter)},
        {L"CallsApp.ViewsUtils.MaxValueCache", object, MAKE(MaxValueCache)},
        {L"CallsApp.ViewsUtils.RichTextToInlinesListConverter", object,
         MAKE(RichTextToInlinesListConverter)},
        {L"CallsApp.ViewsUtils.DisplaySizeTrigger",
         L"Windows.UI.Xaml.StateTriggerBase",
         MAKE(DisplaySizeTrigger),
         {Member{L"MaxSizeInInches", L"Double",
                 [](Object ^o) -> Object ^ { return safe_cast<DisplaySizeTrigger ^>(o)->limit; },
                 [](Object ^o, Object ^value)
                 { safe_cast<DisplaySizeTrigger ^>(o)->SetLimit(AsDouble(value), false); },
                 nullptr},
          Member{L"MobileMaxSizeInInches", L"Double",
                 [](Object ^o) -> Object ^ { return safe_cast<DisplaySizeTrigger ^>(o)->limit; },
                 [](Object ^o, Object ^value)
                 { safe_cast<DisplaySizeTrigger ^>(o)->SetLimit(AsDouble(value), true); },
                 nullptr}}},
        {L"CallsApp.ViewsUtils.HighContrastTrigger",
         L"Windows.UI.Xaml.StateTriggerBase",
         MAKE(HighContrastTrigger),
         {Member{L"Inverted", L"Boolean",
                 [](Object ^o) -> Object ^
                                       { return safe_cast<HighContrastTrigger ^>(o)->inverted; },
                 [](Object ^o, Object ^value)
                 { safe_cast<HighContrastTrigger ^>(o)->SetInverted(AsBool(value)); }, nullptr}}},
        {L"Microsoft.People.Controls.PersonPicture",
         control,
         MAKE(People::PersonPicture),
         {FIELD(People::PersonPicture, L"PreferSmallImage", L"Boolean", preferSmallImage, AsBool)}},
        {L"Microsoft.UI.Xaml.Controls.DEPControlsThemeResources",
         L"Windows.UI.Xaml.ResourceDictionary",
         MAKE(Microsoft::UI::Xaml::Controls::DEPControlsThemeResources)},
    };
    return all;
}

} // namespace CallsApp
