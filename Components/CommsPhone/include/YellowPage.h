/*++

Module Name:

    YellowPage.h

Abstract:

    Provider selection and query parameters shared by the dialer, history
    and the original settings picker.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

#include <string>
#include <vector>

namespace CallsApp
{

constexpr wchar_t YellowPageScheme[] = L"ms-yellowpage";
constexpr wchar_t YellowPageBaseUri[] = L"ms-yellowpage:?";
constexpr wchar_t YellowPageContainer[] = L"YellowPageSettings";
constexpr wchar_t YellowPageEnabledKey[] = L"YellowPageEnabled";
constexpr wchar_t YellowPageFamilyKey[] = L"YellowPageDefaultAppPFN";
constexpr wchar_t YellowPageNameKey[] = L"YellowPageDefaultAppName";
constexpr wchar_t YellowPageDisableItem[] = L"DisableItemId";
constexpr wchar_t NearbyNumbersFamily[] = L"Microsoft.NearbyNumbers_8wekyb3d8bbwe";

struct YellowPageProvider
{
    std::wstring family;
    std::wstring name;
};

struct YellowPagePreference
{
    bool enabled = true;
    YellowPageProvider provider;
};

struct YellowPageStatus
{
    bool available = false;
    YellowPagePreference preference;
    std::vector<YellowPageProvider> handlers;
};

inline YellowPagePreference
SelectYellowPageProvider(YellowPageProvider const &item)
{
    if (item.family == YellowPageDisableItem)
    {
        return {false, {}};
    }

    return {true, item};
}

inline YellowPagePreference
ResolveYellowPageProvider(YellowPageStatus const &status,
                          bool selectedAvailable)
{
    auto result = status.preference;

    if (!status.available)
    {
        result.provider = {};
    }
    else if ((!selectedAvailable || result.provider.family.empty()) && !status.handlers.empty())
    {
        //
        // The synchronizer uses the first registered handler. It does
        // not sort the list or prefer a particular publisher.
        //
        result.provider = status.handlers.front();
    }

    return result;
}

inline int
YellowPagePickerIndex(YellowPageStatus const &status)
{
    if (!status.preference.enabled)
    {
        return 0;
    }

    int index = 1;
    for (auto const &handler : status.handlers)
    {
        if (handler.family == status.preference.provider.family)
        {
            return index;
        }

        ++index;
    }

    return -1;
}

enum class YellowPageMatchType
{
    T9 = 0,
    String = 1
};

inline wchar_t const *
YellowPageMethod(YellowPageMatchType type)
{
    return type == YellowPageMatchType::T9 ? L"T9" : L"String";
}

inline std::wstring
YellowPageUri(YellowPageMatchType type,
              std::wstring const &escapedInput)
{
    return std::wstring(YellowPageBaseUri) + L"input=" + escapedInput + L"&method=" +
           YellowPageMethod(type);
}

inline bool
ShowYellowPageSearch(YellowPageMatchType type,
                     bool supported,
                     std::wstring const &input)
{
    size_t minimum = type == YellowPageMatchType::T9 ? 3 : 1;
    return supported && input.size() >= minimum;
}

inline bool
ShowNearbyNumbersPrompt(std::wstring const &provider,
                        bool supported,
                        bool numberEmpty,
                        bool listEmpty)
{
    return supported && numberEmpty && listEmpty && provider == NearbyNumbersFamily;
}

} // namespace CallsApp
