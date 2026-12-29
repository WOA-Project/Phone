#pragma once

#include <windows.h>
#include <memory>
#include <new>
#include <type_traits>

namespace CellManager
{
// One presentation per modem. Dispatch owns the objects until cancellation or a
// reply. Never reuse the old executor indices (0 and 1) as presentation IDs.
template<class Owner>
class MediaPrompt
{
public:
    LONG64 Begin(Owner *owner)
    {
        if (!owner || m_owner || m_last == 0x7fffffffffffffffLL)
        {
            return 0;
        }
        m_owner = owner;
        return ++m_last;
    }

    bool Pending(LONG64 context) const
    {
        return m_owner && context == m_last;
    }

    Owner *Take(LONG64 context)
    {
        return Pending(context) ? Cancel() : nullptr;
    }

    Owner *Cancel(Owner *owner = nullptr)
    {
        if (owner && owner != m_owner)
        {
            return nullptr;
        }
        Owner *old = m_owner;
        m_owner = nullptr;
        return old;
    }

private:
    Owner *m_owner = nullptr;
    LONG64 m_last = 1;
};

// One bounded copy per prompt. The dispatch thread owns the batch. Line and
// subscriber callbacks can invalidate its revision without touching the copy.
template<class Setting, size_t Capacity>
class MediaBatch
{
public:
    struct Packet
    {
        ULONG count;
        Setting values[Capacity];
    };

    static bool Valid(const Setting *values, ULONG count)
    {
        return count <= Capacity && (count == 0 || values != nullptr);
    }

    void Invalidate()
    {
        InterlockedIncrement64(&m_revision);
    }

    LONG64 Revision()
    {
        return InterlockedCompareExchange64(&m_revision, 0, 0);
    }

    HRESULT Assign(const Setting *values, ULONG count, LONG64 revision)
    {
        if (!Valid(values, count))
        {
            return E_INVALIDARG;
        }
        auto packet = std::unique_ptr<Packet>(new (std::nothrow) Packet{});
        if (!packet)
        {
            return E_OUTOFMEMORY;
        }
        packet->count = count;
        for (ULONG i = 0; i < count; ++i)
        {
            packet->values[i] = values[i];
        }
        m_forRevision = revision;
        m_pending = std::move(packet);
        return S_OK;
    }

    std::unique_ptr<Packet> Take(bool accepted)
    {
        auto packet = std::move(m_pending);
        if (!accepted || m_forRevision != Revision())
        {
            return nullptr;
        }
        return packet;
    }

private:
    std::unique_ptr<Packet> m_pending;
    LONG64 m_forRevision = 0;
    volatile LONG64 m_revision = 0;
};
}
