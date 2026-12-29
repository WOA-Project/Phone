/*++

Module Name:

    ContentList.cpp

Abstract:

    What a message contains: text, pictures, video, sound and files.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "Texts.h"

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
WUX::DataTemplate ^
ContentSelector::SelectTemplateCore(Object ^item,
                                    WUX::DependencyObject ^)
{
    return SelectTemplateCore(item);
}

WUX::DataTemplate ^
ContentSelector::SelectTemplateCore(Object ^item)
{
    auto list = owner.Resolve<ContentList>();
    auto content = dynamic_cast<ContentItem ^>(item);
    if (!list || !content)
    {
        return nullptr;
    }
    return dynamic_cast<WUX::DataTemplate ^>(
        list->Resources->Lookup(ref new String(content->TemplateName())));
}

ContentList::ContentList()
{
    LOAD(L"ContentList");
}

void
ContentList::OnPart(int id,
                    Object ^target)
{
    if (id == 2)
    {
        safe_cast<ContentSelector ^>(target)->owner = Platform::WeakReference(this);
    }
}

void
ContentList::Show(WFC::IVector<Object ^> ^items)
{
    DataContext = items;
}

/*++

Routine Description:

    The connection ids of the templates: 41 text, 40 the box to write in, 36 picture, 31 animation,
    27 video, 17 sound, 13 file, 9 a file of a message that is being written, 5 the map and 4 the
way there.

--*/

WUXM::IComponentConnector ^
ContentList::Template(int id,
                      Object ^target)
{
    auto root = dynamic_cast<WUX::FrameworkElement ^>(target);
    if (!root)
    {
        return nullptr;
    }
    switch (id)
    {
    case 41:
    case 40:
    case 36:
    case 31:
    case 27:
    case 17:
    case 13:
    case 9:
    case 5:
    case 4:
        break;
    default:
        return nullptr;
    }
    Platform::WeakReference weak(this);
    auto view = ref new ItemView(
        root,
        [weak, id](ItemView ^view)
        {
            if (auto self = weak.Resolve<ContentList>())
            {
                self->ShowItem(view, id);
            }
        },
        [weak, id](ItemView ^view, int part)
        {
            auto self = weak.Resolve<ContentList>();
            if (self && part == id)
            {
                self->Clicked(view, id);
            }
        });
    if (id != 41 && id != 40 && id != 4)
    {
        root->ContextRequested +=
            ref new WF::TypedEventHandler<WUX::UIElement ^,
                                          WUX::Input::ContextRequestedEventArgs ^>(
                [weak](WUX::UIElement ^sender, WUX::Input::ContextRequestedEventArgs ^args)
                {
                    if (auto self = weak.Resolve<ContentList>())
                    {
                        self->OnMenu(sender, args);
                    }
                });
    }
    return view;
}

void
HideEmptyPlate(WUXC::TextBlock ^block)
{
    if (auto plate = dynamic_cast<WUX::FrameworkElement ^>(block->Parent))
    {
        plate->Visibility = ToVisibility(!block->Text->IsEmpty());
    }
}

void
ShowSize(ItemView ^view,
         int id,
         std::wstring const &size)
{
    view->Text(id, size);
    if (auto block = view->Get<WUXC::TextBlock>(id))
    {
        if (block->Parent)
        {
            HideEmptyPlate(block);
        }
        else // the template is still being put together
        {
            block->Loaded += ref new WUX::RoutedEventHandler(
                [](Object ^sender, WUX::RoutedEventArgs ^)
                { HideEmptyPlate(safe_cast<WUXC::TextBlock ^>(sender)); });
        }
    }
}

void
ContentList::ShowItem(ItemView ^view,
                      int root)
{
    auto item = safe_cast<ContentItem ^>(view->Item);
    auto size = item->editing && item->data.size ? FormatSize(item->data.size) : L"";
    switch (root)
    {
    case 41:
        if (auto block = view->Get<WUXC::RichTextBlock>(41))
        {
            FillText(block, item->data.text, item->time, textBrush);
        }
        break;
    case 40:
        box = view->Get<WUXC::TextBox>(40);
        if (box)
        {
            box->PlaceholderText = Messaging::Text(L"ReplyBox_PlaceHolderText");
            SetName(box, box->PlaceholderText);
            if (boxMade)
            {
                boxMade(box);
            }
        }
        break;
    case 36:
        view->Text(38, item->Label());
        ShowSize(view, 39, size);
        Start(item->LoadThumbnail());
        break;
    case 31:
        view->Text(33, item->Label());
        ShowSize(view, 35, size);
        Start(item->LoadThumbnail());
        if (auto image = view->Get<AnimatedImage>(34))
        {
            image->Show(item->thumbnail);
        }
        break;
    case 27:
        ShowSize(view, 30, size);
        if (auto viewer = view->Get<InlineVideoViewer>(29))
        {
            viewer->Show(item);
        }
        break;
    case 17:
        ShowSize(view, 21, size);
        if (auto player = view->Get<InlineAudioPlayer>(19))
        {
            player->item = item;
        }
        break;
    case 13:
        view->Text(16, item->Label());
        break;
    case 5:
        Start(item->LoadWay());
        break;
    case 9:
        view->Text(11, item->data.name.empty() ? item->Label() : item->data.name);
        ShowSize(view, 12, size);
        break;
    }
    if (auto button = view->Get<WUXC::Primitives::ButtonBase>(root); button && root != 4)
    {
        SetName(button, Str(item->Label()));
    }
}

void
ContentList::Clicked(ItemView ^view,
                     int root)
{
    auto item = safe_cast<ContentItem ^>(view->Item);
    if (root == 4)
    {
        Start(OpenMap(WayLink(item->place, item->way.walk)));
        return;
    }
    if (remove)
    {
        auto button = view->Get<WUXC::Primitives::ButtonBase>(root);
        if (button && button->ContextFlyout)
        {
            OnMenu(button, nullptr);
        }
        return;
    }
    if (item->kind == ContentKind::Location)
    {
        Start(OpenMap(MapLink(item->place)));
    }
    else if (item->kind != ContentKind::Audio)
    {
        Go().viewer(item);
    }
}

/*++

Routine Description:

    The menu is a resource of the app, one for all attachments.

--*/

void
ContentList::OnMenu(Object ^sender,
                    Object ^args)
{
    auto element = safe_cast<WUX::FrameworkElement ^>(sender);
    auto view = dynamic_cast<ItemView ^>(element->Tag);
    auto item = view ? dynamic_cast<ContentItem ^>(view->Item) : nullptr;
    auto from = dynamic_cast<WUXC::MenuFlyout ^>(element->ContextFlyout);
    if (!from)
    {
        from = Resource<WUXC::MenuFlyout>(L"AttachmentFlyout");
    }
    if (!item || !from)
    {
        return;
    }
    if (auto context = dynamic_cast<WUX::Input::ContextRequestedEventArgs ^>(args))
    {
        context->Handled = true;
    }

    static struct
    {
        wchar_t const *name;
        wchar_t const *text;
        bool editing;
        bool reading;
    } const entries[] = {
        {L"OpenAttachment", L"Attachment_OpenAttachmentButtonLabel", true, true},
        {L"SaveAttachment", L"Attachment_SaveAttachmentButtonLabel", false, true},
        {L"SaveRingtone", L"Attachment_SaveRingtoneButtonLabel", false, true},
        {L"CopyAttachment", L"MessageItem_CopyCommandLabel", false, false},
        {L"ForwardAttachment", L"MessageItem_ForwardCommandLabel", false, true},
        {L"DeleteAttachment", L"MessageItem_DeleteCommandLabel", false, true},
        {L"SeeDetailsAttachment", L"MessageItem_DetailsCommandLabel", false, true},
        {L"RemoveAttachment", L"Attachment_RemoveButtonLabel", true, false},
    };

    for (WUXC::MenuFlyoutItemBase ^each : from->Items)
    {
        auto entry = dynamic_cast<WUXC::MenuFlyoutItem ^>(each);
        if (!entry)
        {
            each->Visibility = ToVisibility(!remove); // the line between them
            continue;
        }
        auto name = Std(entry->Name);
        for (auto &known : entries)
        {
            if (name.compare(0, wcslen(known.name), known.name))
            {
                continue;
            }
            entry->Text = Text(known.text);
            auto show = remove ? known.editing : known.reading;
            if (!wcscmp(known.name, L"SaveRingtone"))
            {
                show = show && item->kind == ContentKind::Audio;
            }
            else if (!wcscmp(known.name, L"SaveAttachment"))
            {
                show = show && item->kind != ContentKind::Location;
            }
            entry->Visibility = ToVisibility(show);
            if (dynamic_cast<String ^>(entry->Tag) != nullptr)
            {
                continue; // its handler is there already
            }
            entry->Tag = ref new String(known.name);
            entry->Click += ref new WUX::RoutedEventHandler(
                [](Object ^sender, RoutedEventArgs ^)
                {
                    auto entry = safe_cast<WUXC::MenuFlyoutItem ^>(sender);
                    auto view = dynamic_cast<ItemView ^>(entry->DataContext);
                    if (view && view->Item)
                    {
                        auto list = dynamic_cast<ContentList ^>(entry->CommandParameter);
                        if (list)
                        {
                            list->OnMenuItem(sender, nullptr);
                        }
                    }
                });
        }
        entry->DataContext = view;
        entry->CommandParameter = this;
    }
    from->ShowAt(element);
}

void
ContentList::OnMenuItem(Object ^sender,
                        RoutedEventArgs ^)
{
    auto entry = safe_cast<WUXC::MenuFlyoutItem ^>(sender);
    auto view = safe_cast<ItemView ^>(entry->DataContext);
    auto item = safe_cast<ContentItem ^>(view->Item);
    auto name = safe_cast<String ^>(entry->Tag);
    if (name == L"RemoveAttachment")
    {
        remove(item);
    }
    else if (name == L"OpenAttachment")
    {
        if (item->kind == ContentKind::Location)
        {
            Start(OpenMap(MapLink(item->place)));
        }
        else
        {
            Go().viewer(item);
        }
    }
    else if (name == L"SaveAttachment")
    {
        Start(SaveAs(item, false));
    }
    else if (name == L"SaveRingtone")
    {
        Start(SaveAs(item, true));
    }
    else if (command)
    {
        command(item, name == L"ForwardAttachment"  ? L"Forward"
                      : name == L"DeleteAttachment" ? L"Delete"
                                                    : L"Details");
    }
}

AnimatedImage::AnimatedImage()
{
    LOAD(L"AnimatedImage");
    p.Click(3, ref new WUX::RoutedEventHandler(this, &AnimatedImage::OnPlay));
}

void
AnimatedImage::Show(WUX::Media::ImageSource ^image)
{
    if (auto control = p.Get<WUXC::Image>(2))
    {
        control->Source = image;
    }
}

void
AnimatedImage::OnPlay(Object ^,
                      RoutedEventArgs ^)
{
    auto control = p.Get<WUXC::Image>(2);
    if (auto bitmap = dynamic_cast<WUX::Media::Imaging::BitmapImage ^>(control->Source))
    {
        bitmap->Play();
    }
}

ManagedMediaElement::ManagedMediaElement()
{
    LOAD(L"ManagedMediaElement");
    element = ref new WUXC::MediaElement();
    element->AutoPlay = false;
    p.Get<WUXC::Grid>(2)->Children->Append(element);
}

Task<void>
ManagedMediaElement::Open(WSS::IRandomAccessStreamReference ^from,
                          bool play)
{
    auto self = this;
    auto stream = co_await from->OpenReadAsync();
    self->element->AutoPlay = play;
    self->element->SetSource(stream, stream->ContentType);
}

MediaPlayer::MediaPlayer()
{
    LOAD(L"MediaPlayer");
}

//
// The templates own these viewers. Their thumbnails, players, buttons and
// masks stay deferred until the corresponding view model supplies a state.
//
RemoteImageViewer::RemoteImageViewer()
{
    LOAD(L"RemoteImageViewer");
}

MojiMessageViewer::MojiMessageViewer()
{
    LOAD(L"MojiMessageViewer");
}

MojiPreview::MojiPreview()
{
    LOAD(L"MojiPreview");
}

MojiPlayer::MojiPlayer()
{
    m_background = ref new WUX::Media::SolidColorBrush(Windows::UI::Colors::Black);
    LOAD(L"MojiPlayer");
}

WUX::Media::SolidColorBrush ^
MojiPlayer::BackgroundColor()
{
    return m_background;
}

void
MojiPlayer::SetBackgroundColor(WUX::Media::SolidColorBrush ^brush)
{
    if (!brush)
    {
        return;
    }

    auto before = m_background->Color;
    auto after = brush->Color;

    if (before.A == after.A && before.R == after.R &&
        before.G == after.G && before.B == after.B)
    {
        return;
    }

    //
    // The compiled binding targets Fill on the four mask paths. Update
    // only the paths already connected, leaving the other masks deferred.
    //
    m_background = brush;

    for (int id = 4; id <= 7; ++id)
    {
        if (auto mask = p.Get<WUX::Shapes::Path>(id))
        {
            mask->Fill = m_background;
        }
    }
}

void
MojiPlayer::OnPart(int id,
                   Object ^target)
{
    if (id >= 4 && id <= 7)
    {
        safe_cast<WUX::Shapes::Path ^>(target)->Fill = m_background;
    }
}

InlineVideoViewer::InlineVideoViewer()
{
    LOAD(L"InlineVideoViewer");
    for (auto id : {2, 3})
    {
        p.Click(id, ref new WUX::RoutedEventHandler(this, &InlineVideoViewer::OnClick));
    }
}

void
InlineVideoViewer::Show(ContentItem ^of)
{
    if (item == of)
    {
        return;
    }
    item = of;
    p.Show(2, true);
    p.Show(3, false);
    if (auto icon = p.Get<WUXC::FontIcon>(6))
    {
        icon->Glyph = of->Icon();
    }
    p.Text(7, Str(of->Label()));
    Start(LoadFrame());
}

/*++

Routine Description:

    Shows a frame of the video with the play button once there is one.

--*/

Task<void>
InlineVideoViewer::LoadFrame()
{
    auto self = this;
    auto of = self->item;
    auto from = of->data.thumbnail;
    if (!from && of->data.data)
    {
        auto file = co_await ToFile(of);
        auto thumbnail = co_await file->GetThumbnailAsync(
            Windows::Storage::FileProperties::ThumbnailMode::SingleItem, 254);
        if (!thumbnail || thumbnail->Type != Windows::Storage::FileProperties::ThumbnailType::Image)
        {
            co_return;
        }
        from = WSS::RandomAccessStreamReference::CreateFromStream(thumbnail);
    }
    if (!from)
    {
        co_return;
    }
    auto stream = co_await from->OpenReadAsync();
    auto bitmap = ref new WUX::Media::Imaging::BitmapImage();
    co_await bitmap->SetSourceAsync(stream);
    if (self->item != of)
    {
        co_return;
    }
    if (auto player = self->p.Get<MediaPlayer>(4))
    {
        Named<WUXC::Grid>(player, L"Thumbnail");
        if (auto image = Named<WUXC::Image>(player, L"ThumbnailImage"))
        {
            image->Source = bitmap;
            image->MaxWidth = 254;
            image->Visibility = WUX::Visibility::Visible;
            Named<WUXC::Grid>(player, L"Thumbnail")->Visibility = WUX::Visibility::Visible;
            self->p.Show(2, false);
            self->p.Show(3, true);
        }
    }
}

void
InlineVideoViewer::OnClick(Object ^,
                           RoutedEventArgs ^)
{
    if (item)
    {
        Go().viewer(item);
    }
}

InlineAudioPlayer::InlineAudioPlayer()
{
    LOAD(L"InlineAudioPlayer");
    SetName(p.Get<WUXC::Button>(5), Messaging::Text(L"InlineAudioPlayer_PlayButtonLabel"));
    SetName(p.Get<WUXC::Button>(6), Messaging::Text(L"InlineAudioPlayer_StopButtonLabel"));
    auto toggle = Calls<InlineAudioPlayer>(this, [](InlineAudioPlayer ^self) { self->Toggle(); });
    p.Click(5, toggle);
    p.Click(6, toggle);
    Platform::WeakReference weak(this);
    m_timer = ref new WUX::DispatcherTimer();
    m_timer->Interval = WF::TimeSpan{1000000};
    m_timer->Tick += ref new WF::EventHandler<Object ^>(
        [weak](Object ^sender, Object ^)
        {
            if (auto self = weak.Resolve<InlineAudioPlayer>())
            {
                self->Update();
            }
            else
            {
                safe_cast<WUX::DispatcherTimer ^>(sender)->Stop();
            }
        });
    Update();
}

void
InlineAudioPlayer::Update()
{
    using WUX::Media::MediaElementState;
    auto element = p.Get<ManagedMediaElement>(4)->element;
    auto state = element->CurrentState;
    auto active = state == MediaElementState::Playing || state == MediaElementState::Opening ||
                  state == MediaElementState::Buffering;
    p.Show(5, !active);
    p.Show(6, active);
    if (auto bar = p.Get<WUXC::ProgressBar>(7))
    {
        bar->Maximum = (std::max)(1.0, element->NaturalDuration.TimeSpan.Duration / 1e7);
        bar->Value = active ? element->Position.Duration / 1e7 : 0;
    }
    if (state == MediaElementState::Paused || state == MediaElementState::Stopped)
    {
        m_timer->Stop();
    }
}

void
InlineAudioPlayer::Toggle()
{
    auto player = p.Get<ManagedMediaElement>(4);
    if (player->element->CurrentState == WUX::Media::MediaElementState::Playing)
    {
        player->element->Stop();
        Update();
    }
    else if (item && item->data.data)
    {
        Start(player->Open(item->data.data, true));
        m_timer->Start();
    }
}

/*++

Routine Description:

    The parts of a message are streams. Other programs and the dialogs want a file.

--*/

Task<Windows::Storage::StorageFile ^>
ToFile(ContentItem ^item)
{
    using namespace Windows::Storage;
    static std::pair<wchar_t const *, wchar_t const *> const endings[] = {
        {L"image/jpeg", L".jpg"},     {L"image/jpg", L".jpg"},     {L"image/png", L".png"},
        {L"image/gif", L".gif"},      {L"image/bmp", L".bmp"},     {L"video/mp4", L".mp4"},
        {L"video/3gpp", L".3gp"},     {L"video/3gpp2", L".3g2"},   {L"audio/amr", L".amr"},
        {L"audio/mpeg", L".mp3"},     {L"audio/mp4", L".m4a"},     {L"audio/3gpp", L".3gp"},
        {L"audio/x-wav", L".wav"},    {L"audio/wav", L".wav"},     {L"text/x-vcard", L".vcf"},
        {L"text/vcard", L".vcf"},     {L"text/calendar", L".ics"}, {L"text/x-vcalendar", L".vcs"},
        {L"application/pdf", L".pdf"}};
    auto name = item->data.name;
    for (auto &letter : name)
    {
        if (wcschr(L"\\/:*?\"<>|", letter) || letter < L' ')
        {
            letter = L'_';
        }
    }
    if (name.empty())
    {
        name = item->Label();
    }
    if (name.find(L'.') == std::wstring::npos)
    {
        for (auto &ending : endings)
        {
            if (!_wcsicmp(item->data.mime.c_str(), ending.first))
            {
                name += ending.second;
            }
        }
    }
    auto from = co_await item->data.data->OpenReadAsync();
    auto file = co_await ApplicationData::Current->TemporaryFolder->CreateFileAsync(
        Str(name), CreationCollisionOption::GenerateUniqueName);
    auto to = co_await file->OpenAsync(FileAccessMode::ReadWrite);
    co_await WSS::RandomAccessStream::CopyAndCloseAsync(from->GetInputStreamAt(0),
                                                        to->GetOutputStreamAt(0));
    co_return file;
}

Task<void>
SaveAs(ContentItem ^item,
       bool ringtone)
{
    using namespace Windows::Storage;
    auto failed = false;
    try
    {
        auto file = co_await ToFile(item);
        if (ringtone)
        {
            //
            // Windows asks where the tone is used.
            //
            auto options = ref new Windows::System::LauncherOptions();
            options->TargetApplicationPackageFamilyName = L"Microsoft.Tonepicker_8wekyb3d8bbwe";
            auto input = ref new WFC::ValueSet();
            input->Insert(L"Action", L"SaveRingtone");
            input->Insert(
                L"ToneFileSharingToken",
                Windows::ApplicationModel::DataTransfer::SharedStorageAccessManager::AddFile(file));
            input->Insert(L"DisplayName", file->DisplayName);
            co_await Windows::System::Launcher::LaunchUriForResultsAsync(
                ref new WF::Uri(L"ms-tonepicker:"), options, input);
            co_return;
        }
        auto picker = ref new Pickers::FileSavePicker();
        auto endings = ref new Platform::Collections::Vector<String ^>();
        endings->Append(file->FileType->IsEmpty() ? L"." : file->FileType);
        picker->FileTypeChoices->Insert(Str(item->Label()), endings);
        picker->SuggestedFileName = file->DisplayName;
        picker->SuggestedStartLocation = Pickers::PickerLocationId::PicturesLibrary;
        auto target = co_await picker->PickSaveFileAsync();
        if (target)
        {
            co_await file->CopyAndReplaceAsync(target);
        }
    }
    catch (Platform::Exception ^)
    {
        failed = true;
    }
    if (failed)
    {
        co_await Ask(Text(L"Attachment_SaveErrorTitle"), Text(L"Attachment_SaveErrorContent"),
                     Text(L"CloseButtonLabel"));
    }
}
} // namespace Controls
} // namespace Microsoft::Apps::Messaging
