/*++

Module Name:

    WwanService.h

Abstract:

    CellManager's connection to the WWAN AutoConfig service (WwanSvc).

    In build 18908 CellManager ran in WwanSvc and called it directly. It
    now uses the WWAN API for requests and receives modem notifications
    through the same connection.

--*/

#pragma once

#include "WwanTypes.h"

//
// RPC and CellService can make synchronous WWAN calls during initialization.
// Prepare the connection before starting either of them.
//

HRESULT WwanServicePrepare();

//
// Start the executor and subscribe to the modem list. WwanSvc can start
// later and publish the list when it discovers the modems.
//

HRESULT WwanServiceConnect();

//
// Read the modem configuration with the identifier assigned by the RIL.
// WwanSvc assigns its own identifier to the same modem.
//

bool ReadModemConfig(WNF_CELL_MODEM_CONFIG_TYPE& config);

//
// Stop taking requests and wait for outstanding calls and notifications.
// Pair each successful WwanServicePrepare with WwanServiceDisconnect,
// including when service initialization fails.
//

void WwanServiceDisconnect();
