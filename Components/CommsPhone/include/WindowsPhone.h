/*++

Module Name:

    WindowsPhone.h

Abstract:

    What the sources of the phone share.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include "Phone.h"
#include "Notifications.h"
#include "Texts.h"
#include "Voicemail.h"

using namespace Windows::ApplicationModel::Calls;
using namespace Windows::ApplicationModel::Contacts;
using concurrency::create_task;
using concurrency::task;

namespace CallsApp
{
Call ReadCall(PhoneCallHistoryEntry ^from);

} // namespace CallsApp
