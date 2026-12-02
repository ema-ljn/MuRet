#include "Protocol/PlayerViewport.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace
{
using namespace MyDll::Protocol;

const unsigned char StockRow[StockPlayerViewportRowBytes] = {
    0x92, 0xc1, 125, 124, 0x21, 0xff, 0xff, 0xff, 0xff, 0xff, 0, 0, 0,   0,   0,    0,
    0x33, 0x44, 'Q', 'a', 'V',  'p',  0,    0,    0,    0,    0, 0, 126, 124, 0x31, 0};
const unsigned char ClientRow[ClientPlayerViewportRowBytes] = {
    0x92, 0xc1, 125,  124,  0x21, 0xff, 0xf0, 0xff, 0xff, 0xff, 0, 0, 0, 0, 7, 9, 0xf0, 0xff, 0xff, 0xff, 0xf0, 0,
    0,    0,    0x33, 0x44, 0,    0,    'Q',  'a',  'V',  'p',  0, 0, 0, 0, 0, 0, 126,  124,  0x31, 0,    0,    0};

void WalkPeerKeepsIdentitySpawnFlagAndCoordinates()
{
    unsigned char stock[PlayerViewportHeaderBytes + sizeof(StockRow)] = {0xc2, 0, sizeof(stock), 0x12, 1};
    memcpy(stock + PlayerViewportHeaderBytes, StockRow, sizeof(StockRow));
    const NeutralViewportActor actor = {4801, 7, 9};
    unsigned char out[MaxClientPlayerViewportBytes];
    const unsigned bytes = TranslateNeutralPlayerViewport(stock, sizeof(stock), &actor, 1, out);
    assert(bytes == PlayerViewportHeaderBytes + sizeof(ClientRow));
    assert(out[0] == 0xc2 && out[1] == 0 && out[2] == bytes && out[3] == 0x12 && out[4] == 1);
    assert(memcmp(out + PlayerViewportHeaderBytes, ClientRow, sizeof(ClientRow)) == 0);
}

void MissingOrWrongSnapshotDoesNotEmitAnyRows()
{
    unsigned char stock[PlayerViewportHeaderBytes + 2 * sizeof(StockRow)] = {0xc2, 0, sizeof(stock), 0x12, 2};
    memcpy(stock + PlayerViewportHeaderBytes, StockRow, sizeof(StockRow));
    memcpy(stock + PlayerViewportHeaderBytes + sizeof(StockRow), StockRow, sizeof(StockRow));
    stock[PlayerViewportHeaderBytes + sizeof(StockRow) + 1] = 0xc2;
    const NeutralViewportActor wrong[] = {{4801, 7, 9}, {4803, 7, 9}};
    unsigned char expected[MaxClientPlayerViewportBytes] = {0};
    unsigned char out[MaxClientPlayerViewportBytes] = {0};
    assert(!TranslateNeutralPlayerViewport(stock, sizeof(stock), wrong, 1, out));
    assert(!TranslateNeutralPlayerViewport(stock, sizeof(stock), wrong, 2, out));
    assert(memcmp(out, expected, sizeof(out)) == 0);
}

void FixtureViewportKeepsOnlyTheAttestedPeer()
{
    unsigned char stock[StockSinglePlayerViewportBytes] = {0xc2, 0, sizeof(stock), 0x12, 1};
    memcpy(stock + PlayerViewportHeaderBytes, StockRow, sizeof(StockRow));
    const NeutralViewportActor peer = {4801, 7, 9};
    const NeutralViewportActor wrong = {4802, 7, 9};
    const char character[10] = "QaVp";
    const char previousOccupant[10] = "QaOld";
    unsigned char blank[ClientSinglePlayerViewportBytes] = {0};
    unsigned char out[ClientSinglePlayerViewportBytes] = {0};
    assert(!TranslateFixtureViewport(stock, sizeof(stock), peer, previousOccupant, out));
    assert(!TranslateFixtureViewport(stock, sizeof(stock), wrong, character, out));
    assert(!TranslateFixtureViewport(stock, sizeof(stock) - 1, peer, character, out));
    assert(memcmp(out, blank, sizeof(out)) == 0);
    assert(TranslateFixtureViewport(stock, sizeof(stock), peer, character, out));
    assert(out[0] == 0xc2 && out[1] == 0 && out[2] == sizeof(out) && out[3] == 0x12 && out[4] == 1);
    assert(memcmp(out + PlayerViewportHeaderBytes, ClientRow, sizeof(ClientRow)) == 0);
}
} // namespace

int main()
{
    WalkPeerKeepsIdentitySpawnFlagAndCoordinates();
    MissingOrWrongSnapshotDoesNotEmitAnyRows();
    FixtureViewportKeepsOnlyTheAttestedPeer();
    puts("PASS M2 neutral player viewport (3 cases; supplied snapshots only)");
    return 0;
}
