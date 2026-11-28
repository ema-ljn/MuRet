#include "DataServerCharacter.h"

#include <string.h>

namespace MyDll
{
namespace Protocol
{
namespace DataServer
{
namespace
{
const unsigned BlockedCharacterMask = 1;
} // namespace

bool MatchesCharacterReply(const unsigned char* frame, size_t bytes, const ExpectedCharacterReply& expected)
{
    if (!frame || bytes != CharacterReplyBytes || frame[0] != CharacterReplyMarker ||
        frame[CharacterReplyHeadOffset] != CharacterReplyHead || !frame[CharacterReplyResultOffset] ||
        (frame[CharacterReplyControlOffset] & BlockedCharacterMask))
        return false;
    const unsigned declared = (static_cast<unsigned>(frame[1]) << 8) | frame[CharacterReplyLowSizeOffset];
    const unsigned index =
        frame[CharacterReplyIndexOffset] | (static_cast<unsigned>(frame[CharacterReplyIndexOffset + 1]) << 8);
    return declared == bytes && index == expected.index &&
           !memcmp(frame + CharacterReplyAccountOffset, expected.account, sizeof(expected.account)) &&
           !memcmp(frame + CharacterReplyNameOffset, expected.character, sizeof(expected.character));
}
} // namespace DataServer
} // namespace Protocol
} // namespace MyDll
