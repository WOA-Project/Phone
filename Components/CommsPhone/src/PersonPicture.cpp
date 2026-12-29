/*++

Module Name:

    PersonPicture.cpp

Abstract:

    The picture of a person, or the initials.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"

namespace Microsoft
{
namespace People
{
namespace Controls
{
using Windows::ApplicationModel::Contacts::Contact;

PersonPicture::PersonPicture()
{
    DefaultStyleKey = L"Microsoft.People.Controls.PersonPicture";
    SizeChanged += ref new WUX::SizeChangedEventHandler(this, &PersonPicture::OnSize);
    DefaultStyleResourceUri =
        ref new WF::Uri(L"ms-appx:///Microsoft.People.Controls/Themes/Generic.xaml");
}

void
PersonPicture::Show(Contact ^contact)
{
    m_contact = contact;
    Update();
}

void
PersonPicture::OnSize(Object ^,
                      WUX::SizeChangedEventArgs ^args)
{
    if (auto initials = dynamic_cast<TextBlock ^>(GetTemplateChild(L"PersonInitialsTextBlock")))
    {
        initials->FontSize =
            (std::max)(1.0f, (std::min)(args->NewSize.Width, args->NewSize.Height) * 0.4f);
    }
}

void
PersonPicture::OnApplyTemplate()
{
    Control::OnApplyTemplate();
    Update();
}

static std::wstring
Initials(Contact ^contact)
{
    std::wstring result;
    auto addInitial = [&](String ^part)
    {
        if (part && !part->IsEmpty() && iswalpha(part->Data()[0]))
        {
            result += static_cast<wchar_t>(towupper(part->Data()[0]));
        }
    };
    addInitial(contact->FirstName);
    addInitial(contact->LastName);
    if (!result.empty() || !contact->DisplayName)
    {
        return result;
    }
    auto name = Std(contact->DisplayName);
    for (size_t i = 0; i < name.size() && result.size() < 2; i++)
    {
        if (iswalpha(name[i]) && (!i || name[i - 1] == L' '))
        {
            result += static_cast<wchar_t>(towupper(name[i]));
        }
    }
    return result;
}

void
PersonPicture::Update()
{
    auto initials = dynamic_cast<TextBlock ^>(GetTemplateChild(L"PersonInitialsTextBlock"));
    if (!initials)
    {
        return;
    }
    auto version = ++m_version;
    auto text = m_contact ? Initials(m_contact) : L"";
    if (text.empty())
    {
        initials->FontFamily = ref new WUX::Media::FontFamily(L"Segoe MDL2 Assets");
        initials->Text = L"\xE77B";
    }
    else
    {
        initials->ClearValue(TextBlock::FontFamilyProperty);
        initials->Text = Str(text);
    }
    WUX::VisualStateManager::GoToState(this, L"Initials", false);
    auto picture = m_contact ? (preferSmallImage ? m_contact->SmallDisplayPicture
                                                 : m_contact->LargeDisplayPicture)
                             : nullptr;
    if (!picture)
    {
        return;
    }
    Platform::WeakReference weak(this);
    concurrency::create_task(picture->OpenReadAsync())
        .then(
            [weak, version](
                concurrency::task<Windows::Storage::Streams::IRandomAccessStreamWithContentType ^>
                    opened)
            {
                auto self = weak.Resolve<PersonPicture>();
                if (!self || self->m_version != version)
                {
                    return;
                }
                try
                {
                    auto bitmap = ref new WUX::Media::Imaging::BitmapImage();
                    bitmap->SetSource(opened.get());
                    auto brush = ref new WUX::Media::ImageBrush();
                    brush->ImageSource = bitmap;
                    brush->Stretch = WUX::Media::Stretch::UniformToFill;
                    if (auto ellipse = dynamic_cast<WUX::Shapes::Ellipse ^>(
                            self->GetTemplateChild(L"PersonPictureEllipse")))
                    {
                        ellipse->Fill = brush;
                    }
                    WUX::VisualStateManager::GoToState(self, L"Photo", false);
                }
                catch (Platform::Exception ^)
                {
                }
            },
            concurrency::task_continuation_context::use_current());
}

} // namespace Controls

} // namespace People

} // namespace Microsoft
