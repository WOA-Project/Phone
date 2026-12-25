/*++

Module Name:

    PersonPicture.cpp

Abstract:

    The round picture or the initials of a contact.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"

using WUX::Media::Imaging::BitmapImage;

namespace Microsoft::UI::Xaml::Controls
{
PersonPicture::PersonPicture()
{
    DefaultStyleKey = L"Microsoft.UI.Xaml.Controls.PersonPicture";
    //
    // Some pages name no style. It came from the control library of the original then.
    //
    Style = Microsoft::Apps::Messaging::Resource<WUX::Style>(L"PersonPictureStyle");
    SizeChanged += ref new WUX::SizeChangedEventHandler(this, &PersonPicture::OnSize);
}

WUX::DependencyProperty ^
PersonPicture::ContactProperty::get()
{
    static auto property = WUX::DependencyProperty::Register(
        L"Contact", WUXI::TypeName(Object::typeid),
        WUXI::TypeName{L"Microsoft.UI.Xaml.Controls.PersonPicture", WUXI::TypeKind::Custom},
        ref new WUX::PropertyMetadata(
            nullptr,
            ref new WUX::PropertyChangedCallback(
                [](WUX::DependencyObject ^sender, WUX::DependencyPropertyChangedEventArgs ^args)
                { safe_cast<PersonPicture ^>(sender)->Show(As<Contact>(args->NewValue)); })));
    return property;
}

void
PersonPicture::Show(Contact ^contact)
{
    m_contact = contact;
    m_group = false;
    Update();
}

void
PersonPicture::ShowGroup()
{
    m_contact = nullptr;
    m_group = true;
    Update();
}

void
PersonPicture::OnSize(Object ^,
                      WUX::SizeChangedEventArgs ^args)
{
    if (auto initials = dynamic_cast<WUXC::TextBlock ^>(GetTemplateChild(L"InitialsTextBlock")))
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
    auto add = [&](wchar_t letter) { result += static_cast<wchar_t>(towupper(letter)); };
    for (auto part : {contact->FirstName, contact->LastName})
    {
        if (!part->IsEmpty() && iswalpha(part->Data()[0]))
        {
            add(part->Data()[0]);
        }
    }
    if (!result.empty())
    {
        return result;
    }
    auto name = Std(contact->DisplayName);
    for (size_t i = 0; i < name.size() && result.size() < 2; i++)
    {
        if (iswalpha(name[i]) && (!i || name[i - 1] == L' '))
        {
            add(name[i]);
        }
    }
    return result;
}

void
PersonPicture::Update()
{
    auto initials = dynamic_cast<WUXC::TextBlock ^>(GetTemplateChild(L"InitialsTextBlock"));
    if (!initials)
    {
        return;
    }
    m_version++;
    auto text = m_contact ? Initials(m_contact) : L"";
    if (text.empty())
    {
        initials->FontFamily = ref new WUX::Media::FontFamily(L"Segoe MDL2 Assets");
        initials->Text = m_group ? L"\xE716" : L"\xE77B";
    }
    else
    {
        initials->ClearValue(WUXC::TextBlock::FontFamilyProperty);
        initials->Text = Str(text);
    }
    WUX::VisualStateManager::GoToState(this, L"Initials", false);
    WUX::VisualStateManager::GoToState(this, L"NoBadge", false);
    if (m_contact)
    {
        Start(LoadPicture());
    }
}

Task<void>
PersonPicture::LoadPicture()
{
    auto self = this;
    auto version = self->m_version;
    auto picture = self->m_contact->SmallDisplayPicture;
    picture = picture ? picture : self->m_contact->LargeDisplayPicture;
    if (!picture)
    {
        co_return;
    }
    auto stream = co_await picture->OpenReadAsync();
    auto bitmap = ref new BitmapImage();
    co_await bitmap->SetSourceAsync(stream);
    auto ellipse =
        dynamic_cast<WUX::Shapes::Ellipse ^>(self->GetTemplateChild(L"PersonPictureEllipse"));
    if (version != self->m_version || !ellipse)
    {
        co_return;
    }
    auto brush = ref new WUX::Media::ImageBrush();
    brush->ImageSource = bitmap;
    brush->Stretch = WUX::Media::Stretch::UniformToFill;
    ellipse->Fill = brush;
    WUX::VisualStateManager::GoToState(self, L"Photo", false);
}
} // namespace Microsoft::UI::Xaml::Controls
