/*++

Module Name:

    Voicemail.cpp

Abstract:

    Visual voicemail through the PhoneOm.dll of this package.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Voicemail.h"
#include <algorithm>

//
// Read from PhoneVoicemail.dll.
//
struct IVoicemailItem : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetUniqueIdLength(UINT *size) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetUniqueId(BYTE *id,
                UINT size) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetObjectId(UINT *id) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetSenderPhoneNumber(WCHAR *number,
                         UINT size) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetDurationSeconds(UINT *seconds) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetDateTime(FILETIME *time) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetWasHeard(BOOL *heard) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    SetWasHeard(BOOL heard) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetWasSeen(BOOL *seen) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    MarkSeen() = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetAudioFile(WCHAR *path,
                 UINT size) = 0;
};

struct IVoicemailSink : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    OnChanged(int kind,
              BYTE const *id,
              UINT size) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    OnReset() = 0;
};

struct IVoicemailList : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetFirstItem(IVoicemailItem **item) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetNextItem(IVoicemailItem **item) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetItem(BYTE const *id,
            UINT size,
            IVoicemailItem **item) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    DeleteItem(BYTE const *id,
               UINT size) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    Advise(IVoicemailSink *sink) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    Unadvise() = 0;
};

struct IVoicemailAccessor : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetVoicemails(WCHAR const *number,
                  IVoicemailList **list) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    ResetNewMessageCount() = 0;
    virtual HRESULT STDMETHODCALLTYPE
    Initialize(WCHAR const *path) = 0;
};

static std::wstring
ToText(std::vector<BYTE> const &id)
{
    std::wstring text;
    for (auto b : id)
    {
        text += L"0123456789ABCDEF"[b >> 4];
        text += L"0123456789ABCDEF"[b & 15];
    }
    return text;
}

static std::vector<BYTE>
ToBytes(std::wstring const &text)
{
    std::vector<BYTE> id;
    auto digit = [](wchar_t c) { return static_cast<BYTE>(c <= L'9' ? c - L'0' : c - L'A' + 10); };
    for (size_t i = 0; i + 1 < text.size(); i += 2)
    {
        id.push_back(static_cast<BYTE>(digit(text[i]) << 4 | digit(text[i + 1])));
    }
    return id;
}

bool
VoicemailState::operator==(VoicemailState const &other) const
{
    return provisioning == other.provisioning && connection == other.connection &&
           wizard == other.wizard && result == other.result &&
           std::equal(messages.begin(), messages.end(), other.messages.begin(),
                      other.messages.end(),
                      [](VoicemailMessage const &a, VoicemailMessage const &b)
                      {
                          return a.id == b.id && a.number == b.number && a.time == b.time &&
                                 a.seconds == b.seconds && a.heard == b.heard;
                      });
}

//
// The list says that something is different, on a thread of its own.
//
class VoicemailStore::Sink : public IVoicemailSink
{
    LONG m_references = 1;
    SRWLOCK m_lock = SRWLOCK_INIT;
    std::function<void()> m_changed;

  public:
    Sink(std::function<void()> changed) : m_changed(changed)
    {
    }

    void
    End()
    {
        VoicemailLock hold(m_lock);
        m_changed = nullptr;
    }

    HRESULT STDMETHODCALLTYPE
    QueryInterface(REFIID id,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        *object = IsEqualIID(id, __uuidof(IUnknown)) ? this : nullptr;
        if (!*object)
        {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE
    AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    ULONG STDMETHODCALLTYPE
    Release() override
    {
        auto left = InterlockedDecrement(&m_references);
        if (!left)
        {
            delete this;
        }
        return left;
    }

    HRESULT STDMETHODCALLTYPE
    OnChanged(int,
              BYTE const *,
              UINT) override
    {
        return OnReset();
    }

    HRESULT STDMETHODCALLTYPE
    OnReset() override
    {
        VoicemailLock hold(m_lock);
        if (m_changed)
        {
            m_changed();
        }
        return S_OK;
    }
};

VoicemailStore::VoicemailStore(HMODULE phoneOm,
                               std::function<void()> changed)
    : m_phoneOm(phoneOm),
      m_changed(changed),
      m_thread([this] { Run(); })
{
}

VoicemailStore::~VoicemailStore()
{
    {
        VoicemailLock hold(m_lock);
        m_ended = true;
    }
    WakeConditionVariable(&m_wake);
    m_thread.join();
}

void
VoicemailStore::Run()
{
    auto started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;)
    {
        std::function<void()> work;
        {
            VoicemailLock hold(m_lock);
            while (!m_ended && m_work.empty())
            {
                SleepConditionVariableSRW(&m_wake, &m_lock, INFINITE, 0);
            }
            if (m_ended)
            {
                break;
            }
            work = std::move(m_work.front());
            m_work.pop_front();
        }
        work();
    }
    for (auto &source : m_sources)
    {
        Close(source.second);
    }
    if (SUCCEEDED(started))
    {
        CoUninitialize();
    }
}

void
VoicemailStore::Queue(std::function<void()> work)
{
    {
        VoicemailLock hold(m_lock);
        m_work.push_back(std::move(work));
    }
    WakeConditionVariable(&m_wake);
}

template <typename... A>
HRESULT
VoicemailStore::Call(char const *name,
                     A... arguments)
{
    auto call =
        m_phoneOm
            ? reinterpret_cast<HRESULT(STDAPICALLTYPE *)(A...)>(GetProcAddress(m_phoneOm, name))
            : nullptr;
    return call ? call(arguments...) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

VoicemailState
VoicemailStore::StateOf(GUID const &line)
{
    VoicemailLock hold(m_lock);
    auto found = m_states.find(line);
    return found == m_states.end() ? VoicemailState() : found->second;
}

void
VoicemailStore::Refresh(std::vector<GUID> const &lines)
{
    Queue(
        [this, lines]
        {
            for (auto &line : lines)
            {
                Read(line);
            }
        });
}

void
VoicemailStore::Read(GUID const &line)
{
    VoicemailState state;
    __declspec(align(8)) BYTE information[4096] = {}; // 1756 are used
    int complete = 0, supported = 0;
    GUID const *id = &line;
    state.result = Call("PhoneGetProviderLineInfo", id, static_cast<void *>(information));
    if (SUCCEEDED(state.result))
    {
        state.provisioning = *reinterpret_cast<DWORD *>(information + 408);
        state.connection = *reinterpret_cast<DWORD *>(information + 412);
        state.wizard = state.provisioning && !state.NeedsPassword() &&
                       SUCCEEDED(Call("PhoneIsVvmSetupComplete", id, &complete)) && !complete &&
                       SUCCEEDED(Call("PhoneSupportsLocalVvmConfig", id, &supported)) && supported;
    }
    auto &source = m_sources[line];
    if (state.HasMessages())
    {
        state.result = source.list ? S_OK : Open(line, source);
        if (SUCCEEDED(state.result))
        {
            state.result = ReadMessages(source.list, state.messages);
        }
        if (FAILED(state.result))
        {
            Close(source); // tried again with the next change
        }
    }
    else
    {
        Close(source);
    }
    bool same;
    {
        VoicemailLock hold(m_lock);
        auto &old = m_states[line];
        same = old == state;
        old = state;
    }
    if (!same && m_changed)
    {
        m_changed();
    }
}

HRESULT
VoicemailStore::Open(GUID const &line,
                     Source &source)
{
    GUID const *id = &line;
    IUnknown *accessor = nullptr;
    HRESULT hr = Call("PhoneGetVisualVoicemailAccessor", id, &accessor);
    if (FAILED(hr))
    {
        return hr;
    }
    source.accessor = static_cast<IVoicemailAccessor *>(accessor); // it is asked for by this id
    hr = source.accessor->GetVoicemails(nullptr, &source.list);
    if (FAILED(hr))
    {
        return hr;
    }
    auto sink = new Sink([this, line] { Refresh({line}); });
    source.sink = sink;
    if (FAILED(source.list->Advise(sink)))
    {
        sink->End();
    } // then only the changes of the line are noticed
    return S_OK;
}

void
VoicemailStore::Close(Source &source)
{
    if (source.sink)
    {
        static_cast<Sink *>(source.sink)->End();
    }
    if (source.list)
    {
        source.list->Unadvise();
        source.list->Release();
    }
    if (source.sink)
    {
        source.sink->Release();
    }
    if (source.accessor)
    {
        source.accessor->Release();
    }
    source = Source();
}

HRESULT
VoicemailStore::ReadMessages(IVoicemailList *list,
                             std::vector<VoicemailMessage> &messages)
{
    IVoicemailItem *item = nullptr;
    HRESULT hr = list->GetFirstItem(&item);
    while (SUCCEEDED(hr) && item)
    {
        VoicemailMessage message;
        UINT size = 0;
        WCHAR number[256] = L"";
        FILETIME time = {};
        BOOL heard = FALSE;
        HRESULT read = item->GetUniqueIdLength(&size);
        std::vector<BYTE> id(SUCCEEDED(read) && size <= 256 ? size : 0);
        if (!id.empty())
        {
            read = item->GetUniqueId(id.data(), size);
        }
        if (SUCCEEDED(read) && !id.empty())
        {
            message.id = ToText(id);
            if (SUCCEEDED(item->GetSenderPhoneNumber(number, ARRAYSIZE(number))))
            {
                message.number = number;
            }
            if (FAILED(item->GetDurationSeconds(&message.seconds)))
            {
                message.seconds = 0;
            }
            if (SUCCEEDED(item->GetDateTime(&time)))
            {
                message.time =
                    static_cast<ULONGLONG>(time.dwHighDateTime) << 32 | time.dwLowDateTime;
            }
            if (SUCCEEDED(item->GetWasHeard(&heard)))
            {
                message.heard = heard != FALSE;
            }
            messages.push_back(message);
        }
        item->Release();
        item = nullptr;
        hr = list->GetNextItem(&item);
    }
    std::stable_sort(messages.begin(), messages.end(),
                     [](VoicemailMessage const &a, VoicemailMessage const &b)
                     { return a.time > b.time; });
    return FAILED(hr) ? hr : S_OK;
}

IVoicemailList *
VoicemailStore::ListOf(GUID const &line)
{
    auto &source = m_sources[line];
    if (!source.list && FAILED(Open(line, source)))
    {
        Close(source);
    }
    return source.list;
}

void
VoicemailStore::Sync(GUID const &line)
{
    Queue(
        [this, line]
        {
            GUID const *id = &line;
            Call("PhoneStartVisualVoicemailSync", id, 1ul);
        });
}

void
VoicemailStore::SavePassword(GUID const &line,
                             std::wstring const &password)
{
    Queue(
        [this, line, password]
        {
            GUID const *id = &line;
            Call("PhoneSaveVvmPassword", id, password.c_str());
            Read(line);
        });
}

void
VoicemailStore::Delete(GUID const &line,
                       std::wstring const &id)
{
    Queue(
        [this, line, id]
        {
            auto bytes = ToBytes(id);
            if (auto list = ListOf(line))
            {
                list->DeleteItem(bytes.data(), static_cast<UINT>(bytes.size()));
            }
            Read(line);
        });
}

void
VoicemailStore::SetHeard(GUID const &line,
                         std::wstring const &id)
{
    Queue(
        [this, line, id]
        {
            auto bytes = ToBytes(id);
            IVoicemailItem *item = nullptr;
            auto list = ListOf(line);
            if (!list ||
                FAILED(list->GetItem(bytes.data(), static_cast<UINT>(bytes.size()), &item)) ||
                !item)
            {
                return;
            }
            item->SetWasHeard(TRUE);
            item->Release();
            Read(line);
        });
}

void
VoicemailStore::Fetch(GUID const &line,
                      std::wstring const &id,
                      std::function<void(HRESULT,
                                         std::wstring)> ready)
{
    Queue(
        [this, line, id, ready]
        {
            auto bytes = ToBytes(id);
            WCHAR path[MAX_PATH] = L"";
            IVoicemailItem *item = nullptr;
            auto list = ListOf(line);
            HRESULT hr = list ? list->GetItem(bytes.data(), static_cast<UINT>(bytes.size()), &item)
                              : E_NOT_VALID_STATE;
            if (SUCCEEDED(hr) && !item)
            {
                hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
            }
            if (SUCCEEDED(hr))
            {
                hr = item->GetAudioFile(path, ARRAYSIZE(path));
            }
            if (item)
            {
                item->Release();
            }
            ready(hr, SUCCEEDED(hr) ? path : L"");
        });
}
