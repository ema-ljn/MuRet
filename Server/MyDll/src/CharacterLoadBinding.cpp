#include "CharacterLoadBinding.h"

#include "CharacterSetup.h"
#include "Protocol/ExtendedCharacter.h"

#include <limits.h>
#include <string.h>

namespace MyDll
{
namespace Boot
{
namespace
{
// 06-selection-native-integration § Real f14 binding still required
enum
{
    ObjectStride = 0xd0c,
    ObjectIndex = 0,
    ObjectConnected = 4,
    ObjectSocket = 0x10,
    ObjectName = 0x6a,
    ObjectMap = 0xd9
};

unsigned long ReadField(const unsigned char* bytes)
{
    unsigned long value;
    memcpy(&value, bytes, sizeof(value));
    return value;
}
} // namespace

bool CaptureCharacterLoad(unsigned long originGeneration, const unsigned char* frame, unsigned length,
                          CharacterLoadDelivery& out)
{
    Protocol::CustomDb::LoadReply parsed;
    if (!originGeneration || !Protocol::CustomDb::ReadLoadReply(frame, length, parsed) ||
        !IsPlayableCharacterIndex(parsed.index))
        return false;
    out.originGeneration = originGeneration;
    out.length = length;
    memcpy(out.frame, frame, length);
    memset(out.frame + length, 0, sizeof(out.frame) - length);
    return true;
}

CharacterLoadBinding::CharacterLoadBinding(const unsigned char* objects, size_t objectBytes, unsigned index,
                                           CharacterCell& cell, unsigned long lastSerial)
    : m_objects(objects), m_objectBytes(objectBytes), m_index(index), m_cell(cell), m_post(index, 0),
      m_lastTicket(lastSerial), m_ticket(0), m_socket(ULONG_MAX), m_started(false)
{
}

bool CharacterLoadBinding::AdvanceTransport(unsigned long generation)
{
    return m_post.AdvanceTransport(generation);
}

bool CharacterLoadBinding::CloseTransport(unsigned long originGeneration)
{
    return m_post.CloseTransport(originGeneration);
}

bool CharacterLoadBinding::ReadStockSlot(CharacterSlotSnapshot& slot) const
{
    if (!m_objects || !IsPlayableCharacterIndex(m_index) || m_index >= m_objectBytes / ObjectStride)
        return false;
    const unsigned char* const row = m_objects + m_index * ObjectStride;
    if (ReadField(row + ObjectIndex) != m_index)
        return false;
    slot.index = m_index;
    slot.connected = ReadField(row + ObjectConnected);
    slot.socket = ReadField(row + ObjectSocket);
    return true;
}

bool CharacterLoadBinding::ReadStockOccupant(CharacterOccupant& occupant, unsigned long& socket,
                                             bool socketMayBeClosed) const
{
    CharacterSlotSnapshot slot;
    if (!ReadStockSlot(slot) || slot.connected != CharacterSlotPlaying ||
        (!socketMayBeClosed && slot.socket == ULONG_MAX))
        return false;
    const unsigned char* const row = m_objects + m_index * ObjectStride;
    if (!row[ObjectName] || !memchr(row + ObjectName, 0, sizeof(occupant.name)))
        return false;
    occupant.index = m_index;
    memcpy(occupant.name, row + ObjectName, sizeof(occupant.name));
    occupant.map = row[ObjectMap];
    socket = slot.socket;
    return true;
}

bool CharacterLoadBinding::ReadCurrentOccupant(CharacterOccupant& occupant) const
{
    unsigned long socket;
    if (!m_ticket || !ReadStockOccupant(occupant, socket) || socket != m_socket || strcmp(occupant.name, m_name) != 0)
        return false;
    occupant.token = m_ticket;
    return true;
}

CharacterLoadTicket CharacterLoadBinding::AdmitAfterStock(int stockResult)
{
    CharacterLoadTicket ticket = {m_index, 0};
    CharacterOccupant occupant;
    unsigned long socket;
    if (!stockResult || m_ticket || m_lastTicket == ULONG_MAX || !ReadStockOccupant(occupant, socket))
        return ticket;
    memcpy(m_name, occupant.name, sizeof(m_name));
    m_socket = socket;
    m_ticket = ++m_lastTicket;
    m_started = false;
    ticket.serial = m_ticket;
    return ticket;
}

bool CharacterLoadBinding::IsCurrent(const CharacterLoadTicket& ticket) const
{
    return m_ticket && ticket.index == m_index && ticket.serial == m_ticket;
}

PostSetupResult CharacterLoadBinding::BeginLoad(const CharacterLoadTicket& ticket, const PostSetupActions& actions)
{
    CharacterOccupant current;
    if (!IsCurrent(ticket) || m_started || !ReadCurrentOccupant(current))
        return PostSetupSkipped;
    const PostSetupResult result = m_post.ContinueAfterStock(1, current, m_cell, actions);
    m_started = result != PostSetupSkipped;
    return result;
}

bool CharacterLoadBinding::OwnsCurrentOccupant(const CharacterLoadTicket& ticket) const
{
    CharacterOccupant current;
    return IsCurrent(ticket) && ReadCurrentOccupant(current);
}

LoadReplyResult CharacterLoadBinding::Deliver(const CharacterLoadDelivery& delivery)
{
    CharacterOccupant current;
    if (!m_post.IsOpenTransport(delivery.originGeneration) || !ReadCurrentOccupant(current))
        return LoadReplyIgnored;
    return m_post.ApplyReply(delivery.originGeneration, current, delivery.frame, delivery.length, m_cell);
}

bool CharacterLoadBinding::CaptureSave(const CharacterLoadTicket& ticket, unsigned short leadership,
                                       CharacterSaveRequest& request) const
{
    CharacterOccupant current;
    unsigned long socket;
    return m_started && IsCurrent(ticket) && ReadStockOccupant(current, socket, true) &&
           (socket == m_socket || socket == ULONG_MAX) && !strcmp(current.name, m_name) &&
           CaptureLoadedCharacterSave(current, m_cell, leadership, request);
}

bool CharacterLoadBinding::Retire(const CharacterLoadTicket& ticket)
{
    if (!IsCurrent(ticket))
        return false;
    m_ticket = 0;
    m_post.Cancel();
    return true;
}
} // namespace Boot
} // namespace MyDll
