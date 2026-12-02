#include "M1GuildAttachment.h"

#include <string.h>

namespace MyDll
{
namespace Boot
{
namespace
{
// 0x004512b0, 0x004517d0 and 0x0042c9a7 use the live 100-member layout.
enum
{
    NodeName = 0x004,
    NodeMark = 0x00d,
    NodeTotalCount = 0x02e,
    NodeMasterName = 0x02f,
    NodeMasterIndex = 0x47b,
    NodeMasterUsed = 0x543,
    NodeWarState = 0x660,
    CharacterIdentityBytes = 10
};

unsigned ReadWord(const unsigned char* p)
{
    return p[0] | (static_cast<unsigned>(p[1]) << 8);
}

unsigned long ReadDword(const unsigned char* p)
{
    return ReadWord(p) | (static_cast<unsigned long>(ReadWord(p + 2)) << 16);
}
} // namespace

bool ReadFixtureMasterGuild(unsigned slot, unsigned long number, const char* character, const char* guild,
                            const unsigned char (&node)[GuildNodeFixtureBytes], Protocol::UnalliedGuildEntry& out)
{
    if (!number || number > 0xffff || ReadDword(node) != number || slot > 0xffff ||
        memcmp(node + NodeName, guild, Protocol::GuildNameBytes + 1) || node[NodeTotalCount] != 1 ||
        node[NodeMasterUsed] != 1 || memcmp(node + NodeMasterName, character, CharacterIdentityBytes) ||
        ReadWord(node + NodeMasterIndex) != slot || node[NodeWarState])
        return false;

    out.memberIndex = static_cast<unsigned short>(slot);
    out.guildNumber = static_cast<unsigned short>(number);
    out.master = true;
    memcpy(out.name, node + NodeName, sizeof(out.name));
    memcpy(out.mark, node + NodeMark, sizeof(out.mark));
    return true;
}
} // namespace Boot
} // namespace MyDll
