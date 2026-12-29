/*++

Module Name:

    QuietHours.h

Abstract:

    Do not disturb for calls. While it is on, a call only rings if the settings of the user let it
    through. All others are rejected and end up as missed calls. The package 19564-MessageUpkeep
    uses the lower half for messages.

    Two parts of Windows are gone:

    - CallsAssistantMode of PhoneService.dll asked for each call. 25227 dropped it: QuietHours.
    - TelephonyQuietHoursSettingsImpl of QuietHours.dll had the answer. 28020 still has it, 29617
      only has the empty class: QuietHoursRules. The settings themselves stayed.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "Object.h"
#include <atomic>
#include <string>
#include <wrl/client.h>

class WorkQueue;
struct ContactId;

//
// QuietHours.dll. Methods that are not used have no arguments. Texts and lists are freed with
// CoTaskMemFree.
//
enum QuietHoursSetting
{
    QuietHoursAllCalls = 0,
    QuietHoursAllMessages = 1,
    QuietHoursNoPinnedContacts = 3, // set: the pinned contacts do not get through. Name not known
    QuietHoursRepeatedCalls = 4
};

enum QuietMomentMode
{
    QuietMomentEmergency = 4
};

struct QuietHoursProfile : IUnknown
{
    virtual void Reserved3() = 0;
    virtual void Reserved4() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSetting(int setting, BOOL *enabled) = 0; // 5
    virtual void Reserved6() = 0;
    virtual void Reserved7() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAllowedContacts(UINT *count, PWSTR **contacts) = 0; // 8
};

struct QuietMoment : IUnknown
{
    virtual void Reserved3() = 0;
    virtual void Reserved4() = 0;
    virtual void Reserved5() = 0;
    virtual void Reserved6() = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsApplicable(BOOL applicable) = 0; // 7
};

struct QuietMomentsManager : IUnknown
{
    virtual void Reserved3() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetQuietMoment(int mode, QuietMoment **moment) = 0; // 4
};

struct QuietHoursPinnedContacts : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetPinnedContactList(UINT *count, PWSTR **contacts) = 0; // 3
};

struct __declspec(uuid("6bff4732-81ec-4ffb-ae67-b6c1bc29631f")) QuietHoursSettings : IUnknown
{
    virtual void Reserved3() = 0;
    virtual void Reserved4() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProfile(PCWSTR id, QuietHoursProfile **profile) = 0; // 5
    virtual void Reserved6() = 0;
    virtual void Reserved7() = 0;
    virtual HRESULT STDMETHODCALLTYPE get_QuietMomentsManager(QuietMomentsManager **manager) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE get_OffProfileId(PWSTR *id) = 0;                            // 9
    virtual void Reserved10() = 0;
    virtual void Reserved11() = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActiveProfile(PWSTR *id) = 0;                       // 12
    virtual HRESULT STDMETHODCALLTYPE get_PinnedContacts(QuietHoursPinnedContacts **list) = 0; // 13
};

struct __declspec(uuid("aba357ca-6168-4a87-aaff-2aab23b70db2")) TelephonyQuietHours : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE ShouldAllowAllCalls(BOOL *allowed) = 0;                                // 3
    virtual HRESULT STDMETHODCALLTYPE ShouldAllowAllMessages(BOOL *allowed) = 0;                             // 4
    virtual HRESULT STDMETHODCALLTYPE ShouldAllowCall(PCWSTR contact, PCWSTR number, BOOL *allowed) = 0;     // 5
    virtual HRESULT STDMETHODCALLTYPE ShouldAllowMessage(PCWSTR contact, PCWSTR number, BOOL *allowed) = 0;  // 6
    virtual HRESULT STDMETHODCALLTYPE ShouldAllowVoipCall(PCWSTR contact, BOOL *allowed) = 0;                // 7
    virtual HRESULT STDMETHODCALLTYPE EnterEmergencyMode() = 0;                                              // 8
};

const CLSID CLSID_QuietHoursSettings = {
    0xf53321fa, 0x34f8, 0x4b7f, {0xb9, 0xa3, 0x36, 0x18, 0x77, 0xcb, 0x94, 0xcf}};
const CLSID CLSID_TelephonyQuietHours = {
    0xdf573df3, 0xea14, 0x49e1, {0xa5, 0x1a, 0x9d, 0x7b, 0x79, 0x4b, 0x85, 0x18}};

//
// QuietHoursAccess.cpp
//
using QuietHoursCallback = void (*)(void *context);

HRESULT WatchQuietHours(QuietHoursCallback callback, void *context, void **watch); // calls once at the start
void UnwatchQuietHours(void *watch);                                               // waits for the callback
HRESULT OpenQuietHoursObject(REFCLSID classId, REFIID iid, void **object); // that of the signed-in user
bool GetQuietHoursOverride(DWORD& value);                                  // AssistantModeOverride
HRESULT GetContactText(const ContactId& contact, std::wstring& text);
bool IsSameCaller(PCWSTR first, PCWSTR second);

//
// QuietHoursRules.cpp
//
HRESULT CreateQuietHoursRules(QuietHoursSettings *settings, TelephonyQuietHours **rules);

//
// Asks the object of Windows, and QuietHoursRules on builds where that is empty.
//
template <class Function>
HRESULT AskQuietHours(Function&& function)
{
    Microsoft::WRL::ComPtr<TelephonyQuietHours> object;
    HRESULT hr = OpenQuietHoursObject(CLSID_TelephonyQuietHours, __uuidof(TelephonyQuietHours),
                                      reinterpret_cast<void **>(object.GetAddressOf()));
    if (SUCCEEDED(hr))
    {
        hr = function(object.Get());
    }
    if ((hr != E_NOTIMPL) && (hr != REGDB_E_CLASSNOTREG))
    {
        return hr;
    }

    Microsoft::WRL::ComPtr<QuietHoursSettings> settings;
    hr = OpenQuietHoursObject(CLSID_QuietHoursSettings, __uuidof(QuietHoursSettings),
                              reinterpret_cast<void **>(settings.GetAddressOf()));
    if (SUCCEEDED(hr))
    {
        hr = CreateQuietHoursRules(settings.Get(), object.ReleaseAndGetAddressOf());
    }
    return SUCCEEDED(hr) ? function(object.Get()) : hr;
}

class QuietHours : public Object<IUnknown>
{
    WorkQueue *const m_queue;
    void *m_watch = nullptr;
    std::atomic<bool> m_allowsAll{true}; // until the settings are known
    std::atomic<bool> m_stopped{false};

    ~QuietHours();

    void ReadSettings();
    static void OnSettingsChanged(void *context);

public:
    QuietHours();
    HRESULT Start();
    void Shutdown();

    bool IsOn() const;
    bool AllowsCall(const ContactId *contact, PCWSTR number); // waits. contact is null: there is none
    void EnterEmergencyMode();
};
