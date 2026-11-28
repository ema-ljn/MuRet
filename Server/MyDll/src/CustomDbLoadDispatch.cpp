#include "CustomDbLoadDispatch.h"

namespace MyDll
{
namespace Boot
{
namespace
{
class InboxLock
{
public:
    explicit InboxLock(CRITICAL_SECTION& lock) : m_lock(lock)
    {
        EnterCriticalSection(&m_lock);
    }

    ~InboxLock()
    {
        LeaveCriticalSection(&m_lock);
    }

private:
    InboxLock(const InboxLock&);
    InboxLock& operator=(const InboxLock&);

    CRITICAL_SECTION& m_lock;
};
} // namespace

CustomDbLoadDispatch::CustomDbLoadDispatch(unsigned long generation, CharacterLoadDelivery* inbox, unsigned capacity,
                                           CRITICAL_SECTION& lock)
    : m_generation(generation), m_inbox(inbox), m_capacity(inbox ? capacity : 0), m_lock(lock), m_head(0), m_count(0),
      m_state(Open)
{
}

bool CustomDbLoadDispatch::QueueReply(void* context, const CharacterLoadDelivery& delivery)
{
    return context && static_cast<CustomDbLoadDispatch*>(context)->Enqueue(delivery);
}

bool CustomDbLoadDispatch::Enqueue(const CharacterLoadDelivery& delivery)
{
    const InboxLock guard(m_lock);
    if (!m_generation || delivery.originGeneration != m_generation || m_state != Open || m_count == m_capacity)
        return false;
    m_inbox[(m_head + m_count) % m_capacity] = delivery;
    ++m_count;
    return true;
}

bool CustomDbLoadDispatch::RecordClose(unsigned long generation)
{
    const InboxLock guard(m_lock);
    if (!generation || generation != m_generation || m_state != Open)
        return false;
    m_state = ClosePending;
    return true;
}

CustomDbLoadDispatchResult CustomDbLoadDispatch::DispatchNext(CharacterLoadBinding& binding)
{
    const InboxLock guard(m_lock);
    if (m_state == ClosePending)
    {
        m_state = CloseDispatched;
        return binding.CloseTransport(m_generation) ? LoadDispatchClosed : LoadDispatchStaleClose;
    }
    return m_count ? DispatchReplyLocked(binding) : LoadDispatchIdle;
}

CustomDbLoadDispatchResult CustomDbLoadDispatch::DispatchReplyLocked(CharacterLoadBinding& binding)
{
    const CharacterLoadDelivery delivery = m_inbox[m_head];
    m_head = (m_head + 1) % m_capacity;
    --m_count;
    if (m_state == CloseDispatched)
        return LoadDispatchIgnored;

    const LoadReplyResult result = binding.Deliver(delivery);
    if (result == LoadReplyApplied)
        return LoadDispatchApplied;
    if (result == LoadReplyFailed)
        return LoadDispatchFailed;
    return LoadDispatchIgnored;
}
} // namespace Boot
} // namespace MyDll
