#pragma once

#include "CharacterLoadBinding.h"

#include <windows.h>

namespace MyDll
{
namespace Boot
{
enum CustomDbLoadDispatchResult
{
    LoadDispatchIdle,
    LoadDispatchClosed,
    LoadDispatchStaleClose,
    LoadDispatchIgnored,
    LoadDispatchApplied,
    LoadDispatchFailed
};

// The caller owns the inbox and lock through worker exit; only the dispatch owner touches the binding.
class CustomDbLoadDispatch
{
public:
    CustomDbLoadDispatch(unsigned long generation, CharacterLoadDelivery* inbox, unsigned capacity,
                         CRITICAL_SECTION& lock);
    static bool QueueReply(void* context, const CharacterLoadDelivery& delivery);
    bool RecordClose(unsigned long generation);
    CustomDbLoadDispatchResult DispatchNext(CharacterLoadBinding& binding);

private:
    CustomDbLoadDispatch(const CustomDbLoadDispatch&);
    CustomDbLoadDispatch& operator=(const CustomDbLoadDispatch&);

    enum State
    {
        Open,
        ClosePending,
        CloseDispatched
    };

    bool Enqueue(const CharacterLoadDelivery& delivery);
    CustomDbLoadDispatchResult DispatchReplyLocked(CharacterLoadBinding& binding);

    const unsigned long m_generation;
    CharacterLoadDelivery* const m_inbox;
    const unsigned m_capacity;
    CRITICAL_SECTION& m_lock;
    unsigned m_head;
    unsigned m_count;
    State m_state;
};
} // namespace Boot
} // namespace MyDll
