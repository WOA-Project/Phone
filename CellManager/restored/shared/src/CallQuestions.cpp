/*++

Module Name:

    CallQuestions.cpp

Abstract:

    The questions of CallProgress that belong to commands the service does not have any more: the
    charges of a video call, the number of the voicemail, and the end of the emergency callback
    mode. Cases 15, 42 and 69 of _ShowActionDialog, and _ShowVideoCallChargesPrompt.

    Not the same as in the original: the audio service was told of the emergency callback mode.
    The interface for it has a new id in every version of Windows.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallProgress.h"
#include <shlwapi.h>

namespace
{
enum TextId : UINT
{
    TextVoicemailName = 10060,
    TextVoicemailTitle = 10065,
    TextCall = 10067,
    TextVoicemailQuestion = 10070,
    TextFailed = 10073,
    TextOk = 10091,
    TextCancel = 10092,
    TextNumberNotSaved = 10093,
    TextEmergencyMode = 10094,
    TextEmergencyModeHint = 10095,
    TextEndMode = 10096,
    TextEmergencyCall = 10097,
    TextVideoCancel = 50033,
    TextCharges = 50034,
    TextChargesHint = 50035,
    TextDontShowAgain = 50036,
    TextVideo = 50038
};

const size_t MaximumNumber = 32;

//
// _GetRegistryLocalizedStringWithResource: a text of the operator, which can be one of a file
//
std::wstring OwnText(PCWSTR name, UINT fallback)
{
    std::wstring text = ReadPhoneText(SettingsKey, name);
    if (!text.empty() && (text[0] == L'@'))
    {
        WCHAR loaded[1024];
        text = SUCCEEDED(SHLoadIndirectString(text.c_str(), loaded, ARRAYSIZE(loaded), nullptr)) ? loaded : L"";
    }
    return text.empty() ? PhoneText(fallback) : text;
}
}

bool CallProgress::StartPrompt()
{
    Lock lock(m_lock);
    const bool start = !m_prompt && !m_stopped;
    m_prompt = m_prompt || start;
    return start;
}

void CallProgress::EndPrompt()
{
    Lock lock(m_lock);
    m_prompt = false;
}

void CallProgress::OnRequestFailed(const GUID& line, DWORD error)
try
{
    ProcessError(line, error);
}
catch (const std::exception&)
{
}

void CallProgress::AskVideoCharges(std::function<void(bool)> agreed)
{
    RunLater([self = Reference<CallProgress>(this), agreed = std::move(agreed)] { self.Object->AskCharges(agreed); });
}

void CallProgress::AskCharges(const std::function<void(bool)>& agreed)
{
    NoticeText text;
    text.Title = OwnText(L"VideoCallingChargesTitle", TextCharges);
    text.Text = OwnText(L"VideoCallingChargesMessage", TextChargesHint);
    text.CheckBox = PhoneText(TextDontShowAgain);
    text.Buttons[0] = PhoneText(TextVideo);
    text.Buttons[1] = PhoneText(TextVideoCancel);
    if (!StartPrompt())
    {
        return;
    }
    NoticeAnswer answer;
    const HRESULT hr = Ask(text, answer);
    EndPrompt();
    if (SUCCEEDED(hr) && (answer.Button == 0))
    {
        agreed(answer.Checked);
    }
}

void CallProgress::AskVoicemailNumber(std::function<HRESULT(PCWSTR)> save, std::function<void(PCWSTR, PCWSTR)> dial)
{
    RunLater([self = Reference<CallProgress>(this), save = std::move(save), dial = std::move(dial)] {
        self.Object->AskVoicemail(save, dial);
    });
}

void CallProgress::AskVoicemail(const std::function<HRESULT(PCWSTR)>& save,
                                const std::function<void(PCWSTR, PCWSTR)>& dial)
{
    NoticeText text;
    text.Title = PhoneText(TextVoicemailTitle);
    text.Text = PhoneText(TextVoicemailQuestion);
    text.Buttons[0] = PhoneText(TextCall);
    text.Buttons[1] = PhoneText(TextCancel);
    text.Input = true;
    NoticeAnswer answer;
    if (FAILED(Ask(text, answer)) || (answer.Button != 0) || answer.Input.empty())
    {
        return;
    }

    const std::wstring number = answer.Input.substr(0, MaximumNumber);
    if (SUCCEEDED(save(number.c_str())))
    {
        dial(number.c_str(), PhoneText(TextVoicemailName).c_str());
        return;
    }
    NoticeText failed;
    failed.Title = PhoneText(TextFailed);
    failed.Text = PhoneText(TextNumberNotSaved);
    failed.Buttons[0] = PhoneText(TextOk);
    Ask(failed, answer);
}

void CallProgress::AskEmergencyMode(std::function<void()> exit, std::function<void()> dial)
{
    RunLater([self = Reference<CallProgress>(this), exit = std::move(exit), dial = std::move(dial)] {
        self.Object->AskEmergency(exit, dial);
    });
}

void CallProgress::AskEmergency(const std::function<void()>& exit, const std::function<void()>& dial)
{
    NoticeText text;
    text.Title = PhoneText(TextEmergencyMode);
    text.Text = PhoneText(TextEmergencyModeHint);
    text.Buttons[0] = PhoneText(TextEmergencyCall);
    text.Buttons[1] = PhoneText(TextEndMode);
    NoticeAnswer answer;
    if (SUCCEEDED(Ask(text, answer, &m_emergencyMode)))
    {
        (answer.Button == 0) ? dial() : exit();
    }
}

void CallProgress::OnEmergencyModeEnd()
{
    Lock lock(m_lock);
    if (m_emergencyMode != nullptr)
    {
        m_emergencyMode->Dismiss();
    }
}
