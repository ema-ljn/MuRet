#pragma once

namespace MyDll
{
namespace Protocol
{
// 13-world-wire § Movement
enum
{
    NativeWalkRequest = 0xa3,
    StockWalkUpdate = 0x10,
    ClientWalkUpdate = 0xd3,
    WorldAction = 0x18,
    WalkUpdateBytes = 8,
    ActionUpdateBytes = 7
};

struct WalkUpdateCell
{
    unsigned char x;
    unsigned char y;
};

bool IsNativeWalkRequest(const unsigned char* packet, unsigned length, unsigned encrypted);
bool TranslateWalkUpdate(const unsigned char* stock, unsigned length, unsigned char (&out)[WalkUpdateBytes]);
unsigned WalkUpdateIndex(const unsigned char (&packet)[WalkUpdateBytes]);
WalkUpdateCell WalkUpdateDestination(const unsigned char (&packet)[WalkUpdateBytes]);
bool TranslateActionUpdate(const unsigned char* stock, unsigned length, unsigned char (&out)[ActionUpdateBytes]);
} // namespace Protocol
} // namespace MyDll
