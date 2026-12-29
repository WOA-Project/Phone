/*++

Module Name:

    CellularModemContainerUicc.cpp

Abstract:

    The SIM cards in the slots of a modem, their applications, names and PINs.

--*/

#include "pch.h"
#include <intsafe.h>
#include "CellularModemContainer.h"
#include "WPRegistrationPolicy.h"
#include "resource.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

//
// Where the name of a SIM card is stored: under its ICCID, without a store name.
//
static const UICCDATASTOREACCESSMODE FriendlyNameAccessMode = (UICCDATASTOREACCESSMODE)1;

//
// The data store gives back up to 16 characters.
//
static const ULONG StoredFriendlyNameSize = 16 * sizeof(WCHAR);

//
// Length of the id of a line.
//
static const ULONG LineIdLength = 43;

//
// What the one who asks for a PIN operation waits for.
//
struct PinRequest
{
    HANDLE Event;
    HRESULT Result;
};

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnUICCAdded(IUICC *uicc, ISlot *slot)
{
    uicc->AddRef();
    slot->AddRef();
    EnqueueEvent(ModemEvent_UiccAdded, uicc, slot);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnUICCAdded(IUICC *uicc, ISlot *slot)
{
    CComPtr<IUICC> spUicc;
    CComPtr<ISlot> spSlot;
    spUicc.Attach(uicc);
    spSlot.Attach(slot);

    ULONG slotIndex;

    slot->GetSlotIndex(&slotIndex);
    EventWriteCellularModemContainer_OnUICCAdded(slotIndex, Dispatch_GetIndex());

    std::unique_ptr<CUICCContainer> container(new (std::nothrow) CUICCContainer(uicc));
    std::swap(m_hashUICCs[uicc], container);

    //
    // While the modem starts, the applications come after all cards are known.
    //
    if (m_fUiccAppsFetched)
    {
        uicc->RegisterForChanges(this);
    }
    uicc->GetATR(this, slotIndex);
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnUICCRemoved(IUICC *uicc, ISlot *slot)
{
    uicc->AddRef();
    slot->AddRef();
    EnqueueEvent(ModemEvent_UiccRemoved, uicc, slot);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnUICCRemoved(IUICC *uicc, ISlot *slot)
{
    CComPtr<IUICC> spUicc;
    CComPtr<ISlot> spSlot;
    spUicc.Attach(uicc);
    spSlot.Attach(slot);

    ULONG slotIndex;
    RILUICCATRINFO noAtr = {};

    slot->GetSlotIndex(&slotIndex);
    EventWriteCellularModemContainer_OnUICCRemoved(slotIndex, Dispatch_GetIndex());
    EmbeddedDispatch_PublishATRForSlot(slotIndex, &noAtr);
    m_hashUICCs.erase(m_hashUICCs.find(uicc));
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::UICCIccID(BYTE *iccId, ULONG iccIdLength, IUICC *uicc)
{
    CELL_ASSERT(iccIdLength == 10);

    BYTE *copy = new (std::nothrow) BYTE[10];
    if (iccId == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    if (iccIdLength != 0)
    {
        memcpy_s(copy, 10, iccId, iccIdLength);
    }
    uicc->AddRef();
    EnqueueEvent(ModemEvent_UiccIccId, copy, (void *)(ULONG_PTR)iccIdLength, uicc);
    return S_OK;
}

void CCellularModemContainer::Dispatch_UICCIccID(BYTE *iccId, ULONG, IUICC *uicc)
{
    CComPtr<IUICC> spUicc;
    std::unique_ptr<BYTE[]> spIccId(iccId);
    spUicc.Attach(uicc);

    for (auto& entry : m_hashUICCs)
    {
        BYTE otherIccId[10] = {};
        ULONG length = sizeof(otherIccId);

        entry.second->GetIccId(otherIccId, &length);
        if (memcmp(iccId, otherIccId, length) == 0)
        {
            EventWriteCellularModemContainer_UICCWithSameIccidDetected();
            break;
        }
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::IsVirtualCardFlag(BOOL isVirtualCard, IUICC *uicc)
{
    uicc->AddRef();
    EnqueueEvent(ModemEvent_UiccIsVirtual, (void *)(LONG_PTR)isVirtualCard, uicc);
    return S_OK;
}

void CCellularModemContainer::Dispatch_IsVirtualCardFlag(BOOL isVirtualCard, IUICC *uicc)
{
    CComPtr<IUICC> spUicc;
    spUicc.Attach(uicc);

    ULONG slotIndex = 0;

    uicc->GetSlotIndex(&slotIndex);
    auto it = m_hashUICCs.find(uicc);
    if (it == m_hashUICCs.end())
    {
        //
        // The first argument is the line of the original source.
        //
        EventWriteCellularModemContainer_UiccNotFoundInHashUICCs(4141, slotIndex);
    }
    else
    {
        it->second->m_isVirtualCard = (isVirtualCard == TRUE);
        EventWriteCellularModemContainer_VirtualCardFlagIsSet(slotIndex, isVirtualCard == TRUE);
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnUICCAppAdded(IUICCApp *app, IUICC *uicc)
{
    app->AddRef();
    uicc->AddRef();
    EnqueueEvent(ModemEvent_UiccAppAdded, app, uicc);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnUICCAppAdded(IUICCApp *app, IUICC *uicc)
{
    CComPtr<IUICCApp> spApp;
    CComPtr<IUICC> spUicc;
    CComPtr<ILine> line;
    spApp.Attach(app);
    spUicc.Attach(uicc);

    RILUICCAPPTYPE appType = RIL_UICCAPPTYPE_UNKNOWN;
    ULONG slotIndex = 255;
    ULONG appHandle = 0;

    app->GetSlotIndex(&slotIndex);
    app->GetUiccAppHandle(&appHandle);
    app->QueryInterface(__uuidof(ILine), (void **)&line);

    if (line == nullptr)
    {
        app->GetType(&appType);
        if (appType == RIL_UICCAPPTYPE_MF)
        {
            //
            // The languages the user prefers are in the file PL, in the root of
            // the card.
            //
            WCHAR preferredLanguagesPath[] = {0x3F00, 0x2F05};

            app->ReadRecordOnFilePath(this, preferredLanguagesPath, ARRAYSIZE(preferredLanguagesPath), 1, slotIndex);
        }
        EventWriteCellularModemContainer_OnAppAddedCLineObjectWrongType();
    }

    auto it = m_hashUICCs.find(uicc);
    CELL_ASSERT(it != m_hashUICCs.end());
    if (it != m_hashUICCs.end())
    {
        it->second->AddUiccApp(app);

        if ((line != nullptr) && m_fUiccAppsFetched && it->second->m_fetchDone)
        {
            if (slotIndex >= m_vSlots.size())
            {
                __FatalError(
                    MODEMCONTAINER_FILE, 4210, "dwSlotIndex is out of the range of m_vSlots", GetLastError());
                return;
            }
            m_vSlots[slotIndex]->m_fUiccChanged = true;
            if (m_pRegistrationPolicy != nullptr)
            {
                m_pRegistrationPolicy->ConfigureCans(
                    m_vCanContainers, m_hashUICCs, true, SlotAffinityForInternetData_Automatic, false);
            }
        }
    }

    if (line != nullptr)
    {
        line->GetType(&appType);
        EventWriteCellularModemContainer_OnAppAdded(
            Dispatch_GetIndex(), (ULONG)EmbeddedDispatch_GetAllAvailableLines().size(), appHandle, appType);
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnReadRecordCompletion(
    HRESULT result, BYTE *record, ULONG recordSize, LONG64 context)
{
    ULONG slotIndex = (ULONG)context;
    CWnfPublisher<WNF_CELL_PREFERRED_LANGUAGES_TYPE> *publisher = m_slotWnfStates[slotIndex].m_preferredLanguages.get();
    WNF_CELL_PREFERRED_LANGUAGES_TYPE& languages = publisher->m_Data;

    if (FAILED(result))
    {
        languages.LanguageCount = 0;
        memset(languages.Languages, 0xFF, sizeof(languages.Languages));
    }
    else
    {
        ULONG count = 0;

        while ((count < recordSize / sizeof(WORD)) && (((const WORD *)record)[count] != 0xFFFF))
        {
            count++;
        }
        languages.LanguageCount = count;
        if (count != 0)
        {
            memcpy_s(languages.Languages, sizeof(languages.Languages), record, count * sizeof(WORD));
        }
    }

    HRESULT hr = publisher->Publish();
    if (FAILED(hr))
    {
        return hr;
    }
    EventWriteCellularModemContainer_PreferredLanguagesPublished(slotIndex, languages.LanguageCount);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnUICCAppRemoved(IUICCApp *app, IUICC *uicc)
{
    app->AddRef();
    uicc->AddRef();
    EnqueueEvent(ModemEvent_UiccAppRemoved, app, uicc);
    return S_OK;
}

void CCellularModemContainer::Dispatch_OnUICCAppRemoved(IUICCApp *app, IUICC *uicc)
{
    CComPtr<IUICCApp> spApp;
    CComPtr<IUICC> spUicc;
    CComPtr<ILine> line;
    spApp.Attach(app);
    spUicc.Attach(uicc);

    ULONG appHandle;
    RILUICCAPPTYPE appType = RIL_UICCAPPTYPE_UNKNOWN;

    app->GetUiccAppHandle(&appHandle);
    app->GetType(&appType);
    app->QueryInterface(__uuidof(ILine), (void **)&line);
    if (line != nullptr)
    {
        EventWriteCellularModemContainer_OnAppRemoved(
            Dispatch_GetIndex(), (ULONG)EmbeddedDispatch_GetAllAvailableLines().size(), appHandle, appType);
    }

    auto it = m_hashUICCs.find(uicc);
    if (it == m_hashUICCs.end())
    {
        return;
    }

    ULONG slotIndex = 255;

    app->GetSlotIndex(&slotIndex);
    if (slotIndex >= m_vSlots.size())
    {
        __FatalError(MODEMCONTAINER_FILE, 4332, "dwSlotIndex is out of the range of m_vSlots", GetLastError());
        return;
    }

    it->second->RemoveUiccApp(app);
    if (line != nullptr)
    {
        m_vSlots[slotIndex]->m_fUiccChanged = true;
        if (m_pRegistrationPolicy != nullptr)
        {
            m_pRegistrationPolicy->ConfigureCans(
                m_vCanContainers, m_hashUICCs, true, SlotAffinityForInternetData_Automatic, false);
        }
        else
        {
            CELL_ASSERT(m_vCans.empty());
        }
    }
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnUICCAppFetchDone(IUICC *uicc)
{
    uicc->AddRef();
    EnqueueEvent(ModemEvent_UiccAppFetchDone, uicc);
    return S_OK;
}

//
// When the applications of all cards are known, each card gets its name and the
// executors get their lines.
//
void CCellularModemContainer::Dispatch_OnUICCAppFetchDone(IUICC *uicc)
{
    CComPtr<IUICC> spUicc;
    spUicc.Attach(uicc);

    auto it = m_hashUICCs.find(uicc);
    if (it != m_hashUICCs.end())
    {
        it->second->m_fetchDone = true;
    }

    for (auto& entry : m_hashUICCs)
    {
        if (!entry.second->m_fetchDone)
        {
            ULONG slotIndex = 0;

            uicc->GetSlotIndex(&slotIndex);
            EventWriteCellularModemContainer_OnAppFetchDone(slotIndex);
            return;
        }
    }

    if (m_spCellular == nullptr)
    {
        EventWriteCellularModemContainer_ParentCellularMissing();
    }
    else
    {
        CComPtr<ICellularDataStoreInternal> dataStore;

        m_spCellular->QueryInterface(__uuidof(ICellularDataStoreInternal), (void **)&dataStore);
        if (dataStore == nullptr)
        {
            EventWriteCellularModemContainer_ParentCellularNotDatastore();
        }
        else
        {
            for (auto& entry : m_hashUICCs)
            {
                std::vector<CComPtr<ILine>> lines = entry.second->GetLines();

                if (lines.empty())
                {
                    continue;
                }

                BYTE iccId[10];
                ULONG iccIdLength = sizeof(iccId);
                ULONG slotIndex = 0;
                WNF_CELL_UICC_STATUS_DETAILS_TYPE details = {};
                ULONG nameSize = StoredFriendlyNameSize;

                lines[0]->GetUiccId(iccId, &iccIdLength);
                HRESULT hr = dataStore->AddUiccDataStoreEntry(iccId, iccIdLength);
                if (FAILED(hr))
                {
                    EventWriteCellularModemContainer_ErrorDatastore(hr);
                }
                lines[0]->GetSlotIndex(&slotIndex);

                hr = dataStore->GetNamedValue(
                    iccId,
                    iccIdLength,
                    nullptr,
                    L"FriendlyName",
                    (BYTE *)details.FriendlyName,
                    &nameSize,
                    FriendlyNameAccessMode,
                    UiccDataStoreLocation_1);
                if (FAILED(hr))
                {
                    //
                    // The card is new. Its name tells the slot, if there are
                    // several.
                    //
                    WCHAR name[CELL_UICC_FRIENDLY_NAME_LENGTH] = {};
                    HMODULE resources = LoadLibraryExW(
                        L"CellManagerRes.dll",
                        nullptr,
                        LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_SEARCH_SYSTEM32);

                    // The desktop image may have neither CellManagerRes nor the phone
                    // feature provider. Phone 18362 returns false for both features.
                    BOOL feature1 = FALSE;
                    BOOL feature3 = FALSE;
                    if (m_spProductFeatures != nullptr)
                    {
                        m_spProductFeatures->IsFeatureEnabled(CellManagerProductFeature_1, &feature1);
                        m_spProductFeatures->IsFeatureEnabled(CellManagerProductFeature_3, &feature3);
                    }
                    UINT nameId;
                    if (m_vSlots.size() == 1)
                    {
                        nameId = feature1 ? IDS_SIM_NAME_FEATURE1 : IDS_SIM_NAME;
                    }
                    else if (feature1)
                    {
                        nameId = (slotIndex != 0) ? IDS_SIM_NAME_SLOT1_FEATURE1 : IDS_SIM_NAME_SLOT0_FEATURE1;
                    }
                    else if (!feature3 || (slotIndex != 0))
                    {
                        nameId = (slotIndex != 0) ? IDS_SIM_NAME_SLOT1 : IDS_SIM_NAME_SLOT0;
                    }
                    else
                    {
                        nameId = IDS_SIM_NAME_SLOT0_FEATURE3;
                    }
                    int length = 0;
                    if (resources != nullptr)
                    {
                        length = LoadStringW(resources, nameId, name, ARRAYSIZE(name));
                        FreeLibrary(resources);
                    }
                    if (!length)
                    {
                        length = LoadStringW(reinterpret_cast<HMODULE>(&__ImageBase), nameId, name, ARRAYSIZE(name));
                    }
                    if (!length)
                    {
                        EventWriteCellularModemContainer_DefaultFriendlyName(HRESULT_FROM_WIN32(ERROR_RESOURCE_NAME_NOT_FOUND));
                        if (m_vSlots.size() == 1)
                        {
                            StringCchPrintfW(details.FriendlyName, ARRAYSIZE(details.FriendlyName), L"SIM");
                        }
                        else
                        {
                            StringCchPrintfW(
                                details.FriendlyName, ARRAYSIZE(details.FriendlyName), L"SIM %d", slotIndex + 1);
                        }
                    }
                    else
                    {
                        StringCchCopyW(details.FriendlyName, ARRAYSIZE(details.FriendlyName), name);
                    }
                }

                if (iccIdLength != 0)
                {
                    memcpy_s(details.IccId, sizeof(details.IccId), iccId, iccIdLength);
                }
                m_slotWnfStates[slotIndex].m_uiccStatusDetails->Publish(details);
            }

            HRESULT hr = dataStore->UiccDatastoreHousekeep();
            if (FAILED(hr))
            {
                EventWriteCellularModemContainer_ErrorDatastore(hr);
            }
        }
    }

    m_fUiccAppsFetched = true;
    EventWriteCellularModemContainer_AllAppFetchsDone();

    bool refresh = std::any_of(m_vSlots.begin(), m_vSlots.end(), [](const std::unique_ptr<CSlotContainer>& slot)
    {
        return slot->m_fUiccChanged;
    });

    if (m_pRegistrationPolicy != nullptr)
    {
        m_pRegistrationPolicy->ConfigureCans(
            m_vCanContainers, m_hashUICCs, refresh, SlotAffinityForInternetData_Automatic, false);
    }
}

//
// Without setByUser the name is only taken for a card that has none yet, and it
// is published, not stored.
//
HRESULT CCellularModemContainer::Dispatch_SetFriendlyName(
    BYTE const *iccId, ULONG iccIdLength, PCWSTR friendlyName, BOOL setByUser)
{
    HRESULT hr = E_FAIL;
    size_t nameLength;
    CComPtr<ICellularDataStoreInternal> dataStore;

    CELL_ASSERT(friendlyName != nullptr);
    if (m_spCellular == nullptr)
    {
        return hr;
    }
    m_spCellular->QueryInterface(__uuidof(ICellularDataStoreInternal), (void **)&dataStore);
    if (dataStore == nullptr)
    {
        return hr;
    }

    HRESULT hrLength = StringCchLengthW(friendlyName, CELL_UICC_FRIENDLY_NAME_LENGTH, &nameLength);
    if (FAILED(hrLength))
    {
        return hrLength;
    }

    for (auto& entry : m_hashUICCs)
    {
        BYTE uiccId[10];
        ULONG uiccIdLength = sizeof(uiccId);

        entry.second->GetIccId(uiccId, &uiccIdLength);
        if (memcmp(iccId, uiccId, sizeof(uiccId)) != 0)
        {
            continue;
        }

        WCHAR storedName[CELL_UICC_FRIENDLY_NAME_LENGTH] = {};
        ULONG storedNameSize = StoredFriendlyNameSize;

        hr = dataStore->GetNamedValue(
            uiccId,
            uiccIdLength,
            nullptr,
            L"FriendlyName",
            (BYTE *)storedName,
            &storedNameSize,
            FriendlyNameAccessMode,
            UiccDataStoreLocation_1);
        if (FAILED(hr) || setByUser)
        {
            if (setByUser)
            {
                hr = dataStore->SetNamedValue(
                    iccId,
                    iccIdLength,
                    nullptr,
                    L"FriendlyName",
                    (const BYTE *)friendlyName,
                    (ULONG)(nameLength * sizeof(WCHAR)),
                    FriendlyNameAccessMode,
                    UiccDataStoreLocation_1);
                if (FAILED(hr))
                {
                    EventWriteCellularModemContainer_ErrorDatastore(hr);
                }
            }
            EventWriteCellularModemContainer_CreateFriendlyName(friendlyName);

            ULONG slotIndex = 0;
            entry.second->m_uicc->GetSlotIndex(&slotIndex);

            CWnfPublisher<WNF_CELL_UICC_STATUS_DETAILS_TYPE> *publisher =
                m_slotWnfStates[slotIndex].m_uiccStatusDetails.get();
            StringCchCopyW(publisher->m_Data.FriendlyName, ARRAYSIZE(publisher->m_Data.FriendlyName), friendlyName);
            publisher->Publish();
            m_vSlots[slotIndex]->m_fHasFriendlyName = true;

            if (m_fDataSimChangedWithPreferenceArdPending && (m_dataSimChangedWithPreferenceArdSlot == slotIndex))
            {
                Dispatch_ShowConfigureDataAffinityOnImsiDetectionArd(slotIndex);
            }
        }
        return hr;
    }

    if (setByUser)
    {
        //
        // The card is not in the phone, but it may come back.
        //
        EventWriteCellularModemContainer_NoMatchedIccIdInSetFriendlyName();
        hr = dataStore->SetNamedValue(
            iccId,
            iccIdLength,
            nullptr,
            L"FriendlyName",
            (const BYTE *)friendlyName,
            (ULONG)(nameLength * sizeof(WCHAR)),
            FriendlyNameAccessMode,
            UiccDataStoreLocation_1);
        if (FAILED(hr))
        {
            EventWriteCellularModemContainer_ErrorDatastore(hr);
        }
        else
        {
            EventWriteCellularModemContainer_CreateFriendlyName(friendlyName);
        }
    }
    return hr;
}

//
// Keeps PIN1 of a card, so that the user does not have to enter it again when
// the modem comes back.
//
HRESULT CCellularModemContainer::Dispatch_SaveUiccPin(BYTE *lineId, ULONG lineIdLength, RILUICCKEYREF keyRef, char *pin)
{
    if (keyRef != RIL_UICCKEYREF_PIN1)
    {
        return E_INVALIDARG;
    }

    auto lines = EmbeddedDispatch_GetAllAvailableLines();
    if (lineIdLength != LineIdLength)
    {
        return E_INVALIDARG;
    }

    CComPtr<ILine> line = GetLine(lineId);
    if (line == nullptr)
    {
        return E_INVALIDARG;
    }

    ULONG slotIndex = 0;
    HRESULT hr = line->GetSlotIndex(&slotIndex);
    if (FAILED(hr))
    {
        return hr;
    }

    for (auto& entry : m_hashUICCs)
    {
        ULONG uiccSlotIndex = (ULONG)-1;

        entry.second->m_uicc->GetSlotIndex(&uiccSlotIndex);
        if (uiccSlotIndex == slotIndex)
        {
            size_t size = strlen(pin) + 1;

            entry.second->m_pin.reset(new char[size]);
            strcpy_s(entry.second->m_pin.get(), size, pin);
            return S_OK;
        }
    }
    return E_FAIL;
}

HRESULT CCellularModemContainer::EmbeddedDispatch_VerifyPinIfCached(IUICCApp *app)
{
    ULONG slotIndex = 0;

    app->GetSlotIndex(&slotIndex);
    for (auto& entry : m_hashUICCs)
    {
        ULONG uiccSlotIndex = 0;

        entry.first->GetSlotIndex(&uiccSlotIndex);
        if (uiccSlotIndex == slotIndex)
        {
            if (entry.second->m_pin == nullptr)
            {
                return E_FAIL;
            }
            app->UnlockPin(this, RIL_UICCKEYREF_PIN1, entry.second->m_pin.get(), 0);
            return S_OK;
        }
    }
    return E_FAIL;
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnUnlockPinCompletion(HRESULT result, LONG64 context)
{
    //
    // VerifyPinIfCached does not wait, it gives no context.
    //
    if (context != 0)
    {
        PinRequest *request = (PinRequest *)context;

        request->Result = result;
        SetEvent(request->Event);
    }
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnChangePinCompletion(HRESULT result, LONG64 context)
{
    PinRequest *request = (PinRequest *)context;

    request->Result = result;
    SetEvent(request->Event);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CCellularModemContainer::OnEnablePinCompletion(HRESULT result, LONG64 context)
{
    PinRequest *request = (PinRequest *)context;

    request->Result = result;
    SetEvent(request->Event);
    return S_OK;
}

HRESULT CCellularModemContainer::EmbeddedDispatch_GetUiccId(
    ULONG slotIndex, BYTE *iccId, ULONG *iccIdLength, bool *found)
{
    *found = false;
    for (auto& entry : m_hashUICCs)
    {
        ULONG uiccSlotIndex = 0;

        entry.first->GetSlotIndex(&uiccSlotIndex);
        if (uiccSlotIndex == slotIndex)
        {
            *found = true;
            return entry.second->GetIccId(iccId, iccIdLength);
        }
    }
    return S_OK;
}

CComPtr<ILine> CCellularModemContainer::GetLine(BYTE const *lineId)
{
    auto lines = EmbeddedDispatch_GetAllAvailableLines();
    BYTE id[LineIdLength] = {};
    ULONG idLength = LineIdLength;

    for (const CComPtr<ILine>& line : lines)
    {
        line->GetId(id, &idLength);
        CELL_ASSERT(idLength == LineIdLength);
        if (memcmp(lineId, id, idLength) == 0)
        {
            return line;
        }
    }
    return nullptr;
}

std::vector<CComPtr<ILine>> const CCellularModemContainer::EmbeddedDispatch_GetAllAvailableLines()
{
    std::vector<CComPtr<ILine>> allLines;

    for (auto& entry : m_hashUICCs)
    {
        std::vector<CComPtr<ILine>> lines = entry.second->GetLines();

        for (ULONG i = 0; i < lines.size(); i++)
        {
            allLines.push_back(lines[i]);
        }
    }
    return allLines;
}

//
// The slot whose lines the executor has.
//
HRESULT CCellularModemContainer::GetUiccSlotIndexForCan(GUID *canId, ULONG *slotIndex)
{
    if (slotIndex == nullptr)
    {
        return E_INVALIDARG;
    }

    for (auto& canContainer : m_vCanContainers)
    {
        CComPtr<ICan> can;
        GUID id;

        if (SUCCEEDED(canContainer->GetCan(&can)) && SUCCEEDED(can->GetId(&id)) && (id == *canId))
        {
            std::vector<CComPtr<ILine>> lines;

            if (SUCCEEDED(canContainer->GetConfiguredLines(lines)) && !lines.empty() &&
                SUCCEEDED(lines[0]->GetSlotIndex(slotIndex)))
            {
                return S_OK;
            }
            break;
        }
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT CCellularModemContainer::GetCardInfoFromSlotIndex(
    ULONG slotIndex, std::unique_ptr<RILUICCCARDINFO, void(__cdecl *)(void *)>& cardInfo, ULONG& cardInfoSize)
{
    for (auto& entry : m_hashUICCs)
    {
        ULONG uiccSlotIndex = (ULONG)-1;

        entry.second->m_uicc->GetSlotIndex(&uiccSlotIndex);
        if (uiccSlotIndex != slotIndex)
        {
            continue;
        }

        std::vector<CComPtr<IUICCApp>> apps;
        ULONGLONG size = 0;

        entry.second->GetUiccApps(apps);
        if (FAILED(ULongLongMult(apps.size(), sizeof(RILUICCAPPINFO), &size)) ||
            FAILED(ULongLongAdd(size, FIELD_OFFSET(RILUICCCARDINFO, AppInfo), &size)) ||
            FAILED(ULongLongToULong(size, &cardInfoSize)))
        {
            return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        }

        std::unique_ptr<RILUICCCARDINFO, void(__cdecl *)(void *)> info(
            (RILUICCCARDINFO *)WwanMemAlloc((ULONG)size), WwanMemFree);
        if (info == nullptr)
        {
            return E_OUTOFMEMORY;
        }

        info->cbSize = cardInfoSize;
        info->dwNumApps = (ULONG)apps.size();
        info->fIsVirtualCard = entry.second->m_isVirtualCard;
        info->dwParams = RIL_PARAM_CARDINFO_ISVIRTUAL | RIL_PARAM_CARDINFO_NUMAPPS;

        ULONG iccIdLength = sizeof(info->IccId);
        if (SUCCEEDED(entry.second->GetIccId(info->IccId, &iccIdLength)))
        {
            info->dwParams |= RIL_PARAM_CARDINFO_ICCID;
        }
        if (info->dwNumApps != 0)
        {
            info->dwParams |= RIL_PARAM_CARDINFO_APPINFO;
        }

        for (ULONG i = 0; i < apps.size(); i++)
        {
            RILUICCAPPINFO& appInfo = info->AppInfo[i];
            BYTE appId[33];

            appInfo.cbSize = sizeof(appInfo);
            appInfo.dwAppIdLength = sizeof(appId);
            if (SUCCEEDED(apps[i]->GetAppId(appId, &appInfo.dwAppIdLength)))
            {
                appInfo.dwParams |= RIL_PARAM_UICCAPPINFO_APPIDLENGTH | RIL_PARAM_UICCAPPINFO_APPID;
                memcpy_s(appInfo.bAppId, sizeof(appInfo.bAppId), appId, sizeof(appInfo.bAppId));
            }
            if (SUCCEEDED(apps[i]->GetUiccAppHandle((ULONG *)&appInfo.hUiccApp)))
            {
                appInfo.dwParams |= RIL_PARAM_UICCAPPINFO_HUICCAPP;
            }
            if (SUCCEEDED(apps[i]->GetType(&appInfo.dwUiccAppType)))
            {
                appInfo.dwParams |= RIL_PARAM_UICCAPPINFO_APPTYPE;
            }
        }
        cardInfo = std::move(info);
        return S_OK;
    }
    return E_FAIL;
}
