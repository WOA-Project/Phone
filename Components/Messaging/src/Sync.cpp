/*++

Module Name:

    Sync.cpp

Abstract:

    The sync and the accounts of Windows.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Sync.h"

namespace Microsoft::Apps::Messaging
{
using namespace Windows::Security::Authentication::Web::Core;
using WAC::ChatMessageManager;
using WAC::ChatRestoreHistorySpan;
using WF::Metadata::ApiInformation;
using Windows::Management::Workplace::MdmPolicy;
using Windows::Management::Workplace::MessagingSyncPolicy;

class WindowsSync final : public ISync
{
  public:
    bool
    IsPresent() override
    {
        return ApiInformation::IsTypePresent(L"Windows.ApplicationModel.Chat.ChatSyncManager") &&
               ApiInformation::IsPropertyPresent(L"Windows.ApplicationModel.Chat.ChatMessage",
                                                 L"SyncId");
    }

    bool
    IsAllowed() override
    {
        if (!ApiInformation::IsTypePresent(L"Windows.Management.Workplace.MessagingSyncPolicy"))
        {
            return true;
        }
        try
        {
            return MdmPolicy::GetMessagingSyncPolicy() == MessagingSyncPolicy::Allowed;
        }
        catch (Platform::Exception ^)
        {
            return true; // no answer is no ban
        }
    }

    Task<SyncState>
    Read() override
    {
        auto manager = co_await ChatMessageManager::RequestSyncManagerAsync();
        auto now = manager->Configuration;
        SyncState state;
        state.on = now->IsSyncEnabled;
        state.window = static_cast<int>(now->RestoreHistorySpan);
        co_return state;
    }

    Task<void>
    SetOn(bool on) override
    {
        auto manager = co_await ChatMessageManager::RequestSyncManagerAsync();
        auto now = manager->Configuration;
        now->IsSyncEnabled = on;
        co_await manager->SetConfigurationAsync(now);
    }

    Task<void>
    SetWindow(int window) override
    {
        auto manager = co_await ChatMessageManager::RequestSyncManagerAsync();
        auto now = manager->Configuration;
        now->RestoreHistorySpan = static_cast<ChatRestoreHistorySpan>(window);
        co_await manager->SetConfigurationAsync(now);
    }

    Task<void>
    StartSync() override
    {
        auto manager = co_await ChatMessageManager::RequestSyncManagerAsync();
        manager->StartSync();
    }

    Task<void>
    Associate(UserAccount account) override
    {
        auto manager = co_await ChatMessageManager::RequestSyncManagerAsync();
        co_await manager->AssociateAccountAsync(account.account);
    }

    Task<void>
    Unassociate() override
    {
        auto manager = co_await ChatMessageManager::RequestSyncManagerAsync();
        co_await manager->UnassociateAccountAsync();
    }

    void
    ShowAccounts() override
    {
        Windows::UI::ApplicationSettings::AccountsSettingsPane::Show();
    }

    Task<WebAccountProvider ^>
    FindProvider(Provider which) override
    {
        if (which == Provider::Microsoft)
        {
            co_return co_await WebAuthenticationCoreManager::FindAccountProviderAsync(
                L"https://login.microsoft.com", L"consumers");
        }
        auto provider = co_await WebAuthenticationCoreManager::FindAccountProviderAsync(
            L"https://login.windows.local");
        co_return provider && provider->Authority == L"consumers" ? provider : nullptr;
    }

    Task<UserAccount>
    FindAccount(WebAccountProvider ^provider,
                std::wstring id) override
    {
        auto account = co_await WebAuthenticationCoreManager::FindAccountAsync(provider, Str(id));
        co_return Describe(account);
    }

    Task<UserAccount>
    RequestAccount(WebAccountProvider ^provider,
                   UserAccount known) override
    {
        auto request = ref new WebTokenRequest(provider, L"service::ssl.live.com::MBI_SSL");
        auto result = co_await (
            known.account ? WebAuthenticationCoreManager::RequestTokenAsync(request, known.account)
                          : WebAuthenticationCoreManager::RequestTokenAsync(request));
        if (result->ResponseStatus != WebTokenRequestStatus::Success)
        {
            Note((L"token request " + std::to_wstring(static_cast<int>(result->ResponseStatus)))
                     .c_str());
            co_return UserAccount();
        }
        co_return Describe(result->ResponseData->GetAt(0)->WebAccount);
    }

    Task<void>
    SignOut(UserAccount account) override
    {
        co_await account.account->SignOutAsync();
    }

    Task<WUX::Media::ImageSource ^>
    Picture(UserAccount account) override
    {
        auto stream = co_await account.account->GetPictureAsync(
            Windows::Security::Credentials::WebAccountPictureSize::Size64x64);
        if (!stream)
        {
            co_return nullptr;
        }
        auto picture = ref new WUX::Media::Imaging::BitmapImage();
        co_await picture->SetSourceAsync(stream);
        co_return picture;
    }

  private:
    static UserAccount
    Describe(WebAccount ^account)
    {
        UserAccount person;
        if (account)
        {
            auto part = [&](String ^name)
            {
                auto all = account->Properties;
                return all->HasKey(name) ? Std(all->Lookup(name)) : std::wstring();
            };
            person.account = account;
            person.id = Std(account->Id);
            person.first = part(L"FirstName");
            person.last = part(L"LastName");
            person.user = Std(account->UserName);
        }
        return person;
    }
};

ISync &
Sync()
{
    static WindowsSync sync;
    return sync;
}
} // namespace Microsoft::Apps::Messaging
