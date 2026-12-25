/*++

Module Name:

    CellMessages.cpp

Abstract:

    Shows the messages of CellMessages.h and waits for their answers

Environment:

    User mode, ARM64

--*/

#include "CellMessages.h"
#include <iterator>
#include <strsafe.h>
#include "LineAdapterChannel.h"

namespace
{
//
// The phone service may not run yet, and nobody has to look at the phone right now
//
const auto PollTime = std::chrono::seconds(2);
const auto GiveUpTime = std::chrono::hours(1);

//
// The strings of CellManagerUI.dll. A title with the number and the name of a SIM card is used
// when there are two.
//
struct Texts
{
    CellMessage message;
    UINT title, titleOfCard, text;
    UINT buttons[2];
    BOOL opensSettings; // the first button
};

const Texts AllTexts[] = {
    {CellMessage::GlobalMode, 101, 0, 104, {105}},
    {CellMessage::GsmMode, 101, 0, 102, {105}},
    {CellMessage::CdmaMode, 101, 0, 103, {105}},
    {CellMessage::NetworkUnavailable, 106, 110, 107, {108, 109}, TRUE},
    {CellMessage::ActivationWithoutRadio, 171, 0, 172, {173}},
    {CellMessage::Activating, 153, 0, 154, {105}}, // Close. The original opened the dialer
    {CellMessage::ActivationFailed, 159, 0, 160, {161}},
    {CellMessage::Activated, 165, 0, 166, {167}},
    {CellMessage::DataIsOff, 111, 0, 112, {113, 114}, TRUE},
    {CellMessage::SuggestGlobalMode, 120, 124, 121, {122, 123}, TRUE},
    {CellMessage::AllowRoaming, 176, 0, 177, {178, 179}},
    {CellMessage::WifiEmergency, 190, 0, 191, {193, 192}}, // the last one also closes it
};

std::wstring
Text(UINT id)
{
    static const HMODULE module = []
    {
        WCHAR path[MAX_PATH];
        const DWORD size = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        WCHAR *name = size < ARRAYSIZE(path) ? wcsrchr(path, L'\\') : nullptr;

        if (name == nullptr ||
            FAILED(StringCchCopyW(name + 1, path + ARRAYSIZE(path) - name - 1, L"cellmanagerui.dll")))
        {
            return HMODULE(nullptr);
        }

        return LoadLibraryExW(path, nullptr,
                              LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    }();
    WCHAR text[512];

    return module != nullptr && LoadStringW(module, id, text, ARRAYSIZE(text)) ? text
                                                                               : std::wstring();
}
} // namespace

CellMessages::CellMessages() : m_channel(CallChannel)
{
}

CellMessages::~CellMessages()
{
    Stop();
}

void
CellMessages::Stop()
{
    {
        std::lock_guard<std::mutex> lock(m_lock);
        m_exit = TRUE;
    }

    m_changed.notify_all();

    if (m_thread.joinable())
    {
        m_thread.join();
    }

    std::lock_guard<std::mutex> lock(m_lock);
    m_entries.clear();
    m_exit = FALSE;
}

void
CellMessages::Show(CellMessage message,
                   DWORD executor,
                   const std::wstring &number,
                   const std::wstring &name,
                   Answer answer)
{
    for (const Texts &texts : AllTexts)
    {
        if (texts.message != message)
        {
            continue;
        }

        Entry entry = {message, executor};
        entry.opensSettings = texts.opensSettings;
        entry.answer = std::move(answer);
        entry.end = std::chrono::steady_clock::now() + GiveUpTime;
        entry.content = Text(texts.title);

        if (!name.empty() && texts.titleOfCard != 0)
        {
            WCHAR title[256];
            StringCchPrintfW(title, ARRAYSIZE(title), Text(texts.titleOfCard).c_str(),
                             number.c_str(), name.c_str());
            entry.content = title;
        }

        (entry.content += channelSeparator) += Text(texts.text);

        for (UINT button : texts.buttons)
        {
            if (button != 0)
            {
                entry.buttons.push_back(Text(button));
                (entry.content += channelSeparator) += entry.buttons.back();
            }
        }

        //
        // Without texts there is nothing to show
        //
        if (entry.content.front() == channelSeparator || entry.content.size() >= channelText)
        {
            return;
        }

        Withdraw(message, executor);

        {
            std::lock_guard<std::mutex> lock(m_lock);
            m_entries.push_back(std::move(entry));

            if (!m_thread.joinable())
            {
                m_thread = std::thread(&CellMessages::Work, this);
            }
        }

        m_changed.notify_all();
        return;
    }
}

void
CellMessages::Withdraw(CellMessage message,
                       DWORD executor)
{
    {
        std::lock_guard<std::mutex> lock(m_lock);

        for (Entry &entry : m_entries)
        {
            if (entry.message == message && entry.executor == executor)
            {
                entry.withdrawn = TRUE;
                entry.answer = nullptr;
            }
        }
    }

    m_changed.notify_all();
}

/*++

Routine Description:

    Shows a message or asks for its answer. TRUE when it is done with.

--*/

BOOL
CellMessages::Advance(Entry &entry)
{
    ChannelRequest request = {};
    ChannelReply reply = {};
    int button = -1;

    request.Command = ChannelAsk;

    if (entry.withdrawn || std::chrono::steady_clock::now() > entry.end)
    {
        if (!entry.id.empty())
        {
            request.A = ChannelQuestionWithdraw;
            wcscpy_s(request.Text, entry.id.c_str());
            m_channel(request, reply);
        }
    }
    else if (entry.id.empty())
    {
        request.A = ChannelQuestionShow;
        request.B = entry.opensSettings;
        wcscpy_s(request.Text, entry.content.c_str());

        if (m_channel(request, reply) == S_OK)
        {
            reply.Text[ARRAYSIZE(reply.Text) - 1] = 0;
            entry.id = reply.Text;
        }

        return FALSE;
    }
    else
    {
        request.A = ChannelQuestionAnswer;
        wcscpy_s(request.Text, entry.id.c_str());

        const HRESULT hr = m_channel(request, reply);

        if (hr != S_OK && hr != E_FAIL)
        {
            return FALSE; // not answered, or the phone service is not there right now
        }

        reply.Text[ARRAYSIZE(reply.Text) - 1] = 0;

        for (size_t i = 0; hr == S_OK && i < entry.buttons.size(); i++)
        {
            if (entry.buttons[i] == reply.Text)
            {
                button = static_cast<int>(i);
            }
        }
    }

    if (entry.answer)
    {
        entry.answer(button);
    }

    return TRUE;
}

void
CellMessages::Work()
{
    std::unique_lock<std::mutex> lock(m_lock);

    while (!m_exit)
    {
        //
        // The channel can take seconds, so without the lock. Entries only go away here, and new ones
        // come at the end.
        //
        for (size_t i = 0; i < m_entries.size() && !m_exit;)
        {
            Entry entry = m_entries[i];
            lock.unlock();
            const BOOL done = Advance(entry);
            lock.lock();

            if (done)
            {
                m_entries.erase(m_entries.begin() + i);
            }
            else
            {
                m_entries[i].id = entry.id;
                i++;
            }
        }

        if (m_exit)
        {
            break;
        }

        const auto news = [this]
        {
            for (const Entry &entry : m_entries)
            {
                if (entry.withdrawn)
                {
                    return true;
                }
            }

            return m_exit != FALSE;
        };

        if (m_entries.empty())
        {
            m_changed.wait(lock, [this] { return m_exit || !m_entries.empty(); });
        }
        else
        {
            m_changed.wait_for(lock, PollTime, news);
        }
    }
}
