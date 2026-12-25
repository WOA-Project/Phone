/*++

Module Name:

    Tiles.cpp

Abstract:

    With two SIMs the app can have one tile in Start for both or one for each.

    Phones have tiles made for this, Windows.Phone.StartScreen.DualSimTile. Where Windows does not
    let the app have one, the tile of the second SIM is an ordinary secondary tile. Windows asks the
    user before it makes that one.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "State.h"
#include "Tasks.h"
#include "Texts.h"
#include "Tiles.h"
#include <roapi.h>
#include <windows.ui.notifications.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

using namespace Windows::UI::Notifications;
using Microsoft::WRL::ComPtr;
using Windows::Data::Xml::Dom::XmlDocument;
using Windows::UI::StartScreen::SecondaryTile;

namespace Microsoft::Apps::Messaging
{
//
// The desktop kit does not have these two.
//
MIDL_INTERFACE("143AB213-D05F-4041-A18C-3E3FCB75B41E")
IDualSimTile : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE put_DisplayName(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DisplayName(HSTRING * value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPinnedToStart(boolean * value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateAsync(IInspectable * *operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE UpdateAsync(IInspectable * *operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeleteAsync(IInspectable * *operation) = 0;
};

MIDL_INTERFACE("50567C9E-C58F-4DC9-B6E8-FA6777EEEB37")
IDualSimTileStatics : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE GetTileForSim2(IDualSimTile * *tile) = 0;
    virtual HRESULT STDMETHODCALLTYPE UpdateDisplayNameForSim1Async(HSTRING name,
                                                                    IInspectable * *operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateTileUpdaterForSim1(IInspectable * *updater) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateTileUpdaterForSim2(IInspectable * *updater) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateBadgeUpdaterForSim1(IInspectable * *updater) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateBadgeUpdaterForSim2(IInspectable * *updater) = 0;
};

static wchar_t const LinkedSetting[] = L"IsLinkedMode";
static wchar_t const SecondTile[] = L"Sim2PrimaryTile"; // Windows calls the one of phones the same

static ComPtr<IDualSimTileStatics>
PhoneTiles()
{
    ComPtr<IDualSimTileStatics> tiles;
    Microsoft::WRL::Wrappers::HStringReference name(L"Windows.Phone.StartScreen.DualSimTile");
    auto status = RoGetActivationFactory(name.Get(), IID_PPV_ARGS(&tiles));
    if (FAILED(status))
    {
        Note((L"no phone tiles " + std::to_wstring(status)).c_str());
    }
    return tiles;
}

static Task<bool>
Finish(HRESULT status,
       ComPtr<IInspectable> operation)
{
    if (FAILED(status) || !operation)
    {
        Note((L"phone tile failed " + std::to_wstring(status)).c_str());
        co_return false;
    }
    auto done = false;
    try
    {
        auto wait =
            safe_cast<WF::IAsyncOperation<bool> ^>(reinterpret_cast<Object ^>(operation.Get()));
        done = co_await wait;
    }
    catch (Platform::Exception ^error)
    {
        Note((L"phone tile failed " + std::to_wstring(error->HResult)).c_str());
    }
    co_return done;
}

/*++

Routine Description:

    A task in the background runs without a window, and nobody has read the lines for it.

--*/

static Task<std::vector<Line>>
KnownLines()
{
    auto lines = CurrentLines();
    if (lines.empty())
    {
        lines = co_await Store().Lines();
    }
    co_return lines;
}

static bool
IsLinkedSetting()
{
    return IsSet(LinkedSetting, true);
}

static HSTRING
Handle(String ^text)
{
    return reinterpret_cast<HSTRING>(text);
}

static String ^
NameOfTile(Line const &line)
{
    auto name = Std(Text(L"Tile_DisplayName_UnlinkedMode"));
    auto at = name.find(L"%s");
    if (at != std::wstring::npos)
    {
        name.replace(at, 2, line.name);
    }
    return Str(name);
}

bool
TilesLinked()
{
    return CurrentLines().size() < 2 || IsLinkedSetting();
}

bool
CanUnlinkTiles()
{
    return CurrentLines().size() > 1;
}

static Task<bool>
MakeTile()
{
    auto lines = co_await KnownLines();
    if (lines.size() < 2)
    {
        co_return false;
    }
    auto first = lines[0], second = lines[1];
    if (auto tiles = PhoneTiles())
    {
        ComPtr<IDualSimTile> tile;
        auto status = tiles->GetTileForSim2(&tile);
        ComPtr<IInspectable> operation;
        if (SUCCEEDED(status) && !tile) // what desktops do
        {
            status = E_NOTIMPL;
        }
        if (SUCCEEDED(status))
        {
            status = tile->put_DisplayName(Handle(NameOfTile(second)));
        }
        if (SUCCEEDED(status))
        {
            status = tile->CreateAsync(&operation);
        }
        if (co_await Finish(status, operation))
        {
            operation = nullptr;
            status = tiles->UpdateDisplayNameForSim1Async(Handle(NameOfTile(first)), &operation);
            co_await Finish(status, operation);
            co_return true;
        }
    }
    if (SecondaryTile::Exists(ref new String(SecondTile)))
    {
        co_return true;
    }
    auto tile = ref new SecondaryTile(ref new String(SecondTile), NameOfTile(second),
                                      ref new String(SecondTile),
                                      ref new WF::Uri(L"ms-appx:///Assets/starttile.dualsim2.png"),
                                      Windows::UI::StartScreen::TileSize::Square150x150);
    tile->VisualElements->ShowNameOnSquare150x150Logo = true;
    co_return co_await tile->RequestCreateAsync();
}

static Task<bool>
RemoveTile()
{
    if (SecondaryTile::Exists(ref new String(SecondTile)))
    {
        auto tile = ref new SecondaryTile(ref new String(SecondTile));
        co_return co_await tile->RequestDeleteAsync();
    }
    auto tiles = PhoneTiles();
    ComPtr<IDualSimTile> tile;
    boolean pinned = false;
    if (!tiles || FAILED(tiles->GetTileForSim2(&tile)) || !tile ||
        FAILED(tile->get_IsPinnedToStart(&pinned)) || !pinned)
    {
        co_return true; // the user has already taken it away in Start
    }
    ComPtr<IInspectable> operation;
    auto status = tile->DeleteAsync(&operation);
    if (!co_await Finish(status, operation))
    {
        co_return false;
    }
    operation = nullptr;
    status =
        tiles->UpdateDisplayNameForSim1Async(Handle(Text(L"Tile_DisplayName_Default")), &operation);
    co_await Finish(status, operation);
    co_return true;
}

Task<bool>
LinkTiles(bool link)
{
    auto done = false;
    try
    {
        done = link ? co_await RemoveTile() : co_await MakeTile();
    }
    catch (Platform::Exception ^error)
    {
        Note((L"tiles failed " + std::to_wstring(error->HResult)).c_str());
    }
    if (done)
    {
        SetSetting(LinkedSetting, link);
        co_await WatchLines(!link);
        co_await RefreshTiles();
    }
    co_return done;
}

static Task<void>
RenameTiles()
{
    auto lines = co_await Store().Lines(); // the names may have changed
    if (lines.size() < 2)
    {
        co_return;
    }
    if (SecondaryTile::Exists(ref new String(SecondTile)))
    {
        auto tile = ref new SecondaryTile(ref new String(SecondTile));
        tile->DisplayName = NameOfTile(lines[1]);
        co_await tile->UpdateAsync();
        co_return;
    }
    auto tiles = PhoneTiles();
    ComPtr<IDualSimTile> tile;
    if (!tiles || FAILED(tiles->GetTileForSim2(&tile)) || !tile)
    {
        co_return;
    }
    ComPtr<IInspectable> operation;
    auto status = tile->put_DisplayName(Handle(NameOfTile(lines[1])));
    if (SUCCEEDED(status))
    {
        status = tile->UpdateAsync(&operation);
    }
    co_await Finish(status, operation);
    operation = nullptr;
    status = tiles->UpdateDisplayNameForSim1Async(Handle(NameOfTile(lines[0])), &operation);
    co_await Finish(status, operation);
}

Task<void>
RefreshTiles()
{
    if (!IsLinkedSetting())
    {
        try
        {
            co_await RenameTiles();
        }
        catch (Platform::Exception ^error)
        {
            Note((L"tiles keep their names " + std::to_wstring(error->HResult)).c_str());
        }
    }
    co_await UpdateBadge();
}

std::wstring
LineOfTile(String ^tile)
{
    if (TilesLinked())
    {
        return L"";
    }
    return CurrentLines()[tile == ref new String(SecondTile) ? 1 : 0].id;
}

static void
ShowCount(BadgeUpdater ^badge,
          unsigned count)
{
    if (!count)
    {
        badge->Clear();
        return;
    }
    auto document = ref new XmlDocument();
    document->LoadXml(Str(L"<badge value=\"" + std::to_wstring(count) + L"\"/>"));
    badge->Update(ref new BadgeNotification(document));
}

static BadgeUpdater ^
BadgeOfSecondTile()
{
    if (SecondaryTile::Exists(ref new String(SecondTile)))
    {
        return BadgeUpdateManager::CreateBadgeUpdaterForSecondaryTile(ref new String(SecondTile));
    }
    ComPtr<IInspectable> updater;
    auto tiles = PhoneTiles();
    if (!tiles || FAILED(tiles->CreateBadgeUpdaterForSim2(&updater)) || !updater)
    {
        return nullptr;
    }
    return safe_cast<BadgeUpdater ^>(reinterpret_cast<Object ^>(updater.Get()));
}

/*++

Routine Description:

    Without a tile of its own the second SIM counts on the one of the app, so that nothing is
missed.

--*/

Task<void>
UpdateBadge()
{
    std::vector<Line> lines;
    if (!IsLinkedSetting())
    {
        lines = co_await KnownLines();
    }
    BadgeUpdater ^second;
    try
    {
        second = lines.size() < 2 ? nullptr : BadgeOfSecondTile();
    }
    catch (Platform::Exception ^)
    {
    }
    auto main = BadgeUpdateManager::CreateBadgeUpdaterForApplication();
    if (!second)
    {
        ShowCount(main, co_await Store().Unseen(L""));
        co_return;
    }
    ShowCount(main, co_await Store().Unseen(lines[0].id));
    ShowCount(second, co_await Store().Unseen(lines[1].id));
}
} // namespace Microsoft::Apps::Messaging
