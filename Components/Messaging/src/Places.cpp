/*++

Module Name:

    Places.cpp

Abstract:

    Places that people send each other: the link in the message, the way there and what is near.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Places.h"
#include "Texts.h"

using namespace Windows::Devices::Geolocation;
using namespace Windows::Services::Maps;

namespace Microsoft::Apps::Messaging
{
//
// The first one is written, all of them are understood. The last one is from Windows Phone 8.
//
static wchar_t const *const Links[] = {
    L"https://maps.bing.com/?where1=",
    L"http://maps.bing.com/?where1=",
    L"http://www.windowsphone.com/l1/",
};

static wchar_t const Token[] = L"OOxcLuThL32XNNSriUlV~jBzM8_FymRNjj0K7NEZi4g~An_J-1s2BDwYKe_Z_t-"
                               L"NFhQsN7-WqbqxTcfyzoKS4QJbBzJ7iu4Vc-gHh7v27H5G";
static wchar_t const Driving[] = L"\xE804";
static wchar_t const Walking[] = L"\xE805";
static double const WalkingDistance = 500; // metres
static long long const WalkingTime = 10;   // minutes

std::wstring
PlaceLink(Place const &place)
{
    wchar_t where[80];
    swprintf_s(where, L"%.6f,%.6f&name=", place.latitude, place.longitude);
    return Links[0] + (where + Std(WF::Uri::EscapeComponent(Str(place.name))));
}

static bool
ReadLink(std::wstring const &link,
         Place &place)
{
    for (auto known : Links)
    {
        auto length = wcslen(known);
        if (link.compare(0, length, known))
        {
            continue;
        }
        wchar_t *end;
        auto at = link.c_str() + length;
        place.latitude = wcstod(at, &end);
        if (end == at || (*end != L',' && wcsncmp(end, L"%2C", 3) && wcsncmp(end, L"%2c", 3)))
        {
            return false;
        }
        at = end + (*end == L',' ? 1 : 3);
        place.longitude = wcstod(at, &end);
        if (end == at || fabs(place.latitude) > 90 || fabs(place.longitude) > 180)
        {
            return false;
        }
        auto name = wcsstr(end, L"&name=");
        place.name.clear();
        if (name)
        {
            name += 6;
            std::wstring text(name, wcscspn(name, L"&"));
            try
            {
                place.name = Std(WF::Uri::UnescapeComponent(Str(text)));
            }
            catch (Platform::Exception ^)
            {
                place.name = text;
            }
        }
        place.link = link;
        return true;
    }
    return false;
}

/*++

Routine Description:

    Takes a text apart into words and places. A place is a link in a line of its own.

--*/

std::vector<TextPart>
SplitPlaces(std::wstring const &text)
{
    std::vector<TextPart> parts;
    std::wstring words;
    auto flush = [&]
    {
        auto from = words.find_first_not_of(L"\r\n");
        if (from != std::wstring::npos)
        {
            auto to = words.find_last_not_of(L"\r\n");
            parts.push_back({false, {}, words.substr(from, to - from + 1)});
        }
        words.clear();
    };
    for (size_t from = 0; from < text.size();)
    {
        auto to = (std::min)(text.find_first_of(L"\r\n", from), text.size());
        Place place;
        if (ReadLink(text.substr(from, to - from), place))
        {
            flush();
            parts.push_back({true, place, {}});
        }
        else
        {
            words += text.substr(from, to - from);
        }
        auto next = (std::min)(text.find_first_not_of(L"\r\n", to), text.size());
        words += text.substr(to, next - to);
        from = next;
    }
    if (parts.empty())
    {
        return {{false, {}, text}};
    }
    flush();
    return parts;
}

std::wstring
PlaceName(Place const &place)
{
    return place.name.empty() ? Std(Text(L"LocationSharing_DefaultLocationName")) : place.name;
}

Geopoint ^
PointOf(Place const &place)
{
    BasicGeoposition position{};
    position.Latitude = place.latitude;
    position.Longitude = place.longitude;
    return ref new Geopoint(position);
}

static std::wstring
Coordinates(wchar_t const *format,
            Place const &place)
{
    wchar_t text[200];
    swprintf_s(text, format, place.latitude, place.longitude, place.latitude, place.longitude);
    return text;
}

std::wstring
MapLink(Place const &place)
{
    return Coordinates(L"bingmaps:?cp=%.6f~%.6f&lvl=15&collection=point.%.6f_%.6f_", place) +
           Std(WF::Uri::EscapeComponent(Str(PlaceName(place))));
}

std::wstring
WayLink(Place const &place,
        bool walk)
{
    return Coordinates(L"bingmaps:?cp=%.6f~%.6f&lvl=15&rtp=~pos.%.6f_%.6f_", place) +
           Std(WF::Uri::EscapeComponent(Str(PlaceName(place)))) + (walk ? L"&mode=w" : L"&mode=d");
}

/*++

Routine Description:

    Opens the Maps app. Newer versions of Windows come without it; the same link then goes to the
    maps of Bing in the browser.

--*/

Task<void>
OpenMap(std::wstring link)
{
    static wchar_t const Scheme[] = L"bingmaps:";
    static wchar_t const Site[] = L"https://www.bing.com/maps";
    using namespace Windows::System;
    auto uri = ref new WF::Uri(Str(link));
    auto support = co_await Launcher::QueryUriSupportAsync(uri, LaunchQuerySupportType::Uri);
    if (support != LaunchQuerySupportStatus::Available && !link.compare(0, wcslen(Scheme), Scheme))
    {
        auto site = Site + link.substr(wcslen(Scheme));
        auto at = site.find(L"&collection=");
        if (at != std::wstring::npos)
        {
            site.replace(at, 12, L"&sp="); // the site has another name for it
        }
        uri = ref new WF::Uri(Str(site));
    }
    co_await Launcher::LaunchUriAsync(uri);
}

/*++

Routine Description:

    Where the user is. Without a question: a message that comes in must not be the reason for one.

--*/

static Task<Geopoint ^>
Here()
{
    using namespace Windows::Security::Authorization::AppCapabilityAccess;
    if (!WF::Metadata::ApiInformation::IsMethodPresent(
            L"Windows.Security.Authorization.AppCapabilityAccess.AppCapability", L"Create") ||
        AppCapability::Create(L"location")->CheckAccess() != AppCapabilityAccessStatus::Allowed)
    {
        co_return nullptr;
    }
    auto position = co_await (ref new Geolocator())->GetGeopositionAsync();
    co_return position->Coordinate->Point;
}

static std::wstring
Rounded(wchar_t const *format,
        double value)
{
    wchar_t text[40];
    swprintf_s(text, format, value);
    return text;
}

static bool
IsMetric()
{
    auto region = Std((ref new Windows::Globalization::GeographicRegion())->CodeTwoLetter);
    for (auto other : {L"US", L"LR", L"AS", L"GU", L"MP", L"VI", L"GB", L"MM", L"BS", L"VG", L"KY",
                       L"BZ", L"FK", L"DM", L"GD"})
    {
        if (region == other)
        {
            return false;
        }
    }
    return true;
}

static std::wstring
DescribeWay(MapRoute ^route,
            bool walk)
{
    auto minutes = route->EstimatedDuration.Duration / 600000000;
    std::wstring time;
    if (minutes < 60)
    {
        time = Format(L"LocationSharing_Minutes", {std::to_wstring((std::max)(minutes, 1ll))});
    }
    else if (minutes % 60)
    {
        time = Format(L"LocationSharing_HoursMinutes",
                      {std::to_wstring(minutes / 60), std::to_wstring(minutes % 60)});
    }
    else
    {
        time = Format(L"LocationSharing_Hours", {std::to_wstring(minutes / 60)});
    }
    auto metres = route->LengthInMeters;
    auto distance = IsMetric()
                        ? Format(L"LocationSharing_Kilometers", {Rounded(L"%.1f", metres * 0.001)})
                        : Format(L"LocationSharing_Miles", {Rounded(L"%.1f", metres * 0.00062137)});
    return Format(L"LocationSharing_DirectionsTimeDistanceEstimation",
                  {walk ? Walking : Driving, time, distance});
}

/*++

Routine Description:

    The way from here: by car, or on foot if that takes no longer than ten minutes.

--*/

Task<Way>
FindWay(Place place)
{
    Way way;
    auto from = co_await Here();
    if (!from)
    {
        co_return way;
    }
    MapService::ServiceToken = ref new String(Token);
    auto to = PointOf(place);
    auto drive = co_await MapRouteFinder::GetDrivingRouteAsync(from, to);
    if (drive->Status != MapRouteFinderStatus::Success)
    {
        co_return way;
    }
    if (drive->Route->LengthInMeters < WalkingDistance)
    {
        auto walk = co_await MapRouteFinder::GetWalkingRouteAsync(from, to);
        if (walk->Status == MapRouteFinderStatus::Success &&
            walk->Route->EstimatedDuration.Duration / 600000000 <= WalkingTime)
        {
            way.walk = true;
            way.text = DescribeWay(walk->Route, true);
            co_return way;
        }
    }
    way.text = DescribeWay(drive->Route, false);
    co_return way;
}

/*++

Routine Description:

    "I'm near ... in ...", or nothing if the service does not know the place.

--*/

Task<std::wstring>
DescribePlace(Place place)
{
    MapService::ServiceToken = ref new String(Token);
    auto found = co_await MapLocationFinder::FindLocationsAtAsync(PointOf(place));
    if (found->Status != MapLocationFinderStatus::Success || !found->Locations->Size)
    {
        co_return std::wstring();
    }
    auto address = found->Locations->GetAt(0)->Address;
    auto street = Std(address->Street), town = Std(address->Town);
    if (street.empty() || town.empty())
    {
        co_return std::wstring();
    }
    co_return Format(L"LocationSharing_NearbyText", {street, town});
}
} // namespace Microsoft::Apps::Messaging
