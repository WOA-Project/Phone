/*++

Module Name:

    WwanExecutorLink.h

Abstract:

    Puts the executor back between Windows and the driver of a phone modem. In
    build 18908 the WWAN service called it directly. Now the requests that belong
    to it come from CellManagerFilter, which sits above the driver, and its
    answers go back the same way.

    Without the filter nothing of this runs, and the driver answers everything.

--*/

#pragma once

#include "WwanTypes.h"

HRESULT WwanExecutorLinkStart();
void WwanExecutorLinkStop();

//
// The WWAN service knows other modems now.
//
void WwanExecutorLinkOnModemList(const WWAN_MODEM_LIST& modems);

//
// The executor has taken over: it switches the radio and answers for the RIL.
//
bool WwanExecutorLinkIsActive();

//
// CellManager wants to know the registration for data, or not any more. That was
// an operation of the executor, the WWAN service does not know it now.
//
void WwanExecutorLinkSetRegistrationWanted(const GUID& interfaceId, BOOL wanted);
