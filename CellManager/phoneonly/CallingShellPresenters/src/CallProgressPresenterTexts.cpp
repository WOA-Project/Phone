/*++

Module Name:

    CallProgressPresenterTexts.cpp

Abstract:

    The window of a call in progress: the texts about the call, and what is only there with a text

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "CallProgressPresenterObject.h"
#include "ResourceText.h"

using namespace Microsoft::WRL;

namespace
{
const size_t NumberLength = 64;

//
// GetAudioCodec(): 3 is voice over LTE, the others have a text in the settings of the SIM
//
const DWORD CodecVoLTE = 3;
const DWORD CodecEVRC = 7;
const DWORD CodecEVRCB = 8;
const DWORD CodecEVRCNW = 9;
const DWORD CodecEVRCWB = 10;
const DWORD CodecEVSFB = 11;
const DWORD CodecEVSNB = 12;
const DWORD CodecEVSSWB = 13;
const DWORD CodecEVSWB = 14;
const DWORD CodecGSMEFR = 15;
const DWORD CodecGSMFR = 16;
const DWORD CodecGSMHR = 17;
const DWORD CodecQCELP13K = 18;
const size_t MaxQualityLength = 10;

const DWORD RealTimeTextFromOtherSide = 3;

//
// The number for a line of text that may run from right to left
//
HRESULT FormatNumber(const Text &number, Text *text)
{
    if (!text->Reserve(NumberLength))
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = GetDisplayNumberWithLeftToRightMarker(number.Get(), text->Buffer(), text->Capacity());
    text->ReleaseBuffer();
    return hr;
}

HRESULT CombineTexts(const Text &branding, const Text &quality, Text *combined)
{
    Text format;
    HRESULT hr = LoadResourceText(L"IDS_COMBINED_BRANDINGTEXT", &format);
    if (FAILED(hr))
    {
        return hr;
    }

    PWSTR message = nullptr;
    DWORD_PTR arguments[] = { reinterpret_cast<DWORD_PTR>(branding.Get()), reinterpret_cast<DWORD_PTR>(quality.Get()) };
    DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_STRING |
                                      FORMAT_MESSAGE_ARGUMENT_ARRAY,
                                  format.Get(), 0, 0, reinterpret_cast<PWSTR>(&message), 0,
                                  reinterpret_cast<va_list *>(arguments));
    if (length == 0)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    hr = combined->Assign(message) ? S_OK : E_OUTOFMEMORY;
    LocalFree(message);
    return hr;
}

//
// The name of the resource for a state. Null if there is no text, or if it needs the name of the caller.
//
PCWSTR GetEndText(PhoneCallEndReason reason)
{
    switch (static_cast<DWORD>(reason))
    {
    case CallProgressReasonBusy:
        return L"IDS_CALLSTATEREASON_BUSY";
    case CallProgressReasonCongestion:
    case CallProgressReasonCongestion2:
        return L"IDS_CALLSTATEREASON_CONGESTION";
    case CallProgressReasonDropped:
        return L"IDS_CALLSTATEREASON_CALLDROPPED";
    default:
        return L"IDS_CALLSTATE_ENDED";
    }
}
}

HRESULT CallProgressPresenter::CopyCallText(HRESULT (STDMETHODCALLTYPE ICallInfoItem::*getter)(Text *), HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text value;
    HRESULT hr = (m_call.Get()->*getter)(&value);
    return FAILED(hr) ? hr : value.CopyTo(text);
}

IFACEMETHODIMP CallProgressPresenter::GetCallStateDescription(HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text name;
    HRESULT hr = m_call->GetDisplayName(&name);
    if (FAILED(hr))
    {
        return hr;
    }

    CallStateInfo info;
    info.IsRemotelyHeld = m_call->IsRemotelyHeld();
    info.IsVideoInterrupted = IsVideoInterrupted();
    info.IsSpeakerOn = m_call->CanTurnSpeakerOff();
    info.IsMuted = m_call->CanUnmute();
    info.IsEndRequested = m_call->IsEndRequested();
    info.RealTimeText = m_call->GetRealTimeTextState();
    info.Transfer = m_call->GetTransferState();
    info.EndReason = m_call->GetEndReason();
    info.State = m_call->GetState();
    info.Quality = m_lowQuality;
    info.Transition = m_transitionText;
    info.Name = &name;

    Text description;
    hr = DescribeCallState(info, &description);
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // BUG in the original: the text for a request of real-time text depends on the real-time text state,
    // but the request is accepted when the transfer of the call has failed, which is another field with
    // the same number 3.
    //
    if (m_call->GetTransferState() == TransferStateFailed && !m_isRealTimeTextAccepted)
    {
        hr = m_call->AcceptRealTimeText();
        if (FAILED(hr))
        {
            return hr;
        }
        m_isRealTimeTextAccepted = TRUE;
    }
    else if (m_call->GetTransferState() != TransferStateFailed && m_isRealTimeTextAccepted)
    {
        m_isRealTimeTextAccepted = FALSE;
    }
    return description.CopyTo(text);
}

HRESULT CallProgressPresenter::DescribeCallState(const CallStateInfo &info, Text *text)
{
    PCWSTR name = nullptr;
    text->Clear();

    if (info.State == CallStateEnded)
    {
        name = info.Transfer == TransferStateSuccessful ? nullptr : GetEndText(info.EndReason);
    }
    else if (info.IsEndRequested)
    {
        name = L"IDS_CALLSTATE_ENDING";
    }
    else if (info.State == CallStateHeld)
    {
        name = info.IsRemotelyHeld ? L"IDS_CALLSTATE_HOLDBOTHPARTY" : L"IDS_CALLSTATE_ONHOLD";
    }
    else if (info.IsRemotelyHeld)
    {
        name = L"IDS_CALLSTATE_HELDREMOTELY";
    }
    else if (info.State == CallStateDialing)
    {
        name = L"IDS_CALLSTATE_DIALING";
    }
    else if (info.State == CallStateActive || info.State == CallStateNone)
    {
        if (info.IsVideoInterrupted)
        {
            name = L"IDS_AUDIOVIDEOCALL_PRECONDITION";
        }
        else if (info.Quality == LowQuality::Warning)
        {
            name = L"IDS_VIDEOCALL_LOW_QUALITY_WARNING";
        }
        else if (info.Quality == LowQuality::DropVideo)
        {
            name = L"IDS_VIDEOCALL_LOW_QUALITY_DROP_VIDEO";
        }
        else if (info.Transition == TransitionText::Requested)
        {
            name = L"IDS_VIDEOCALL_OUTGOING_REQUEST";
        }
        else if (info.Transition == TransitionText::Declined)
        {
            Text format;
            HRESULT hr = LoadResourceText(L"IDS_VIDEOCALL_UPGRADE_DECLINED_FORMAT", &format);
            if (SUCCEEDED(hr))
            {
                hr = text->Format(format.Get(), info.Name->Get());
            }
            if (FAILED(hr))
            {
                return hr;
            }
        }
        else if (info.Transition == TransitionText::TimedOut)
        {
            name = L"IDS_VIDEOCALL_UPGRADE_TIMEOUT";
        }
        else if (info.Transition == TransitionText::Failed)
        {
            name = L"IDS_VIDEOCALL_UPGRADE_FAILED";
        }
        else if (info.Transition != TransitionText::None)
        {
            Expect(false);
        }
        else if (info.IsMuted)
        {
            name = L"IDS_MUTED";
        }
        else if (info.IsSpeakerOn)
        {
            name = L"IDS_SPEAKERON";
        }
    }

    if (name != nullptr)
    {
        HRESULT hr = LoadResourceText(name, text);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (info.RealTimeText == RealTimeTextFromOtherSide)
    {
        return LoadResourceText(L"IDS_REMOTEREALTIMETEXT_UPGRADE", text);
    }
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::GetCallTransferStateDescription(HSTRING *text)
{
    ScopedLock lock(m_lock);
    switch (m_call->GetTransferState())
    {
    case TransferStateNone:
        return S_OK;
    case TransferStateTransferring:
        return LoadResourceText(L"IDS_CALLTRANSFER_STATE_TRANSFERRING", text);
    case TransferStateSuccessful:
        return LoadResourceText(L"IDS_CALLTRANSFER_STATE_SUCCESSFUL", text);
    case TransferStateFailed:
        return LoadResourceText(L"IDS_CALLTRANSFER_STATE_FAILED", text);
    default:
        Expect(false);
        return S_OK;
    }
}

IFACEMETHODIMP CallProgressPresenter::GetCallDuration(HSTRING *duration)
{
    ScopedLock lock(m_lock);
    FILETIME start = {};
    HRESULT hr = m_call->GetStartTime(&start);
    if (FAILED(hr))
    {
        return hr;
    }
    FILETIME end = {};
    hr = m_call->GetEndTime(&end);
    if (FAILED(hr))
    {
        return hr;
    }
    Text text;
    hr = FormatDuration(&start, &end, &text);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!m_call->CanPauseRecording())
    {
        return text.CopyTo(duration);
    }

    Text format;
    hr = LoadResourceText(L"IDS_RECORDING_MINIMIZED_STATE", &format);
    if (FAILED(hr))
    {
        return hr;
    }
    Text recording;
    hr = recording.Format(format.Get(), text.Get());
    return FAILED(hr) ? hr : recording.CopyTo(duration);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsCallDurationVisible()
{
    ScopedLock lock(m_lock);
    HSTRING duration = nullptr;
    GetCallDuration(&duration);
    BOOL isVisible = m_call->GetState() != CallStateDialing && !WindowsIsStringEmpty(duration);
    WindowsDeleteString(duration);
    return isVisible;
}

IFACEMETHODIMP CallProgressPresenter::GetCallIdentifier(HSTRING *text)
{
    return CopyCallText(&ICallInfoItem::GetDisplayName, text);
}

IFACEMETHODIMP CallProgressPresenter::GetPhoneNumber(HSTRING *text)
{
    Text number;
    HRESULT hr = GetNumberText(&number, nullptr);
    return FAILED(hr) ? hr : number.CopyTo(text);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsPhoneNumberVisible()
{
    BOOL isVisible = FALSE;
    GetNumberText(nullptr, &isVisible);
    return isVisible;
}

//
// What stands below the name: the number if the name is not already the number, or why there is none,
// or the place it belongs to. Each result may be null.
//
HRESULT CallProgressPresenter::GetNumberText(Text *text, BOOL *isVisible)
{
    ScopedLock lock(m_lock);
    Text number;
    HRESULT hr = m_call->GetNumber(&number);
    if (FAILED(hr))
    {
        return hr;
    }
    Text hiddenCallerText;
    hr = m_call->GetHiddenCallerText(&hiddenCallerText);
    if (FAILED(hr))
    {
        return hr;
    }

    Text shown;
    if (!number.IsEmpty() && (m_call->IsForwarded() || !m_call->IsNameFromNumber()))
    {
        hr = FormatNumber(number, &shown);
    }
    else if (m_call->IsForwarded() && !hiddenCallerText.IsEmpty())
    {
        hr = shown.Assign(hiddenCallerText) ? S_OK : E_OUTOFMEMORY;
    }
    else
    {
        hr = m_call->GetNumberLocation(&shown);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    if (text != nullptr && !text->Assign(shown))
    {
        return E_OUTOFMEMORY;
    }
    if (isVisible != nullptr)
    {
        *isVisible = !(m_hideVoicemailNumber && m_call->HasFlagBit14()) && !shown.IsEmpty();
    }
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::GetMethodDescription(HSTRING *text)
{
    return CopyCallText(&ICallInfoItem::GetNumberLabel, text);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsMethodDescriptionVisible()
{
    ScopedLock lock(m_lock);
    Text label;
    m_call->GetNumberLabel(&label);
    return !label.IsEmpty() && !HasForwardNumber();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsNumberMethodSeparatorVisible()
{
    return IsPhoneNumberVisible() && IsMethodDescriptionVisible();
}

IFACEMETHODIMP CallProgressPresenter::GetConferenceMemberIdentifiers(HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text identifiers;
    if (m_call->IsNetworkConference())
    {
        HRESULT hr = LoadResourceText(L"IDS_CONFERENCE_CALLNAME", &identifiers);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else
    {
        Text separator;
        HRESULT hr = LoadResourceText(L"IDS_LIST_SEPARATOR", &separator);
        if (FAILED(hr))
        {
            return hr;
        }
        TextList names;
        m_call->GetParticipants(&names, nullptr, nullptr);
        for (const TextList::Node *node = names.First(); node != nullptr; node = node->Next)
        {
            if (node != names.First() && !identifiers.Append(separator.Get(), separator.Length()))
            {
                return E_OUTOFMEMORY;
            }
            if (!identifiers.Append(node->Value.Get(), node->Value.Length()))
            {
                return E_OUTOFMEMORY;
            }
        }
    }
    return identifiers.CopyTo(text);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::AreConferenceMemberIdentifiersVisible()
{
    ScopedLock lock(m_lock);
    return m_call->IsConference();
}

//
// text is not touched if the call was not forwarded
//
IFACEMETHODIMP CallProgressPresenter::GetForwardNumber(HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text number;
    HRESULT hr = m_call->GetForwardedFrom(&number);
    if (FAILED(hr))
    {
        return hr;
    }
    if (number.IsEmpty())
    {
        return S_OK;
    }
    Text formatted;
    hr = FormatNumber(number, &formatted);
    return FAILED(hr) ? hr : formatted.CopyTo(text);
}

BOOL CallProgressPresenter::HasForwardNumber()
{
    HSTRING number = nullptr;
    GetForwardNumber(&number);
    BOOL hasNumber = !WindowsIsStringEmpty(number);
    WindowsDeleteString(number);
    return hasNumber;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsForwardIndicatorVisible()
{
    ScopedLock lock(m_lock);
    return m_call->IsForwarded();
}

IFACEMETHODIMP CallProgressPresenter::GetOperatorBrandingText(HSTRING *text)
{
    ScopedLock lock(m_lock);
    Text branding;
    HRESULT hr = m_call->GetBrandingText(&branding);
    if (FAILED(hr))
    {
        return hr;
    }
    Text quality;
    hr = GetQualityText(&quality);
    if (FAILED(hr))
    {
        return hr;
    }

    if (quality.IsEmpty())
    {
        return branding.CopyTo(text);
    }
    if (branding.IsEmpty())
    {
        return quality.CopyTo(text);
    }
    Text combined;
    hr = CombineTexts(branding, quality, &combined);
    return FAILED(hr) ? hr : combined.CopyTo(text);
}

//
// The name of the audio codec, if the provider wants it to be shown. A codec that should have a text
// and has none is an error, and then the name of the operator is not shown either, as in the original.
//
HRESULT CallProgressPresenter::GetQualityText(Text *text)
{
    DWORD codec = 0;
    HRESULT hr = m_call->GetAudioCodec(&codec);
    if (FAILED(hr))
    {
        return hr;
    }

    TextSettingWithoutDefault *setting = nullptr;
    if (codec == CodecVoLTE)
    {
        setting = &m_settings->VoLTEAudioQualityString;
    }
    else if (m_simSettings != nullptr)
    {
        switch (codec)
        {
        case CodecEVRC:
            setting = &m_simSettings->EVRCAudioQualityString;
            break;
        case CodecEVRCB:
            setting = &m_simSettings->EVRCBAudioQualityString;
            break;
        case CodecEVRCNW:
            setting = &m_simSettings->EVRCNWAudioQualityString;
            break;
        case CodecEVRCWB:
            setting = &m_simSettings->EVRCWBAudioQualityString;
            break;
        case CodecEVSFB:
            setting = &m_simSettings->EVSFBAudioQualityString;
            break;
        case CodecEVSNB:
            setting = &m_simSettings->EVSNBAudioQualityString;
            break;
        case CodecEVSSWB:
            setting = &m_simSettings->EVSSWBAudioQualityString;
            break;
        case CodecEVSWB:
            setting = &m_simSettings->EVSWBAudioQualityString;
            break;
        case CodecGSMEFR:
            setting = &m_simSettings->GSMEFRAudioQualityString;
            break;
        case CodecGSMFR:
            setting = &m_simSettings->GSMFRAudioQualityString;
            break;
        case CodecGSMHR:
            setting = &m_simSettings->GSMHRAudioQualityString;
            break;
        case CodecQCELP13K:
            setting = &m_simSettings->QCELP13KAudioQualityString;
            break;
        }
    }
    if (setting == nullptr)
    {
        return S_OK;
    }

    Text quality;
    hr = GetTextSetting(*setting, &quality);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!quality.IsEmpty() && quality.Length() <= MaxQualityLength && !text->Assign(quality))
    {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsOperatorBrandingTextVisible()
{
    if (m_transitionText != TransitionText::None)
    {
        return FALSE;
    }
    HSTRING text = nullptr;
    GetOperatorBrandingText(&text);
    BOOL isVisible = !WindowsIsStringEmpty(text);
    WindowsDeleteString(text);
    return isVisible;
}

IFACEMETHODIMP CallProgressPresenter::GetReminderText(HSTRING *text)
{
    return CopyCallText(&ICallInfoItem::GetText3844, text);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsReminderPanelVisible()
{
    ScopedLock lock(m_lock);
    Text text;
    return SUCCEEDED(m_call->GetText3844(&text)) && !text.IsEmpty() && !m_videoQuestion->IsShown();
}

IFACEMETHODIMP CallProgressPresenter::GetContactId(HSTRING *id)
{
    ScopedLock lock(m_lock);
    Text text;
    if (m_isVisible || m_call->GetState() != CallStateEnded)
    {
        PhoneContactId contact = {};
        HRESULT hr = m_call->GetContactId(&contact);
        if (FAILED(hr))
        {
            return hr;
        }
        if (contact.Values[0] != 0 || contact.Values[1] != 0 || contact.Values[2] != 0)
        {
            GetContactUdmId(&contact, &text);
        }
    }
    return text.CopyTo(id);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsContactImageVisible()
{
    ScopedLock lock(m_lock);
    return !m_hideCallerImage && (!IsVideoCall() || IsHeld()) ? m_isVisible : FALSE;
}

//
// The name of the line that can do video, or just "Video"
//
IFACEMETHODIMP CallProgressPresenter::GetVideoButtonText(HSTRING *text)
{
    return m_upgradeLineName.IsEmpty() ? LoadResourceText(L"IDS_VIDEO", text) : m_upgradeLineName.CopyTo(text);
}

IFACEMETHODIMP CallProgressPresenter::GetWiFiCallDisconnectErrorText(HSTRING *text)
{
    return CopyCallText(&ICallInfoItem::GetText5252, text);
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsWiFiCallDisconnectErrorTextVisible()
{
    ScopedLock lock(m_lock);
    Text text;
    m_call->GetText5252(&text);
    return !text.IsEmpty();
}
