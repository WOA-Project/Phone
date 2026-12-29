/*++

Module Name:

    RegPath.cpp

Abstract:

    Persistent registry paths as strings.

--*/

#include "pch.h"

ULONG GetPersistentRegPathWstring(ULONG pathId, PCWSTR subKey, std::wstring& path)
{
    ULONG error;

    try
    {
        std::wstring buffer;
        ULONG length = 512;

        for (int attempt = 0;; ++attempt)
        {
            buffer.resize(length);
            error = GetPersistentRegPath(pathId, subKey, &length, &buffer[0]);
            if ((error != ERROR_MORE_DATA) || (attempt >= 3))
            {
                break;
            }
        }
        if (error == ERROR_SUCCESS)
        {
            buffer.resize(length - 1);
            path = std::move(buffer);
        }
    }
    catch (const std::exception&)
    {
        error = ERROR_GEN_FAILURE;
    }
    return error;
}
