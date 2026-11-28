#include "CharacterSlotLifecycle.h"

#include <limits.h>

namespace MyDll
{
namespace Boot
{
CharacterSlotLifecycle::CharacterSlotLifecycle(CharacterLoadBinding& binding)
    : m_binding(binding), m_phase(Vacant), m_connectionEpoch(0), m_socket(ULONG_MAX)
{
    m_ticket.index = 0;
    m_ticket.serial = 0;
}

bool CharacterSlotLifecycle::AttachAfterStockAdd(unsigned long connectionEpoch)
{
    CharacterSlotSnapshot slot;
    if (m_phase != Vacant || connectionEpoch <= m_connectionEpoch || !m_binding.ReadStockSlot(slot) ||
        slot.connected != CharacterSlotConnected || slot.socket == ULONG_MAX)
        return false;
    m_connectionEpoch = connectionEpoch;
    m_socket = slot.socket;
    m_phase = Roster;
    return true;
}

bool CharacterSlotLifecycle::ReadConnectionSlot(CharacterSlotSnapshot& slot) const
{
    return m_binding.ReadStockSlot(slot) && slot.socket == m_socket;
}

CharacterLoadTicket CharacterSlotLifecycle::LoadFromStock(unsigned long connectionEpoch,
                                                          StockCharacterTransition stockLoad, void* context)
{
    const CharacterLoadTicket rejected = {0, 0};
    CharacterSlotSnapshot slot;
    if (m_phase != Roster || connectionEpoch != m_connectionEpoch || !stockLoad || !ReadConnectionSlot(slot) ||
        slot.connected != CharacterSlotSelecting)
        return rejected;

    m_phase = Transition;
    const int loaded = stockLoad(context, slot.index);
    if (!ReadConnectionSlot(slot))
    {
        m_phase = AwaitingDelete;
        return rejected;
    }
    if (!loaded)
    {
        m_phase = slot.connected == CharacterSlotSelecting ? Roster : AwaitingDelete;
        return rejected;
    }
    m_ticket = m_binding.AdmitAfterStock(loaded);
    m_phase = m_ticket.serial ? Occupied : AwaitingDelete;
    return m_ticket;
}

bool CharacterSlotLifecycle::ReturnToSelector(const CharacterLoadTicket& ticket, StockCharacterTransition stockClose,
                                              void* context)
{
    CharacterSlotSnapshot slot;
    if (m_phase != Occupied || !stockClose || !ReadConnectionSlot(slot) || slot.connected != CharacterSlotPlaying ||
        !m_binding.Retire(ticket))
        return false;

    m_phase = Transition;
    m_ticket.serial = 0;
    const bool confirmed =
        stockClose(context, slot.index) == 1 && ReadConnectionSlot(slot) && slot.connected == CharacterSlotSelecting;
    m_phase = confirmed ? Roster : AwaitingDelete;
    return confirmed;
}

bool CharacterSlotLifecycle::BeginDisconnect(unsigned long connectionEpoch)
{
    if (connectionEpoch != m_connectionEpoch || (m_phase != Roster && m_phase != Occupied))
        return false;
    if (m_phase == Occupied && !m_binding.Retire(m_ticket))
        return false;
    m_ticket.serial = 0;
    m_phase = AwaitingDelete;
    return true;
}

bool CharacterSlotLifecycle::ConfirmDelete(unsigned long connectionEpoch)
{
    CharacterSlotSnapshot slot;
    if (m_phase != AwaitingDelete || connectionEpoch != m_connectionEpoch || !m_binding.ReadStockSlot(slot) ||
        slot.connected != CharacterSlotEmpty || slot.socket != ULONG_MAX)
        return false;
    m_phase = Vacant;
    return true;
}
} // namespace Boot
} // namespace MyDll
