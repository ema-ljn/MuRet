#include "NpcShop.h"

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
    ShopGridOffset = 4,
    OrdinaryShopGrid = 0,
    ShopCountOffset = 5,
    MerchantViewport = 0x13,
    ViewportHeaderBytes = 5,
    StockNpcRowBytes = 12,
    MaxViewportRows = 75,
    NpcClassOffset = 2,
    NpcPositionOffset = 6,
    ClientNpcClassOffset = 3,
    ClientNpcPositionOffset = 8,
    ActorIndexMask = 0x7fff,
    ItemFlagsOffset = 3,
    ItemTypeHighBit = 0x80,
    BalanceResult = 0xfe,
    PurchaseItemOffset = StockPurchaseBytes - StockItemInfoBytes,
    PurchaseSlotOffset = PurchaseItemOffset - 1,
    PurchaseRejected = 0xff
};

const InventoryItem StockShopItem = {0, 0};

bool HasShopHeader(const unsigned char* stock, unsigned length)
{
    return stock && length >= ShopListHeaderBytes && (stock[0] == WideFrame || stock[0] == WideEncryptedFrame) &&
           stock[1] == length >> 8 && stock[2] == (length & 0xff) && stock[3] == ShopList &&
           stock[ShopGridOffset] == OrdinaryShopGrid;
}

bool ValidShopSlots(const unsigned char* rows, unsigned count)
{
    bool seen[MaxShopSlots] = {0};
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned slot = rows[i * StockInventoryRowBytes];
        if (slot >= MaxShopSlots || seen[slot])
            return false;
        seen[slot] = true;
    }
    return true;
}
} // namespace

// 0x10008000
unsigned TranslateNpcShopList(const unsigned char* stock, unsigned length, unsigned char (&out)[MaxClientShopListBytes])
{
    if (!HasShopHeader(stock, length))
        return 0;
    const unsigned count = stock[ShopCountOffset];
    const unsigned char* const rows = stock + ShopListHeaderBytes;
    if (count > MaxShopSlots || length != ShopListHeaderBytes + count * StockInventoryRowBytes ||
        !ValidShopSlots(rows, count))
        return 0;

    const unsigned result = ShopListHeaderBytes + count * ClientInventoryRowBytes;
    memcpy(out, stock, ShopListHeaderBytes);
    out[1] = static_cast<unsigned char>(result >> 8);
    out[2] = static_cast<unsigned char>(result);
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char* const source = rows + i * StockInventoryRowBytes;
        unsigned char* const row = out + ShopListHeaderBytes + i * ClientInventoryRowBytes;
        row[0] = source[0];
        WriteItemInfo(source + 1, StockShopItem, row + 1);
    }
    return result;
}

// 0x10009853
bool TranslatePurchaseReply(const unsigned char* stock, unsigned length, unsigned char (&out)[ClientPurchaseBytes])
{
    if (!stock || length != StockPurchaseBytes || stock[0] != ShortFrame || stock[1] != length ||
        stock[2] != ShopPurchase)
        return false;
    const unsigned slot = stock[PurchaseSlotOffset];
    if (slot >= InventorySlots && slot != PurchaseRejected)
        return false;
    memcpy(out, stock, PurchaseItemOffset);
    out[1] = ClientPurchaseBytes;
    if (slot == PurchaseRejected)
        memset(out + PurchaseItemOffset, 0, ClientItemInfoBytes);
    else
        WriteItemInfo(stock + PurchaseItemOffset, StockShopItem, out + PurchaseItemOffset);
    return true;
}
bool ReadNpcShopRequest(const unsigned char* packet, unsigned available, unsigned head, unsigned encrypted,
                        unsigned& argument)
{
    if (head != ShopTalk && head != ShopPurchase && head != ShopList)
        return false;
    const unsigned expected =
        head == ShopTalk ? ShopTalkRequestBytes : (head == ShopPurchase ? ShopBuyRequestBytes : ShopCloseRequestBytes);
    const unsigned expectedEncryption = head == ShopList ? 0 : 1;
    if (!packet || available != expected || encrypted != expectedEncryption || packet[0] != ShortFrame ||
        packet[1] != expected + encrypted || packet[2] != head)
        return false;
    if (head == ShopTalk)
        argument = (static_cast<unsigned>(packet[3]) << 8) | packet[4];
    else
        argument = head == ShopPurchase ? packet[3] : 0;
    return true;
}

// 0x10007b6e
bool TranslateMerchantViewport(const unsigned char* stock, unsigned length, unsigned char merchantClass,
                               unsigned char x, unsigned char y, unsigned& actor,
                               unsigned char (&out)[ClientMerchantViewportBytes])
{
    if (!stock || length < ViewportHeaderBytes || stock[0] != WideFrame || stock[1] != length >> 8 ||
        stock[2] != (length & 0xff) || stock[3] != MerchantViewport)
        return false;
    const unsigned count = stock[ViewportHeaderBytes - 1];
    if (count > MaxViewportRows || length != ViewportHeaderBytes + count * StockNpcRowBytes)
        return false;
    const unsigned char* merchant = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char* row = stock + ViewportHeaderBytes + i * StockNpcRowBytes;
        if (row[NpcClassOffset] != merchantClass || row[NpcPositionOffset] != x || row[NpcPositionOffset + 1] != y)
            continue;
        if (merchant)
            return false;
        merchant = row;
    }
    if (!merchant)
        return false;
    const unsigned char header[ViewportHeaderBytes] = {WideFrame, 0, ClientMerchantViewportBytes, MerchantViewport, 1};
    memset(out, 0, sizeof(out));
    memcpy(out, header, sizeof(header));
    unsigned char* row = out + ViewportHeaderBytes;
    memcpy(row, merchant, NpcClassOffset);
    row[ClientNpcClassOffset] = merchantClass;
    memcpy(row + ClientNpcPositionOffset, merchant + NpcPositionOffset, StockNpcRowBytes - NpcPositionOffset);
    actor = ((static_cast<unsigned>(merchant[0]) << 8) | merchant[1]) & ActorIndexMask;
    return true;
}

// 0x1000a149
bool TranslateShopBalance(const unsigned char* stock, unsigned length, unsigned long balance,
                          unsigned char (&out)[ClientShopBalanceBytes])
{
    if (!stock || length != StockShopBalanceBytes || stock[0] != ShortEncryptedFrame || stock[1] != length ||
        stock[2] != ShopBalance || stock[3] != BalanceResult)
        return false;
    unsigned long encoded = 0;
    for (unsigned i = 4; i < length; ++i)
        encoded = (encoded << 8) | stock[i];
    if (encoded != balance)
        return false;
    memcpy(out, stock, length);
    out[1] = sizeof(out);
    out[length] = 0;
    return true;
}

bool MatchesOrdinaryShopItem(const unsigned char* item, unsigned type)
{
    return (item[0] | (static_cast<unsigned>(item[ItemFlagsOffset] & ItemTypeHighBit) << 1)) == type;
}
} // namespace Protocol
} // namespace MyDll
