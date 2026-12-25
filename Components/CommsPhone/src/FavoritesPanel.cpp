/*++

Module Name:

    FavoritesPanel.cpp

Abstract:

    Speed dial.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"

namespace CallsApp
{
namespace Views
{
FavoritesPanel::FavoritesPanel()
{
    m_bindings = ref new Bindings();
    m_appBindings = ref new Bindings();
    LOAD(L"Views/FavoritesPanel");
    DataContextChanged += ref new DataContextHandler(this, &FavoritesPanel::OnDataContext);
}

void
FavoritesPanel::Connect(int id,
                        Object ^target)
{
    m_parts.all[id] = target;
    if (id != 10)
    {
        return;
    }
    auto list = safe_cast<WUXC::ListView ^>(target);
    list->DragItemsCompleted +=
        ref new WF::TypedEventHandler<WUXC::ListViewBase ^, WUXC::DragItemsCompletedEventArgs ^>(
            this, &FavoritesPanel::OnDragged);
    FollowMenuKey(list);
    list->IsItemClickEnabled = true;
    list->ItemClick += ref new WUXC::ItemClickEventHandler(
        [](Object ^, WUXC::ItemClickEventArgs ^args)
        {
            if (auto item = dynamic_cast<SpeedDialItem ^>(args->ClickedItem))
            {
                item->Call();
            }
        });
}

WUXM::IComponentConnector ^
FavoritesPanel::GetBindingConnector(int id,
                                    Object ^target)
{
    if (id != 2)
    {
        return nullptr;
    }
    return ref new ItemView(
        safe_cast<WUX::FrameworkElement ^>(target),
        [](ItemView ^view)
        {
            auto item = dynamic_cast<SpeedDialItem ^>(view->Item);
            if (!item)
            {
                return;
            }
            view->Text(4, item->Header());
            view->Text(5, item->SubHeader());
            if (auto picture = view->Get<People::PersonPicture>(3))
            {
                picture->Show(item->PersonContact);
            }
        },
        nullptr);
}

void
FavoritesPanel::OnDataContext(WUX::FrameworkElement ^,
                              WUX::DataContextChangedEventArgs ^args)
{
    auto model = dynamic_cast<FavoritesViewModel ^>(args->NewValue);
    if (!model || model == m_model)
    {
        return;
    }
    m_model = model;
    auto app = App();
    m_parts.Get<WUXC::ListView>(10)->ItemsSource = model->List;
    m_parts.Command(12, app->LaunchVoicemail);
    m_parts.Command(13, app->LaunchPhonebook);
    m_parts.Command(14, model->InvokeContactChooser);
    m_parts.Command(18, app->LaunchLinkLines);
    m_parts.Command(19, app->LaunchLinkLines);
    m_parts.Command(20, app->LaunchSettings);
    for (int id : {13, 14, 20})
    {
        m_parts.Show(id, true); // hidden in the page
    }
    Platform::WeakReference weak(this);
    m_bindings->On({L"ListEmpty"},
                   [weak]
                   {
                       auto self = weak.Resolve<FavoritesPanel>();
                       self->m_parts.Show(9, self->m_model->ListEmpty());
                   });
    m_appBindings->On({L"VoicemailCount", L"ShouldShowVoicemailButton", L"IsInLinkedTileMode"},
                      [weak]
                      {
                          auto self = weak.Resolve<FavoritesPanel>();
                          self->m_parts.Show(12, App()->ShouldShowVoicemailButton());
                          self->m_parts.Show(18, HasTwoSims() && !App()->IsInLinkedTileMode());
                          self->m_parts.Show(19, HasTwoSims() && App()->IsInLinkedTileMode());
                          ShowVoicemailCount(self->m_parts, 12, 15, 16, 17);
                      });
    m_bindings->Set(model);
    m_appBindings->Set(app);
}

} // namespace Views

} // namespace CallsApp
