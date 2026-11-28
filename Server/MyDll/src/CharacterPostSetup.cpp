#include "CharacterPostSetup.h"

#include "CharacterSetup.h"
#include "Protocol/ExtendedCharacter.h"

#include <string.h>

namespace MyDll
{
namespace Boot
{
namespace
{
enum
{
    MarriageStateOffset = 0x04,
    PartnerNameOffset = 0x08,
    MarriageValueOffset = 0x14,
    PointsOffset = 0x1c,
    ExtendedLevelOffset = 0x2c,
    LoadFlagOffset = 0x34,
    Unmarried = 0,
    FirstPartner = 3,
    SecondPartner = 4,
    FirstEventMap = 18,
    LastEventMap = 23,
    ExitEventGate = 22
};

const unsigned long MarriageSignBit = 0x80000000UL;

void WriteDword(unsigned char* bytes, unsigned long value)
{
    for (unsigned i = 0; i < 4; ++i)
        bytes[i] = static_cast<unsigned char>(value >> (8 * i));
}

unsigned long ReadDword(const unsigned char* bytes)
{
    unsigned long value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= static_cast<unsigned long>(bytes[i]) << (8 * i);
    return value;
}

unsigned MarriageState(unsigned long value)
{
    if (!value)
        return Unmarried;
    return value & MarriageSignBit ? FirstPartner : SecondPartner;
}

} // namespace

void StoreLoadedCharacter(CharacterCell& cell, const Protocol::CustomDb::LoadReply& reply)
{
    WriteDword(cell + MarriageValueOffset, reply.marriageValue);
    WriteDword(cell + MarriageStateOffset, MarriageState(reply.marriageValue));
    memcpy(cell + PartnerNameOffset, reply.partner, sizeof(reply.partner));
    WriteDword(cell + PointsOffset, reply.points);
    WriteDword(cell + ExtendedLevelOffset, reply.extendedLevel);
    WriteDword(cell + LoadFlagOffset, 1);
}

bool CaptureLoadedCharacterSave(const CharacterOccupant& current, const CharacterCell& cell, unsigned short leadership,
                                CharacterSaveRequest& request)
{
    if (!ReadDword(cell + LoadFlagOffset))
        return false;
    Protocol::CustomDb::SaveFields fields;
    fields.marriageValue = ReadDword(cell + MarriageValueOffset);
    fields.points = ReadDword(cell + PointsOffset);
    memcpy(fields.partner, cell + PartnerNameOffset, sizeof(fields.partner));
    fields.leadership = leadership;
    return Protocol::CustomDb::BuildSaveRequest(current.index, current.name, fields, request);
}

CharacterPostSetup::CharacterPostSetup(unsigned index, unsigned long transportGeneration)
    : m_index(index), m_transportGeneration(transportGeneration), m_transportOpen(transportGeneration != 0),
      m_phase(Unused), m_token(0)
{
}

bool CharacterPostSetup::AdvanceTransport(unsigned long generation)
{
    if (generation <= m_transportGeneration)
        return false;
    m_transportGeneration = generation;
    m_transportOpen = true;
    m_phase = Unused;
    m_token = 0;
    return true;
}

bool CharacterPostSetup::IsOpenTransport(unsigned long generation) const
{
    return m_transportOpen && generation == m_transportGeneration;
}

bool CharacterPostSetup::CloseTransport(unsigned long generation)
{
    if (!IsOpenTransport(generation))
        return false;
    m_transportOpen = false;
    m_phase = Retired;
    m_token = 0;
    return true;
}

// 0x1002b5cb
PostSetupResult CharacterPostSetup::ContinueAfterStock(int stockResult, const CharacterOccupant& current,
                                                       CharacterCell& cell, const PostSetupActions& actions)
{
    const bool inEvent = current.map >= FirstEventMap && current.map <= LastEventMap;
    if (!stockResult || m_phase != Unused || !m_transportOpen || !IsPlayableCharacterIndex(m_index) ||
        current.index != m_index || !current.token || !actions.submitLoad || (inEvent && !actions.moveGate) ||
        !memchr(current.name, 0, sizeof(current.name)))
        return PostSetupSkipped;

    CharacterLoadRequest request;
    if (!Protocol::CustomDb::BuildLoadRequest(m_index, current.name, request))
        return PostSetupSkipped;

    m_token = current.token;
    memcpy(m_name, current.name, sizeof(m_name));
    memset(cell, 0, sizeof(cell));
    const bool submitted = actions.submitLoad(actions.context, m_transportGeneration, request);
    m_phase = submitted ? Pending : Retired;
    if (inEvent)
        actions.moveGate(actions.context, m_index, ExitEventGate);
    return submitted ? LoadSubmitted : LoadNotSubmitted;
}

LoadReplyResult CharacterPostSetup::ApplyReply(unsigned long transportGeneration, const CharacterOccupant& current,
                                               const unsigned char* frame, unsigned length, CharacterCell& cell)
{
    if (m_phase != Pending || !IsOpenTransport(transportGeneration) || current.index != m_index ||
        current.token != m_token || !memchr(current.name, 0, sizeof(current.name)) || strcmp(current.name, m_name) != 0)
        return LoadReplyIgnored;

    Protocol::CustomDb::LoadReply reply;
    if (!Protocol::CustomDb::ReadLoadReply(frame, length, reply) || reply.index != m_index ||
        strcmp(reply.name, m_name) != 0)
        return LoadReplyIgnored;

    m_phase = Retired;
    if (!reply.succeeded)
    {
        WriteDword(cell + LoadFlagOffset, 0);
        return LoadReplyFailed;
    }
    StoreLoadedCharacter(cell, reply);
    return LoadReplyApplied;
}

void CharacterPostSetup::Cancel()
{
    m_phase = Retired;
}
} // namespace Boot
} // namespace MyDll
