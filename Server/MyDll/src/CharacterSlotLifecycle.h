#pragma once

#include "CharacterLoadBinding.h"

namespace MyDll
{
namespace Boot
{
typedef int (*StockCharacterTransition)(void*, unsigned);

// The host owner serializes these transitions and binding dispatch against stock row changes.
class CharacterSlotLifecycle
{
public:
    explicit CharacterSlotLifecycle(CharacterLoadBinding& binding);
    bool AttachAfterStockAdd(unsigned long connectionEpoch);
    CharacterLoadTicket LoadFromStock(unsigned long connectionEpoch, StockCharacterTransition stockLoad, void* context);
    bool ReturnToSelector(const CharacterLoadTicket& ticket, StockCharacterTransition stockClose, void* context);
    bool BeginDisconnect(unsigned long connectionEpoch);
    bool ConfirmDelete(unsigned long connectionEpoch);

private:
    CharacterSlotLifecycle(const CharacterSlotLifecycle&);
    CharacterSlotLifecycle& operator=(const CharacterSlotLifecycle&);

    enum Phase
    {
        Vacant,
        Roster,
        Transition,
        Occupied,
        AwaitingDelete
    };

    bool ReadConnectionSlot(CharacterSlotSnapshot& slot) const;

    CharacterLoadBinding& m_binding;
    Phase m_phase;
    unsigned long m_connectionEpoch;
    unsigned long m_socket;
    CharacterLoadTicket m_ticket;
};
} // namespace Boot
} // namespace MyDll
