/*++

Module Name:

    SuffixFilter.cpp

Abstract:

    Adds the endings the operator wants to the names of networks.

--*/

#include "pch.h"
#include "SuffixFilter.h"
#include "Settings.h"

namespace
{
void AppendSuffix(PWSTR name, size_t nameSize, PCWSTR suffix)
{
    size_t length;

    if (SUCCEEDED(StringCchLengthW(name, nameSize, &length)))
    {
        StringCchCatW(name, nameSize, suffix);
    }
}
}

void CSuffixFilter::InitializeNetworkSuffixes(PCWSTR imsi)
{
    HKEY key = nullptr;
    std::wstring subKey;
    bool opened = false;

    if ((imsi != nullptr) && (*imsi != L'\0'))
    {
        subKey = L"IMSISpecific\\";
        subKey.append(imsi);
        subKey.append(L"\\General");
        subKey.append(L"\\NetworkSuffix");
        opened = (PersistentRegPathOpenKey(
                      REG_ROOT_PATH_CELLULAR_SETTINGS, subKey.c_str(), 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS);
    }
    if (!opened)
    {
        subKey = L"IMSISpecific\\Default\\General";
        subKey.append(L"\\NetworkSuffix");
        if (PersistentRegPathOpenKey(
                REG_ROOT_PATH_CELLULAR_SETTINGS, subKey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        {
            return;
        }
    }

    //
    // The name of a value is the system type as a decimal number, its data the
    // text to add.
    //
    LSTATUS error;
    DWORD index = 0;
    do
    {
        std::shared_ptr<NetworkSuffixContext> context(new NetworkSuffixContext());
        WCHAR valueName[12];
        DWORD valueNameLength = ARRAYSIZE(valueName);
        DWORD type;
        DWORD size = sizeof(context->suffix);

        error = RegEnumValueW(
            key, index, valueName, &valueNameLength, nullptr, &type, (BYTE *)context->suffix, &size);
        if ((error == ERROR_SUCCESS) && (type == REG_SZ) && (valueNameLength >= 1) && (valueNameLength <= 11) &&
            (size >= 1) && (size <= sizeof(context->suffix)))
        {
            int systemType = _wtoi(valueName);

            if ((systemType >= 1) && (systemType < RIL_SYSTEMTYPE_ALL))
            {
                context->systemType = systemType;
                context->suffix[ARRAYSIZE(context->suffix) - 1] = L'\0';
                if (SUCCEEDED(StringCchLengthW(
                        context->suffix, ARRAYSIZE(context->suffix), &context->suffixLength)))
                {
                    m_suffixes.push_back(context);
                }
            }
        }
        ++index;
    } while (error != ERROR_NO_MORE_ITEMS);

    RegCloseKey(key);
}

void CSuffixFilter::ApplyNetworkSuffix(RILREGSTATUSINFO *regStatusInfo, ULONG count)
{
    bool systemTypeKnown = false;

    CELL_ASSERT(count != 0);

    for (ULONG i = count; i > 0; --i)
    {
        const RILREGSTATUSINFO& info = regStatusInfo[i - 1];

        if ((info.dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY) &&
            (info.ratAccessTechnology.dwParams & RIL_PARAM_ACCTECH_SYSTEMTYPE) &&
            (info.ratAccessTechnology.dwSystemType != RIL_SYSTEMTYPE_NONE))
        {
            systemTypeKnown = true;
            break;
        }
    }
    if (!systemTypeKnown)
    {
        return;
    }

    for (size_t i = 0; i < m_suffixes.size(); ++i)
    {
        for (ULONG j = 0; j < count; ++j)
        {
            RILREGSTATUSINFO& info = regStatusInfo[j];
            RILOPERATORNAMES& names = info.ronCurrentOperator;

            if ((info.dwParams & RIL_PARAM_REGSI_CURRENTOPERATOR) &&
                (info.ratAccessTechnology.dwSystemType == m_suffixes[i]->systemType))
            {
                if (names.dwParams & RIL_PARAM_ON_LONGNAME)
                {
                    AppendSuffix(names.wszLongName, ARRAYSIZE(names.wszLongName), m_suffixes[i]->suffix);
                }
                if (names.dwParams & RIL_PARAM_ON_SHORTNAME)
                {
                    AppendSuffix(names.wszShortName, ARRAYSIZE(names.wszShortName), m_suffixes[i]->suffix);
                }
            }
        }
    }
}
