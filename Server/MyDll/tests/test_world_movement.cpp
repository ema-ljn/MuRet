#include "Protocol/WorldMovement.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace
{
using namespace MyDll::Protocol;

void WalkKeepsTheActorDestinationAndDirection()
{
    const unsigned char stock[] = {0xc1, 8, 0x10, 0x12, 0xc1, 126, 125, 0x30};
    const unsigned char expected[] = {0xc1, 8, 0xd3, 0x12, 0xc1, 126, 125, 0x30};
    unsigned char out[WalkUpdateBytes];
    assert(TranslateWalkUpdate(stock, sizeof(stock), out));
    assert(memcmp(out, expected, sizeof(out)) == 0);
    assert(WalkUpdateIndex(out) == 4801);
    const WalkUpdateCell target = WalkUpdateDestination(out);
    assert(target.x == 126 && target.y == 125);
}

void ActionChangesOnlyTheEvidencedAnimation()
{
    unsigned char stock[] = {0xc1, 7, 0x18, 0x12, 0xc1, 3, 0x64};
    unsigned char out[ActionUpdateBytes];
    assert(TranslateActionUpdate(stock, sizeof(stock), out));
    assert(memcmp(out, stock, sizeof(out) - 1) == 0 && out[6] == 0x78);
    stock[6] = 0x63;
    assert(TranslateActionUpdate(stock, sizeof(stock), out));
    assert(memcmp(out, stock, sizeof(out)) == 0);
}

void NativePathLengthMatchesThePackedCellCount()
{
    const unsigned char facing[] = {0xc1, 6, 0xa3, 125, 125, 0x30};
    const unsigned char walk[] = {0xc1, 8, 0xa3, 125, 125, 0x43, 0x34, 0x40};
    assert(IsNativeWalkRequest(facing, sizeof(facing), 0));
    assert(IsNativeWalkRequest(walk, sizeof(walk), 0));
    assert(!IsNativeWalkRequest(walk, sizeof(walk) - 1, 0));
    assert(!IsNativeWalkRequest(walk, sizeof(walk), 1));
}

void WrongMoveShapeDoesNotWriteOutput()
{
    const unsigned char stock[] = {0xc1, 7, 0x10, 0x12, 0xc1, 126, 125};
    unsigned char expected[WalkUpdateBytes] = {0};
    unsigned char out[WalkUpdateBytes] = {0};
    assert(!TranslateWalkUpdate(stock, sizeof(stock), out));
    assert(memcmp(out, expected, sizeof(out)) == 0);
}
} // namespace

int main()
{
    WalkKeepsTheActorDestinationAndDirection();
    ActionChangesOnlyTheEvidencedAnimation();
    NativePathLengthMatchesThePackedCellCount();
    WrongMoveShapeDoesNotWriteOutput();
    puts("PASS M2 world movement (4 cases; no host routes published)");
    return 0;
}
