#pragma once

namespace MyDll
{
namespace Protocol
{
// 13-world-wire § Neutral player viewport
enum
{
    PlayerViewportOpcode = 0x12,
    PlayerViewportHeaderBytes = 5,
    StockPlayerViewportRowBytes = 32,
    ClientPlayerViewportRowBytes = 44,
    StockSinglePlayerViewportBytes = PlayerViewportHeaderBytes + StockPlayerViewportRowBytes,
    ClientSinglePlayerViewportBytes = PlayerViewportHeaderBytes + ClientPlayerViewportRowBytes,
    PlayerViewportNameBytes = 10,
    MaxPlayerViewportRows = 75,
    MaxClientPlayerViewportBytes = PlayerViewportHeaderBytes + MaxPlayerViewportRows * ClientPlayerViewportRowBytes
};

struct NeutralViewportActor
{
    unsigned short index;
    unsigned char effectFirst;
    unsigned char effectSecond;
};

// The caller attests empty equipment and neutral side, map, and authority before taking the snapshot.
unsigned TranslateNeutralPlayerViewport(const unsigned char* stock, unsigned length, const NeutralViewportActor* actors,
                                        unsigned actorCount, unsigned char (&out)[MaxClientPlayerViewportBytes]);
bool TranslateFixtureViewport(const unsigned char* stock, unsigned length, const NeutralViewportActor& actor,
                              const char (&character)[PlayerViewportNameBytes],
                              unsigned char (&out)[ClientSinglePlayerViewportBytes]);
} // namespace Protocol
} // namespace MyDll
