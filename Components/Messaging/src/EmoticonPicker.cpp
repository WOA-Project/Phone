/*++

Module Name:

    EmoticonPicker.cpp

Abstract:

    The emoji below the box that a message is written in.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "Emoji.h"
#include "Texts.h"

using Platform::Collections::Vector;

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
enum
{
    Groups = 7,
    ToneTab = 8,
    Tabs = 9,
    Backspace = 10,
    GroupRoot = 17,
    Title = 18,
    Grid = 19,
    TonePopup = 5,
    ToneSamples = 14, // three of them, light to dark
    ToneList = 26,
};

static int const People = 2; // the group whose emoji take a tone

static wchar_t const RecentSetting[] = L"RecentEmoji";
static size_t const MostRecent = 32;
static double const PickerHeight = 240;
static double const TitleHeight = 32;
static double const ToneHeight = 96;

std::vector<Property> const &
PickerEntry::Properties()
{
    static std::vector<Property> const all = {
        {L"TextIcon", [](Bindable ^o) -> Object ^
         { return Str(safe_cast<PickerEntry ^>(o)->text); }, [](Bindable ^, Object ^) {}},
        {L"Thumbnail", [](Bindable ^) -> Object ^ { return nullptr; }},
    };
    return all;
}

//
// A tone is a character of its own behind the emoji.
//
struct Tone
{
    wchar_t const *modifier;
    wchar_t const *name;
    Windows::UI::Color color;
};

static Tone const Tones[] = {
    {L"", L"EmoticonPicker_DiverseEmojiSkinTone0", {0xFF, 0xD3, 0xD3, 0xD3}},
    {L"\xD83C\xDFFB", L"EmoticonPicker_DiverseEmojiSkinTone1_2", {0xFF, 0xF7, 0xD7, 0xC4}},
    {L"\xD83C\xDFFC", L"EmoticonPicker_DiverseEmojiSkinTone3", {0xFF, 0xD8, 0xB0, 0x94}},
    {L"\xD83C\xDFFD", L"EmoticonPicker_DiverseEmojiSkinTone4", {0xFF, 0xBB, 0x91, 0x67}},
    {L"\xD83C\xDFFE", L"EmoticonPicker_DiverseEmojiSkinTone5", {0xFF, 0x8E, 0x56, 0x2E}},
    {L"\xD83C\xDFFF", L"EmoticonPicker_DiverseEmojiSkinTone6", {0xFF, 0x60, 0x3D, 0x30}},
};

std::vector<Property> const &
PickerTone::Properties()
{
    static std::vector<Property> const all = {
        {L"SkinToneString",
         [](Bindable ^o) -> Object ^
         {
             return ref new WUX::Media::SolidColorBrush(
                 Tones[safe_cast<PickerTone ^>(o)->index].color);
         }},
    };
    return all;
}

String ^
PickerTone::Representation()
{
    return Text(Tones[index].name);
}

PickerItem::PickerItem()
{
    LOAD(L"PickerItem");
    FindName(L"EmojiUnicode");
    p.Show(3, false);
}

WUX::DependencyProperty ^
PickerItem::ViewModelProperty::get()
{
    static auto property = WUX::DependencyProperty::Register(
        L"ViewModel", WUXI::TypeName(Object::typeid),
        WUXI::TypeName{L"Microsoft.Apps.Messaging.Controls.PickerItem", WUXI::TypeKind::Custom},
        ref new WUX::PropertyMetadata(
            nullptr,
            ref new WUX::PropertyChangedCallback(
                [](WUX::DependencyObject ^sender, WUX::DependencyPropertyChangedEventArgs ^args)
                {
                    auto entry = dynamic_cast<PickerEntry ^>(args->NewValue);
                    auto self = safe_cast<PickerItem ^>(sender);
                    self->p.Text(2, entry ? Str(entry->text) : L"");
                })));
    return property;
}

EmoticonPicker::EmoticonPicker()
{
    LOAD(L"EmoticonPicker");
}

/*++

Routine Description:

    Made when it is opened for the first time.

--*/

void
EmoticonPicker::Open()
{
    if (m_made)
    {
        return;
    }
    m_made = true;
    FindName(L"PickerContainer");
    MakeTones();
    Platform::WeakReference weak(this);
    if (auto tabs = p.Get<WUXC::GridView>(Tabs))
    {
        auto entries = ref new Vector<Object ^>();
        for (auto &group : EmojiGroups())
        {
            entries->Append(ref new PickerEntry(group.icon, Text(group.name)));
        }
        tabs->ItemsSource = entries;
        tabs->SelectionMode = WUXC::ListViewSelectionMode::Single;
        tabs->ContainerContentChanging +=
            ref new WF::TypedEventHandler<WUXC::ListViewBase ^,
                                          WUXC::ContainerContentChangingEventArgs ^>(
                [](WUXC::ListViewBase ^, WUXC::ContainerContentChangingEventArgs ^args)
                { SetName(args->ItemContainer, safe_cast<PickerEntry ^>(args->Item)->name); });
        tabs->SelectionChanged += ref new WUXC::SelectionChangedEventHandler(
            [weak](Object ^sender, WUXC::SelectionChangedEventArgs ^)
            {
                auto self = weak.Resolve<EmoticonPicker>();
                auto index = safe_cast<WUXC::GridView ^>(sender)->SelectedIndex;
                auto pages = self ? self->p.Get<WUXC::Primitives::Selector>(Groups) : nullptr;
                if (pages && index >= 0)
                {
                    pages->SelectedIndex = index;
                    self->ShowSelected();
                    self->OpenTones(false);
                    self->EnableTones(index == People);
                }
            });
    }
    if (auto button = p.Get<WUXC::Primitives::RepeatButton>(Backspace))
    {
        SetName(button, Text(L"EmoticonPicker_BackspaceButtonLabel"));
        button->Click += Calls<EmoticonPicker>(this,
                                               [](EmoticonPicker ^self)
                                               {
                                                   if (self->backspace)
                                                   {
                                                       self->backspace();
                                                   }
                                               });
    }
    if (auto pages = p.Get<WUXC::Primitives::Selector>(Groups))
    {
        auto entries = ref new Vector<Object ^>();
        for (size_t i = 0; i < EmojiGroups().size(); i++)
        {
            entries->Append(ref new PickerGroup(static_cast<int>(i)));
        }
        pages->Height = PickerHeight;
        pages->ItemsSource = entries;
        pages->SizeChanged += ref new WUX::SizeChangedEventHandler(
            [weak](Object ^, WUX::SizeChangedEventArgs ^)
            {
                if (auto self = weak.Resolve<EmoticonPicker>())
                {
                    self->FitGroups();
                }
            });
        pages->SelectionChanged += ref new WUXC::SelectionChangedEventHandler(
            [weak](Object ^sender, WUXC::SelectionChangedEventArgs ^)
            {
                auto self = weak.Resolve<EmoticonPicker>();
                auto index = safe_cast<WUXC::Primitives::Selector ^>(sender)->SelectedIndex;
                auto tabs = self ? self->p.Get<WUXC::GridView>(Tabs) : nullptr;
                if (tabs && index >= 0)
                {
                    tabs->SelectedIndex = index;
                }
            });
    }
    if (auto tabs = p.Get<WUXC::GridView>(Tabs))
    {
        tabs->SelectedIndex = Setting(RecentSetting) ? 0 : 1;
    }
}

/*++

Routine Description:

    The button left of the groups. It is only of use for the group of people, and opens the list of
    tones.

--*/

void
EmoticonPicker::MakeTones()
{
    auto tab = p.Get<WUXC::ContentControl>(ToneTab);
    FindName(L"SkinTonePicker");
    auto list = p.Get<WUXC::GridView>(ToneList);
    if (!tab || !list)
    {
        return;
    }
    Platform::WeakReference weak(this);
    auto tones = ref new Vector<Object ^>();
    for (int i = 0; i < static_cast<int>(std::size(Tones)); i++)
    {
        tones->Append(ref new PickerTone(i));
    }
    list->ItemsSource = tones;
    list->ContainerContentChanging +=
        ref new WF::TypedEventHandler<WUXC::ListViewBase ^,
                                      WUXC::ContainerContentChangingEventArgs ^>(
            [](WUXC::ListViewBase ^, WUXC::ContainerContentChangingEventArgs ^args)
            {
                args->ItemContainer->FontFamily =
                    ref new WUX::Media::FontFamily(L"Segoe MDL2 Assets");
                SetName(args->ItemContainer, safe_cast<PickerTone ^>(args->Item)->Representation());
            });
    list->ItemClick += ref new WUXC::ItemClickEventHandler(
        [weak](Object ^, WUXC::ItemClickEventArgs ^args)
        {
            auto self = weak.Resolve<EmoticonPicker>();
            auto tone = dynamic_cast<PickerTone ^>(args->ClickedItem);
            if (self && tone)
            {
                self->m_tone = tone->index;
                self->OpenTones(false);
                self->EnableTones(true);
                if (self->m_people)
                {
                    self->ShowGroup(self->m_people);
                }
            }
        });

    //
    // The original only reacts to a touch on it. In a button it can be used with the keyboard and a
    // screen reader as well.
    //
    m_tones = ref new WUXC::Button();
    auto picture = tab->Content;
    tab->Content = nullptr;
    tab->IsTabStop = false;
    m_tones->Content = picture;
    m_tones->Padding = WUX::Thickness{};
    m_tones->BorderThickness = WUX::Thickness{};
    m_tones->Background = ref new WUX::Media::SolidColorBrush(Windows::UI::Colors::Transparent);
    m_tones->Click += Calls<EmoticonPicker>(this,
                                            [](EmoticonPicker ^self)
                                            {
                                                auto popup =
                                                    self->p.Get<WUXC::Primitives::Popup>(TonePopup);
                                                self->OpenTones(popup && !popup->IsOpen);
                                            });
    tab->Content = m_tones;
    EnableTones(false);
}

void
EmoticonPicker::OpenTones(bool open)
{
    if (auto popup = p.Get<WUXC::Primitives::Popup>(TonePopup))
    {
        auto button = p.Get<WUX::UIElement>(ToneTab);
        if (open && button)
        {
            auto top = button->TransformToVisual(this)->TransformPoint(WF::Point(0, 0)).Y;
            popup->VerticalOffset = top - ToneHeight;
        }
        popup->IsOpen = open;
    }
}

void
EmoticonPicker::EnableTones(bool enabled)
{
    p.Enable(ToneTab, enabled);
    if (m_tones)
    {
        SetName(m_tones, Text(Tones[m_tone].name));
    }
    WUX::Media::Brush ^samples[] = {
        Resource<WUX::Media::Brush>(L"SkinToneColorBrush"),
        ref new WUX::Media::SolidColorBrush(Tones[3].color),
        ref new WUX::Media::SolidColorBrush(Tones[5].color),
    };
    for (int i = 0; i < 3; i++)
    {
        if (auto block = p.Get<WUXC::TextBlock>(ToneSamples + i))
        {
            block->Foreground =
                enabled ? samples[i] : Resource<WUX::Media::Brush>(L"SkinToneDisabledColorBrush");
        }
    }
}

WUXM::IComponentConnector ^
EmoticonPicker::Template(int id,
                         Object ^target)
{
    auto root = dynamic_cast<WUX::FrameworkElement ^>(target);
    if (id != GroupRoot || !root)
    {
        return nullptr;
    }
    Platform::WeakReference weak(this);
    return ref new ItemView(root,
                            [weak](ItemView ^view)
                            {
                                if (auto self = weak.Resolve<EmoticonPicker>())
                                {
                                    self->ShowGroup(view);
                                }
                            });
}

static std::vector<std::wstring>
Recent()
{
    std::vector<std::wstring> result;
    if (auto saved = dynamic_cast<String ^>(Setting(RecentSetting)))
    {
        std::wstring text = Std(saved);
        for (size_t from = 0; from < text.size();)
        {
            auto to = (std::min)(text.find(L'\n', from), text.size());
            result.push_back(text.substr(from, to - from));
            from = to + 1;
        }
    }
    return result;
}

void
EmoticonPicker::Remember(std::wstring const &emoji)
{
    auto recent = Recent();
    recent.erase(std::remove(recent.begin(), recent.end(), emoji), recent.end());
    recent.insert(recent.begin(), emoji);
    recent.resize((std::min)(recent.size(), MostRecent));
    std::wstring text;
    for (auto &each : recent)
    {
        text += each + L"\n";
    }
    SetSetting(RecentSetting, Str(text));
}

void
EmoticonPicker::Choose(PickerEntry ^entry)
{
    if (entry && chosen)
    {
        chosen(entry->text);
        Remember(entry->text);
    }
}

void
EmoticonPicker::ShowGroup(ItemView ^view)
{
    auto index = safe_cast<PickerGroup ^>(view->Item)->index;
    auto &group = EmojiGroups()[index];
    auto entries = ref new Vector<Object ^>();
    std::set<std::wstring> shown;
    if (!index)
    {
        for (auto &emoji : Recent())
        {
            shown.insert(emoji);
            entries->Append(ref new PickerEntry(emoji, Str(emoji)));
        }
    }
    if (index == People)
    {
        m_people = view;
    }
    for (std::wstring emoji : group.emoji)
    {
        if (index == People && emoji != L"\xD83D\xDC6F") // the dancers have no tones
        {
            emoji += Tones[m_tone].modifier;
        }
        if (!shown.count(emoji))
        {
            entries->Append(ref new PickerEntry(emoji, Str(emoji)));
        }
    }
    view->Text(Title, Std(Text(group.name)));
    if (auto grid = view->Get<WUXC::GridView>(Grid))
    {
        if (!grid->ItemsSource)
        {
            Platform::WeakReference weak(this);
            m_grids.emplace_back(grid);
            grid->Height = PickerHeight - TitleHeight;
            grid->HorizontalAlignment = WUX::HorizontalAlignment::Stretch;
            grid->SelectionMode = WUXC::ListViewSelectionMode::None;
            grid->ItemClick += ref new WUXC::ItemClickEventHandler(
                [weak](Object ^, WUXC::ItemClickEventArgs ^args)
                {
                    if (auto self = weak.Resolve<EmoticonPicker>())
                    {
                        self->Choose(dynamic_cast<PickerEntry ^>(args->ClickedItem));
                    }
                });
        }
        grid->ItemsSource = entries;
        FitGroups();
    }
}

void
EmoticonPicker::ShowSelected()
{
    auto list = p.Get<WUXC::ListViewBase>(Groups);
    if (list && list->SelectedItem)
    {
        list->UpdateLayout();
        list->ScrollIntoView(list->SelectedItem, WUXC::ScrollIntoViewAlignment::Leading);
    }
}

/*++

Routine Description:

    One group fills the width of the picker, the others are to its sides.

--*/

void
EmoticonPicker::FitGroups()
{
    auto pages = p.Get<WUXC::Primitives::Selector>(Groups);
    if (!pages || pages->ActualWidth <= 0)
    {
        return;
    }
    for (auto &each : m_grids)
    {
        if (auto grid = each.Resolve<WUXC::GridView>())
        {
            grid->Width = pages->ActualWidth;
        }
    }
    ShowSelected();
}
} // namespace Controls
} // namespace Microsoft::Apps::Messaging
