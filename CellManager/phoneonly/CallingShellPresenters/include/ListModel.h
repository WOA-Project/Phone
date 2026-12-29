/*++

Module Name:

    ListModel.h

Abstract:

    A list of the call progress window whose entries have a number besides the text. Otherwise it is the
    list of ListPicker.h.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include "ListPicker.h"
#include "Text.h"

//
// Hands out one number after the other, 0 after the last one. Object of slice 4, table 18007b8b8, made
// by 180051fb0.
//
struct __declspec(uuid("b24bdc3d-a16e-4034-9fce-cb6b167dadbd")) __declspec(novtable) INumberSequence : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetNext(DWORD *number) = 0;                               //  3  1800521a0
};
HRESULT CreateNumberSequence(const DWORD *numbers, size_t count, INumberSequence **sequence);   // 180051fb0

//
// Object 180019868, table 180079690
//
struct __declspec(uuid("861b5f5a-a21f-4816-97c5-6aa805ee9a3e")) __declspec(novtable) IListModel : IUnknown
{
    //
    // The original took two vectors. There has to be a number for each text.
    //
    virtual HRESULT STDMETHODCALLTYPE Show(const TextList *items, const DWORD *numbers, size_t count) = 0; //  3  180018530
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  4  1800187f0
    virtual BOOL STDMETHODCALLTYPE IsShown() = 0;                                               //  5  180009980
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IListPickerEvents *events) = 0;                 //  6  1800188a0
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IListPickerEvents *events) = 0;              //  7  1800189b0
};

//
// What the page binds to: offset 8 of the object, table 180079640
//
struct __declspec(novtable) IListModelPage : IUnknown
{
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  3  180009be0
    virtual HRESULT STDMETHODCALLTYPE GetItems(ITextSequence **items, INumberSequence **numbers) = 0; //  4  180018ac0
    virtual HRESULT STDMETHODCALLTYPE Select(UINT index) = 0;                                   //  5  180018db0
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IPickerPageEvents *events) = 0;                 //  6  180018f20
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IPickerPageEvents *events) = 0;              //  7  180019030
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           //  8  18000a1e0
};

HRESULT CreateListModel(IListModel **model);                                                    // 180018198

//
// The second interface of the same object, without a new reference
//
IListModelPage *GetListModelPage(IListModel *model);
