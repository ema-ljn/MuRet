#pragma once

#include "WorldEntry.h"

namespace MyDll
{
namespace Protocol
{
// 13-world-wire § Ordinary NPC shop
enum
{
    ShopTalk = 0x30,
    ShopList = 0x31,
    ShopPurchase = 0x32,
    ShopBalance = 0x22,
    ShopTalkRequestBytes = 5,
    ShopBuyRequestBytes = 4,
    ShopCloseRequestBytes = 3,
    ShopTalkReplyBytes = 8,
    StockShopBalanceBytes = 8,
    ClientShopBalanceBytes = 9,
    ClientMerchantViewportBytes = 21,
    MaxShopSlots = 120,
    ShopListHeaderBytes = 6,
    MaxClientShopListBytes = ShopListHeaderBytes + MaxShopSlots * ClientInventoryRowBytes,
    StockPurchaseBytes = 8,
    ClientPurchaseBytes = 11
};

// The caller identifies the NPC shop; a warehouse list can use the same header.
unsigned TranslateNpcShopList(const unsigned char* stock, unsigned length,
                              unsigned char (&out)[MaxClientShopListBytes]);
bool TranslatePurchaseReply(const unsigned char* stock, unsigned length, unsigned char (&out)[ClientPurchaseBytes]);
bool ReadNpcShopRequest(const unsigned char* packet, unsigned available, unsigned head, unsigned encrypted,
                        unsigned& argument);
bool TranslateMerchantViewport(const unsigned char* stock, unsigned length, unsigned char merchantClass,
                               unsigned char x, unsigned char y, unsigned& actor,
                               unsigned char (&out)[ClientMerchantViewportBytes]);
bool TranslateShopBalance(const unsigned char* stock, unsigned length, unsigned long balance,
                          unsigned char (&out)[ClientShopBalanceBytes]);
bool MatchesOrdinaryShopItem(const unsigned char* item, unsigned type);
} // namespace Protocol
} // namespace MyDll
