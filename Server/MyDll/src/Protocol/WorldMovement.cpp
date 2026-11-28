#include "WorldMovement.h"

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
    PathHeaderOffset = 5,
    MinWalkRequestBytes = PathHeaderOffset + 1,
    MaxWalkSteps = 13,
    MaxDirection = 7,
    DirectionBits = 4,
    NibbleMask = 0x0f,
    WalkIndexOffset = 3,
    WalkXOffset = 5,
    WalkYOffset = 6,
    AnimationOffset = ActionUpdateBytes - 1,
    StockAnimation = 0x64,
    ClientAnimation = 0x78
};

bool HasHeader(const unsigned char* packet, unsigned bytes, unsigned head)
{
    return packet && bytes >= 3 && packet[0] == ShortFrame && packet[1] == bytes && packet[2] == head;
}

unsigned StepDirection(const unsigned char* path, unsigned step)
{
    const unsigned pair = path[(step + 1) / 2];
    return step % 2 == 1 ? pair >> DirectionBits : pair & NibbleMask;
}
} // namespace

bool IsNativeWalkRequest(const unsigned char* packet, unsigned length, unsigned encrypted)
{
    if (encrypted || length < MinWalkRequestBytes || !HasHeader(packet, length, NativeWalkRequest))
        return false;
    const unsigned char* const path = packet + PathHeaderOffset;
    const unsigned steps = path[0] & NibbleMask;
    if (steps > MaxWalkSteps || (path[0] >> DirectionBits) > MaxDirection ||
        length != MinWalkRequestBytes + (steps + 1) / 2)
        return false;
    for (unsigned step = 1; step <= steps; ++step)
        if (StepDirection(path, step) > MaxDirection)
            return false;
    return true;
}

unsigned WalkUpdateIndex(const unsigned char (&packet)[WalkUpdateBytes])
{
    return (static_cast<unsigned>(packet[WalkIndexOffset]) << 8) | packet[WalkIndexOffset + 1];
}

WalkUpdateCell WalkUpdateDestination(const unsigned char (&packet)[WalkUpdateBytes])
{
    const WalkUpdateCell cell = {packet[WalkXOffset], packet[WalkYOffset]};
    return cell;
}

// 0x10007fa8
bool TranslateWalkUpdate(const unsigned char* stock, unsigned length, unsigned char (&out)[WalkUpdateBytes])
{
    if (length != WalkUpdateBytes || !HasHeader(stock, length, StockWalkUpdate))
        return false;
    memmove(out, stock, length);
    out[2] = ClientWalkUpdate;
    return true;
}

// 0x10009a87
bool TranslateActionUpdate(const unsigned char* stock, unsigned length, unsigned char (&out)[ActionUpdateBytes])
{
    if (length != ActionUpdateBytes || !HasHeader(stock, length, WorldAction))
        return false;
    memmove(out, stock, length);
    if (out[AnimationOffset] == StockAnimation)
        out[AnimationOffset] = ClientAnimation;
    return true;
}
} // namespace Protocol
} // namespace MyDll
