#pragma once

#include "CharacterPostSetup.h"

#include <stddef.h>

namespace MyDll
{
namespace Boot
{
struct CharacterLoadDelivery
{
    unsigned long originGeneration;
    unsigned length;
    unsigned char frame[Protocol::CustomDb::LoadSuccessBytes];
};

struct CharacterLoadTicket
{
    unsigned index;
    unsigned long serial;
};

// 06-selection-native-integration § Native character lifetime boundaries
enum CharacterSlotState
{
    CharacterSlotEmpty = 0,
    CharacterSlotConnected = 1,
    CharacterSlotSelecting = 2,
    CharacterSlotPlaying = 3
};

struct CharacterSlotSnapshot
{
    unsigned index;
    unsigned long connected;
    unsigned long socket;
};

// Stamp on the originating connection, before passing the bytes to the host owner.
bool CaptureCharacterLoad(unsigned long originGeneration, const unsigned char* frame, unsigned length,
                          CharacterLoadDelivery& out);

// The host owner serializes this binding with the stock row's load and close.
class CharacterLoadBinding
{
public:
    CharacterLoadBinding(const unsigned char* objects, size_t objectBytes, unsigned index, CharacterCell& cell,
                         unsigned long lastSerial = 0);

    bool ReadStockSlot(CharacterSlotSnapshot& slot) const;
    bool AdvanceTransport(unsigned long generation);
    bool CloseTransport(unsigned long originGeneration);
    CharacterLoadTicket AdmitAfterStock(int stockResult);
    PostSetupResult BeginLoad(const CharacterLoadTicket& ticket, const PostSetupActions& actions);
    bool OwnsCurrentOccupant(const CharacterLoadTicket& ticket) const;
    LoadReplyResult Deliver(const CharacterLoadDelivery& delivery);
    bool CaptureSave(const CharacterLoadTicket& ticket, unsigned short leadership, CharacterSaveRequest& request) const;
    bool Retire(const CharacterLoadTicket& ticket);

private:
    CharacterLoadBinding(const CharacterLoadBinding&);
    CharacterLoadBinding& operator=(const CharacterLoadBinding&);

    bool ReadStockOccupant(CharacterOccupant& occupant, unsigned long& socket, bool socketMayBeClosed = false) const;
    bool ReadCurrentOccupant(CharacterOccupant& occupant) const;
    bool IsCurrent(const CharacterLoadTicket& ticket) const;

    const unsigned char* const m_objects;
    const size_t m_objectBytes;
    const unsigned m_index;
    CharacterCell& m_cell;
    CharacterPostSetup m_post;
    unsigned long m_lastTicket;
    unsigned long m_ticket;
    unsigned long m_socket;
    bool m_started;
    char m_name[Protocol::CustomDb::CharacterNameBytes + 1];
};
} // namespace Boot
} // namespace MyDll
