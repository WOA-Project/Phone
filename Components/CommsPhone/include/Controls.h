/*++

Module Name:

    Controls.h

Abstract:

    The small controls of the original app: triggers, panels and converters.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Bindable.h"

//
// Controls, converters and triggers that the pages name. Names and members are those of the
// original.
//
namespace CallsApp
{
struct TextSection
{
    std::wstring text;
    bool highlighted;
};

//
// A text with highlighted parts, such as the digits found in a number.
//
ref class RichText sealed
{
  internal:
    RichText(std::vector<TextSection> parts) : sections(std::move(parts))
    {
    }

    std::vector<TextSection> sections;
};

void ShowRichText(WUXC::TextBlock ^target,
                  RichText ^text);

namespace Controls
{
ref class KeypadButton sealed : WUXC::Button
{
  internal:
    KeypadButton();
    static property WUX::DependencyProperty ^SecondaryContentProperty
    {
        WUX::DependencyProperty ^get();
    }
    static property WUX::DependencyProperty ^SecondaryContentStyleProperty
    {
        WUX::DependencyProperty ^get();
    }
    static property WUX::DependencyProperty ^PrimaryContentStyleProperty
    {
        WUX::DependencyProperty ^get();
    }
    //
    // The key as the command parameter.
    //
    void SetCommands(WUX::Input::ICommand ^clicked,
                     WUX::Input::ICommand ^holding);

  protected:
    virtual void OnPointerReleased(WUX::Input::PointerRoutedEventArgs ^e) override;
    virtual void OnHolding(WUX::Input::HoldingRoutedEventArgs ^e) override;

  private:
    WUX::Input::ICommand ^m_clicked;
    WUX::Input::ICommand ^m_holding;
    WUX::DispatcherTimer ^m_timer;
    bool m_held = false;
    void
    OnPressedChanged();
    void OnTick(Object ^,
                Object ^);
    void OnClicked(Object ^,
                   WUX::RoutedEventArgs ^);
};

ref class TabHeaderTemplate sealed : WUXC::Control
{
  internal:
    TabHeaderTemplate();
    static property WUX::DependencyProperty ^GlyphProperty
    {
        WUX::DependencyProperty ^get();
    }
    static property WUX::DependencyProperty ^BadgeTextProperty
    {
        WUX::DependencyProperty ^get();
    }
    static property WUX::DependencyProperty ^BadgeVisibilityProperty
    {
        WUX::DependencyProperty ^get();
    }
    String ^label;
};

//
// Gives the containers the names of their items for screen readers.
//
ref class AutomationListView sealed : WUXC::ListView
{
  internal:
    AutomationListView()
    {
    }

  protected:
    virtual void PrepareContainerForItemOverride(WUX::DependencyObject ^element,
                                                 Object ^item) override;
};
} // namespace Controls

namespace ViewsUtils
{
//
// Shows the state named in AutomationProperties.ItemStatus, where the pages put it with
// BoolToVisualStateConverter.
//
ref class CallsContentDialog : WUXC::ContentDialog
{
  internal:
    CallsContentDialog()
    {
    }
};

ref class BoolToVisibilityConverter sealed : WUXD::IValueConverter
{
  internal:
    bool invert = false;

  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^)
    {
        return ToVisibility(AsBool(value) != invert);
    }

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

//
// The four converters that pick one of two things.
//
ref class BoolChoice : WUXD::IValueConverter
{
  internal:
    BoolChoice()
    {
    }

    Object ^whenTrue;
    Object ^whenFalse;

  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^)
    {
        return AsBool(value) ? whenTrue : whenFalse;
    }

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

ref class BoolToVisualStateConverter sealed : BoolChoice
{
  internal:
    BoolToVisualStateConverter()
    {
    }
};

ref class BoolToStyleConverter sealed : BoolChoice
{
  internal:
    BoolToStyleConverter()
    {
    }
};

ref class BoolToGlyphConverter sealed : BoolChoice
{
  internal:
    BoolToGlyphConverter()
    {
    }
};

ref class InverseBoolConverter sealed : WUXD::IValueConverter
{
  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^)
    {
        return !AsBool(value);
    }

    virtual Object ^ConvertBack(Object ^value,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        return !AsBool(value);
    }
};

//
// Picks the style of a history item: missed calls stand out, items that cannot be called look
// disabled.
//
ref class CallHistoryItemStyleConverter sealed : WUXD::IValueConverter
{
  internal:
    WUX::Style ^normal;
    WUX::Style ^missed;
    WUX::Style ^disabled;

  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^);

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

ref class CallHistoryItemTemplateSelector sealed : WUXC::DataTemplateSelector
{
  internal:
    CallHistoryItemTemplateSelector()
    {
    }

    WUX::DataTemplate ^normal;
    WUX::DataTemplate ^filter;

  protected:
    virtual WUX::DataTemplate ^SelectTemplateCore(Object ^item) override;

    virtual WUX::DataTemplate ^SelectTemplateCore(Object ^item,
                                                   WUX::DependencyObject ^) override
    {
        return SelectTemplateCore(item);
    }
};

ref class ColorToBrushConverter sealed : WUXD::IValueConverter
{
  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^);

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

ref class IntToBadgeTextConverter sealed : WUXD::IValueConverter
{
  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^);

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

ref class IntToBadgeVisibilityConverter sealed : WUXD::IValueConverter
{
  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^);

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

//
// The largest value so far; used for widths that must not shrink.
//
ref class MaxValueCache sealed : WUXD::IValueConverter
{
  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^);

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }

  private:
    double m_largest = 0;
};

//
// Only named by the shared styles. The pages fill their texts with ShowRichText.
//
ref class RichTextToInlinesListConverter sealed : WUXD::IValueConverter
{
  public:
    virtual Object ^Convert(Object ^value,
                             WUXI::TypeName,
                             Object ^
                             ,
                             String ^)
    {
        return value;
    }

    virtual Object ^ConvertBack(Object ^,
                                 WUXI::TypeName,
                                 Object ^
                                 ,
                                 String ^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

//
// Active on displays of at least MaxSizeInInches, or below MobileMaxSizeInInches. Never if the size
// is unknown.
//
ref class DisplaySizeTrigger sealed : WUX::StateTriggerBase
{
  internal:
    DisplaySizeTrigger()
    {
    }

    void
    SetLimit(double inches,
             bool below);
    double limit = 0;
};

ref class HighContrastTrigger sealed : WUX::StateTriggerBase
{
  internal:
    HighContrastTrigger();
    void
    SetInverted(bool inverted);
    bool inverted = false;

  private:
    Windows::UI::ViewManagement::AccessibilitySettings ^m_settings;
    void
    Update();
};
} // namespace ViewsUtils

//
// Applies AutomationProperties.ItemStatus as the visual state of the element, now and whenever it
// changes.
//
void FollowVisualState(WUX::FrameworkElement ^element);
} // namespace CallsApp
