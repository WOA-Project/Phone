/*++

Module Name:

    Places.h

Abstract:

    Places that people send each other.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

namespace Microsoft::Apps::Messaging
{
struct Place
{
    double latitude = 0;
    double longitude = 0;
    std::wstring name;
    std::wstring link; // as it was sent
};

struct TextPart
{
    bool isPlace;
    Place place;
    std::wstring text;
};

struct Way
{
    bool walk = false;
    std::wstring text; // empty: not known
};

std::wstring
PlaceLink(Place const &place);
std::vector<TextPart>
SplitPlaces(std::wstring const &text);
std::wstring
PlaceName(Place const &place);
Windows::Devices::Geolocation::Geopoint ^
PointOf(Place const &place);

//
// For the Maps app. OpenMap takes both.
//
std::wstring
MapLink(Place const &place);
std::wstring
WayLink(Place const &place,
        bool walk);
Task<void>
OpenMap(std::wstring link);

Task<Way>
FindWay(Place place);
Task<std::wstring>
DescribePlace(Place place);
} // namespace Microsoft::Apps::Messaging
