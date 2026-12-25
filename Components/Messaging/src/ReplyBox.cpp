/*++

Module Name:

    ReplyBox.cpp

Abstract:

    The box that a message is written in, with its attachments.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "Texts.h"

using Platform::Collections::Vector;
using Windows::Storage::StorageFile;

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
enum
{
    States = 1,
    PickerPart = 8,
    Status = 9,
    AttachButton = 11,
    EmoticonButton = 13,
    SendButton = 14,
    Recorder = 15,
    ChoiceMenu = 16,
    ChooseChat = 17,
    ChooseSms = 18,
    EmoticonIcon = 19,
    List = 20,
};

//
// The entries of the attach menu, in the order of the original.
//
enum AttachKind
{
    AttachPhoto,
    AttachCamera,
    AttachContact,
    AttachPlace,
    AttachInk,
    AttachVoice,
    AttachRingtone,
    AttachFile,
};

static wchar_t const EmojiGlyph[] = L"\xE76E", KeyboardGlyph[] = L"\xE765";

ReplyBox::ReplyBox() : m_contents(ref new Vector<Object ^>())
{
    LOAD(L"ReplyBox");
    Platform::WeakReference weak(this);
    Messaging::Attachment empty;
    empty.mime = L"text/plain";
    m_text = ref new ContentItem(empty, true, false);
    m_text->textChanged = [weak]
    {
        if (auto self = weak.Resolve<ReplyBox>())
        {
            self->Update();
        }
    };
    m_contents->Append(m_text);

    auto list = p.Get<ContentList>(List);
    list->boxMade = [weak](WUXC::TextBox ^box)
    {
        if (auto self = weak.Resolve<ReplyBox>())
        {
            self->OnBox(box);
        }
    };
    list->remove = [weak](ContentItem ^item)
    {
        auto self = weak.Resolve<ReplyBox>();
        unsigned at;
        if (self && self->m_contents->IndexOf(item, &at))
        {
            self->m_contents->RemoveAt(at);
            self->Update();
            self->FocusText();
        }
    };
    list->Show(m_contents);

    if (auto button = p.Get<WUXC::AppBarButton>(AttachButton))
    {
        SetName(button, Messaging::Text(L"AppBar_AttachCommandLabel"));
        WUXC::ToolTipService::SetToolTip(button, Messaging::Text(L"AppBar_AttachCommandLabel"));
    }
    MakeAttachMenu();
    auto smiley = p.Get<WUXC::FontIcon>(EmoticonIcon);
    auto smileyButton = p.Get<WUXC::AppBarButton>(EmoticonButton);
    if (smiley && smileyButton)
    {
        smiley->Glyph = ref new String(EmojiGlyph);
        smiley->FontFamily = ref new WUX::Media::FontFamily(L"Segoe MDL2 Assets");
        //
        // The template of the page shows the content of the button and never its icon.
        //
        smileyButton->Icon = nullptr;
        smileyButton->Content = smiley;
    }
    if (auto button = p.Get<WUXC::Button>(EmoticonButton))
    {
        SetName(button, Messaging::Text(L"EmoticonPicker_EmoticonPickerButtonLabel"));
        button->Click += ref new WUX::RoutedEventHandler(this, &ReplyBox::OnEmoticon);
    }
    if (auto button = p.Get<WUXC::Button>(SendButton))
    {
        SetName(button, Messaging::Text(L"QuickAction_BuddyButtonImageAlt"));
        WUXC::ToolTipService::SetToolTip(button, Messaging::Text(L"Send_ToolTip"));
        m_choice = button->ContextFlyout;
        button->ContextFlyout = nullptr; // it comes back when there is a choice
        button->Click += ref new WUX::RoutedEventHandler(this, &ReplyBox::OnSend);
    }
    auto picker = p.Get<EmoticonPicker>(PickerPart);
    picker->Visibility = WUX::Visibility::Collapsed;
    picker->chosen = [weak](std::wstring const &emoji)
    {
        if (auto self = weak.Resolve<ReplyBox>())
        {
            self->Insert(emoji);
        }
    };
    picker->backspace = [weak]
    {
        auto self = weak.Resolve<ReplyBox>();
        if (!self || !self->m_box)
        {
            return;
        }
        auto text = self->m_text->data.text;
        auto from = static_cast<size_t>(self->m_box->SelectionStart);
        auto length = static_cast<size_t>(self->m_box->SelectionLength);
        if (!length && from)
        {
            length = from > 1 && IS_LOW_SURROGATE(text[from - 1]) ? 2 : 1;
            from -= length;
        }
        text.erase((std::min)(from, text.size()), length);
        self->m_box->Text = Str(text);
        self->m_box->Select(static_cast<int>(from), 0);
    };
    SetStatus(L"");
    AllowSend(false);

    AllowDrop = true;
    DragOver += ref new WUX::DragEventHandler(
        [](Object ^, WUX::DragEventArgs ^args)
        {
            using namespace Windows::ApplicationModel::DataTransfer;
            if (args->DataView->Contains(StandardDataFormats::StorageItems) ||
                args->DataView->Contains(StandardDataFormats::Text))
            {
                args->AcceptedOperation = DataPackageOperation::Copy;
                args->Handled = true;
            }
        });
    Drop += ref new WUX::DragEventHandler(
        [weak](Object ^, WUX::DragEventArgs ^args)
        {
            if (auto self = weak.Resolve<ReplyBox>())
            {
                args->Handled = true;
                Start(self->AddShared(args->DataView));
            }
        });
}

void
ReplyBox::OnPart(int,
                 Object ^)
{
}

void
ReplyBox::OnBox(WUXC::TextBox ^box)
{
    if (m_box == box)
    {
        return;
    }
    m_box = box;
    box->AcceptsReturn = true; // Enter sends, Shift and Enter makes a new line
    box->TextWrapping = WUX::TextWrapping::Wrap;
    box->PreviewKeyDown += ref new WUX::Input::KeyEventHandler(this, &ReplyBox::OnKey);
    box->Paste += ref new WUXC::TextControlPasteEventHandler(this, &ReplyBox::OnPaste);
    Platform::WeakReference weak(this);
    box->GotFocus += ref new WUX::RoutedEventHandler(
        [weak](Object ^, RoutedEventArgs ^)
        {
            if (auto self = weak.Resolve<ReplyBox>())
            {
                WUX::VisualStateManager::GoToState(self, L"Focused", false);
                self->StyleButtons(true);
            }
        });
    box->LostFocus += ref new WUX::RoutedEventHandler(
        [weak](Object ^, RoutedEventArgs ^)
        {
            if (auto self = weak.Resolve<ReplyBox>())
            {
                WUX::VisualStateManager::GoToState(self, L"Normal", false);
                self->StyleButtons(false);
            }
        });
    //
    // The binding of the page only writes the text back when the box loses the focus.
    //
    box->TextChanged += ref new WUXC::TextChangedEventHandler(
        [weak](Object ^sender, WUXC::TextChangedEventArgs ^)
        {
            auto self = weak.Resolve<ReplyBox>();
            if (!self)
            {
                return;
            }
            auto text = Std(safe_cast<WUXC::TextBox ^>(sender)->Text);
            if (text != self->m_text->data.text)
            {
                self->m_text->data.text = text;
                self->Update();
            }
        });
    if (box->Text != Str(m_text->data.text))
    {
        box->Text = Str(m_text->data.text);
    }
}

void
ReplyBox::OnKey(Object ^,
                WUX::Input::KeyRoutedEventArgs ^args)
{
    using Windows::UI::Core::CoreVirtualKeyStates;
    using Windows::System::VirtualKey;
    auto shift = WUX::Window::Current->CoreWindow->GetKeyState(VirtualKey::Shift);
    auto touch = Windows::UI::ViewManagement::InputPane::GetForCurrentView()->Visible;
    if (args->Key == VirtualKey::Enter && !touch &&
        (shift & CoreVirtualKeyStates::Down) == CoreVirtualKeyStates::None)
    {
        args->Handled = true;
        OnSend(nullptr, nullptr);
    }
}

void
ReplyBox::OnPaste(Object ^,
                  WUXC::TextControlPasteEventArgs ^args)
{
    using namespace Windows::ApplicationModel::DataTransfer;
    auto data = Clipboard::GetContent();
    if (data->Contains(StandardDataFormats::StorageItems) ||
        (data->Contains(StandardDataFormats::Bitmap) && !data->Contains(StandardDataFormats::Text)))
    {
        args->Handled = true;
        Start(AddShared(data));
    }
}

std::wstring
ReplyBox::Text()
{
    //
    // A box of XAML separates lines with CR only.
    //
    std::wstring result;
    for (Object ^each : m_contents)
    {
        auto item = safe_cast<ContentItem ^>(each);
        if (item->kind == ContentKind::Location)
        {
            result += PlaceLink(item->place) + L"\r\n";
        }
    }
    auto &text = m_text->data.text;
    if (text.empty() && !result.empty())
    {
        result.resize(result.size() - 2);
    }
    for (size_t i = 0; i < text.size(); i++)
    {
        result += text[i];
        if (text[i] == L'\r' && (i + 1 == text.size() || text[i + 1] != L'\n'))
        {
            result += L'\n';
        }
    }
    return result;
}

void
ReplyBox::SetText(std::wstring const &from)
{
    std::wstring text;
    auto parts = SplitPlaces(from);
    for (auto &part : parts)
    {
        if (part.isPlace)
        {
            m_contents->InsertAt(m_contents->Size - 1,
                                 ref new ContentItem(part.place, true, false));
        }
        else
        {
            text += (text.empty() ? L"" : L"\r") + part.text;
        }
    }
    m_text->data.text = text;
    if (m_box)
    {
        m_box->Text = Str(text);
        m_box->Select(m_box->Text->Length(), 0);
    }
    m_text->Notify({L"Text"});
    Update();
}

std::vector<Attachment>
ReplyBox::Attachments()
{
    std::vector<Attachment> result;
    for (Object ^each : m_contents)
    {
        auto item = safe_cast<ContentItem ^>(each);
        if (item != m_text && item->kind != ContentKind::Location)
        {
            result.push_back(item->data);
        }
    }
    return result;
}

void
ReplyBox::Add(Attachment const &attachment)
{
    m_contents->InsertAt(m_contents->Size - 1, ref new ContentItem(attachment, true, false));
    Update();
}

void
ReplyBox::Add(Place const &place)
{
    m_contents->InsertAt(m_contents->Size - 1, ref new ContentItem(place, true, false));
    Update();
}

void
ReplyBox::Clear()
{
    while (m_contents->Size > 1)
    {
        m_contents->RemoveAt(0);
    }
    SetText(L"");
}

bool
ReplyBox::IsEmpty()
{
    return m_contents->Size < 2 && Trim(m_text->data.text).empty();
}

void
ReplyBox::Update()
{
    if (changed)
    {
        changed();
    }
}

void
ReplyBox::SetStatus(std::wstring const &text)
{
    if (auto block = p.Get<WUXC::TextBlock>(Status))
    {
        block->Text = Str(text);
        block->Visibility = ToVisibility(!text.empty());
    }
}

/*++

Routine Description:

    The box turns white while somebody types, so its buttons need other styles then. The reveal ones
    are for Windows 10 1709 and later.

--*/

void
ReplyBox::StyleButtons(bool light)
{
    auto reveal = Windows::Foundation::Metadata::ApiInformation::IsApiContractPresent(
        L"Windows.Foundation.UniversalApiContract", 5);
    auto other =
        light
            ? (reveal ? L"ReplyBoxAppBarButtonRevealLightStyle" : L"ReplyBoxAppBarButtonLightStyle")
            : (reveal ? L"ReplyBoxAppBarButtonRevealStyle" : L"ReplyBoxAppBarButtonStyle");
    auto send =
        light ? (reveal ? L"ReplyBoxSendButtonRevealLightStyle" : L"ReplyBoxSendButtonLightStyle")
              : (reveal ? L"ReplyBoxSendButtonRevealStyle" : L"ReplyBoxSendButtonStyle");
    for (auto id : {AttachButton, EmoticonButton, SendButton})
    {
        auto style = Resource<WUX::Style>(id == SendButton ? send : other);
        auto button = p.Get<WUXC::Button>(id);
        if (button && style)
        {
            button->Style = style;
        }
    }
}

void
ReplyBox::AllowSend(bool allow)
{
    m_allowed = allow;
    p.Enable(SendButton, allow);
}

/*++

Routine Description:

    A long press or a right click on the button chooses how this message goes out.

--*/

void
ReplyBox::AllowChoice(bool allow)
{
    auto button = p.Get<WUXC::Button>(SendButton);
    if (!button || (button->ContextFlyout != nullptr) == allow)
    {
        return;
    }
    if (allow && !m_choice)
    {
        FindName(L"SendButtonFlyout");
        m_choice = p.Get<WUXC::Primitives::FlyoutBase>(ChoiceMenu);
    }
    button->ContextFlyout = allow ? m_choice : nullptr;
    if (!allow || m_choiceReady)
    {
        return;
    }
    m_choiceReady = true;
    auto prepare = [&](int id, wchar_t const *name, bool sms)
    {
        auto text = Messaging::Text(name);
        p.Text(id, text);
        if (auto item = p.Get<WUXC::MenuFlyoutItem>(id))
        {
            SetName(item, Str(Format(L"LineSendOn_Text", {Std(text)})));
        }
        Platform::WeakReference weak(this);
        p.Click(id, ref new WUX::RoutedEventHandler(
                        [weak, sms](Object ^, RoutedEventArgs ^)
                        {
                            auto self = weak.Resolve<ReplyBox>();
                            if (self && self->choose)
                            {
                                self->choose(sms);
                                self->OnSend(nullptr, nullptr);
                            }
                        }));
    };
    prepare(ChooseChat, L"RcsPipe_DisplayName", false);
    prepare(ChooseSms, L"TextLine_DisplayName", true);
}

void
ReplyBox::FocusText()
{
    if (m_box)
    {
        m_box->Focus(WUX::FocusState::Programmatic);
    }
}

void
ReplyBox::Insert(std::wstring const &text)
{
    if (!m_box)
    {
        return;
    }
    auto all = m_text->data.text;
    auto from = (std::min)(static_cast<size_t>(m_box->SelectionStart), all.size());
    all.replace(from, static_cast<size_t>(m_box->SelectionLength), text);
    m_box->Text = Str(all);
    m_box->Select(static_cast<int>(from + text.size()), 0);
}

void
ReplyBox::OnSend(Object ^,
                 RoutedEventArgs ^)
{
    if (m_allowed && send)
    {
        ClosePicker();
        send();
    }
}

void
ReplyBox::OnEmoticon(Object ^,
                     RoutedEventArgs ^)
{
    if (ClosePicker())
    {
        FocusText();
        return;
    }
    Windows::UI::ViewManagement::InputPane::GetForCurrentView()->TryHide();
    auto picker = p.Get<EmoticonPicker>(PickerPart);
    picker->Visibility = WUX::Visibility::Visible;
    picker->Open();
    if (auto icon = p.Get<WUXC::FontIcon>(EmoticonIcon))
    {
        icon->Glyph = ref new String(KeyboardGlyph);
    }
}

bool
ReplyBox::ClosePicker()
{
    auto picker = p.Get<EmoticonPicker>(PickerPart);
    if (picker->Visibility != WUX::Visibility::Visible)
    {
        return false;
    }
    picker->Visibility = WUX::Visibility::Collapsed;
    if (auto icon = p.Get<WUXC::FontIcon>(EmoticonIcon))
    {
        icon->Glyph = ref new String(EmojiGlyph);
    }
    return true;
}

void
ReplyBox::MakeAttachMenu()
{
    static struct
    {
        wchar_t const *text;
        int what;
    } const entries[] = {
        {L"AppBar_AttachPhotoVideoCommandLabel", AttachPhoto},
        {L"AppBar_AttachCameraCommandLabel", AttachCamera},
        {L"AppBar_AttachContactCommandLabel", AttachContact},
        {L"AppBar_AttachLocationCommandLabel", AttachPlace},
        {L"AppBar_AttachInkCommandLabel", AttachInk},
        {L"AppBar_AttachVoiceNoteCommandLabel", AttachVoice},
        {L"AppBar_AttachRingtoneCommandLabel", AttachRingtone},
        {L"AppBar_AttachFileCommandLabel", AttachFile},
    };

    auto menu = ref new WUXC::MenuFlyout();
    menu->Placement = WUXC::Primitives::FlyoutPlacementMode::Top;
    if (auto style = Resource<WUX::Style>(L"MenuFlyoutAcrylicStyle"))
    {
        menu->MenuFlyoutPresenterStyle = style;
    }
    Platform::WeakReference weak(this);
    for (auto &entry : entries)
    {
        auto item = ref new WUXC::MenuFlyoutItem();
        item->Text = Messaging::Text(entry.text);
        auto what = entry.what;
        item->Click += ref new WUX::RoutedEventHandler(
            [weak, what](Object ^, RoutedEventArgs ^)
            {
                if (auto self = weak.Resolve<ReplyBox>())
                {
                    Start(self->Attach(what));
                }
            });
        menu->Items->Append(item);
    }
    if (auto button = p.Get<WUXC::AppBarButton>(AttachButton))
    {
        button->Flyout = menu;
    }
}

static Task<void>
AttachFailed(wchar_t const *text)
{
    co_await Ask(Text(L"AttachmentError_Title"), Text(text), Text(L"CloseButtonLabel"));
}

Task<void>
ReplyBox::Attach(int what)
{
    using namespace Windows::Storage::Pickers;
    auto self = this;
    auto failed = false;
    try
    {
        switch (what)
        {
        case AttachPhoto:
        case AttachRingtone:
        case AttachFile:
        {
            auto picker = ref new FileOpenPicker();
            if (what == AttachPhoto)
            {
                picker->ViewMode = PickerViewMode::Thumbnail;
                picker->SuggestedStartLocation = PickerLocationId::PicturesLibrary;
                for (auto type : {L".jpg", L".jpeg", L".png", L".gif", L".bmp", L".heic", L".mp4",
                                  L".3gp", L".mov", L".wmv"})
                {
                    picker->FileTypeFilter->Append(ref new String(type));
                }
            }
            else if (what == AttachRingtone)
            {
                picker->ViewMode = PickerViewMode::Thumbnail;
                picker->SuggestedStartLocation = PickerLocationId::MusicLibrary;
                for (auto type : {L".amr", L".mp3", L".wma", L".m4r"})
                {
                    picker->FileTypeFilter->Append(ref new String(type));
                }
            }
            else
            {
                picker->FileTypeFilter->Append(L"*");
            }
            auto files = co_await picker->PickMultipleFilesAsync();
            for (unsigned i = 0; i < files->Size; i++)
            {
                co_await self->AddFile(files->GetAt(i));
            }
            break;
        }
        case AttachCamera:
        {
            auto camera = ref new Windows::Media::Capture::CameraCaptureUI();
            auto file = co_await camera->CaptureFileAsync(
                Windows::Media::Capture::CameraCaptureUIMode::PhotoOrVideo);
            if (file)
            {
                co_await self->AddFile(file);
            }
            break;
        }
        case AttachContact:
        {
            auto people = co_await Store().Pick();
            if (people.empty() || !people[0].contact)
            {
                break;
            }
            auto card = co_await Windows::ApplicationModel::Contacts::ContactManager::
                ConvertContactToVCardAsync(people[0].contact);
            auto stream = co_await card->OpenReadAsync();
            Attachment attachment;
            attachment.mime = L"text/x-vcard";
            attachment.name = people[0].name + L".vcf";
            attachment.data = card;
            attachment.size = stream->Size;
            self->Add(attachment);
            break;
        }
        case AttachPlace:
            co_await self->AttachLocation();
            break;
        case AttachInk:
            self->Draw();
            break;
        case AttachVoice:
            self->RecordVoice();
            break;
        }
    }
    catch (Platform::Exception ^)
    {
        failed = true;
    }
    if (failed)
    {
        self->Update();
        co_await AttachFailed(L"AttachmentError_Generic");
    }
    self->FocusText();
}

/*++

Routine Description:

    Makes a picture small enough for the operator. The first try only changes the quality.

--*/

static Task<StorageFile ^>
Shrink(StorageFile ^file,
       unsigned long long limit)
{
    using namespace Windows::Graphics::Imaging;
    auto from = co_await file->OpenReadAsync();
    auto decoder = co_await BitmapDecoder::CreateAsync(from);
    auto side = (std::max)(decoder->OrientedPixelWidth, decoder->OrientedPixelHeight);
    auto result =
        co_await Windows::Storage::ApplicationData::Current->TemporaryFolder->CreateFileAsync(
            file->DisplayName + L".jpg",
            Windows::Storage::CreationCollisionOption::GenerateUniqueName);
    for (auto target = (std::min)(side, 2048u); target >= 240; target = target * 3 / 4)
    {
        auto transform = ref new BitmapTransform();
        auto scale = static_cast<double>(target) / side;
        transform->ScaledWidth = static_cast<unsigned>(decoder->PixelWidth * scale);
        transform->ScaledHeight = static_cast<unsigned>(decoder->PixelHeight * scale);
        transform->InterpolationMode = BitmapInterpolationMode::Fant;
        auto pixels = co_await decoder->GetSoftwareBitmapAsync(
            BitmapPixelFormat::Bgra8, BitmapAlphaMode::Ignore, transform,
            ExifOrientationMode::RespectExifOrientation, ColorManagementMode::ColorManageToSRgb);
        auto to = co_await result->OpenAsync(Windows::Storage::FileAccessMode::ReadWrite);
        to->Size = 0;
        auto encoder = co_await BitmapEncoder::CreateAsync(BitmapEncoder::JpegEncoderId, to);
        encoder->SetSoftwareBitmap(pixels);
        co_await encoder->FlushAsync();
        auto size = to->Size;
        delete to;
        if (size <= limit)
        {
            co_return result;
        }
    }
    co_return nullptr;
}

Task<void>
ReplyBox::AddFile(StorageFile ^file)
{
    auto self = this;
    self->m_busy++;
    self->SetStatus(Std(Messaging::Text(L"Attachment_Attaching")));
    self->AllowSend(false);
    auto problem = L"";
    try
    {
        auto used = self->Attachments();
        auto found = FindLine(self->line);
        unsigned long long limit = (self->chat && found && found->service.maxFileKilobytes
                                        ? found->service.maxFileKilobytes
                                    : found && found->maxKilobytes ? found->maxKilobytes
                                                                   : 1024) *
                                   1024ULL;
        for (auto &attachment : used)
        {
            limit -= (std::min)(limit, attachment.size);
        }
        auto properties = co_await file->GetBasicPropertiesAsync();
        auto size = properties->Size;
        Attachment attachment;
        attachment.mime = Std(file->ContentType);
        attachment.name = Std(file->Name);
        auto kind = KindOf(attachment);
        if (!self->chat && found && found->maxAttachments && used.size() >= found->maxAttachments)
        {
            problem = L"MessageSendError_TooManyAttachments";
        }
        else if (size > limit && kind == ContentKind::Image)
        {
            file = co_await Shrink(file, limit);
            if (file)
            {
                properties = co_await file->GetBasicPropertiesAsync();
                size = properties->Size;
                attachment.mime = L"image/jpeg";
                attachment.name = Std(file->Name);
            }
            else
            {
                problem = L"AttachmentError_TooLarge";
            }
        }
        else if (size > limit)
        {
            problem = L"AttachmentError_TooLarge";
        }
        if (!*problem)
        {
            attachment.data = WSS::RandomAccessStreamReference::CreateFromFile(file);
            attachment.size = size;
            self->Add(attachment);
        }
    }
    catch (Platform::Exception ^)
    {
        problem = L"AttachmentError_Generic";
    }
    self->m_busy--;
    self->Update();
    if (*problem)
    {
        co_await AttachFailed(problem);
    }
}

Task<void>
ReplyBox::AddShared(Windows::ApplicationModel::DataTransfer::DataPackageView ^data)
{
    using Windows::ApplicationModel::DataTransfer::StandardDataFormats;
    auto self = this;
    std::wstring text;
    if (data->Contains(StandardDataFormats::StorageItems))
    {
        auto items = co_await data->GetStorageItemsAsync();
        for (unsigned i = 0; i < items->Size; i++)
        {
            if (auto file = dynamic_cast<StorageFile ^>(items->GetAt(i)))
            {
                co_await self->AddFile(file);
            }
        }
    }
    else if (data->Contains(StandardDataFormats::Bitmap) &&
             !data->Contains(StandardDataFormats::Text))
    {
        auto picture = co_await data->GetBitmapAsync();
        auto from = co_await picture->OpenReadAsync();
        auto decoder = co_await Windows::Graphics::Imaging::BitmapDecoder::CreateAsync(from);
        auto pixels = co_await decoder->GetSoftwareBitmapAsync();
        auto file =
            co_await Windows::Storage::ApplicationData::Current->TemporaryFolder->CreateFileAsync(
                L"picture.png", Windows::Storage::CreationCollisionOption::GenerateUniqueName);
        auto to = co_await file->OpenAsync(Windows::Storage::FileAccessMode::ReadWrite);
        auto encoder = co_await Windows::Graphics::Imaging::BitmapEncoder::CreateAsync(
            Windows::Graphics::Imaging::BitmapEncoder::PngEncoderId, to);
        encoder->SetSoftwareBitmap(pixels);
        co_await encoder->FlushAsync();
        delete to;
        co_await self->AddFile(file);
    }
    if (data->Contains(StandardDataFormats::Text))
    {
        text = Std(co_await data->GetTextAsync());
    }
    if (data->Contains(StandardDataFormats::WebLink))
    {
        auto link = co_await data->GetWebLinkAsync();
        auto address = Std(link->AbsoluteUri);
        if (text.find(address) == std::wstring::npos)
        {
            text = text.empty() ? address : Format(L"Share_WebLinkFormat", {text, address});
        }
    }
    if (!text.empty())
    {
        auto before = self->m_text->data.text;
        self->SetText(before.empty() ? text : before + L"\r" + text);
    }
}

Task<void>
ReplyBox::AttachLocation()
{
    using namespace Windows::Devices::Geolocation;
    auto self = this;
    auto access = co_await Geolocator::RequestAccessAsync();
    if (access != GeolocationAccessStatus::Allowed)
    {
        auto answer = co_await Ask(Messaging::Text(L"AttachmentError_LocationDisabledTitle"),
                                   Messaging::Text(L"AttachmentError_LocationDisabled"),
                                   Messaging::Text(L"AttachmentError_LocationDisabledSettings"),
                                   Messaging::Text(L"AttachmentError_LocationDisabledCancel"));
        if (answer == WUXC::ContentDialogResult::Primary)
        {
            Messaging::Open(L"ms-settings:privacy-location");
        }
        co_return;
    }
    self->SetStatus(Std(Messaging::Text(L"Attachment_Attaching")));
    auto locator = ref new Geolocator();
    locator->DesiredAccuracy = PositionAccuracy::High;
    auto position = co_await locator->GetGeopositionAsync();
    auto where = position->Coordinate->Point->Position;
    Place place;
    place.latitude = where.Latitude;
    place.longitude = where.Longitude;
    place.name = Std(Messaging::Text(L"LocationSharing_DefaultLocationName"));
    self->Add(place);
    auto text = co_await DescribePlace(place);
    if (!text.empty() && self->m_text->data.text.empty())
    {
        self->SetText(text);
    }
}

void
ReplyBox::RecordVoice()
{
    auto recorder = Named<VoiceNoteRecorder>(this, L"VoiceNoteRecorder");
    if (!recorder)
    {
        return;
    }
    recorder->Visibility = WUX::Visibility::Visible;
    Platform::WeakReference weak(this);
    recorder->done = [weak](StorageFile ^file)
    {
        auto self = weak.Resolve<ReplyBox>();
        if (!self)
        {
            return;
        }
        self->p.Show(Recorder, false);
        if (file)
        {
            Start(self->AddFile(file));
        }
        else
        {
            Start(Ask(Messaging::Text(L"VoiceNoteRecorder_GenericErrorTitle"),
                      Messaging::Text(L"VoiceNoteRecorder_GenericErrorContent"),
                      Messaging::Text(L"CloseButtonLabel"))
                      .then([](WUXC::ContentDialogResult) {}));
        }
    };
    Start(recorder->Record(60));
}

/*++

Routine Description:

    The drawing surface stands in the place of the emoji.

--*/

void
ReplyBox::Draw()
{
    ClosePicker();
    auto grid = dynamic_cast<WUXC::Grid ^>(p.Get<EmoticonPicker>(PickerPart)->Parent);
    if (!grid)
    {
        return;
    }
    auto ink = ref new InkControl();
    WUXC::Grid::SetRow(ink, 1);
    grid->Children->Append(ink);
    Platform::WeakReference weak(this), surface(ink);
    ink->done = [weak, surface](StorageFile ^file)
    {
        auto self = weak.Resolve<ReplyBox>();
        auto ink = surface.Resolve<InkControl>();
        if (!self || !ink)
        {
            return;
        }
        auto grid = safe_cast<WUXC::Grid ^>(ink->Parent);
        unsigned at;
        if (grid && grid->Children->IndexOf(ink, &at))
        {
            grid->Children->RemoveAt(at);
        }
        if (file)
        {
            Start(self->AddFile(file));
        }
    };
}

InkControl::InkControl()
{
    using Windows::UI::Core::CoreInputDeviceTypes;
    LOAD(L"InkControl");
    p.Text(4, Text(L"AppBar_AttachCommandLabel"));
    p.Text(5, Text(L"Attachment_Cancel"));
    auto canvas = p.Get<WUXC::InkCanvas>(2);
    canvas->InkPresenter->InputDeviceTypes =
        CoreInputDeviceTypes::Mouse | CoreInputDeviceTypes::Pen | CoreInputDeviceTypes::Touch;
    if (auto toolbar = p.Get<WUXC::InkToolbar>(3))
    {
        toolbar->TargetInkCanvas = canvas;
    }
    p.Click(4, Calls<InkControl>(this, [](InkControl ^self) { Start(self->Accept()); }));
    p.Click(5, Calls<InkControl>(this, [](InkControl ^self) { self->done(nullptr); }));
}

/*++

Routine Description:

    The drawing becomes a GIF, which every phone can show.

--*/

Task<void>
InkControl::Accept()
{
    using namespace Windows::Graphics::Imaging;
    auto self = this;
    auto canvas = self->p.Get<WUXC::InkCanvas>(2);
    if (!canvas->InkPresenter->StrokeContainer->GetStrokes()->Size)
    {
        self->done(nullptr);
        co_return;
    }
    auto folder = Windows::Storage::ApplicationData::Current->TemporaryFolder;
    auto file = co_await folder->CreateFileAsync(
        L"drawing.gif", Windows::Storage::CreationCollisionOption::GenerateUniqueName);
    auto to = co_await file->OpenAsync(Windows::Storage::FileAccessMode::ReadWrite);
    co_await canvas->InkPresenter->StrokeContainer->SaveAsync(to);
    delete to;
    self->done(file);
}

std::vector<Property> const &
VoiceState::Properties()
{
    static std::vector<Property> const all = {
        {L"RecordingStatusDisplay",
         [](Bindable ^) -> Object ^ { return Text(L"VoiceNoteRecorder_RecordingStatus"); }},
        {L"TimeRemainingDisplay",
         [](Bindable ^o) -> Object ^
         {
             auto self = safe_cast<VoiceState ^>(o);
             auto left = static_cast<int>(self->maximum - self->current + 0.5);
             wchar_t text[16];
             swprintf_s(text, L"%d:%02d", left / 60, left % 60);
             return ref new String(text);
         }},
        {L"MaxProgressBarValue",
         [](Bindable ^o) -> Object ^ { return safe_cast<VoiceState ^>(o)->maximum; }},
        {L"CurrentProgressBarValue",
         [](Bindable ^o) -> Object ^ { return safe_cast<VoiceState ^>(o)->current; }},
        {L"StopButtonName",
         [](Bindable ^) -> Object ^ { return Text(L"VoiceNoteRecorder_StopButtonName"); }},
    };
    return all;
}

VoiceNoteRecorder::VoiceNoteRecorder() : m_state(ref new VoiceState())
{
    LOAD(L"VoiceNoteRecorder");
    DataContext = m_state;
    Platform::WeakReference weak(this);
    p.Click(2, Calls<VoiceNoteRecorder>(this, [](VoiceNoteRecorder ^self) { self->Stop(); }));
    m_timer = ref new WUX::DispatcherTimer();
    m_timer->Interval = WF::TimeSpan{2500000};
    m_timer->Tick += ref new WF::EventHandler<Object ^>(
        [weak](Object ^sender, Object ^)
        {
            auto self = weak.Resolve<VoiceNoteRecorder>();
            if (!self)
            {
                safe_cast<WUX::DispatcherTimer ^>(sender)->Stop();
                return;
            }
            self->m_state->current = (GetTickCount64() - self->m_began) / 1000.0;
            self->m_state->Notify({L"TimeRemainingDisplay", L"CurrentProgressBarValue"});
            if (self->m_state->current >= self->m_state->maximum)
            {
                self->Stop();
            }
        });
    Unloaded += ref new WUX::RoutedEventHandler(
        [weak](Object ^, RoutedEventArgs ^)
        {
            if (auto self = weak.Resolve<VoiceNoteRecorder>())
            {
                self->Stop();
            }
        });
}

Task<void>
VoiceNoteRecorder::Record(double seconds)
{
    using namespace Windows::Media::Capture;
    using namespace Windows::Media::MediaProperties;
    auto self = this;
    auto failed = false;
    try
    {
        auto settings = ref new MediaCaptureInitializationSettings();
        settings->StreamingCaptureMode = StreamingCaptureMode::Audio;
        auto capture = ref new MediaCapture();
        co_await capture->InitializeAsync(settings);
        self->m_file =
            co_await Windows::Storage::ApplicationData::Current->TemporaryFolder->CreateFileAsync(
                Text(L"VoiceNoteRecorder_DefaultFileName"),
                Windows::Storage::CreationCollisionOption::GenerateUniqueName);
        auto profile = ref new MediaEncodingProfile();
        profile->Container = ref new ContainerEncodingProperties();
        profile->Container->Subtype = L"AMR";
        profile->Audio = AudioEncodingProperties::CreatePcm(8000, 1, 16);
        profile->Audio->Subtype = L"AMR-NB";
        profile->Audio->Bitrate = 12200;
        co_await capture->StartRecordToStorageFileAsync(profile, self->m_file);
        self->m_capture = capture;
        self->m_began = GetTickCount64();
        self->m_state->maximum = seconds;
        self->m_state->current = 0;
        self->m_state->Notify(
            {L"MaxProgressBarValue", L"TimeRemainingDisplay", L"CurrentProgressBarValue"});
        self->m_timer->Start();
    }
    catch (Platform::Exception ^)
    {
        failed = true;
    }
    if (failed && self->done)
    {
        self->done(nullptr);
    }
}

void
VoiceNoteRecorder::Stop()
{
    m_timer->Stop();
    if (m_capture.Get())
    {
        Start(Finish());
    }
}

Task<void>
VoiceNoteRecorder::Finish()
{
    auto self = this;
    auto capture = self->m_capture.Get();
    self->m_capture = nullptr;
    auto file = self->m_file;
    try
    {
        co_await capture->StopRecordAsync();
    }
    catch (Platform::Exception ^)
    {
        file = nullptr;
    }
    delete capture;
    if (self->done)
    {
        self->done(file);
    }
}
} // namespace Controls
} // namespace Microsoft::Apps::Messaging
