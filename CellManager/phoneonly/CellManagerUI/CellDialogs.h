/*++

Module Name:

    CellDialogs.h

Abstract:

    Original CellManagerUI prompts from build 18362. The display owner
    supplies the module with the string resources and serializes calls on
    the display thread. The model performs no live activation.

--*/

#pragma once

#include <windows.h>
#include <string>
#include <list>

namespace PhoneDialogs
{
enum class Action
{
    Reply,
    CellularSettings,
    EmergencyDialer
};

struct Button
{
    std::wstring Text;
    std::wstring Arguments;
    Action Kind = Action::Reply;
};

struct Dialog
{
    GUID Modem = {};
    DWORD Requested = 0;     // CellManagerArdType in include/CellularTypes.idl
    DWORD Stored = 0;        // CCellARD value used in the original activation text
    std::wstring Title;
    std::wstring Body;
    Button Buttons[2];
    unsigned Count = 0;
};

//
// Copies the resource strings and inserts. On failure the caller keeps
// the previous contents of the dialog.
//
HRESULT CreateCellDialog(
    HMODULE resources,
    DWORD type,
    PCWSTR first,
    PCWSTR second,
    REFGUID modem,
    Dialog& output);

struct Selection
{
    GUID Modem;
    DWORD Requested;
    DWORD Stored;
    LONG64 Context;
    unsigned ButtonIndex;
    Action Kind;
};

struct Display
{
    //
    // The display can close synchronously. Copy any information needed
    // after Show returns.
    //
    virtual HRESULT Show(ULONGLONG id, const Dialog& dialog) = 0;
    virtual HRESULT Dismiss(ULONGLONG id) = 0;
    virtual ~Display() = default;
};

//
// One owner per display lifetime. An ID is local to this object and is never a
// credential or a replacement for an authenticated interprocess reply channel.
//
class DialogOwner
{
public:
    explicit DialogOwner(Display& display) :
        m_display(display)
    {
    }

    DialogOwner(const DialogOwner&) = delete;
    DialogOwner& operator=(const DialogOwner&) = delete;
    ~DialogOwner();

    HRESULT Launch(const Dialog& dialog, LONG64 context, ULONGLONG& id);
    HRESULT ShellReady(bool ready);
    HRESULT Dismiss(ULONGLONG id);
    HRESULT Closed(ULONGLONG id);
    HRESULT Select(ULONGLONG id, unsigned index, Selection& result);
    void Stop();

private:
    struct Pending
    {
        ULONGLONG Id;
        LONG64 Context;
        bool Visible;
        Dialog Item;
    };

    using Entries = std::list<Pending>;

    Entries::iterator Find(ULONGLONG id);
    HRESULT Present(Entries::iterator it);

    Display& m_display;
    Entries m_pending;
    ULONGLONG m_last = 0;
    bool m_ready = false;
    bool m_stopped = false;
};
}
