#include "WorldEntry.h"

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
    MapJoinWordOffset = MapJoinBytes - 2,
    PreviousTailOffset = MapJoinWordOffset - 4,
    InventoryCountOffset = InventoryHeaderBytes - 1,
    ItemNumber = 0,
    ItemFlags = 3,
    ItemExtension = 4,
    ItemGroup = 5,
    ItemTail = 6,
    TypeHighBit = 0x80,
    TypeLowByteMask = 0xff,
    StockItemTypeSignBit = 0x8000,
    StockItemFlagsMask = 0x7f,
    ItemNumberMask = 0x1f,
    GroupShift = 5,
    GroupWireShift = 4,
    ExtensionHighMask = 0xf0,
    ExtensionLowMask = 0x0f,
    ExtendedNumberMarker = 0x80,
    ExtendedNumberBit = 0x20,
    SpecialExtension = 5,
    EmptyItem = 0xffff
};

unsigned long ReadTail(const unsigned char* bytes)
{
    return static_cast<unsigned long>(bytes[0]) | (static_cast<unsigned long>(bytes[1]) << 8) |
           (static_cast<unsigned long>(bytes[2]) << 16) | (static_cast<unsigned long>(bytes[3]) << 24);
}

bool HasInventoryHeader(const unsigned char* stock, unsigned length)
{
    return stock && length >= InventoryHeaderBytes && stock[0] == WideEncryptedFrame && stock[1] == (length >> 8) &&
           stock[2] == (length & 0xff) && stock[3] == Character && stock[4] == InventoryList;
}

bool ReadInventoryCount(const unsigned char* stock, unsigned length, unsigned& count)
{
    if (!HasInventoryHeader(stock, length))
        return false;
    count = stock[InventoryCountOffset];
    return count <= InventorySlots && length == InventoryHeaderBytes + count * StockInventoryRowBytes;
}

bool IsStockItem(unsigned type)
{
    return !(type & StockItemTypeSignBit);
}

// GameServer ItemByteConvert at 0x00482ae0 sets a threshold flag, not type bit eight.
bool MatchesCompactType(const unsigned char* stock, unsigned type)
{
    return IsStockItem(type) && stock[ItemNumber] == (type & TypeLowByteMask) &&
           ((stock[ItemFlags] & TypeHighBit) != 0) == (type > TypeLowByteMask);
}

} // namespace

void WriteItemInfo(const unsigned char* stock, const InventoryItem& item, unsigned char* out)
{
    const unsigned type = stock[ItemNumber] | ((stock[ItemFlags] & TypeHighBit) << 1);
    const bool extended = item.type != EmptyItem && (item.translationFlags & ExtensionHighMask) == ExtendedNumberMarker;
    memcpy(out, stock, StockItemInfoBytes);
    out[ItemNumber] = static_cast<unsigned char>((type & ItemNumberMask) | (extended ? ExtendedNumberBit : 0));
    out[ItemFlags] &= StockItemFlagsMask;
    const bool hasSpecialExtension = (item.translationFlags & ExtensionLowMask) == SpecialExtension;
    out[ItemExtension] = static_cast<unsigned char>(hasSpecialExtension ? SpecialExtension : 0);
    out[ItemGroup] = static_cast<unsigned char>((type >> GroupShift) << GroupWireShift);
    out[ItemTail] = 0;
}

bool InventoryListMatchesStockItems(const unsigned char* stock, unsigned length,
                                    const InventoryItem (&inventory)[InventorySlots])
{
    unsigned count = 0;
    if (!ReadInventoryCount(stock, length, count))
        return false;

    bool seen[InventorySlots] = {false};
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char* const row = stock + InventoryHeaderBytes + i * StockInventoryRowBytes;
        const unsigned slot = row[0];
        if (slot >= InventorySlots || seen[slot] || !MatchesCompactType(row + 1, inventory[slot].type))
            return false;
        seen[slot] = true;
    }
    for (unsigned slot = 0; slot < InventorySlots; ++slot)
        if (IsStockItem(inventory[slot].type) != seen[slot])
            return false;
    return true;
}

// 0x1000afa5
bool TranslateMapJoin(const unsigned char* stock, unsigned length, unsigned short leadership,
                      unsigned char (&out)[MapJoinBytes], unsigned long& previousTail)
{
    if (!stock || length != MapJoinBytes || stock[0] != ShortEncryptedFrame || stock[1] != length ||
        stock[2] != Character || stock[3] != MapJoin)
        return false;

    previousTail = ReadTail(stock + PreviousTailOffset);
    memmove(out, stock, MapJoinWordOffset);
    out[MapJoinWordOffset] = static_cast<unsigned char>(leadership);
    out[MapJoinWordOffset + 1] = static_cast<unsigned char>(leadership >> 8);
    return true;
}

// 0x1000778b
unsigned TranslateInventory(const unsigned char* stock, unsigned length,
                            const InventoryItem (&inventory)[InventorySlots],
                            unsigned char (&out)[MaxClientInventoryBytes])
{
    unsigned count = 0;
    if (!ReadInventoryCount(stock, length, count))
        return 0;
    const unsigned char* const rows = stock + InventoryHeaderBytes;
    for (unsigned check = 0; check < count; ++check)
        if (rows[check * StockInventoryRowBytes] >= InventorySlots)
            return 0;

    memcpy(out, stock, InventoryHeaderBytes);
    const unsigned size = InventoryHeaderBytes + count * ClientInventoryRowBytes;
    out[1] = static_cast<unsigned char>(size >> 8);
    out[2] = static_cast<unsigned char>(size);
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char* const source = rows + i * StockInventoryRowBytes;
        unsigned char* const row = out + InventoryHeaderBytes + i * ClientInventoryRowBytes;
        row[0] = source[0];
        WriteItemInfo(source + 1, inventory[source[0]], row + 1);
    }
    return size;
}
} // namespace Protocol
} // namespace MyDll
