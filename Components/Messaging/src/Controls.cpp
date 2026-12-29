/*++

Module Name:

    Controls.cpp

Abstract:

    The small controls and converters that the pages name.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "Recognizer.h"
#include "Texts.h"

using WUX::Media::Imaging::BitmapImage;

namespace Microsoft::Apps::Messaging
{
/*++

Routine Description:

    The compiled ErrorPage has no children. Its constructor starts a
    ContentDialog with the strings for the store that failed to open.
    Only the primary button takes the user to the privacy settings.

--*/

static Task<void>
ShowPrivacyDialog(Privacy::ErrorType error)
{
    auto strings = Privacy::DialogFor(error);
    if (!strings)
    {
        co_return;
    }

    auto dialog = ref new WUXC::ContentDialog();
    dialog->Title = Text(strings->title);
    dialog->Content = Text(strings->content);
    dialog->PrimaryButtonText = Text(strings->primaryButtonText);

    auto answer = co_await dialog->ShowAsync();
    auto settings = Privacy::SettingsFor(error, static_cast<int>(answer));
    if (settings)
    {
        auto uri = ref new WF::Uri(ref new String(settings));
        co_await Windows::System::Launcher::LaunchUriAsync(uri);
    }
}

ErrorPage::ErrorPage(Privacy::ErrorType error)
{
    LOAD(L"ErrorPage");
    ::Start(ShowPrivacyDialog(error));
}

namespace Controls
{
RecipientControl::RecipientControl()
{
    LOAD(L"Recipient");
}

static bool
IsInverted(Object ^parameter)
{
    auto text = As<String>(parameter);
    return text && !_wcsicmp(text->Data(), L"not");
}

Object ^
BooleanToVisibilityConverter::Convert(Object ^value,
                                      WUXI::TypeName,
                                      Object ^parameter,
                                      String ^)
{
    return ToVisibility(AsBool(value) != IsInverted(parameter));
}

Object ^
BooleanToVisibilityConverter::ConvertBack(Object ^value,
                                          WUXI::TypeName,
                                          Object ^,
                                          String ^)
{
    return safe_cast<Platform::IBox<Visibility> ^>(value)->Value == WUX::Visibility::Visible;
}

Object ^
ObjectToVisibilityConverter::Convert(Object ^value,
                                     WUXI::TypeName,
                                     Object ^parameter,
                                     String ^)
{
    auto text = As<String>(value);
    auto there = text ? !text->IsEmpty() : value != nullptr;
    return ToVisibility(there != IsInverted(parameter));
}

Object ^
ObjectToVisibilityConverter::ConvertBack(Object ^,
                                         WUXI::TypeName,
                                         Object ^,
                                         String ^)
{
    throw ref new Platform::NotImplementedException();
}

Object ^
DirectionToColorConverter::Convert(Object ^value,
                                   WUXI::TypeName,
                                   Object ^parameter,
                                   String ^)
{
    auto flag = dynamic_cast<Platform::IBox<bool> ^>(value);
    auto incoming = flag && flag->Value;
    return Resource<WUX::Media::Brush>(incoming != IsInverted(parameter)
                                           ? L"IncomingMessageItemTextTextBrush"
                                           : L"MessageItemTextTextBrush");
}

Object ^
BooleanInverter::Convert(Object ^value,
                         WUXI::TypeName,
                         Object ^,
                         String ^)
{
    return !AsBool(value);
}

Object ^
BooleanInverter::ConvertBack(Object ^value,
                             WUXI::TypeName,
                             Object ^,
                             String ^)
{
    return !AsBool(value);
}

WUX::DependencyProperty ^
AttachedText::HasRichTextProperty::get()
{
    static auto property = WUX::DependencyProperty::RegisterAttached(
        L"HasRichText", WUXI::TypeName(bool ::typeid),
        WUXI::TypeName{L"Microsoft.Apps.Messaging.Framework.LinkedRichTextBlock",
                       WUXI::TypeKind::Custom},
        ref new WUX::PropertyMetadata(false));
    return property;
}

struct Link
{
    size_t from;
    size_t length;
    std::wstring uri;
};

/*++

Routine Description:

    Normal form C, so that a letter and its accent count as one.

--*/

static std::wstring
Compose(std::wstring const &text)
{
    if (text.empty())
    {
        return text;
    }
    auto from = static_cast<int>(text.size());
    std::wstring composed(size_t{3} * text.size(), L' ');
    auto length = NormalizeString(NormalizationC, text.data(), from, &composed[0],
                                  static_cast<int>(composed.size()));
    if (length <= 0)
    {
        return text;
    }
    composed.resize(static_cast<size_t>(length));
    return composed;
}

/*++

Routine Description:

    Finds what can be opened: web and mail addresses, places, phone numbers and dates. Words like
    tomorrow are meant from the time of the message.

--*/

static std::vector<Link>
FindLinks(std::wstring const &text,
          long long time)
{
    static Recognizer::Reader const reader(
        Std(Windows::ApplicationModel::Package::Current->InstalledLocation->Path) + L"\\TEE",
        Std(Windows::Globalization::ApplicationLanguages::Languages->GetAt(0)));

    SYSTEMTIME universal, when;
    FILETIME file = {static_cast<DWORD>(time), static_cast<DWORD>(time >> 32)};
    if (time <= 0 || !FileTimeToSystemTime(&file, &universal) ||
        !SystemTimeToTzSpecificLocalTime(nullptr, &universal, &when))
    {
        GetLocalTime(&when);
    }

    auto escape = [](std::wstring const &part) { return Std(WF::Uri::EscapeComponent(Str(part))); };
    std::vector<Link> result;
    for (auto &found : reader.Read(text, when))
    {
        std::wstring uri;
        switch (found.kind)
        {
        case Recognizer::Kind::Email:
            uri = L"mailto:" + found.value;
            break;
        case Recognizer::Kind::Url:
            uri = _wcsnicmp(found.value.c_str(), L"http://", 7) &&
                          _wcsnicmp(found.value.c_str(), L"https://", 8)
                      ? L"http://" + found.value
                      : found.value;
            break;
        case Recognizer::Kind::Address:
            uri = L"bingmaps:?where=" + escape(found.value);
            break;
        case Recognizer::Kind::Phone:
            uri = L"tel:" + found.value;
            break;
        case Recognizer::Kind::Event:
            uri = L"outlookcal:addevent?start=" + found.start;
            if (!found.subject.empty())
            {
                uri += L"&subject=" + escape(found.subject);
            }
            if (!found.location.empty())
            {
                uri += L"&location=" + escape(found.location);
            }
            break;
        }
        Note((L"link " + uri).c_str());
        result.push_back({found.from, found.length, uri});
    }
    return result;
}

void
FillText(WUXC::RichTextBlock ^block,
         std::wstring const &from,
         long long time,
         WUX::Media::Brush ^foreground)
{
    using namespace WUX::Documents;
    auto text = Compose(from);
    if (foreground)
    {
        block->Foreground = foreground;
    }
    block->Blocks->Clear();
    auto paragraph = ref new Paragraph();
    auto plain = [&](size_t from, size_t to)
    {
        if (to > from)
        {
            auto run = ref new Run();
            run->Text = Str(text.substr(from, to - from));
            paragraph->Inlines->Append(run);
        }
    };
    size_t done = 0;
    for (auto &link : FindLinks(text, time))
    {
        plain(done, link.from);
        done = link.from + link.length;
        auto hyperlink = ref new Hyperlink();
        auto run = ref new Run();
        run->Text = Str(text.substr(link.from, link.length));
        hyperlink->Inlines->Append(run);
        if (foreground)
        {
            hyperlink->Foreground = foreground;
        }
        auto uri = link.uri;
        hyperlink->Click += ref new WF::TypedEventHandler<Hyperlink ^, HyperlinkClickEventArgs ^>(
            [uri](Hyperlink ^, HyperlinkClickEventArgs ^) { Open(uri); });
        paragraph->Inlines->Append(hyperlink);
    }
    plain(done, text.size());
    block->Blocks->Append(paragraph);
}

std::vector<Property> const &
LineChoice::Properties()
{
    static std::vector<Property> const all = {
        {L"DisplayText",
         [](Bindable ^o) -> Object ^ { return safe_cast<LineChoice ^>(o)->Representation(); }},
        {L"Color",
         [](Bindable ^o) -> Object ^
         {
             auto brush = LineBrush(safe_cast<LineChoice ^>(o)->line.id, L"DefaultLineBrush");
             return safe_cast<WUX::Media::SolidColorBrush ^>(brush)->Color;
         }},
    };
    return all;
}

String ^
LineChoice::Representation()
{
    return Str(line.number.empty() ? line.name
                                   : Format(L"LineItem_DetailLineDisplayText",
                                            {line.name, FormatNumber(line.number)}));
}

LineSwitcher::LineSwitcher()
{
    LOAD(L"LineSwitcher");
    if (auto box = p.Get<WUXC::ComboBox>(5))
    {
        box->SelectionChanged +=
            ref new WUXC::SelectionChangedEventHandler(this, &LineSwitcher::OnSelection);
        SetName(box, Text(L"LineSwitcher_Label"));
    }
}

void
LineSwitcher::Fill(std::wstring const &selected)
{
    auto box = p.Get<WUXC::ComboBox>(5);
    auto items = ref new Platform::Collections::Vector<Object ^>();
    auto index = CurrentLines().empty() ? -1 : 0;
    for (auto &line : CurrentLines())
    {
        if (line.id == selected)
        {
            index = static_cast<int>(items->Size);
        }
        items->Append(ref new LineChoice(line));
    }
    m_filling = true;
    box->ItemsSource = items;
    box->SelectedIndex = index;
    m_filling = false;
    p.Show(5, items->Size > 1);
    box->IsEnabled = items->Size > 1;
}

std::wstring
LineSwitcher::Selected()
{
    auto choice = dynamic_cast<LineChoice ^>(p.Get<WUXC::ComboBox>(5)->SelectedItem);
    return choice ? choice->line.id : L"";
}

void
LineSwitcher::OnSelection(Object ^,
                          WUXC::SelectionChangedEventArgs ^)
{
    //
    // The send button gets the colour of the line as well.
    //
    auto line =
        safe_cast<WUX::Media::SolidColorBrush ^>(LineBrush(Selected(), L"DefaultLineBrush"));
    if (auto brush = p.Get<WUX::Media::SolidColorBrush>(6))
    {
        brush->Color = line->Color;
    }
    if (auto send = Resource<WUX::Media::SolidColorBrush>(L"SendButtonEnabledBackgroundBrush"))
    {
        send->Color = line->Color;
    }
    if (!m_filling && changed)
    {
        changed();
    }
}

MessagingContentDialog::MessagingContentDialog()
{
    Loading += ref new WF::TypedEventHandler<WUX::FrameworkElement ^, Object ^>(
        this, &MessagingContentDialog::OnLoading);
}

void
MessagingContentDialog::OnLoading(WUX::FrameworkElement ^,
                                  Object ^)
{
    //
    // The dialog uses the direction of the Messaging resources. The
    // original defaults to left-to-right if the value cannot be parsed.
    //
    FlowDirection = Text(L"FlowDirection") == L"RightToLeft"
                        ? WUX::FlowDirection::RightToLeft
                        : WUX::FlowDirection::LeftToRight;
}

LimitedCapabilityDialog::LimitedCapabilityDialog()
{
    LOAD(L"LimitedCapabilityDialog");

    Title = Text(L"LimitedCapabilityDialog_Title");
    p.Text(2, Text(L"LimitedCapabilityDialog_Paragraph1"));
    p.Text(3, Text(L"LimitedCapabilityDialog_Paragraph2"));
    p.Text(6, Text(L"LimitedCapabilityDialog_Dismiss"));
    p.Text(7, Text(L"LimitedCapabilityDialog_DoNotShowAgain"));

    p.Click(5, Calls<LimitedCapabilityDialog>(this, [](LimitedCapabilityDialog ^self)
    {
        self->Hide();
    }));
}

Task<void>
LimitedCapabilityDialog::ShowIfNeeded(
    Windows::ApplicationModel::Activation::ApplicationExecutionState previous)
{
    using Windows::ApplicationModel::Activation::ApplicationExecutionState;
    using Windows::System::Profile::AnalyticsInfo;

    static wchar_t const preference[] = L"NeverShowLimitedCapabilityDialogAgainSelected";

    //
    // OnLaunchedInternal schedules the notice after navigation. A running
    // or suspended instance keeps its current view without a second prompt.
    //
    if (previous != ApplicationExecutionState::NotRunning &&
        previous != ApplicationExecutionState::Terminated &&
        previous != ApplicationExecutionState::ClosedByUser)
    {
        co_return;
    }

    //
    // PlatformInfo uses the device family here, independently of the
    // number of lines or the capabilities of an individual transport.
    //
    if (AnalyticsInfo::VersionInfo->DeviceFamily != L"Windows.Desktop" ||
        IsSet(preference, false))
    {
        co_return;
    }

    auto dialog = ref new LimitedCapabilityDialog();

    co_await ShowDialog(dialog, true, [dialog]
    {
        SetSetting(preference, dialog->DoNotShowAgain());
    });
}

bool
LimitedCapabilityDialog::DoNotShowAgain()
{
    auto value = p.Get<WUXC::CheckBox>(4)->IsChecked;
    return value && value->Value;
}

LineSetupDialog::LineSetupDialog(String ^lineName,
                                 String ^title,
                                 String ^message,
                                 LineSetupCommand const &next,
                                 LineSetupCommand const *cancel)
{
    using Windows::Graphics::Display::DisplayInformation;
    using Windows::Graphics::Display::DisplayOrientations;
    using ButtonClick = WF::TypedEventHandler<WUXC::ContentDialog ^,
                                              WUXC::ContentDialogButtonClickEventArgs ^>;

    LOAD(L"LineSetupDialog");

    //
    // The setup page requests portrait while it is open. The original
    // Closing handler clears the preference to allow rotation again.
    //
    Closing += ref new WF::TypedEventHandler<WUXC::ContentDialog ^,
                                              WUXC::ContentDialogClosingEventArgs ^>(
        [](WUXC::ContentDialog ^, WUXC::ContentDialogClosingEventArgs ^)
        {
            DisplayInformation::AutoRotationPreferences = DisplayOrientations::None;
        });

    DisplayInformation::AutoRotationPreferences = DisplayOrientations::Portrait;

    p.Get<WUXC::Grid>(3)->SizeChanged +=
        ref new WUX::SizeChangedEventHandler(this, &LineSetupDialog::OnSizeChanged);

    p.Text(21, Text(L"LineSwitcher_Label"));
    p.Text(22, lineName);
    p.Text(8, Text(L"TextLine_DisplayName"));
    p.Text(12, lineName);
    p.Text(5, title);
    p.Text(6, message);

    //
    // The primary button advances only when there is a single command.
    // With both commands present, Cancel occupies the primary slot.
    //
    m_next = next.onCommandInvoked;
    if (!cancel || !cancel->label || cancel->label->IsEmpty())
    {
        PrimaryButtonText = next.label;
        PrimaryButtonClick += ref new ButtonClick(this, &LineSetupDialog::OnNextClick);
        return;
    }

    m_cancel = cancel->onCommandInvoked;
    PrimaryButtonText = cancel->label;
    PrimaryButtonClick += ref new ButtonClick(this, &LineSetupDialog::OnCancelClick);
    SecondaryButtonText = next.label;
    SecondaryButtonClick += ref new ButtonClick(this, &LineSetupDialog::OnNextClick);
}

void
LineSetupDialog::OnSizeChanged(Object ^,
                               WUX::SizeChangedEventArgs ^)
{
    //
    // Round the thread width once, with ties to even. The four bubble
    // widths retain their fractional parts.
    //
    double width = std::nearbyint(p.Get<WUXC::Grid>(3)->ActualWidth);

    p.Get<WUXC::Grid>(9)->Width = width * 0.33;
    p.Get<WUXC::Grid>(11)->Width = width * 0.72;
    p.Get<WUXC::Grid>(13)->Width = width * 0.64;
    p.Get<WUXC::Grid>(15)->Width = width * 0.64;
}

void
LineSetupDialog::OnNextClick(WUXC::ContentDialog ^,
                             WUXC::ContentDialogButtonClickEventArgs ^)
{
    if (m_next)
    {
        m_next->Execute(nullptr);
    }

    Hide();
}

void
LineSetupDialog::OnCancelClick(WUXC::ContentDialog ^,
                               WUXC::ContentDialogButtonClickEventArgs ^)
{
    if (m_cancel)
    {
        m_cancel->Execute(nullptr);
    }

    Hide();
}

ref class NoticeTitle sealed : Bindable
{
  internal:
    NoticeTitle(ServiceNotice const &of) : notice(of)
    {
    }

    ServiceNotice notice;

    std::vector<Property> const &
    Properties() override
    {
        static std::vector<Property> const all = {
            {L"MobileOperatorName",
             [](Bindable ^o) -> Object ^
             {
                 auto line = FindLine(safe_cast<NoticeTitle ^>(o)->notice.line);
                 return BoxText(line ? Str(line->name) : L"");
             }},
            {L"MessageTitle", [](Bindable ^o) -> Object ^
             { return BoxText(Str(safe_cast<NoticeTitle ^>(o)->notice.title)); }},
        };
        return all;
    }
};

RcsEndUserMessagePopup::RcsEndUserMessagePopup(ServiceNotice const &notice)
{
    LOAD(L"RcsEndUserMessagePopup");
    SetName(this, Str(notice.title));
    Title = ref new NoticeTitle(notice);
    p.Text(3, Str(notice.text));
    auto answer = [&](unsigned which)
    { return which < notice.answers.size() ? Str(notice.answers[which]) : L""; };
    PrimaryButtonText = answer(0);
    SecondaryButtonText = answer(1);
}

Task<void>
RcsEndUserMessagePopup::ShowOne(ServiceNotice notice)
{
    auto chosen = co_await ShowDialog(ref new RcsEndUserMessagePopup(notice), true);
    if (chosen == WUXC::ContentDialogResult::None)
    {
        co_return;
    }
    try
    {
        co_await notice.reply(chosen == WUXC::ContentDialogResult::Primary ? 0 : 1);
    }
    catch (Platform::Exception ^)
    {
    } // the service is gone
}
} // namespace Controls
} // namespace Microsoft::Apps::Messaging
