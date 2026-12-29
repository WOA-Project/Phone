/*++

Module Name:

    CellManagerUi.h

Abstract:

    What CellManagerUI.dll offers to CellManager: the dialogs (ARD) shown to the
    user, and what the edition of the phone supports. The DLL is not part of the
    desktop editions; creating its objects simply fails there.

    Only the methods CellManager calls are known. Their names are descriptive,
    their order is that of the calls.

--*/

#pragma once

//
// The user pressed a button of the dialog.
//
#define CELLMANAGER_UI_DISMISS_BUTTON 1

//
// How a dialog was closed.
//
struct CellManagerUiDismissInfo
{
    DWORD dwReason;     // 0x00: 1 if the user pressed a button
    DWORD dwButton;     // 0x04: which one, counted from 0
};
static_assert(sizeof(CellManagerUiDismissInfo) == 8, "CellManagerUiDismissInfo");

//
// Dialogs the callers have no name for in CellManagerArdType.
//

//
// One dialog.
//
struct ICellManagerArd : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Show(ICellManagerArdCallback *callback, LONG64 context) = 0;
    virtual HRESULT STDMETHODCALLTYPE Dismiss(void) = 0;
};

//
// Makes a dialog. The two strings are inserted in its text and may be null.
//
struct __declspec(uuid("384e466c-925a-48fe-8669-bcae6785c0e5")) ICellManagerUiFactory : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE CreateArd(
        CellManagerArdType type, PCWSTR text1, PCWSTR text2, GUID modemId, ICellManagerArd **ard) = 0;
};

//
// Whether the edition has a feature. The meaning of the numbers is taken from
// the names of a SIM they choose.
//
enum CellManagerProductFeature : int
{
    CellManagerProductFeature_1 = 1,
    CellManagerProductFeature_3 = 3
};

struct __declspec(uuid("05f7b7c2-8f62-49b2-9a5d-f63cfa4ba5cb")) ICellManagerProductFeatures : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE IsFeatureEnabled(CellManagerProductFeature feature, BOOL *enabled) = 0;
};
