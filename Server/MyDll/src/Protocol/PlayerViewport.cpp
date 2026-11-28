#include "PlayerViewport.h"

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
    ActorIndexMask = 0x7fff,
    RowCountOffset = PlayerViewportHeaderBytes - 1,
    RightHandOffset = 5,
    LeftHandOffset = 6,
    EffectFirstOffset = 14,
    EffectSecondOffset = 15,
    StockEffectsOffset = 16,
    ClientEffectsOffset = 24,
    LeftPackedOffset = 17,
    ExtendedArmorOffset = 18,
    StockNameOffset = 18,
    ClientNameOffset = 28,
    EmptyHand = 0xff,
    EmptyHighNibble = 0xf0
};

bool HasPlayerHeader(const unsigned char* stock, unsigned length)
{
    return stock && length >= PlayerViewportHeaderBytes && (stock[0] == WideFrame || stock[0] == WideEncryptedFrame) &&
           stock[1] == length >> 8 && stock[2] == (length & 0xff) && stock[3] == PlayerViewportOpcode;
}

bool MatchesEmptyActor(const unsigned char* source, const NeutralViewportActor& actor)
{
    const unsigned index = (static_cast<unsigned>(source[0]) << 8) | source[1];
    return (index & ActorIndexMask) == actor.index && source[RightHandOffset] == EmptyHand &&
           source[LeftHandOffset] == EmptyHand;
}

void WriteNeutralRow(const unsigned char* source, const NeutralViewportActor& actor, unsigned char* row)
{
    const unsigned char emptyArmor[] = {0xff, 0xff, 0xf0};
    memset(row, 0, ClientPlayerViewportRowBytes);
    memcpy(row, source, StockNameOffset);
    row[LeftHandOffset] = EmptyHighNibble;
    row[EffectFirstOffset] = actor.effectFirst;
    row[EffectSecondOffset] = actor.effectSecond;
    row[StockEffectsOffset] = EmptyHighNibble;
    row[LeftPackedOffset] = EmptyHand;
    memcpy(row + ExtendedArmorOffset, emptyArmor, sizeof(emptyArmor));
    memcpy(row + ClientEffectsOffset, source + StockEffectsOffset, StockNameOffset - StockEffectsOffset);
    memcpy(row + ClientNameOffset, source + StockNameOffset, StockPlayerViewportRowBytes - StockNameOffset);
}
} // namespace

// 0x10008dcf
unsigned TranslateNeutralPlayerViewport(const unsigned char* stock, unsigned length, const NeutralViewportActor* actors,
                                        unsigned actorCount, unsigned char (&out)[MaxClientPlayerViewportBytes])
{
    if (!HasPlayerHeader(stock, length) || actorCount > MaxPlayerViewportRows || stock[RowCountOffset] != actorCount ||
        length != PlayerViewportHeaderBytes + actorCount * StockPlayerViewportRowBytes || (actorCount && !actors))
        return 0;
    const unsigned char* const rows = stock + PlayerViewportHeaderBytes;
    for (unsigned check = 0; check < actorCount; ++check)
        if (!MatchesEmptyActor(rows + check * StockPlayerViewportRowBytes, actors[check]))
            return 0;

    const unsigned result = PlayerViewportHeaderBytes + actorCount * ClientPlayerViewportRowBytes;
    memcpy(out, stock, PlayerViewportHeaderBytes);
    out[1] = static_cast<unsigned char>(result >> 8);
    out[2] = static_cast<unsigned char>(result);
    for (unsigned i = 0; i < actorCount; ++i)
        WriteNeutralRow(rows + i * StockPlayerViewportRowBytes, actors[i],
                        out + PlayerViewportHeaderBytes + i * ClientPlayerViewportRowBytes);
    return result;
}

bool TranslateFixtureViewport(const unsigned char* stock, unsigned length, const NeutralViewportActor& actor,
                              const char (&character)[PlayerViewportNameBytes],
                              unsigned char (&out)[ClientSinglePlayerViewportBytes])
{
    if (length != StockSinglePlayerViewportBytes || !HasPlayerHeader(stock, length) || stock[0] != WideFrame ||
        stock[RowCountOffset] != 1)
        return false;
    const unsigned char* const row = stock + PlayerViewportHeaderBytes;
    if (!MatchesEmptyActor(row, actor) || memcmp(row + StockNameOffset, character, sizeof(character)))
        return false;
    memcpy(out, stock, PlayerViewportHeaderBytes);
    out[2] = sizeof(out);
    WriteNeutralRow(row, actor, out + PlayerViewportHeaderBytes);
    return true;
}
} // namespace Protocol
} // namespace MyDll
