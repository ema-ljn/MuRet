#include "NpcShopQualification.h"

#include "HostBoot.h"
#include "Protocol/NpcShop.h"
#include "Protocol/Selection.h"

#include <string.h>
#include <windows.h>

namespace MyDll
{
namespace Boot
{
namespace
{
using namespace Protocol;

// 13-world-wire § Bulk extended shop control
const unsigned ObjectStride = 0xd0c;
const unsigned FirstPlayer = 0x12c0;
const unsigned ObjectConnected = 4;
const unsigned ObjectType = 0x5c;
const unsigned ObjectClass = 0x83;
const unsigned ObjectX = 0xd4;
const unsigned ObjectY = 0xd6;
const unsigned ObjectMap = 0xd9;
const unsigned ObjectTargetShop = 0x282;
const unsigned ObjectShop = 0x284;
const unsigned ObjectInterface = 0xc1e;
const unsigned InterfaceUseMask = 3;
const unsigned InterfaceTypeShift = 4;
const unsigned ShopInterfaceType = 3;
const unsigned ShopRange = 5;
const unsigned Lorencia = 0;
const unsigned Y = 131;
const unsigned Playing = 3;
const unsigned NpcType = 3;
const unsigned ViewHeaderBytes = 5;
const unsigned ViewRowBytes = ClientMerchantViewportBytes - ViewHeaderBytes;
const unsigned ViewCode = 0x13;

struct Merchant
{
    unsigned char kind;
    unsigned char shop;
    unsigned char x;
};

const Merchant Merchants[] = {{251, 0, 120}, {250, 3, 123}, {248, 4, 126}, {253, 5, 129}};
const unsigned MerchantCount = sizeof(Merchants) / sizeof(Merchants[0]);

enum Stage
{
    Idle,
    Opening,
    Acknowledged,
    Listed
};

struct VisibleNpc
{
    bool seen;
    unsigned actor;
};

VisibleNpc s_visible[MerchantCount];
unsigned s_selected;
Stage s_stage;

const unsigned char* Row(unsigned index)
{
    return GameServer102iObjects() + index * ObjectStride;
}

template <class T> T Read(const unsigned char* address)
{
    T result;
    memcpy(&result, address, sizeof(result));
    return result;
}

bool MatchesMerchant(unsigned index, const Merchant& merchant)
{
    if (index >= FirstPlayer)
        return false;
    const unsigned char* row = Row(index);
    return Read<DWORD>(row) == index && Read<DWORD>(row + ObjectConnected) == Playing && row[ObjectType] == NpcType &&
           Read<WORD>(row + ObjectClass) == merchant.kind && row[ObjectMap] == Lorencia &&
           Read<WORD>(row + ObjectShop) == merchant.shop && Read<WORD>(row + ObjectX) == merchant.x &&
           Read<WORD>(row + ObjectY) == Y;
}

bool CanReach(unsigned player, unsigned index)
{
    const Merchant& merchant = Merchants[index];
    const unsigned char* row = Row(player);
    const unsigned x = Read<WORD>(row + ObjectX);
    const unsigned y = Read<WORD>(row + ObjectY);
    return s_visible[index].seen && row[ObjectMap] == Lorencia && x + ShopRange >= merchant.x &&
           x <= merchant.x + ShopRange && y + ShopRange >= Y && y <= Y + ShopRange &&
           MatchesMerchant(s_visible[index].actor, merchant);
}

bool ActiveShop(unsigned player)
{
    const unsigned char* row = Row(player);
    const unsigned state = row[ObjectInterface];
    return (state & InterfaceUseMask) && state >> InterfaceTypeShift == ShopInterfaceType &&
           Read<WORD>(row + ObjectTargetShop) == Merchants[s_selected].shop && CanReach(player, s_selected);
}

unsigned FormatMerchantRow(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                           NpcShopReceipt record)
{
    unsigned count = 0;
    for (unsigned i = 0; i < MerchantCount; ++i)
    {
        const Merchant& merchant = Merchants[i];
        unsigned actor = 0;
        unsigned char translated[ClientMerchantViewportBytes];
        if (!TranslateMerchantViewport(packet, length, merchant.kind, merchant.x, Y, actor, translated) ||
            !MatchesMerchant(actor, merchant))
            continue;
        memcpy(out + ViewHeaderBytes + count * ViewRowBytes, translated + ViewHeaderBytes, ViewRowBytes);
        ++count;
        if (!s_visible[i].seen || s_visible[i].actor != actor)
            record("MARKET_VIEW", slot, merchant.shop, actor);
        s_visible[i].seen = true;
        s_visible[i].actor = actor;
    }
    if (!count)
        return 0;
    const unsigned size = ViewHeaderBytes + count * ViewRowBytes;
    const unsigned char header[] = {WideFrame, 0, static_cast<unsigned char>(size), ViewCode,
                                    static_cast<unsigned char>(count)};
    memcpy(out, header, sizeof(header));
    return size;
}

unsigned FormatMarketList(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                          NpcShopReceipt record)
{
    unsigned char translated[MaxClientShopListBytes];
    const unsigned size = TranslateNpcShopList(packet, length, translated);
    if (size <= ShopListHeaderBytes || size > MaxClientInventoryBytes)
        return 0;
    s_stage = Listed;
    memcpy(out, translated, size);
    record("MARKET_LIST", slot, Merchants[s_selected].shop, (size - ShopListHeaderBytes) / ClientInventoryRowBytes);
    return size;
}
} // namespace

void BeginNpcShopEpoch()
{
    memset(s_visible, 0, sizeof(s_visible));
    s_stage = Idle;
    s_selected = 0;
}

bool AdmitNpcShopFixtureRequest(unsigned head, const unsigned char* packet, unsigned length, unsigned slot,
                                unsigned encrypted, NpcShopReceipt record)
{
    const bool talk = head == ShopTalk && encrypted == 1 && length == ShopTalkRequestBytes - 1;
    const bool close = head == ShopList && !encrypted && length == ShopCloseRequestBytes;
    unsigned actor = 0;
    if ((!talk && !close) || !ReadNpcShopRequest(packet, length + encrypted, head, encrypted, actor))
        return false;
    if (close && s_stage == Listed && ActiveShop(slot))
    {
        s_stage = Idle;
        record("MARKET_CLOSE", slot, Merchants[s_selected].shop, 0);
        return true;
    }
    if (!talk || s_stage != Idle || (Row(slot)[ObjectInterface] & InterfaceUseMask))
        return false;
    for (unsigned i = 0; i < MerchantCount; ++i)
    {
        if (actor != s_visible[i].actor || !CanReach(slot, i))
            continue;
        s_selected = i;
        s_stage = Opening;
        record("MARKET_TALK", slot, Merchants[i].shop, actor);
        return true;
    }
    return false;
}

unsigned FormatNpcShopFixtureSend(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                                  NpcShopReceipt record)
{
    if (length >= ViewHeaderBytes && packet[0] == WideFrame)
    {
        if (packet[3] == ViewCode)
            return FormatMerchantRow(slot, packet, length, out, record);
        if (packet[3] == ShopList && s_stage == Acknowledged && ActiveShop(slot))
            return FormatMarketList(slot, packet, length, out, record);
    }
    if (s_stage != Opening || length != ShopTalkReplyBytes || packet[0] != ShortEncryptedFrame || packet[1] != length ||
        packet[2] != ShopTalk || packet[3] != 0 || !ActiveShop(slot))
        return 0;
    s_stage = Acknowledged;
    memcpy(out, packet, 4);
    memset(out + 4, 0, length - 4);
    return length;
}

unsigned FormatNpcShopFixtureInventory(unsigned, const unsigned char* packet, unsigned length,
                                       unsigned char (&out)[MaxClientInventoryBytes], NpcShopReceipt)
{
    if (length != InventoryHeaderBytes || packet[5] != 0)
        return 0;
    const InventoryItem inventory[InventorySlots] = {0};
    return TranslateInventory(packet, length, inventory, out);
}
} // namespace Boot
} // namespace MyDll
