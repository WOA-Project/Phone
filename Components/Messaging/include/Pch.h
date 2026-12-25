/*++

Module Name:

    Pch.h

Abstract:

    Included by every source: the short names of the XAML namespaces and strings.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include <agile.h>
#include <collection.h>
#include <ppltasks.h>
#include <pplawait.h>
#include <algorithm>
#include <functional>
#include <initializer_list>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <cmath>
#include <string>
#include <vector>
#include <cwctype>
#include <Windows.h>

namespace WF = Windows::Foundation;
namespace WFC = Windows::Foundation::Collections;
namespace WUX = Windows::UI::Xaml;
namespace WUXC = Windows::UI::Xaml::Controls;
namespace WUXD = Windows::UI::Xaml::Data;
namespace WUXM = Windows::UI::Xaml::Markup;
namespace WUXI = Windows::UI::Xaml::Interop;
namespace WAC = Windows::ApplicationModel::Chat;
namespace WSS = Windows::Storage::Streams;
using Platform::Object;
using Platform::String;
using WUX::Visibility;

inline std::wstring
Std(String ^text)
{
    return std::wstring(text->Data(), text->Length());
}

inline String ^
Str(std::wstring const &text)
{
    return ref new String(text.data(), static_cast<unsigned>(text.size()));
}

/*++

Routine Description:

    Errors that the app can go on with. They are not written down.

--*/

inline void
Note(wchar_t const *)
{
}

/*++

Routine Description:

    Sharing opens a second window with a thread of its own, and what a window shows belongs to its
    thread. The object stays until the program ends.

--*/

template <typename T>
T &
PerWindow()
{
    static thread_local T *object;
    if (!object)
    {
        object = new T();
    }
    return *object;
}

template <typename T> using Task = concurrency::task<T>;

/*++

Routine Description:

    Work that nobody waits for. An error only ends that work.

--*/

inline void
Start(Task<void> work)
{
    work.then(
        [](Task<void> done)
        {
            try
            {
                done.get();
            }
            catch (Platform::Exception ^)
            {
            }
            catch (std::exception const &)
            {
            }
        });
}
