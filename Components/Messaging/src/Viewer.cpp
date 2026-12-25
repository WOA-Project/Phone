/*++

Module Name:

    Viewer.cpp

Abstract:

    A picture or a video in the whole window.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Texts.h"
#include "Views.h"

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
enum
{
    LayoutRoot = 2,
    ShareButton = 9,
    SaveButton = 10,
    OpenButton = 11,
    CloseButton = 12,
};

ImmersiveContentViewer::ImmersiveContentViewer(ContentItem ^of) : m_item(of)
{
    LOAD(L"ImmersiveContentViewer");
    p.Text(ShareButton, Text(L"Attachment_ShareAttachmentButtonLabel"));
    p.Text(SaveButton, Text(L"Attachment_SaveAttachmentButtonLabel"));
    p.Text(OpenButton, Text(L"Attachment_OpenAttachmentButtonLabel"));
    p.Text(CloseButton, Text(L"ImmersiveViewer_CloseButtonLabel"));
    using Self = ImmersiveContentViewer;
    p.Click(ShareButton, Calls<Self>(this, [](Self ^self) { Start(self->Share()); }));
    p.Click(SaveButton, Calls<Self>(this, [](Self ^self) { Start(SaveAs(self->m_item, false)); }));
    p.Click(OpenButton, Calls<Self>(this, [](Self ^self) { Start(self->OpenOutside()); }));
    p.Click(CloseButton, Calls<Self>(this,
                                     [](Self ^self)
                                     {
                                         if (self->close)
                                         {
                                             self->close();
                                         }
                                     }));
    Loaded += Calls<Self>(this,
                          [](Self ^self)
                          {
                              if (auto button = self->p.Get<WUXC::Control>(CloseButton))
                              {
                                  button->Focus(WUX::FocusState::Programmatic);
                              }
                          });
    Start(Load());
}

Task<void>
ImmersiveContentViewer::Load()
{
    auto self = this;
    if (self->m_item->kind == ContentKind::Video)
    {
        if (auto video = Named<ManagedMediaElement>(self, L"Video"))
        {
            co_await video->Open(self->m_item->data.data, true);
        }
        co_return;
    }
    auto scroller = Named<WUXC::ScrollViewer>(self, L"ImageScrollViewer");
    auto image = Named<WUXC::Image>(self, L"Image");
    if (!scroller || !image)
    {
        co_return;
    }
    Platform::WeakReference weak(image);
    auto fit = [weak](WUXC::ScrollViewer ^in)
    {
        if (auto picture = weak.Resolve<WUXC::Image>())
        {
            picture->MaxWidth = in->ActualWidth;
            picture->MaxHeight = in->ActualHeight;
        }
    };
    scroller->SizeChanged +=
        ref new WUX::SizeChangedEventHandler([fit](Object ^sender, WUX::SizeChangedEventArgs ^)
                                             { fit(safe_cast<WUXC::ScrollViewer ^>(sender)); });
    fit(scroller);
    auto stream = co_await self->m_item->data.data->OpenReadAsync();
    auto bitmap = ref new WUX::Media::Imaging::BitmapImage();
    image->Source = bitmap;
    SetName(image, Str(self->m_item->Label()));
    co_await bitmap->SetSourceAsync(stream);
}

Task<void>
ImmersiveContentViewer::OpenOutside()
{
    auto self = this;
    auto file = co_await ToFile(self->m_item);
    co_await Windows::System::Launcher::LaunchFileAsync(file);
}

Task<void>
ImmersiveContentViewer::Share()
{
    using namespace Windows::ApplicationModel::DataTransfer;
    auto self = this;
    auto failed = false;
    try
    {
        auto file = co_await ToFile(self->m_item);
        auto manager = DataTransferManager::GetForCurrentView();
        auto token = std::make_shared<WF::EventRegistrationToken>();
        *token = manager->DataRequested +=
            ref new WF::TypedEventHandler<DataTransferManager ^, DataRequestedEventArgs ^>(
                [file, token](DataTransferManager ^from, DataRequestedEventArgs ^args)
                {
                    from->DataRequested -= *token;
                    auto files =
                        ref new Platform::Collections::Vector<Windows::Storage::IStorageItem ^>();
                    files->Append(file);
                    args->Request->Data->Properties->Title = Text(L"Attachment_ShareMediaTitle");
                    args->Request->Data->SetStorageItems(files);
                });
        DataTransferManager::ShowShareUI();
    }
    catch (Platform::Exception ^)
    {
        failed = true;
    }
    if (failed)
    {
        co_await Ask(Text(L"Attachment_ShareErrorTitle"), Text(L"Attachment_ShareErrorContent"),
                     Text(L"CloseButtonLabel"));
    }
}
} // namespace Controls
} // namespace Microsoft::Apps::Messaging
