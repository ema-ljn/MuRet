#pragma once

#include "Protocol/ExtendedCharacter.h"

namespace MyDll
{
namespace Boot
{
// 06-selection-native-integration § Isolated post-setup and CustomDB F1
enum
{
    CharacterCellBytes = 0x58
};

typedef unsigned char CharacterCell[CharacterCellBytes];
typedef unsigned char CharacterLoadRequest[Protocol::CustomDb::LoadRequestBytes];
typedef unsigned char CharacterSaveRequest[Protocol::CustomDb::SaveRequestBytes];

struct CharacterOccupant
{
    unsigned index;
    unsigned long token;
    char name[Protocol::CustomDb::CharacterNameBytes + 1];
    unsigned char map;
};

bool CaptureLoadedCharacterSave(const CharacterOccupant& current, const CharacterCell& cell, unsigned short leadership,
                                CharacterSaveRequest& request);
void StoreLoadedCharacter(CharacterCell& cell, const Protocol::CustomDb::LoadReply& reply);

struct PostSetupActions
{
    void* context;
    bool (*submitLoad)(void*, unsigned long transportGeneration, const CharacterLoadRequest&);
    void (*moveGate)(void*, unsigned index, unsigned gate);
};

enum PostSetupResult
{
    PostSetupSkipped,
    LoadSubmitted,
    LoadNotSubmitted
};

enum LoadReplyResult
{
    LoadReplyIgnored,
    LoadReplyApplied,
    LoadReplyFailed
};

// The owner serializes calls with slot transitions and keeps one tracker per slot.
class CharacterPostSetup
{
public:
    CharacterPostSetup(unsigned index, unsigned long transportGeneration);
    bool AdvanceTransport(unsigned long generation);
    bool IsOpenTransport(unsigned long generation) const;
    bool CloseTransport(unsigned long generation);

    // Actions must not re-enter the tracker; submitLoad copies the request before returning.
    PostSetupResult ContinueAfterStock(int stockResult, const CharacterOccupant& current, CharacterCell& cell,
                                       const PostSetupActions& actions);
    LoadReplyResult ApplyReply(unsigned long transportGeneration, const CharacterOccupant& current,
                               const unsigned char* frame, unsigned length, CharacterCell& cell);
    void Cancel();

private:
    CharacterPostSetup(const CharacterPostSetup&);
    CharacterPostSetup& operator=(const CharacterPostSetup&);

    enum Phase
    {
        Unused,
        Pending,
        Retired
    };

    const unsigned m_index;
    unsigned long m_transportGeneration;
    bool m_transportOpen;
    Phase m_phase;
    unsigned long m_token;
    char m_name[Protocol::CustomDb::CharacterNameBytes + 1];
};
} // namespace Boot
} // namespace MyDll
