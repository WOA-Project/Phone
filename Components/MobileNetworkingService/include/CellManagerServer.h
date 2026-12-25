/*++

Module Name:

    CellManagerServer.h

Abstract:

    Lets CellularAPI.dll ask CellManager to change something.

Environment:

    User mode service

--*/

#pragma once

class CellManager;

//
// Start only after CellManager::Initialize, and stop before DeInitialize.
//
BOOL
StartCellManagerServer(CellManager *Manager);
void
StopCellManagerServer();
