/*++

Module Name:

    Controls.cpp

Abstract:

    The small controls and converters that the pages name.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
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

    Finds web addresses, mail addresses and phone numbers.

--*/

static std::vector<Link>
FindLinks(std::wstring const &text)
{
    std::vector<Link> result;
    for (size_t i = 0; i < text.size();)
    {
        if (iswspace(text[i]))
        {
            i++;
            continue;
        }
        auto end = i;
        while (end < text.size() && !iswspace(text[end]))
        {
            end++;
        }
        auto first = i, last = end;
        while (first < last && wcschr(L"([{<\"'", text[first]))
        {
            first++;
        }
        while (last > first && wcschr(L")]}>\"'.,;:!?", text[last - 1]))
        {
            last--;
        }
        auto word = text.substr(first, last - first);
        auto starts = [&](wchar_t const *with)
        { return !_wcsnicmp(word.c_str(), with, wcslen(with)); };
        auto at = word.find(L'@');
        if ((starts(L"http://") || starts(L"https://")) && word.size() > 10)
        {
            result.push_back({first, word.size(), word});
        }
        else if (starts(L"www.") && word.size() > 7)
        {
            result.push_back({first, word.size(), L"http://" + word});
        }
        else if (at != std::wstring::npos && at > 0 && word.find(L'.', at) > at + 1 &&
                 word.find(L'.', at) < word.size() - 1)
        {
            result.push_back({first, word.size(), L"mailto:" + word});
        }
        else if (iswdigit(word.empty() ? L' ' : word[0]) || starts(L"+") || text[i] == L'(')
        {
            //
            // A number may be written in several groups.
            //
            auto stop = i;
            while (stop < text.size() && (iswdigit(text[stop]) || wcschr(L"+()-. ", text[stop])))
            {
                stop++;
            }
            while (stop > i && !iswdigit(text[stop - 1]))
            {
                stop--;
            }
            auto number = text.substr(i, stop - i);
            auto digits = OnlyDigits(number).size();
            auto whole = stop == text.size() || !iswalnum(text[stop]);
            if (whole && digits >= 7 && digits <= 15 && number.find(L"..") == std::wstring::npos)
            {
                result.push_back({i, stop - i, L"tel:" + OnlyDigits(number)});
                end = stop;
            }
        }
        i = end;
    }
    return result;
}

void
FillText(WUXC::RichTextBlock ^block,
         std::wstring const &text,
         WUX::Media::Brush ^foreground)
{
    using namespace WUX::Documents;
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
    for (auto &link : FindLinks(text))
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
