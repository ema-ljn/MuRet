#include "Protocol/NpcShop.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace
{
using namespace MyDll::Protocol;

void ShopRowsKeepTheirSlotAndExpandTheItem()
{
    const unsigned char stock[] = {0xc2, 0, 16, 0x31, 0, 2, 119, 0x25, 0x2c, 0x11, 0x83, 5, 0x07, 0x08, 0x33, 0x18};
    const unsigned char expected[] = {0xc2, 0,    22, 0x31, 0, 2, 119,  0x05, 0x2c, 0x11, 0x03,
                                      0,    0x90, 0,  5,    7, 8, 0x33, 0x18, 0,    0,    0};
    unsigned char out[MaxClientShopListBytes];
    assert(TranslateNpcShopList(stock, sizeof(stock), out) == sizeof(expected));
    assert(memcmp(out, expected, sizeof(expected)) == 0);
}

void DenseGridKeepsEveryRepeatedItemInItsOwnSlot()
{
    enum
    {
        Rows = 73,
        StockBytes = ShopListHeaderBytes + Rows * StockInventoryRowBytes,
        ClientBytes = ShopListHeaderBytes + Rows * ClientInventoryRowBytes
    };
    unsigned char stock[StockBytes] = {0xc2, StockBytes >> 8, StockBytes & 0xff, ShopList, 0, Rows};
    const unsigned char potion[] = {0xc0, 0, 1, 0x80};
    for (unsigned i = 0; i < Rows; ++i)
    {
        unsigned char* row = stock + ShopListHeaderBytes + i * StockInventoryRowBytes;
        row[0] = static_cast<unsigned char>(i);
        memcpy(row + 1, potion, sizeof(potion));
    }
    unsigned char out[MaxClientShopListBytes];
    assert(TranslateNpcShopList(stock, sizeof(stock), out) == ClientBytes);
    assert(out[1] == ClientBytes >> 8 && out[2] == (ClientBytes & 0xff) && out[5] == Rows);
    const unsigned char clientPotion[] = {0, 0, 1, 0, 0, 0xe0, 0};
    for (unsigned index = 0; index < Rows; ++index)
    {
        const unsigned char* row = out + ShopListHeaderBytes + index * ClientInventoryRowBytes;
        assert(row[0] == index && memcmp(row + 1, clientPotion, sizeof(clientPotion)) == 0);
    }
}

void UnsupportedGridOrOutOfRangeSlotDoesNotWriteOutput()
{
    unsigned char stock[] = {0xc4, 0, 11, 0x31, 3, 1, 119, 0x25, 0x2c, 0x11, 0x03};
    unsigned char expected[MaxClientShopListBytes] = {0};
    unsigned char out[MaxClientShopListBytes] = {0};
    assert(!TranslateNpcShopList(stock, sizeof(stock), out));
    stock[4] = 0;
    stock[6] = 120;
    assert(!TranslateNpcShopList(stock, sizeof(stock), out));
    assert(memcmp(out, expected, sizeof(out)) == 0);
}

void SuccessfulPurchaseKeepsTheSlotAndExcellentFlags()
{
    const unsigned char stock[] = {0xc1, 8, 0x32, 12, 0x25, 0x2c, 0x11, 0x83};
    const unsigned char expected[] = {0xc1, 11, 0x32, 12, 0x05, 0x2c, 0x11, 0x03, 0, 0x90, 0};
    unsigned char out[ClientPurchaseBytes];
    assert(TranslatePurchaseReply(stock, sizeof(stock), out));
    assert(memcmp(out, expected, sizeof(out)) == 0);
}

void RejectedPurchaseDoesNotCopyStockScratchBytes()
{
    const unsigned char stock[] = {0xc1, 8, 0x32, 0xff, 0x25, 0x2c, 0x11, 0x83};
    const unsigned char expected[] = {0xc1, 11, 0x32, 0xff, 0, 0, 0, 0, 0, 0, 0};
    unsigned char out[ClientPurchaseBytes];
    assert(TranslatePurchaseReply(stock, sizeof(stock), out));
    assert(memcmp(out, expected, sizeof(out)) == 0);
}

void TalkRequestRequiresAnInitializedActorKey()
{
    unsigned char talk[] = {0xc1, 6, 0x30, 0, 13};
    unsigned actor = 123;
    assert(!ReadNpcShopRequest(talk, sizeof(talk) - 1, ShopTalk, 1, actor));
    --talk[1];
    assert(!ReadNpcShopRequest(talk, sizeof(talk), ShopTalk, 1, actor));
    assert(actor == 123);
    ++talk[1];
    assert(ReadNpcShopRequest(talk, sizeof(talk), ShopTalk, 1, actor));
    assert(actor == 13);
}

void MerchantViewportKeepsOneAttestedClassAndCell()
{
    const unsigned char stock[] = {0xc2, 0, 29,   0x13, 2,    0, 9, 1, 0,   0,   0,   125, 135,  125, 135,
                                   0x10, 0, 0x80, 13,   0xfd, 0, 0, 0, 124, 135, 124, 135, 0x10, 0};
    const unsigned char expected[] = {0xc2, 0, 21,  0x13, 1,   0x80, 13,   0, 0xfd, 0, 0,
                                      0,    0, 124, 135,  124, 135,  0x10, 0, 0,    0};
    unsigned actor = 0;
    unsigned char out[ClientMerchantViewportBytes];
    assert(!TranslateMerchantViewport(stock, sizeof(stock), 0xfd, 126, 135, actor, out));
    assert(TranslateMerchantViewport(stock, sizeof(stock), 0xfd, 124, 135, actor, out));
    assert(actor == 13 && memcmp(out, expected, sizeof(out)) == 0);
}

void PurchaseBalanceUsesNativeZenAndOriginalTrailingByte()
{
    const unsigned char stock[] = {0xc3, 8, 0x22, 0xfe, 0, 0x0c, 0x4c, 0x0c};
    const unsigned char expected[] = {0xc3, 9, 0x22, 0xfe, 0, 0x0c, 0x4c, 0x0c, 0};
    unsigned char out[ClientShopBalanceBytes];
    assert(!TranslateShopBalance(stock, sizeof(stock), 1000000, out));
    assert(TranslateShopBalance(stock, sizeof(stock), 805900, out));
    assert(memcmp(out, expected, sizeof(out)) == 0);
}

void OrdinaryItemMatchIncludesTheNinthTypeBit()
{
    const unsigned char item[] = {0x90, 0, 0xff, 0x80};
    assert(!MatchesOrdinaryShopItem(item, 0x90));
    assert(!MatchesOrdinaryShopItem(item, 0x390));
    assert(MatchesOrdinaryShopItem(item, 0x190));
}
} // namespace

int main()
{
    ShopRowsKeepTheirSlotAndExpandTheItem();
    DenseGridKeepsEveryRepeatedItemInItsOwnSlot();
    UnsupportedGridOrOutOfRangeSlotDoesNotWriteOutput();
    SuccessfulPurchaseKeepsTheSlotAndExcellentFlags();
    RejectedPurchaseDoesNotCopyStockScratchBytes();
    TalkRequestRequiresAnInitializedActorKey();
    MerchantViewportKeepsOneAttestedClassAndCell();
    PurchaseBalanceUsesNativeZenAndOriginalTrailingByte();
    OrdinaryItemMatchIncludesTheNinthTypeBit();
    puts("PASS M3 ordinary NPC shop wire (9 cases; no transaction exercised here)");
    return 0;
}
