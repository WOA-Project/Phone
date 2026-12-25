/*++

Module Name:

    Controls.cpp

Abstract:

    The small controls of the original app: triggers, panels and converters.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "ViewModels.h"

using namespace Windows::UI::Xaml::Input;
using WUX::DependencyProperty;

namespace CallsApp
{
static DependencyProperty ^
Register(wchar_t const *name,
         WUXI::TypeName type,
         WUXI::TypeName owner,
         Object ^value = nullptr)
{
    return DependencyProperty::Register(ref new String(name), type, owner,
                                        ref new WUX::PropertyMetadata(value));
}

void
ShowRichText(WUXC::TextBlock ^target,
             RichText ^text)
{
    target->Inlines->Clear();
    if (!text)
    {
        return;
    }
    auto contrast = (ref new Windows::UI::ViewManagement::AccessibilitySettings())->HighContrast;
    for (auto &section : text->sections)
    {
        auto run = ref new WUX::Documents::Run();
        run->Text = Str(section.text);
        if (section.highlighted && contrast)
        {
            auto underline = ref new WUX::Documents::Underline();
            underline->Inlines->Append(run);
            target->Inlines->Append(underline);
            continue;
        }
        if (section.highlighted)
        {
            run->Foreground = As<WUX::Media::Brush>(
                WUX::Application::Current->Resources->Lookup(L"InlineHighlightBrush"));
        }
        target->Inlines->Append(run);
    }
}

void
FollowVisualState(WUX::FrameworkElement ^element)
{
    auto apply = [](WUX::DependencyObject ^sender)
    {
        auto status =
            As<String>(sender->GetValue(WUX::Automation::AutomationProperties::ItemStatusProperty));
        if (status && !status->IsEmpty())
        {
            if (auto control = dynamic_cast<WUXC::Control ^>(sender))
            {
                WUX::VisualStateManager::GoToState(control, status, false);
            }
        }
    };
    element->RegisterPropertyChangedCallback(
        WUX::Automation::AutomationProperties::ItemStatusProperty,
        ref new WUX::DependencyPropertyChangedCallback(
            [apply](WUX::DependencyObject ^sender, DependencyProperty ^) { apply(sender); }));
    apply(element);
}

namespace Controls
{
DependencyProperty ^
KeypadButton::SecondaryContentProperty::get()
{
    static DependencyProperty ^property =
        Register(L"SecondaryContent", String::typeid, KeypadButton::typeid);
    return property;
}

DependencyProperty ^
KeypadButton::SecondaryContentStyleProperty::get()
{
    static DependencyProperty ^property =
        Register(L"SecondaryContentStyle", WUX::Style::typeid, KeypadButton::typeid);
    return property;
}

DependencyProperty ^
KeypadButton::PrimaryContentStyleProperty::get()
{
    static DependencyProperty ^property =
        Register(L"PrimaryContentStyle", WUX::Style::typeid, KeypadButton::typeid);
    return property;
}

KeypadButton::KeypadButton()
{
    DefaultStyleKey = L"CallsApp.Controls.KeypadButton";
    m_timer = ref new WUX::DispatcherTimer();
    m_timer->Interval = WF::TimeSpan{5000000};
    m_timer->Tick += ref new WF::EventHandler<Object ^>(this, &KeypadButton::OnTick);
    Click += ref new WUX::RoutedEventHandler(this, &KeypadButton::OnClicked);
    Platform::WeakReference weak(this);
    RegisterPropertyChangedCallback(IsPressedProperty,
                                    ref new WUX::DependencyPropertyChangedCallback(
                                        [weak](WUX::DependencyObject ^, DependencyProperty ^)
                                        {
                                            if (auto self = weak.Resolve<KeypadButton>())
                                            {
                                                self->OnPressedChanged();
                                            }
                                        }));
}

void
KeypadButton::SetCommands(ICommand ^clicked,
                          ICommand ^holding)
{
    m_clicked = clicked;
    m_holding = holding;
}

void
KeypadButton::OnPressedChanged()
{
    m_timer->Stop();
    if (!IsPressed)
    {
        return;
    }
    m_held = false;
    if (m_holding)
    {
        m_timer->Start();
    }
}

void
KeypadButton::OnTick(Object ^,
                     Object ^)
{
    m_timer->Stop();
    m_held = true;
    if (m_holding && m_holding->CanExecute(Content))
    {
        m_holding->Execute(Content);
    }
}

void
KeypadButton::OnClicked(Object ^,
                        WUX::RoutedEventArgs ^)
{
    if (!m_held && m_clicked)
    {
        m_clicked->Execute(Content);
    }
    m_held = false;
}

void
KeypadButton::OnPointerReleased(PointerRoutedEventArgs ^e)
{
    m_timer->Stop();
    Button::OnPointerReleased(e);
}

/*++

Routine Description:

    The timer does this for every kind of input.

--*/

void
KeypadButton::OnHolding(HoldingRoutedEventArgs ^e)
{
    e->Handled = true;
}

DependencyProperty ^
TabHeaderTemplate::GlyphProperty::get()
{
    static DependencyProperty ^property =
        Register(L"Glyph", String::typeid, TabHeaderTemplate::typeid);
    return property;
}

DependencyProperty ^
TabHeaderTemplate::BadgeTextProperty::get()
{
    static DependencyProperty ^property =
        Register(L"BadgeText", String::typeid, TabHeaderTemplate::typeid);
    return property;
}

DependencyProperty ^
TabHeaderTemplate::BadgeVisibilityProperty::get()
{
    static DependencyProperty ^property =
        Register(L"BadgeVisibility", WUX::Visibility::typeid, TabHeaderTemplate::typeid,
                 WUX::Visibility::Collapsed);
    return property;
}

TabHeaderTemplate::TabHeaderTemplate()
{
    DefaultStyleKey = L"CallsApp.Controls.TabHeaderTemplate";
}

void
AutomationListView::PrepareContainerForItemOverride(WUX::DependencyObject ^element,
                                                    Object ^item)
{
    ListView::PrepareContainerForItemOverride(element, item);
    if (auto named = dynamic_cast<ListItem ^>(item))
    {
        WUX::Automation::AutomationProperties::SetName(element, named->AutomationName());
    }
}
} // namespace Controls

namespace ViewsUtils
{
Object ^
CallHistoryItemStyleConverter::Convert(Object ^value,
                                       WUXI::TypeName,
                                       Object ^
                                       ,
                                       String ^)
{
    auto item = dynamic_cast<CallItem ^>(value);
    if (!item)
    {
        return normal;
    }
    if (!item->IsNumberActionable())
    {
        return disabled;
    }
    return item->IsMissedCall() ? missed : normal;
}

WUX::DataTemplate ^
CallHistoryItemTemplateSelector::SelectTemplateCore(Object ^item)
{
    return dynamic_cast<FilteredCallItem ^>(item) ? filter : normal;
}

Object ^
ColorToBrushConverter::Convert(Object ^value,
                               WUXI::TypeName,
                               Object ^
                               ,
                               String ^)
{
    auto color = dynamic_cast<Platform::IBox<Windows::UI::Color> ^>(value);
    return color ? ref new WUX::Media::SolidColorBrush(color->Value) : nullptr;
}

static int
AsInt(Object ^value)
{
    auto box = dynamic_cast<Platform::IBox<int> ^>(value);
    return box ? box->Value : 0;
}

Object ^
IntToBadgeTextConverter::Convert(Object ^value,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
{
    auto count = AsInt(value);
    return BoxText(count > 99 ? L"99+" : count > 0 ? count.ToString() : L"");
}

Object ^
IntToBadgeVisibilityConverter::Convert(Object ^value,
                                       WUXI::TypeName,
                                       Object ^
                                       ,
                                       String ^)
{
    return ToVisibility(AsInt(value) != 0);
}

Object ^
MaxValueCache::Convert(Object ^value,
                       WUXI::TypeName,
                       Object ^
                       ,
                       String ^)
{
    if (auto box = dynamic_cast<Platform::IBox<double> ^>(value))
    {
        m_largest = (std::max)(m_largest, box->Value);
    }
    return m_largest;
}

void
DisplaySizeTrigger::SetLimit(double inches,
                             bool below)
{
    limit = inches;
    auto size =
        Windows::Graphics::Display::DisplayInformation::GetForCurrentView()->DiagonalSizeInInches;
    SetActive(size && size->Value > 0 && (floor(size->Value + 0.5) < inches) == below);
}

HighContrastTrigger::HighContrastTrigger()
{
    m_settings = ref new Windows::UI::ViewManagement::AccessibilitySettings();
    Platform::WeakReference weak(this);
    m_settings->HighContrastChanged +=
        ref new WF::TypedEventHandler<Windows::UI::ViewManagement::AccessibilitySettings ^,
                                      Object ^>(
            [weak](Windows::UI::ViewManagement::AccessibilitySettings ^, Object ^)
            {
                if (auto self = weak.Resolve<HighContrastTrigger>())
                {
                    self->Update();
                }
            });
    Update();
}

void
HighContrastTrigger::SetInverted(bool value)
{
    inverted = value;
    Update();
}

void
HighContrastTrigger::Update()
{
    SetActive(m_settings->HighContrast != inverted);
}
} // namespace ViewsUtils
} // namespace CallsApp
