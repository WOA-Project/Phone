//
// Headers every file of the service uses.
//

#pragma once

#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <objbase.h>
#include <rpc.h>
#include <atlbase.h>
#include <atlcomcli.h>
#include <strsafe.h>

#include <algorithm>
#include <array>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

using ATL::CComPtr;

#include "Native.h"
#include "rilapitypes.h"
#include "CellularTypes.h"
#include "WnfNames.h"
#include "CellularApi.h"
#include "CellManagerEvents.h"
#include "Diagnostics.h"
#include "Forward.h"
#include "WnfTypes.h"
#include "Synchronizer.h"
#include "WnfPublisher.h"
