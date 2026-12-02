#pragma once

#include <stddef.h>

namespace MyDll
{
namespace Protocol
{
namespace DataServer
{
// 06-selection-native-integration § DataServer frame to occupant in isolation
enum
{
    CharacterReplyBytes = 0x3bc,
    CharacterIdentityBytes = 10,
    CharacterReplyMarker = 0xc2,
    CharacterReplyHead = 0x06,
    CharacterReplyLowSizeOffset = 2,
    CharacterReplyHeadOffset = 3,
    CharacterReplyResultOffset = 4,
    CharacterReplyIndexOffset = 6,
    CharacterReplyAccountOffset = 8,
    CharacterReplyNameOffset = 0x12,
    CharacterReplyMapOffset = 0x374,
    CharacterReplyControlOffset = 0x384
};

struct ExpectedCharacterReply
{
    unsigned index;
    char account[CharacterIdentityBytes];
    char character[CharacterIdentityBytes];
};

bool MatchesCharacterReply(const unsigned char* frame, size_t bytes, const ExpectedCharacterReply& expected);
} // namespace DataServer
} // namespace Protocol
} // namespace MyDll
