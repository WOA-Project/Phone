/*++

Module Name:

    ApnSettingsStore.cpp

Abstract:

    Access points the user entered in earlier versions, from the data store of
    CellularAPI.dll.

--*/

#include "pch.h"
#include <dpapi.h>
#include "ApnSettingsStore.h"

#pragma comment(lib, "crypt32.lib")

namespace
{
const WCHAR ApnStoreName[] = L"e34cbfa3-14fc-4317-a1d4-b49fe87c9f80";

//
// What the store has: the settings, then the encrypted password.
//
struct StoredApnHeader
{
    ULONG size;                     // of everything
    ULONG encryptedPasswordSize;
};

template <typename T>
struct StoredApn : public StoredApnHeader
{
    T settings;

    BYTE *EncryptedPassword() { return (BYTE *)(this + 1); }
};
static_assert(sizeof(StoredApn<CellularInternetApnSettings>) == 1180, "StoredApn<CellularInternetApnSettings>");
static_assert(sizeof(StoredApn<CellularMmsApnSettings>) == 1716, "StoredApn<CellularMmsApnSettings>");

//
// Settings that are only read in part do not stay in memory.
//
template <typename T>
class ZeroOnFailure
{
public:
    explicit ZeroOnFailure(T *settings) : m_settings(settings)
    {
    }

    ~ZeroOnFailure()
    {
        if (m_settings != nullptr)
        {
            ZeroMemory(m_settings, sizeof(*m_settings));
        }
    }

    void Dismiss() { m_settings = nullptr; }

private:
    T *m_settings;
};
}

HRESULT CApnSettingsStore::LoadInternetApnSettingsFromCellularDataStore(
    const BYTE *iccId, ULONG iccIdLength, CellularInternetApnSettings *settings)
{
    ZeroOnFailure<CellularInternetApnSettings> zeroSettings(settings);
    std::unique_ptr<BYTE[]> data;
    ULONG storedSize = 0;
    ULONG size = sizeof(storedSize);

    HRESULT hr = m_dataStore->GetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"InternetAPNSize", (BYTE *)&storedSize, &size, UiccDataStoreAccessMode_2,
        UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }
    if (storedSize == 0)
    {
        EventWriteApnSettingsStore_ZeroSizeOfStoredApn("Internet", iccIdLength, iccId);
        return E_FAIL;
    }

    data.reset(new (std::nothrow) BYTE[storedSize]);
    if (data == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    size = storedSize;
    hr = m_dataStore->GetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"InternetAPN", data.get(), &size, UiccDataStoreAccessMode_2,
        UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }

    auto stored = (StoredApn<CellularInternetApnSettings> *)data.get();
    if (stored->size - stored->encryptedPasswordSize != sizeof(*stored))
    {
        InvalidateInternetApnSettingsInCellularDataStore(iccId, iccIdLength);
        EventWriteApnSettingsStore_CorruptedStoredApn("Internet", iccIdLength, iccId);
        return E_FAIL;
    }
    if (memcpy_s(settings, sizeof(*settings), &stored->settings, sizeof(stored->settings)) != 0)
    {
        return E_FAIL;
    }

    //
    // The rest is of use without the password too.
    //
    hr = DecryptApnPassword(stored->EncryptedPassword(), stored->encryptedPasswordSize, settings->password);
    if (FAILED(hr))
    {
        EventWriteApnSettingsStore_DecryptApnPasswordFailed("Internet", hr, iccIdLength, iccId);
    }

    zeroSettings.Dismiss();
    return S_OK;
}

HRESULT CApnSettingsStore::LoadMmsApnSettingsFromCellularDataStore(
    const BYTE *iccId, ULONG iccIdLength, CellularMmsApnSettings *settings)
{
    ZeroOnFailure<CellularMmsApnSettings> zeroSettings(settings);
    std::unique_ptr<BYTE[]> data;
    ULONG storedSize = 0;
    ULONG size = sizeof(storedSize);

    HRESULT hr = m_dataStore->GetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"MMSAPNSize", (BYTE *)&storedSize, &size, UiccDataStoreAccessMode_2,
        UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }
    if (storedSize == 0)
    {
        EventWriteApnSettingsStore_ZeroSizeOfStoredApn("MMS", iccIdLength, iccId);
        return E_FAIL;
    }

    data.reset(new (std::nothrow) BYTE[storedSize]);
    if (data == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    size = storedSize;
    hr = m_dataStore->GetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"MMSAPN", data.get(), &size, UiccDataStoreAccessMode_2,
        UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }

    auto stored = (StoredApn<CellularMmsApnSettings> *)data.get();
    if (stored->size - stored->encryptedPasswordSize != sizeof(*stored))
    {
        InvalidateMmsApnSettingsInCellularDataStore(iccId, iccIdLength);
        EventWriteApnSettingsStore_CorruptedStoredApn("MMS", iccIdLength, iccId);
        return E_FAIL;
    }
    if (memcpy_s(settings, sizeof(*settings), &stored->settings, sizeof(stored->settings)) != 0)
    {
        return E_FAIL;
    }

    hr = DecryptApnPassword(stored->EncryptedPassword(), stored->encryptedPasswordSize, settings->password);
    if (FAILED(hr))
    {
        EventWriteApnSettingsStore_DecryptApnPasswordFailed("MMS", hr, iccIdLength, iccId);
    }

    zeroSettings.Dismiss();
    return S_OK;
}

HRESULT CApnSettingsStore::InvalidateInternetApnSettingsInCellularDataStore(const BYTE *iccId, ULONG iccIdLength)
{
    ULONG storedSize = 0;
    BYTE stored[sizeof(StoredApn<CellularInternetApnSettings>)] = {};

    HRESULT hr = m_dataStore->SetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"InternetAPNSize", (const BYTE *)&storedSize, sizeof(storedSize),
        UiccDataStoreAccessMode_2, UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }

    hr = m_dataStore->SetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"InternetAPN", stored, sizeof(stored), UiccDataStoreAccessMode_2,
        UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }
    return S_OK;
}

HRESULT CApnSettingsStore::InvalidateMmsApnSettingsInCellularDataStore(const BYTE *iccId, ULONG iccIdLength)
{
    ULONG storedSize = 0;
    BYTE stored[sizeof(StoredApn<CellularMmsApnSettings>)] = {};

    HRESULT hr = m_dataStore->SetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"MMSAPNSize", (const BYTE *)&storedSize, sizeof(storedSize),
        UiccDataStoreAccessMode_2, UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }

    hr = m_dataStore->SetNamedValue(
        iccId, iccIdLength, ApnStoreName, L"MMSAPN", stored, sizeof(stored), UiccDataStoreAccessMode_2,
        UiccDataStoreLocation_1);
    if (FAILED(hr))
    {
        return hr;
    }
    return S_OK;
}

HRESULT CApnSettingsStore::DecryptApnPassword(BYTE *encrypted, ULONG encryptedSize, PWSTR password)
{
    const size_t passwordSize = ARRAYSIZE(CellularInternetApnSettings::password);
    DATA_BLOB encryptedBlob = {encryptedSize, encrypted};
    DATA_BLOB passwordBlob = {};
    HRESULT hr = S_OK;

    if (!CryptUnprotectData(&encryptedBlob, nullptr, nullptr, nullptr, nullptr, 0, &passwordBlob))
    {
        hr = E_FAIL;
    }
    else if (passwordBlob.cbData > 1)
    {
        hr = StringCchCopyNW(
            password, passwordSize, (PCWSTR)passwordBlob.pbData, passwordBlob.cbData / sizeof(WCHAR));
    }

    if (FAILED(hr))
    {
        *password = L'\0';
    }
    if (passwordBlob.pbData != nullptr)
    {
        LocalFree(passwordBlob.pbData);
    }
    return hr;
}
