#pragma once

#include "Protocol/GuildEntry.h"

namespace MyDll
{
namespace Boot
{
// 06-selection-native-integration § Guild delivery after stock entry.
enum
{
    GuildNodeFixtureBytes = 0x661
};

bool ReadFixtureMasterGuild(unsigned slot, unsigned long number, const char* character, const char* guild,
                            const unsigned char (&node)[GuildNodeFixtureBytes], Protocol::UnalliedGuildEntry& out);
} // namespace Boot
} // namespace MyDll
