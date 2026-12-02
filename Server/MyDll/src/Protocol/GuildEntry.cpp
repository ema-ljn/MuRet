#include "GuildEntry.h"

#include "Selection.h"

#include <string.h>

namespace MyDll
{
namespace Protocol
{
namespace
{
enum
{
    SizeHigh = 1,
    SizeLow = 2,
    WideHead = 3,
    Count = 4,
    StockMemberHead = 0x5b,
    StockMemberIndex = 5,
    StockGuildNumber = 7,
    ClientMemberHead = 0x65,
    MemberGuildNumber = 5,
    MemberStatus = 9,
    MemberIndex = 12,
    MasterStatus = 0x80,
    ClientIdentityHead = 0x66,
    IdentityGuildNumber = 4,
    IdentityName = 17,
    IdentityMark = IdentityName + GuildNameBytes
};

unsigned ReadBigEndianWord(const unsigned char* bytes)
{
    return (static_cast<unsigned>(bytes[0]) << 8) | bytes[1];
}

void WriteGuildNumber(unsigned char* bytes, unsigned short number)
{
    bytes[0] = static_cast<unsigned char>(number);
    bytes[1] = static_cast<unsigned char>(number >> 8);
}

bool MatchesAttachment(const unsigned char* stock, unsigned length, const UnalliedGuildEntry& attached)
{
    return stock && length == GuildEntryStockBytes && stock[0] == WideFrame && stock[SizeHigh] == 0 &&
           stock[SizeLow] == length && stock[WideHead] == StockMemberHead && stock[Count] == 1 &&
           attached.guildNumber && attached.name[0] &&
           ReadBigEndianWord(stock + StockMemberIndex) == attached.memberIndex &&
           ReadBigEndianWord(stock + StockGuildNumber) == attached.guildNumber;
}
} // namespace

// 0x1000b7f0, one attached member without a union.
bool TranslateUnalliedGuildEntry(const unsigned char* stock, unsigned length, const UnalliedGuildEntry& attached,
                                 GuildEntryFrames& out)
{
    if (!MatchesAttachment(stock, length, attached))
        return false;

    memset(&out, 0, sizeof(out));
    out.member[0] = WideFrame;
    out.member[SizeLow] = GuildEntryMemberBytes;
    out.member[WideHead] = ClientMemberHead;
    out.member[Count] = 1;
    WriteGuildNumber(out.member + MemberGuildNumber, attached.guildNumber);
    out.member[MemberStatus] = static_cast<unsigned char>(attached.master ? MasterStatus : 0);
    memcpy(out.member + MemberIndex, stock + StockMemberIndex, sizeof(attached.memberIndex));

    out.identity[0] = ShortFrame;
    out.identity[1] = GuildEntryIdentityBytes;
    out.identity[2] = ClientIdentityHead;
    WriteGuildNumber(out.identity + IdentityGuildNumber, attached.guildNumber);
    memcpy(out.identity + IdentityName, attached.name, sizeof(attached.name));
    memcpy(out.identity + IdentityMark, attached.mark, sizeof(attached.mark));
    return true;
}
} // namespace Protocol
} // namespace MyDll
