# 0038. Zero the unused item on a rejected NPC purchase

**Status** · Proposed; isolated wire test.

The pinned GameServer's `C1/32` producer initializes the result
to `FF` on rejection but does not initialize the item bytes on
every branch. The installed MyDll translates those bytes as
if they held an item. The client checks `FF` before reading
the item, so returning those bytes is unnecessary.

The new translator preserves the 11-byte reply and its `FF`
result, and sets only the unused item bytes to zero. Successful
purchases still translate the actual item. The fixture
`RejectedPurchaseDoesNotCopyStockScratchBytes` uses nonzero
source bytes and requires the full zeroed reply.

This decision does not change a purchase rule or enable a
host route. See [the NPC shop wire notes](../../Server/MyDll/docs/research/13-world-wire.md#ordinary-npc-shop).
