#pragma once

#include "CharacterLoadBinding.h"

namespace MyDll
{
namespace Boot
{
// The sink copies the delivery into the owner's queue before returning and does not re-enter.
typedef bool (*QueueCharacterLoadReply)(void*, const CharacterLoadDelivery&);

// One serialized reader per connection. A false result seals the reader.
class CustomDbLoadReceiver
{
public:
    CustomDbLoadReceiver(unsigned long generation, QueueCharacterLoadReply queue, void* context);
    unsigned long OriginGeneration() const;
    bool Feed(const unsigned char* bytes, unsigned length);
    bool Finish();

private:
    CustomDbLoadReceiver(const CustomDbLoadReceiver&);
    CustomDbLoadReceiver& operator=(const CustomDbLoadReceiver&);

    bool QueueFrame();
    bool Seal();

    const unsigned long m_generation;
    QueueCharacterLoadReply const m_queue;
    void* const m_context;
    unsigned char m_frame[Protocol::CustomDb::LoadSuccessBytes];
    unsigned m_buffered;
    unsigned m_frameBytes;
    bool m_open;
};
} // namespace Boot
} // namespace MyDll
