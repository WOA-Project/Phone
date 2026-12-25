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
namespace Controls
{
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
             auto &line = safe_cast<LineChoice ^>(o)->line;
             if (line.colored)
             {
                 return line.color;
             }
             auto accent =
                 Resource<WUX::Media::SolidColorBrush>(L"SystemControlForegroundAccentBrush");
             return accent->Color;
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
    if (auto brush = p.Get<WUX::Media::SolidColorBrush>(6))
    {
        auto choice = dynamic_cast<LineChoice ^>(p.Get<WUXC::ComboBox>(5)->SelectedItem);
        if (choice && choice->line.colored)
        {
            brush->Color = choice->line.color;
        }
        else if (auto usual =
                     Resource<WUX::Media::SolidColorBrush>(L"SystemControlForegroundBaseHighBrush"))
        {
            brush->Color = usual->Color;
        }
    }
    if (!m_filling && changed)
    {
        changed();
    }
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
    Style = nullptr; // its own one has no margins on Windows 11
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
