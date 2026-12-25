/*++

Module Name:

    Sync.h

Abstract:

    The Microsoft account and the sync of messages between devices. Windows does the sync itself:
    the app has the settings, the account and the start.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Bindable.h"

namespace Microsoft::Apps::Messaging
{
using Windows::Security::Credentials::WebAccount;
using Windows::Security::Credentials::WebAccountProvider;

struct UserAccount
{
    WebAccount ^account;
    std::wstring id; // empty: there is none
    std::wstring first;
    std::wstring last;
    std::wstring user;
};

//
// Where a sign in starts: at the account of Windows, or at the one the user picks.
//
enum class Provider
{
    Windows,
    Microsoft
};

struct SyncState
{
    bool on = false;
    int window = 0; // of ChatRestoreHistorySpan: the last month, the last year, any time
};

//
// Windows' side of the account and the sync. The test version has a made up one.
//
class ISync
{
  public:
    virtual ~ISync() = default;

    virtual bool
    IsPresent() = 0;
    virtual bool
    IsAllowed() = 0; // by the organization
    virtual Task<SyncState>
    Read() = 0;
    virtual Task<void>
    SetOn(bool on) = 0;
    virtual Task<void>
    SetWindow(int window) = 0;
    virtual Task<void>
    StartSync() = 0;
    virtual Task<void>
    Associate(UserAccount account) = 0;
    virtual Task<void>
    Unassociate() = 0;

    virtual void
    ShowAccounts() = 0;
    virtual Task<WebAccountProvider ^>
    FindProvider(Provider which) = 0; // null: Windows has no such account
    virtual Task<UserAccount>
    FindAccount(WebAccountProvider ^provider,
                std::wstring id) = 0;
    virtual Task<UserAccount>
    RequestAccount(WebAccountProvider ^provider,
                   UserAccount known) = 0; // no id: refused
    virtual Task<void>
    SignOut(UserAccount account) = 0;
    virtual Task<WUX::Media::ImageSource ^>
    Picture(UserAccount account) = 0;
};

ISync &
Sync();

//
// The account of a window. The buttons of the pages bind AccountText and AccountImage.
//
ref class Account sealed : Bindable
{
  internal:
    Account();

    bool signedIn = false;
    std::wstring text;
    WUX::Media::ImageSource ^image;

    void
    Listen(Object ^owner,
           std::function<void()> changed);
    Task<void>
    Restore();
    void
    Choose();
    Task<void>
    SignIn(WebAccountProvider ^provider);
    Task<void>
    SignOut();
    std::vector<Property> const &
    Properties() override;

  private:
    struct Listener
    {
        Platform::WeakReference owner;
        std::function<void()> changed;
    };

    std::vector<Listener> m_listeners;
    bool m_ready = false; // the first look is over
    bool m_looking = false;

    Task<void>
    Look(Provider which);
    Task<void>
    Show(UserAccount account);
    void
    Forget();
    void
    Tell();
    Task<void>
    FillPane(
        Windows::UI::ApplicationSettings::AccountsSettingsPaneCommandsRequestedEventArgs ^args);
};

Account ^
TheAccount();

//
// Whether messages are synced: the user did not switch it off, Windows has it on and may do it.
//
Task<bool>
IsSyncOn();

//
// Asks Windows for a sync. Nothing is shown when it fails: Windows tries again by itself.
//
Task<void>
TryStartSync();
} // namespace Microsoft::Apps::Messaging
