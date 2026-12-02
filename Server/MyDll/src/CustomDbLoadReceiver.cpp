#include "CustomDbLoadReceiver.h"

#include "Protocol/ExtendedCharacter.h"

#include <string.h>

namespace MyDll
{
namespace Boot
{
CustomDbLoadReceiver::CustomDbLoadReceiver(unsigned long generation, QueueCharacterLoadReply queue, void* context)
    : m_generation(generation), m_queue(queue), m_context(context), m_buffered(0), m_frameBytes(0),
      m_open(generation != 0 && queue != NULL)
{
}

unsigned long CustomDbLoadReceiver::OriginGeneration() const
{
    return m_generation;
}

bool CustomDbLoadReceiver::Feed(const unsigned char* bytes, unsigned length)
{
    if (!m_open || (!bytes && length))
        return Seal();
    while (length)
    {
        const unsigned target = m_frameBytes ? m_frameBytes : Protocol::CustomDb::LoadReplyPrefixBytes;
        const unsigned missing = target - m_buffered;
        const unsigned count = length < missing ? length : missing;
        memcpy(m_frame + m_buffered, bytes, count);
        m_buffered += count;
        bytes += count;
        length -= count;

        if (m_buffered != target)
            continue;
        if (!m_frameBytes)
        {
            m_frameBytes = Protocol::CustomDb::LoadReplyFrameBytes(m_frame, m_buffered);
            if (!m_frameBytes)
                return Seal();
        }
        else if (!QueueFrame())
            return Seal();
    }
    return true;
}

bool CustomDbLoadReceiver::QueueFrame()
{
    CharacterLoadDelivery delivery;
    if (!CaptureCharacterLoad(m_generation, m_frame, m_frameBytes, delivery) || !m_queue(m_context, delivery))
        return false;
    m_buffered = 0;
    m_frameBytes = 0;
    return true;
}

bool CustomDbLoadReceiver::Seal()
{
    m_open = false;
    return false;
}

bool CustomDbLoadReceiver::Finish()
{
    const bool atBoundary = m_open && !m_buffered;
    Seal();
    return atBoundary;
}
} // namespace Boot
} // namespace MyDll
