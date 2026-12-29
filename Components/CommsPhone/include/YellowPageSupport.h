/*++

Module Name:

    YellowPageSupport.h

Abstract:

    Settings and URI support checks shared by the phone's lookup surfaces.

Environment:

    Windows Runtime app, ARM64 (C++/CX).

--*/

#pragma once

#include "Pch.h"
#include "YellowPage.h"

namespace CallsApp
{

YellowPagePreference
ReadYellowPagePreference();

void
WriteYellowPagePreference(YellowPagePreference const &preference);

concurrency::task<YellowPageStatus>
QueryYellowPageSupport(bool includeHandlers);

} // namespace CallsApp
