#pragma once

namespace MyDll
{
namespace Protocol
{
// 06-selection-native-integration § Guild delivery after stock entry
enum
{
    GuildNameBytes = 8,
    GuildMarkBytes = 32,
    GuildEntryStockBytes = 9,
    GuildEntryMemberBytes = 17,
    GuildEntryIdentityBytes = 60
};

struct UnalliedGuildEntry
{
    unsigned short memberIndex;
    unsigned short guildNumber;
    bool master;
    char name[GuildNameBytes];
    unsigned char mark[GuildMarkBytes];
};

struct GuildEntryFrames
{
    unsigned char member[GuildEntryMemberBytes];
    unsigned char identity[GuildEntryIdentityBytes];
};

bool TranslateUnalliedGuildEntry(const unsigned char* stock, unsigned length, const UnalliedGuildEntry& attached,
                                 GuildEntryFrames& out);
} // namespace Protocol
} // namespace MyDll
