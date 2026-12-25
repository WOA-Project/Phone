/*++

Module Name:

    AutoSuggest.cpp

Abstract:

    The box for recipients: chosen people, what is being typed and the suggestions for it.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "Texts.h"

using Platform::Collections::Vector;
using WUX::Input::KeyRoutedEventArgs;
using WUX::Media::VisualTreeHelper;

namespace Microsoft::People::AutoSuggest
{
static wchar_t const Styles[] = L"ms-appx:///Microsoft.People.AutoSuggest/Themes/Generic.xaml";

template <typename T>
static T ^
Above(WUX::DependencyObject ^from)
{
    for (auto at = from; at; at = VisualTreeHelper::GetParent(at))
    {
        if (auto found = dynamic_cast<T ^>(at))
        {
            return found;
        }
    }
    return nullptr;
}

std::wstring
SnappedContact::Name()
{
    if (!text.empty())
    {
        return text;
    }
    return person.name.empty() ? FormatNumber(number) : person.name;
}

std::vector<Property> const &
SnappedContact::Properties()
{
    static std::vector<Property> const all = {
        {L"DisplayName", [](Bindable ^o) -> Object ^
         { return BoxText(Str(safe_cast<SnappedContact ^>(o)->Name())); }},
    };
    return all;
}

WUX::DataTemplate ^
SnappedContactDataTemplateSelector::SelectTemplateCore(Object ^item,
                                                       WUX::DependencyObject ^)
{
    auto contact = dynamic_cast<SnappedContact ^>(item);
    return contact && contact->isSearch ? search : snapped;
}

SnappedContactControl::SnappedContactControl()
{
    DefaultStyleKey = L"Microsoft.People.AutoSuggest.SnappedContactControl";
    DefaultStyleResourceUri = ref new WF::Uri(ref new String(Styles));
    DataContextChanged +=
        ref new WF::TypedEventHandler<WUX::FrameworkElement ^, WUX::DataContextChangedEventArgs ^>(
            [](WUX::FrameworkElement ^sender, WUX::DataContextChangedEventArgs ^)
            { safe_cast<SnappedContactControl ^>(sender)->Update(false); });
}

void
SnappedContactControl::OnApplyTemplate()
{
    Control::OnApplyTemplate();
    Update(false);
}

void
SnappedContactControl::Update(bool selected)
{
    auto contact = dynamic_cast<SnappedContact ^>(DataContext);
    auto name = dynamic_cast<WUXC::TextBlock ^>(GetTemplateChild(L"DisplayName"));
    if (!contact || !name)
    {
        return;
    }
    name->Text = Str(contact->Name() + L";");
    WUX::VisualStateManager::GoToState(this,
                                       selected ? L"SnappedContactSelected"
                                       : contact->person.contact
                                           ? L"SnappedContactResolvedUnselected"
                                           : L"SnappedContactUnresolvedUnselectedNofocused",
                                       false);
}

void
SnappedContactControl::OnKeyDown(KeyRoutedEventArgs ^args)
{
    Control::OnKeyDown(args);
}

ContactSearchInputControl::ContactSearchInputControl()
{
    DefaultStyleKey = L"Microsoft.People.AutoSuggest.ContactSearchInputControl";
    DefaultStyleResourceUri = ref new WF::Uri(ref new String(Styles));
}

/*++

Routine Description:

    The template only has a panel. The box belongs to the control around it, which keeps it when the
    list makes its items again.

--*/

void
ContactSearchInputControl::OnApplyTemplate()
{
    Control::OnApplyTemplate();
    auto panel = dynamic_cast<WUXC::Grid ^>(GetTemplateChild(L"ContactSearchInputPanel"));
    auto owner = Above<ContactAutoSuggestControl>(this);
    if (!panel || !owner)
    {
        return;
    }
    auto box = owner->Box();
    if (auto before = dynamic_cast<WUXC::Panel ^>(box->Parent))
    {
        unsigned at;
        if (before->Children->IndexOf(box, &at))
        {
            before->Children->RemoveAt(at);
        }
    }
    panel->Children->Append(box);
}

PickerButtonControl::PickerButtonControl()
{
    DefaultStyleKey = L"Microsoft.People.AutoSuggest.PickerButtonControl";
    DefaultStyleResourceUri = ref new WF::Uri(ref new String(Styles));
    for (auto property : {WUXC::Primitives::ButtonBase::IsPointerOverProperty,
                          WUXC::Primitives::ButtonBase::IsPressedProperty,
                          WUXC::Control::FocusStateProperty, WUXC::Control::IsEnabledProperty})
    {
        RegisterPropertyChangedCallback(
            property, ref new WUX::DependencyPropertyChangedCallback(
                          [](WUX::DependencyObject ^sender, WUX::DependencyProperty ^)
                          { safe_cast<PickerButtonControl ^>(sender)->Update(); }));
    }
}

void
PickerButtonControl::Update()
{
    auto focused = m_boxFocused || FocusState != WUX::FocusState::Unfocused;
    WUX::VisualStateManager::GoToState(this,
                                       !IsEnabled  ? L"PickerButtonDisabled"
                                       : IsPressed ? L"PickerButtonPressed"
                                       : IsPointerOver
                                           ? (focused ? L"PickerButtonReleasedHoveredFocused"
                                                      : L"PickerButtonReleasedHoveredNofocused")
                                           : (focused ? L"PickerButtonReleasedUnhoveredFocused"
                                                      : L"PickerButtonReleasedUnhoveredNofocused"),
                                       false);
}

void
PickerButtonControl::ShowBoxFocus(bool focused)
{
    m_boxFocused = focused;
    Update();
}

SuggestionListItemControl::SuggestionListItemControl()
{
    DefaultStyleKey = L"Microsoft.People.AutoSuggest.SuggestionListItemControl";
    DefaultStyleResourceUri = ref new WF::Uri(ref new String(Styles));
    DataContextChanged +=
        ref new WF::TypedEventHandler<WUX::FrameworkElement ^, WUX::DataContextChangedEventArgs ^>(
            [](WUX::FrameworkElement ^sender, WUX::DataContextChangedEventArgs ^)
            { safe_cast<SuggestionListItemControl ^>(sender)->Update(); });
}

void
SuggestionListItemControl::OnApplyTemplate()
{
    Control::OnApplyTemplate();
    Update();
}

void
SuggestionListItemControl::Update()
{
    auto suggestion = dynamic_cast<Suggestion ^>(DataContext);
    if (!suggestion)
    {
        return;
    }
    auto put = [&](String ^part, std::wstring const &text)
    {
        if (auto block = dynamic_cast<WUXC::TextBlock ^>(GetTemplateChild(part)))
        {
            block->Text = Str(text);
        }
    };
    put(L"MainText", suggestion->person.name.empty() ? FormatNumber(suggestion->number.number)
                                                     : suggestion->person.name);
    put(L"ProgressIndicatorTextBlock", L"");
    put(L"DetailText", FormatNumber(suggestion->number.number));
    put(L"DetailLabel", suggestion->number.label);
    if (auto picture = dynamic_cast<Controls::PersonPicture ^>(GetTemplateChild(L"ProfilePicture")))
    {
        picture->Show(suggestion->person.contact);
    }
}

SuggestionListControl::SuggestionListControl()
{
    LOAD(L"Microsoft.People.AutoSuggest/SuggestionListControl");
    auto list = p.Get<WUXC::ListView>(4);
    list->IsTabStop = false;
    Platform::WeakReference weak(this);
    list->ItemClick += ref new WUXC::ItemClickEventHandler(
        [weak](Object ^, WUXC::ItemClickEventArgs ^args)
        {
            auto self = weak.Resolve<SuggestionListControl>();
            auto suggestion = dynamic_cast<Suggestion ^>(args->ClickedItem);
            if (self && suggestion && self->chosen)
            {
                self->chosen(suggestion);
            }
        });
}

void
SuggestionListControl::Show(std::vector<Suggestion ^> const &suggestions)
{
    auto items = ref new Vector<Object ^>();
    for (auto suggestion : suggestions)
    {
        items->Append(suggestion);
    }
    p.Get<WUXC::ListView>(4)->ItemsSource = items;
    p.Get<WUXC::ListView>(4)->SelectedIndex = -1;
}

bool
SuggestionListControl::Move(int by)
{
    auto list = p.Get<WUXC::ListView>(4);
    auto to = list->SelectedIndex + by;
    if (to < 0 || to >= static_cast<int>(list->Items->Size))
    {
        return false;
    }
    list->SelectedIndex = to;
    list->ScrollIntoView(list->SelectedItem);
    return true;
}

Suggestion ^
SuggestionListControl::Current()
{
    return dynamic_cast<Suggestion ^>(p.Get<WUXC::ListView>(4)->SelectedItem);
}

/*++

Routine Description:

    One line after the other, as far as the width goes.

--*/

static WF::Size
Wrap(WFC::IVector<WUX::UIElement ^> ^children,
     float width,
     bool arrange)
{
    WF::Size all{0, 0};
    float x = 0, y = 0, height = 0;
    for (auto child : children)
    {
        auto size = child->DesiredSize;
        if (x > 0 && x + size.Width > width)
        {
            x = 0;
            y += height;
            height = 0;
        }
        if (arrange)
        {
            child->Arrange(WF::Rect(x, y, size.Width, size.Height));
        }
        x += size.Width;
        height = (std::max)(height, size.Height);
        all.Width = (std::max)(all.Width, x);
    }
    all.Height = y + height;
    return all;
}

WF::Size
WrapPanel::MeasureOverride(WF::Size available)
{
    for (auto child : Children)
    {
        child->Measure(available);
    }
    return Wrap(Children, available.Width, false);
}

WF::Size
WrapPanel::ArrangeOverride(WF::Size size)
{
    Wrap(Children, size.Width, true);
    return size;
}

enum
{
    RemoveItem = 3,
    OpenItem = 4,
    PopupPart = 11,
    PopupList = 13,
    BoxBorder = 15,
    Removed = 16,
    SnappedList = 17,
    PickerPart = 18,
};

ContactAutoSuggestControl::ContactAutoSuggestControl() : m_items(ref new Vector<Object ^>())
{
    LOAD(L"Microsoft.People.AutoSuggest/ContactAutoSuggestControl");
    auto search = ref new SnappedContact(L"", Person());
    search->isSearch = true;
    m_items->Append(search);
    auto list = p.Get<WUXC::ListView>(SnappedList);
    list->SelectionMode = WUXC::ListViewSelectionMode::None;
    list->IsTabStop = false;
    list->ItemsSource = m_items;
    Platform::WeakReference weak(this);
    if (auto suggestions = p.Get<SuggestionListControl>(PopupList))
    {
        suggestions->chosen = [weak](Suggestion ^suggestion)
        {
            if (auto self = weak.Resolve<ContactAutoSuggestControl>())
            {
                self->m_box->Text = L"";
                self->AddPerson(suggestion->person, suggestion->number.number);
                self->Open(false);
                self->FocusBox();
            }
        };
    }
    if (auto button = p.Get<WUXC::Button>(PickerPart))
    {
        button->FontFamily = ref new WUX::Media::FontFamily(L"Segoe MDL2 Assets");
        SetName(button, Text(L"ContactPickerButton_AutomationName"));
        button->Click += Calls<ContactAutoSuggestControl>(this, [](ContactAutoSuggestControl ^self)
                                                          { Start(self->Pick()); });
    }
    if (auto border = p.Get<WUXC::Border>(BoxBorder))
    {
        border->Tapped += ref new WUX::Input::TappedEventHandler(
            [weak](Object ^, WUX::Input::TappedRoutedEventArgs ^)
            {
                if (auto self = weak.Resolve<ContactAutoSuggestControl>())
                {
                    self->FocusBox();
                }
            });
    }
    UpdateState();
}

WUX::DependencyProperty ^
ContactAutoSuggestControl::MaxInputListHeightProperty::get()
{
    static auto property = WUX::DependencyProperty::Register(
        L"MaxInputListHeight", WUXI::TypeName(double ::typeid),
        WUXI::TypeName{L"Microsoft.People.AutoSuggest.ContactAutoSuggestControl",
                       WUXI::TypeKind::Custom},
        ref new WUX::PropertyMetadata(
            72.0,
            ref new WUX::PropertyChangedCallback(
                [](WUX::DependencyObject ^sender, WUX::DependencyPropertyChangedEventArgs ^args)
                {
                    auto self = safe_cast<ContactAutoSuggestControl ^>(sender);
                    if (auto border = self->p.Get<WUXC::Border>(BoxBorder))
                    {
                        border->MaxHeight = safe_cast<double>(args->NewValue);
                    }
                })));
    return property;
}

void
ContactAutoSuggestControl::OnPart(int,
                                  Object ^)
{
}

WUXM::IComponentConnector ^
ContactAutoSuggestControl::Template(int id,
                                    Object ^target)
{
    if (id != 2)
    {
        return nullptr;
    }
    Platform::WeakReference weak(this);
    auto control = safe_cast<SnappedContactControl ^>(target);
    control->ContextRequested +=
        ref new WF::TypedEventHandler<WUX::UIElement ^, WUX::Input::ContextRequestedEventArgs ^>(
            [weak](WUX::UIElement ^sender, WUX::Input::ContextRequestedEventArgs ^args)
            {
                auto self = weak.Resolve<ContactAutoSuggestControl>();
                auto control = safe_cast<SnappedContactControl ^>(sender);
                unsigned at;
                if (!self || !self->m_items->IndexOf(control->DataContext, &at))
                {
                    return;
                }
                args->Handled = true;
                auto menu = ref new WUXC::MenuFlyout();
                auto item = ref new WUXC::MenuFlyoutItem();
                item->Text = PeopleText(L"RemoveSnappedContactLabel");
                auto contact = control->DataContext;
                item->Click += ref new WUX::RoutedEventHandler(
                    [weak, contact](Object ^, WUX::RoutedEventArgs ^)
                    {
                        auto self = weak.Resolve<ContactAutoSuggestControl>();
                        unsigned at;
                        if (self && self->m_items->IndexOf(contact, &at))
                        {
                            self->Remove(at);
                        }
                    });
                menu->Items->Append(item);
                auto person = safe_cast<SnappedContact ^>(contact)->person;
                if (person.contact && !person.contact->Id->IsEmpty())
                {
                    auto open = ref new WUXC::MenuFlyoutItem();
                    open->Text = PeopleText(L"OpenSnappedContactLabel");
                    auto id = Std(person.contact->Id);
                    open->Click += ref new WUX::RoutedEventHandler(
                        [id](Object ^, WUX::RoutedEventArgs ^)
                        { Apps::Messaging::Open(L"ms-people:viewcontact?ContactId=" + id); });
                    menu->Items->Append(open);
                }
                menu->ShowAt(control);
            });
    return nullptr;
}

WUXC::TextBox ^
ContactAutoSuggestControl::Box()
{
    if (m_box)
    {
        return m_box;
    }
    m_box = ref new WUXC::TextBox();
    if (auto style =
            dynamic_cast<WUX::Style ^>(Resources->HasKey(L"ContactSearchTextBoxStyle")
                                           ? Resources->Lookup(L"ContactSearchTextBoxStyle")
                                           : nullptr))
    {
        m_box->Style = style;
    }
    m_box->MinWidth = 100;
    m_box->IsSpellCheckEnabled = false;
    m_box->IsTextPredictionEnabled = false;
    SetName(m_box, Text(L"Compose_AddRecipientAutomationName"));
    auto scope = ref new WUX::Input::InputScope();
    auto name = ref new WUX::Input::InputScopeName();
    name->NameValue = WUX::Input::InputScopeNameValue::NameOrPhoneNumber;
    scope->Names->Append(name);
    m_box->InputScope = scope;
    m_box->PreviewKeyDown +=
        ref new WUX::Input::KeyEventHandler(this, &ContactAutoSuggestControl::OnKey);
    Platform::WeakReference weak(this);
    m_box->TextChanged += ref new WUXC::TextChangedEventHandler(
        [weak](Object ^, WUXC::TextChangedEventArgs ^)
        {
            auto self = weak.Resolve<ContactAutoSuggestControl>();
            if (!self)
            {
                return;
            }
            auto text = Std(self->m_box->Text);
            if (!text.empty() && wcschr(L";,", text.back()))
            {
                self->Commit();
                return;
            }
            Start(self->Search());
            if (self->changed)
            {
                self->changed();
            }
        });
    m_box->GotFocus += Calls<ContactAutoSuggestControl>(this, [](ContactAutoSuggestControl ^self)
                                                        { self->UpdateState(); });
    m_box->LostFocus += Calls<ContactAutoSuggestControl>(this,
                                                         [](ContactAutoSuggestControl ^self)
                                                         {
                                                             if (!self->m_open)
                                                             {
                                                                 self->Commit();
                                                             }
                                                             self->UpdateState();
                                                         });
    return m_box;
}

void
ContactAutoSuggestControl::FocusBox()
{
    Box()->Focus(WUX::FocusState::Programmatic);
}

void
ContactAutoSuggestControl::UpdateState()
{
    auto focused = m_box && m_box->FocusState != WUX::FocusState::Unfocused;
    WUX::VisualStateManager::GoToState(
        this, focused ? L"MainControlFocused" : L"MainControlUnhoveredNofocused", false);
    if (auto button = p.Get<PickerButtonControl>(PickerPart))
    {
        button->ShowBoxFocus(focused);
    }
}

std::vector<std::wstring>
ContactAutoSuggestControl::Numbers()
{
    std::vector<std::wstring> result;
    for (Object ^each : m_items)
    {
        auto item = safe_cast<SnappedContact ^>(each);
        if (!item->isSearch && !item->number.empty())
        {
            result.push_back(item->number);
        }
    }
    //
    // A number that is still being typed counts too.
    //
    auto typed = m_box ? Trim(Std(m_box->Text)) : L"";
    if (IsNumber(typed))
    {
        result.push_back(OnlyDigits(typed));
    }
    return result;
}

bool
ContactAutoSuggestControl::IsValid()
{
    for (Object ^each : m_items)
    {
        auto item = safe_cast<SnappedContact ^>(each);
        if (!item->isSearch && item->number.empty())
        {
            return false;
        }
    }
    auto typed = m_box ? Trim(Std(m_box->Text)) : L"";
    return typed.empty() || IsNumber(typed);
}

void
ContactAutoSuggestControl::Add(std::wstring const &number)
{
    Person person;
    AddPerson(person, number);
    auto item = safe_cast<SnappedContact ^>(m_items->GetAt(m_items->Size - 2));
    Platform::WeakReference weak(this);
    Store().Find(number).then(
        [weak, item](concurrency::task<Person> found)
        {
            auto self = weak.Resolve<ContactAutoSuggestControl>();
            unsigned at;
            try
            {
                item->person = found.get();
            }
            catch (Platform::Exception ^)
            {
                return;
            }
            if (self && self->m_items->IndexOf(item, &at))
            {
                self->m_items->SetAt(at, item); // shows it again
            }
        },
        concurrency::task_continuation_context::use_current());
}

void
ContactAutoSuggestControl::AddPerson(Person const &person,
                                     std::wstring const &number)
{
    for (Object ^each : m_items)
    {
        auto item = safe_cast<SnappedContact ^>(each);
        if (!item->isSearch && !number.empty() && SameNumber(item->number, number))
        {
            return;
        }
    }
    m_items->InsertAt(m_items->Size - 1, ref new SnappedContact(number, person));
    if (changed)
    {
        changed();
    }
}

void
ContactAutoSuggestControl::Remove(unsigned index)
{
    auto item = safe_cast<SnappedContact ^>(m_items->GetAt(index));
    m_items->RemoveAt(index);
    if (auto spoken = p.Get<WUXC::TextBlock>(Removed))
    {
        spoken->Text = Str(Fill(PeopleText(L"SnappedContactRemoved"), {item->Name()}));
    }
    if (changed)
    {
        changed();
    }
}

/*++

Routine Description:

    Turns what was typed into a recipient. Something that is neither a number nor a known name stays
    there, so the user can correct it.

--*/

bool
ContactAutoSuggestControl::Commit()
{
    auto text = m_box ? Trim(Std(m_box->Text)) : L"";
    while (!text.empty() && wcschr(L";,", text.back()))
    {
        text.pop_back();
    }
    if (!IsNumber(text))
    {
        return false;
    }
    m_box->Text = L"";
    Open(false);
    Add(OnlyDigits(text));
    return true;
}

void
ContactAutoSuggestControl::OnKey(Object ^,
                                 KeyRoutedEventArgs ^args)
{
    using Windows::System::VirtualKey;
    auto suggestions = p.Get<SuggestionListControl>(PopupList);
    switch (args->Key)
    {
    case VirtualKey::Down:
    case VirtualKey::Up:
        if (m_open && suggestions)
        {
            suggestions->Move(args->Key == VirtualKey::Down ? 1 : -1);
            args->Handled = true;
        }
        break;
    case VirtualKey::Escape:
        if (m_open)
        {
            Open(false);
            args->Handled = true;
        }
        break;
    case VirtualKey::Enter:
    {
        auto current = m_open && suggestions ? suggestions->Current() : nullptr;
        if (!current && m_open && suggestions && !IsNumber(Trim(Std(m_box->Text))))
        {
            suggestions->Move(1); // the first one is the best one
            current = suggestions->Current();
        }
        if (current)
        {
            suggestions->chosen(current);
        }
        else
        {
            Commit();
        }
        args->Handled = true;
        break;
    }
    case VirtualKey::Back:
        if (m_box->Text->IsEmpty() && m_items->Size > 1)
        {
            Remove(m_items->Size - 2);
            args->Handled = true;
        }
        break;
    }
}

Task<void>
ContactAutoSuggestControl::Search()
{
    auto self = this;
    auto version = ++self->m_version;
    auto text = Trim(Std(self->m_box->Text));
    if (text.empty())
    {
        self->Open(false);
        co_return;
    }
    auto people = co_await Store().Suggest(text);
    if (version != self->m_version)
    {
        co_return;
    }
    std::vector<Suggestion ^> suggestions;
    for (auto &person : people)
    {
        for (auto &number : person.numbers)
        {
            suggestions.push_back(ref new Suggestion(person, number));
        }
    }
    self->p.Get<SuggestionListControl>(PopupList)->Show(suggestions);
    self->Open(!suggestions.empty());
}

void
ContactAutoSuggestControl::Open(bool open)
{
    m_open = open;
    auto popup = p.Get<WUXC::Primitives::Popup>(PopupPart);
    auto border = p.Get<WUXC::Border>(BoxBorder);
    if (popup && border)
    {
        popup->VerticalOffset = border->ActualHeight;
        popup->IsOpen = open;
    }
}

Task<void>
ContactAutoSuggestControl::Pick()
{
    auto self = this;
    auto people = co_await Store().Pick();
    if (people.empty() || people[0].numbers.empty())
    {
        self->FocusBox();
        co_return;
    }
    auto person = people[0];
    if (person.numbers.size() == 1)
    {
        self->AddPerson(person, OnlyDigits(person.numbers[0].number));
        self->FocusBox();
        co_return;
    }
    //
    // Which of the numbers?
    //
    auto menu = ref new WUXC::MenuFlyout();
    for (auto &number : person.numbers)
    {
        auto item = ref new WUXC::MenuFlyoutItem();
        item->Text = Str(
            Format(L"SwitchNumberMenu_AddressFormat", {FormatNumber(number.number), number.label}));
        auto digits = OnlyDigits(number.number);
        item->Click += ref new WUX::RoutedEventHandler(
            [self, person, digits](Object ^, WUX::RoutedEventArgs ^)
            {
                self->AddPerson(person, digits);
                self->FocusBox();
            });
        menu->Items->Append(item);
    }
    menu->ShowAt(self->p.Get<WUXC::Button>(PickerPart));
}

ComposeHeader::ComposeHeader()
{
    LOAD(L"ComposeHeader");
    //
    // The label is the only text without an id: the pages bind it.
    //
    auto label = ref new WFC::PropertySet();
    label->Insert(L"ToLabel", Text(L"Compose_ToLabel"));
    DataContext = label;
    if (auto grid = dynamic_cast<WUXC::Grid ^>(Content))
    {
        for (WUX::UIElement ^child : grid->Children)
        {
            if (auto block = dynamic_cast<WUXC::TextBlock ^>(child))
            {
                block->Text = Text(L"Compose_ToLabel");
            }
        }
    }
    if (box)
    {
        box->IsEnabled = true;
    }
}

void
ComposeHeader::OnPart(int id,
                      Object ^target)
{
    if (id == 4)
    {
        box = safe_cast<ContactAutoSuggestControl ^>(target);
    }
}
} // namespace Microsoft::People::AutoSuggest
