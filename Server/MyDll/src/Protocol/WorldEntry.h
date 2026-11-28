#pragma once

namespace MyDll
{
namespace Protocol
{
// 06-selection-native-integration § World-entry reply bytes
enum
{
    MapJoin = 0x03,
    InventoryList = 0x10,
    SelectCharacterBytes = 14,
    MapJoinBytes = 0x34,
    InventorySlots = 76,
    InventoryHeaderBytes = 6,
    StockItemInfoBytes = 4,
    ClientItemInfoBytes = 7,
    StockInventoryRowBytes = 1 + StockItemInfoBytes,
    ClientInventoryRowBytes = 1 + ClientItemInfoBytes,
    MaxClientInventoryBytes = InventoryHeaderBytes + InventorySlots * ClientInventoryRowBytes
};

struct InventoryItem
{
    unsigned short type;
    unsigned char translationFlags;
};

bool TranslateMapJoin(const unsigned char* stock, unsigned length, unsigned short leadership,
                      unsigned char (&out)[MapJoinBytes], unsigned long& previousTail);
// The caller owns disjoint StockItemInfoBytes and ClientItemInfoBytes spans.
void WriteItemInfo(const unsigned char* stock, const InventoryItem& item, unsigned char* out);
bool InventoryListMatchesStockItems(const unsigned char* stock, unsigned length,
                                    const InventoryItem (&inventory)[InventorySlots]);
// Stock and output are separate buffers.
unsigned TranslateInventory(const unsigned char* stock, unsigned length,
                            const InventoryItem (&inventory)[InventorySlots],
                            unsigned char (&out)[MaxClientInventoryBytes]);
} // namespace Protocol
} // namespace MyDll
