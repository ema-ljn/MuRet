#pragma once

#include "CharacterLoadBinding.h"

namespace MyDll
{
namespace Boot
{
struct CharacterEntryStages
{
    void* context;
    void (*mapJoin)(void*, unsigned);
    void (*inventory)(void*, unsigned);
    void (*skills)(void*, unsigned);
    void (*guildRequest)(void*, unsigned);
};

// The serialized owner supplies private stages that do not publish or re-enter.
bool StageCharacterEntry(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket, const PostSetupActions& post,
                         const CharacterEntryStages& stages);
} // namespace Boot
} // namespace MyDll
