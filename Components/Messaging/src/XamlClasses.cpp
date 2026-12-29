/*++

Module Name:

    XamlClasses.cpp

Abstract:

    The classes that the compiled pages name, for the type table of XAML.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "TypeInfo.h"
#include "Views.h"

namespace Microsoft::Apps::Messaging
{
#define MAKE(Type)                                                                                 \
    []() -> Object ^ { return ref new Type(); }

#define DEPENDENCY(Class, Name, Type)                                                              \
    Member                                                                                         \
    {                                                                                              \
        L#Name, Type, [](Object ^o) -> Object ^                                                    \
        { return safe_cast<Class ^>(o)->GetValue(Class::Name##Property); },                        \
            [](Object ^o, Object ^value)                                                           \
        { safe_cast<Class ^>(o)->SetValue(Class::Name##Property, value); },                        \
            []() -> WUX::DependencyProperty ^ { return Class::Name##Property; }                    \
    }

#define FIELD(Class, Name, Type, Field, Cast)                                                      \
    Member                                                                                         \
    {                                                                                              \
        Name, Type, [](Object ^o) -> Object ^ { return safe_cast<Class ^>(o)->Field; },            \
            [](Object ^o, Object ^value) { safe_cast<Class ^>(o)->Field = Cast(value); }, nullptr  \
    }

//
// Bound by a page, but the control gets the value from the app.
//
enum class Unused
{
    ContactSearchTextBoxAutomationName,
    ContactPickerButtonAutomationName,
    ContactPickerButtonVisibility,
    PhoneNumberDesired,
    IsMessagable,
    Count,
};

static wchar_t const *const unusedNames[] = {
    L"ContactSearchTextBoxAutomationName",
    L"ContactPickerButtonAutomationName",
    L"ContactPickerButtonVisibility",
    L"PhoneNumberDesired",
    L"IsMessagable",
};

template <Unused which>
static WUX::DependencyProperty ^
UnusedProperty()
{
    static auto property = WUX::DependencyProperty::Register(
        ref new String(unusedNames[static_cast<int>(which)]), WUXI::TypeName(Object::typeid),
        WUXI::TypeName(People::ContactAutoSuggestControl::typeid),
        ref new WUX::PropertyMetadata(nullptr));
    return property;
}

template <Unused which>
static Member
UnusedMember()
{
    return Member{
        unusedNames[static_cast<int>(which)], L"Object", [](Object ^o) -> Object ^
        { return safe_cast<WUX::DependencyObject ^>(o)->GetValue(UnusedProperty<which>()); },
        [](Object ^o, Object ^value)
        { safe_cast<WUX::DependencyObject ^>(o)->SetValue(UnusedProperty<which>(), value); },
        UnusedProperty<which>};
}

/*++

Routine Description:

    The name that tests and screen readers use for a panel.

--*/

static Member
AutomationId()
{
    return Member{L"AutomationId", L"String",
                  [](Object ^o) -> Object ^
                  {
                      return WUX::Automation::AutomationProperties::GetAutomationId(
                          safe_cast<WUX::DependencyObject ^>(o));
                  },
                  [](Object ^o, Object ^value)
                  {
                      WUX::Automation::AutomationProperties::SetAutomationId(
                          safe_cast<WUX::DependencyObject ^>(o), dynamic_cast<String ^>(value));
                  },
                  nullptr};
}

//
// The preview accepts a Brush, while the message viewer requests a
// SolidColorBrush. Only a solid colour materializes the deferred player.
//
template <typename Viewer>
static Member
MojiBackground(wchar_t const *type)
{
    return Member{
        L"BackgroundColor", type, nullptr,
        [](Object ^instance, Object ^value)
        {
            auto brush = dynamic_cast<WUX::Media::SolidColorBrush ^>(value);
            if (brush)
            {
                auto viewer = safe_cast<Viewer ^>(instance);
                auto player = Named<Controls::MojiPlayer>(viewer, L"MojiPlayer");
                player->SetBackgroundColor(brush);
            }
        },
        nullptr};
}

static std::vector<Member>
SelectorKeys()
{
    static wchar_t const *const names[] = {
        L"ContentTextTemplateKey",        L"ContentIconTemplateKey",
        L"ContentEditIconTemplateKey",    L"ContentTextBoxTemplateKey",
        L"ContentThumbnailTemplateKey",   L"ContentEmbeddedPlayerTemplateKey",
        L"ContentUnsupportedTemplateKey", L"ContentLocationTemplateKey",
        L"ContentInlineAudioTemplateKey", L"ContentInlineVideoTemplateKey",
        L"ContentRemoteImageTemplateKey",
    };
    std::vector<Member> members;
    for (auto name : names)
    {
        members.push_back(FIELD(Controls::ContentSelector, name, L"String", key, As<String>));
    }
    return members;
}

std::vector<Class> const &
Classes()
{
    using namespace Controls;
#define VIEW(Name)                                                                                 \
    {L"Microsoft.Apps.Messaging.Views." L#Name L"Base", L"Windows.UI.Xaml.Controls.Page"},         \
        {L"Microsoft.Apps.Messaging.Views." L#Name,                                                \
         L"Microsoft.Apps.Messaging.Views." L#Name L"Base", MAKE(Views::Name)}
#define CONTROL(Name, Base)                                                                        \
    {                                                                                              \
        L"Microsoft.Apps.Messaging.Controls." L#Name, Base, MAKE(Name)                             \
    }
    static wchar_t const user[] = L"Windows.UI.Xaml.Controls.UserControl",
                         control[] = L"Windows.UI.Xaml.Controls.Control",
                         list[] = L"Windows.UI.Xaml.Controls.ListView",
                         dialog[] = L"Windows.UI.Xaml.Controls.ContentDialog", object[] = L"Object",
                         solid[] = L"Windows.UI.Xaml.Media.SolidColorBrush",
                         selector[] = L"Windows.UI.Xaml.Controls.DataTemplateSelector",
                         templates[] = L"Windows.UI.Xaml.DataTemplate";
    static std::vector<Class> const all = {
        {L"Messaging.App", L"Windows.UI.Xaml.Application"},
        {L"Microsoft.Apps.Messaging.ErrorPage", L"Windows.UI.Xaml.Controls.Page"},
        VIEW(ConversationPage),
        VIEW(LandingPage),
        VIEW(SearchPage),
        VIEW(ChatPage),
        VIEW(ComposePage),
        VIEW(LinkTilesPage),
        VIEW(SettingsPage),
        VIEW(GroupPage),
        VIEW(MessageDetailsPage),
        VIEW(ContactAddressesPage),
        {L"Microsoft.Apps.Messaging.Views.SplitViewHost", L"Windows.UI.Xaml.Controls.Page",
         MAKE(Views::SplitViewHost)},
        CONTROL(ConversationList, user),
        CONTROL(ConversationListHeader, L"Windows.UI.Xaml.Controls.ContentControl"),
        CONTROL(AccountAppBarButton, L"Windows.UI.Xaml.Controls.AppBarButton"),
        {L"Microsoft.Apps.Messaging.Controls.AutomatableConversationListView", list,
         MAKE(AutomatableListView)},
        {L"Microsoft.Apps.Messaging.Controls.AutomatableMessageListView", list,
         MAKE(AutomatableListView)},
        {L"Microsoft.Apps.Messaging.Controls.SearchListView", list, MAKE(AutomatableListView)},
        CONTROL(ChatHeader, user),
        CONTROL(LineSwitcher, user),
        CONTROL(MessageList, user),
        {L"Microsoft.Apps.Messaging.Controls.MojiMessageViewer",
         user,
         MAKE(MojiMessageViewer),
         {MojiBackground<MojiMessageViewer>(solid)}},
        {L"Microsoft.Apps.Messaging.Controls.MojiPreview",
         user,
         MAKE(MojiPreview),
         {MojiBackground<MojiPreview>(L"Windows.UI.Xaml.Media.Brush"),
          Member{L"PlayerSize", L"Int32", nullptr,
                 [](Object ^o, Object ^value)
                 {
                     auto size = safe_cast<Platform::IBox<int> ^>(value);
                     safe_cast<MojiPreview ^>(o)->playerSize = size->Value;
                 },
                 nullptr}}},
        {L"Microsoft.Apps.Messaging.Controls.MojiPlayer",
         user,
         MAKE(MojiPlayer),
         {Member{L"BackgroundColor", solid,
                 [](Object ^o) -> Object ^
                 {
                     return safe_cast<MojiPlayer ^>(o)->BackgroundColor();
                 },
                 [](Object ^o, Object ^value)
                 {
                     auto brush = safe_cast<WUX::Media::SolidColorBrush ^>(value);
                     safe_cast<MojiPlayer ^>(o)->SetBackgroundColor(brush);
                 },
                 nullptr}}},
        CONTROL(ContentList, user),
        {L"Microsoft.Apps.Messaging.Controls.ContentSelector", selector, MAKE(ContentSelector),
         SelectorKeys()},
        CONTROL(ContentTextBox, L"Windows.UI.Xaml.Controls.TextBox"),
        CONTROL(AnimatedImageControl, user),
        CONTROL(AnimatedImage, L"Microsoft.Apps.Messaging.Controls.AnimatedImageControl"),
        CONTROL(InlineVideoViewer, user),
        CONTROL(RemoteImageViewer, user),
        CONTROL(InlineAudioPlayer, user),
        CONTROL(ManagedMediaElement, user),
        CONTROL(MediaPlayer, user),
        CONTROL(ReplyBox, user),
        CONTROL(VoiceNoteRecorder, user),
        CONTROL(EmoticonPicker, user),
        {L"Microsoft.Apps.Messaging.Controls.PickerItem",
         user,
         MAKE(PickerItem),
         {DEPENDENCY(PickerItem, ViewModel, object)}},
        {L"Microsoft.Apps.Messaging.Controls.ObjectToPickerTabVM", object, MAKE(PassConverter)},
        {L"Microsoft.Apps.Messaging.Controls.SkinToneToColorConverter", object,
         MAKE(PassConverter)},
        {L"Microsoft.Apps.Messaging.Controls.BooleanToSkinToneColorConverter", object,
         MAKE(PassConverter)},
        {L"Microsoft.Apps.Messaging.Controls.DirectionToColorConverter", object,
         MAKE(DirectionToColorConverter)},
        {L"Microsoft.Apps.Messaging.Controls.ComposeHeader", user, MAKE(People::ComposeHeader)},
        {L"Microsoft.Apps.Messaging.Controls.Recipient", user, MAKE(RecipientControl)},
        CONTROL(RecipientListView, list),
        CONTROL(PhoneNumberListView, list),
        CONTROL(SearchItemList, user),
        CONTROL(CloudSyncSettings, user),
        CONTROL(AboutControl, user),
        CONTROL(MessagingContentDialog, dialog),
        {L"Microsoft.Apps.Messaging.Controls.LimitedCapabilityDialog",
         L"Microsoft.Apps.Messaging.Controls.MessagingContentDialog", MAKE(LimitedCapabilityDialog)},
        {L"Microsoft.Apps.Messaging.Controls.LineSetupDialog",
         L"Microsoft.Apps.Messaging.Controls.MessagingContentDialog"},
        {L"Microsoft.Apps.Messaging.Controls.RcsEndUserMessagePopup",
         L"Microsoft.Apps.Messaging.Controls.MessagingContentDialog"},
        CONTROL(ImmersiveMediaTransportControls,
                L"Windows.UI.Xaml.Controls.MediaTransportControls"),
        CONTROL(InkControl, user),
        {L"Microsoft.Apps.Messaging.Controls.ImmersiveContentViewer", user},
        {L"Microsoft.Apps.Messaging.Framework.LinkedRichTextBlock",
         object,
         nullptr,
         {Member{L"HasRichText", L"Boolean",
                 [](Object ^o) -> Object ^
                 {
                     return safe_cast<WUX::DependencyObject ^>(o)->GetValue(
                         AttachedText::HasRichTextProperty);
                 },
                 [](Object ^o, Object ^value)
                 {
                     safe_cast<WUX::DependencyObject ^>(o)->SetValue(
                         AttachedText::HasRichTextProperty, value);
                 },
                 []() -> WUX::DependencyProperty ^ { return AttachedText::HasRichTextProperty; },
                 true}}},
        {L"Microsoft.Apps.Messaging.Framework.BooleanInverter", object, MAKE(BooleanInverter)},
        {L"Microsoft.Apps.Common.Utilities.Controls.AutomatableGrid",
         L"Windows.UI.Xaml.Controls.Grid",
         MAKE(AutomatableGrid),
         {AutomationId()}},
        {L"Microsoft.Apps.Common.Utilities.Controls.AutomatableItemsControl",
         L"Windows.UI.Xaml.Controls.ItemsControl", MAKE(AutomatableItemsControl)},
        {L"Microsoft.Apps.Common.Utilities.Controls.AutomatableStackPanel",
         L"Windows.UI.Xaml.Controls.StackPanel",
         MAKE(AutomatableStackPanel),
         {AutomationId()}},
        {L"Microsoft.Apps.Common.Utilities.XamlExtensions.BooleanToVisibilityConverter", object,
         MAKE(BooleanToVisibilityConverter)},
        {L"Microsoft.Apps.Common.Utilities.XamlExtensions.ObjectToVisibilityConverter", object,
         MAKE(ObjectToVisibilityConverter)},
        {L"Microsoft.People.AutoSuggest.AutomatableListView", list, MAKE(AutomatableListView)},
        {L"Microsoft.People.AutoSuggest.ContactAutoSuggestControl",
         user,
         MAKE(People::ContactAutoSuggestControl),
         {DEPENDENCY(People::ContactAutoSuggestControl, MaxInputListHeight, L"Double"),
          UnusedMember<Unused::ContactSearchTextBoxAutomationName>(),
          UnusedMember<Unused::ContactPickerButtonAutomationName>(),
          UnusedMember<Unused::ContactPickerButtonVisibility>(),
          UnusedMember<Unused::PhoneNumberDesired>(), UnusedMember<Unused::IsMessagable>()}},
        {L"Microsoft.People.AutoSuggest.ContactSearchInputControl", control,
         MAKE(People::ContactSearchInputControl)},
        {L"Microsoft.People.AutoSuggest.PickerButtonControl", L"Windows.UI.Xaml.Controls.Button",
         MAKE(People::PickerButtonControl)},
        {L"Microsoft.People.AutoSuggest.SnappedContactControl", control,
         MAKE(People::SnappedContactControl)},
        {L"Microsoft.People.AutoSuggest.SnappedContactDataTemplateSelector",
         selector,
         MAKE(People::SnappedContactDataTemplateSelector),
         {FIELD(People::SnappedContactDataTemplateSelector, L"SnappedContact", templates, snapped,
                As<WUX::DataTemplate>),
          FIELD(People::SnappedContactDataTemplateSelector, L"ContactSearch", templates, search,
                As<WUX::DataTemplate>)}},
        {L"Microsoft.People.AutoSuggest.SuggestionListControl", user,
         MAKE(People::SuggestionListControl)},
        {L"Microsoft.People.AutoSuggest.SuggestionListItemControl", control,
         MAKE(People::SuggestionListItemControl)},
        {L"Microsoft.People.AutoSuggest.WrapPanel", L"Windows.UI.Xaml.Controls.Panel",
         MAKE(People::WrapPanel)},
        {L"Microsoft.UI.Xaml.Controls.PersonPicture",
         control,
         MAKE(PersonPicture),
         {DEPENDENCY(PersonPicture, Contact, object)}},
    };
#undef VIEW
#undef CONTROL
    return all;
}
} // namespace Microsoft::Apps::Messaging
