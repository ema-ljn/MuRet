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

// 13-world-wire § Bounded candidate purchase
const unsigned StockRowStride = 0xd0c;
const unsigned FirstPlayerIndex = 0x12c0;
const unsigned RowConnected = 4;
const unsigned RowType = 0x5c;
const unsigned RowClass = 0x83;
const unsigned RowMoney = 0x94;
const unsigned RowX = 0xd4;
const unsigned RowY = 0xd6;
const unsigned RowMap = 0xd9;
const unsigned RowTargetShop = 0x282;
const unsigned RowShop = 0x284;
const unsigned RowInterface = 0xc1e;
const unsigned RowInventory = 0xc24;
const unsigned ItemStride = 0x84;
const unsigned ItemType = 6;
const unsigned ItemTranslation = 0x79;
const unsigned NpcType = 3;
const unsigned PotionGirl = 253;
const unsigned PotionShop = 5;
const unsigned PotionGirlX = 124;
const unsigned PotionGirlY = 135;
const unsigned TalkRange = 5;
const unsigned Lorencia = 0;
const unsigned InterfaceUseMask = 3;
const unsigned InterfaceTypeShift = 4;
const unsigned ShopInterface = 3;
const unsigned OrbOfFireSlash = 0x190;
const unsigned ShopSlot = 0;
const unsigned FirstBagSlot = 12;
const unsigned EmptyItem = 0xffff;
const unsigned RejectedPurchase = 0xff;
const unsigned InitialZen = 1000000;

enum ShopStage
{
    WaitingForMerchant,
    MerchantVisible,
    Opening,
    Acknowledged,
    Listed,
    Buying,
    Finished,
    ClosedShop
};

ShopStage s_stage;
unsigned s_merchant;
bool s_attempted;
bool s_succeeded;
bool s_balanceObserved;
unsigned long s_balanceAfter;
unsigned s_bagSlot;

const unsigned char* Row(unsigned index)
{
    return GameServer102iObjects() + index * StockRowStride;
}

template <class T> T Read(const unsigned char* address)
{
    T result;
    memcpy(&result, address, sizeof(result));
    return result;
}

bool IsPotionGirl(unsigned index)
{
    if (index >= FirstPlayerIndex)
        return false;
    const unsigned char* row = Row(index);
    return Read<DWORD>(row) == index && Read<DWORD>(row + RowConnected) == 3 && row[RowType] == NpcType &&
           Read<WORD>(row + RowClass) == PotionGirl && row[RowMap] == Lorencia &&
           Read<WORD>(row + RowShop) == PotionShop && Read<WORD>(row + RowX) == PotionGirlX &&
           Read<WORD>(row + RowY) == PotionGirlY;
}

bool InRange(unsigned player)
{
    const unsigned char* row = Row(player);
    const unsigned x = Read<WORD>(row + RowX);
    const unsigned y = Read<WORD>(row + RowY);
    return x >= PotionGirlX - TalkRange && x <= PotionGirlX + TalkRange && y >= PotionGirlY - TalkRange &&
           y <= PotionGirlY + TalkRange;
}

bool ActiveShop(unsigned player)
{
    const unsigned char* row = Row(player);
    const unsigned state = row[RowInterface];
    return (state & InterfaceUseMask) != 0 && state >> InterfaceTypeShift == ShopInterface &&
           Read<WORD>(row + RowTargetShop) == PotionShop && InRange(player) && IsPotionGirl(s_merchant);
}

bool ReadItem(unsigned player, unsigned slot, InventoryItem& item)
{
    if (slot >= InventorySlots)
        return false;
    const DWORD address = Read<DWORD>(Row(player) + RowInventory);
    if (!address || address > MAXDWORD - InventorySlots * ItemStride)
        return false;
    unsigned char snapshot[ItemStride];
    SIZE_T bytes = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address + slot * ItemStride), snapshot,
                           sizeof(snapshot), &bytes) ||
        bytes != sizeof(snapshot))
        return false;
    item.type = Read<WORD>(snapshot + ItemType);
    item.translationFlags = snapshot[ItemTranslation];
    return true;
}

unsigned FormatVisibleMerchant(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                               NpcShopReceipt record)
{
    unsigned actor = 0;
    unsigned char translated[ClientMerchantViewportBytes];
    if (!TranslateMerchantViewport(packet, length, PotionGirl, PotionGirlX, PotionGirlY, actor, translated) ||
        !IsPotionGirl(actor))
        return 0;
    if (s_stage == WaitingForMerchant)
    {
        s_merchant = actor;
        s_stage = MerchantVisible;
        record("SHOP_VIEW", slot, actor, sizeof(translated));
    }
    memcpy(out, translated, sizeof(translated));
    return sizeof(translated);
}

unsigned FormatShopList(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                        NpcShopReceipt record)
{
    if (s_stage != Acknowledged || length != ShopListHeaderBytes + StockInventoryRowBytes || !ActiveShop(slot) ||
        packet[ShopListHeaderBytes] != ShopSlot ||
        !MatchesOrdinaryShopItem(packet + ShopListHeaderBytes + 1, OrbOfFireSlash))
        return 0;
    unsigned char translated[MaxClientShopListBytes];
    const unsigned size = TranslateNpcShopList(packet, length, translated);
    if (!size)
        return 0;
    s_stage = Listed;
    memcpy(out, translated, size);
    record("SHOP_LIST", slot, OrbOfFireSlash, size);
    return size;
}

unsigned FormatPurchase(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                        NpcShopReceipt record)
{
    unsigned char translated[ClientPurchaseBytes];
    if (!TranslatePurchaseReply(packet, length, translated))
        return 0;
    s_stage = Finished;
    const unsigned result = translated[3];
    InventoryItem item;
    if (result != RejectedPurchase)
    {
        if (!s_balanceObserved || result != FirstBagSlot || !ReadItem(slot, result, item) ||
            item.type != OrbOfFireSlash || !MatchesOrdinaryShopItem(packet + 4, OrbOfFireSlash))
            return 0;
        s_succeeded = true;
        s_bagSlot = result;
    }
    memcpy(out, translated, sizeof(translated));
    record(s_succeeded ? "SHOP_ITEM" : "SHOP_REJECTED", slot, result, s_succeeded ? OrbOfFireSlash : 0);
    return sizeof(translated);
}
} // namespace

void BeginNpcShopEpoch()
{
    s_stage = WaitingForMerchant;
    s_merchant = 0;
}

bool AdmitNpcShopFixtureRequest(unsigned head, const unsigned char* packet, unsigned length, unsigned slot,
                                unsigned encrypted, NpcShopReceipt record)
{
    const bool nativeDecrypt = (head == ShopTalk && length == ShopTalkRequestBytes - 1) ||
                               (head == ShopPurchase && length == ShopBuyRequestBytes - 1);
    const bool plainClose = head == ShopList && !encrypted && length == ShopCloseRequestBytes;
    if (!(encrypted == 1 && nativeDecrypt) && !plainClose)
        return false;
    // The pinned C3 handler's logical length omits the final byte of its normalized C1 frame.
    unsigned argument = 0;
    if (!ReadNpcShopRequest(packet, length + encrypted, head, encrypted, argument))
        return false;
    if (head == ShopTalk && s_stage == MerchantVisible && !s_attempted && argument == s_merchant &&
        !(Row(slot)[RowInterface] & InterfaceUseMask) && IsPotionGirl(argument) && InRange(slot))
    {
        s_stage = Opening;
        record("SHOP_TALK_RX", slot, argument, length);
        return true;
    }
    if (head == ShopPurchase && s_stage == Listed && !s_attempted && argument == ShopSlot && ActiveShop(slot))
    {
        InventoryItem empty;
        if (Read<DWORD>(Row(slot) + RowMoney) != InitialZen || !ReadItem(slot, FirstBagSlot, empty) ||
            empty.type != EmptyItem)
            return false;
        s_attempted = true;
        s_stage = Buying;
        record("SHOP_BUY_RX", slot, argument, InitialZen);
        return true;
    }
    if (head != ShopList || (s_stage != Listed && s_stage != Finished) || !ActiveShop(slot))
        return false;
    s_stage = ClosedShop;
    record("SHOP_CLOSE_RX", slot, 0, 0);
    return true;
}

unsigned FormatNpcShopFixtureSend(unsigned slot, const unsigned char* packet, unsigned length, unsigned char* out,
                                  NpcShopReceipt record)
{
    if (length < 3)
        return 0;
    if (packet[0] == WideFrame && length >= 5)
    {
        if (packet[3] == ShopList)
            return FormatShopList(slot, packet, length, out, record);
        return FormatVisibleMerchant(slot, packet, length, out, record);
    }
    if (s_stage == Opening && length == ShopTalkReplyBytes && packet[0] == ShortEncryptedFrame && packet[1] == length &&
        packet[2] == ShopTalk && packet[3] == 0 && ActiveShop(slot))
    {
        s_stage = Acknowledged;
        memcpy(out, packet, 4);
        memset(out + 4, 0, length - 4);
        return length;
    }
    if (s_stage != Buying || !ActiveShop(slot))
        return 0;
    if (packet[2] == ShopPurchase)
        return FormatPurchase(slot, packet, length, out, record);
    const unsigned long balance = Read<DWORD>(Row(slot) + RowMoney);
    unsigned char translated[ClientShopBalanceBytes];
    if (balance >= InitialZen || !TranslateShopBalance(packet, length, balance, translated))
        return 0;
    s_balanceObserved = true;
    s_balanceAfter = balance;
    memcpy(out, translated, sizeof(translated));
    record("SHOP_ZEN", slot, InitialZen, balance);
    return sizeof(translated);
}

unsigned FormatNpcShopFixtureInventory(unsigned slot, const unsigned char* packet, unsigned length,
                                       unsigned char (&out)[MaxClientInventoryBytes], NpcShopReceipt record)
{
    const unsigned long balance = Read<DWORD>(Row(slot) + RowMoney);
    InventoryItem inventory[InventorySlots] = {0};
    if (!s_succeeded && !s_attempted && balance == InitialZen && length == InventoryHeaderBytes && packet[5] == 0)
        return TranslateInventory(packet, length, inventory, out);
    if (!s_succeeded || balance != s_balanceAfter || length != InventoryHeaderBytes + StockInventoryRowBytes ||
        packet[5] != 1 || packet[6] != s_bagSlot || !MatchesOrdinaryShopItem(packet + 7, OrbOfFireSlash) ||
        !ReadItem(slot, s_bagSlot, inventory[s_bagSlot]) || inventory[s_bagSlot].type != OrbOfFireSlash)
        return 0;
    const unsigned size = TranslateInventory(packet, length, inventory, out);
    if (size)
        record("SHOP_BAG_RELOAD", slot, s_bagSlot, balance);
    return size;
}
} // namespace Boot
} // namespace MyDll
