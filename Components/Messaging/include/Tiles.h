/*++

Module Name:

    Tiles.h

Abstract:

    With two SIMs the app can have one tile in Start for both or one for each.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Chat.h"

namespace Microsoft::Apps::Messaging
{
bool
TilesLinked();
bool
CanUnlinkTiles();

/*++

Routine Description:

    Makes the tile of the second SIM or takes it away.

Return Value:

    False when Windows or the user did not agree. Nothing has changed then.

--*/

Task<bool>
LinkTiles(bool link);

/*++

Routine Description:

    The line whose messages belong to a tile. Empty: all of them.

--*/

std::wstring
LineOfTile(String ^tile);

//
// The names of the lines and the number of new messages on the tiles.
//
Task<void>
RefreshTiles();

//
// Only the number.
//
Task<void>
UpdateBadge();
} // namespace Microsoft::Apps::Messaging
