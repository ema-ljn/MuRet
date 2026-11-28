# Bounded world wire qualification

The work starts with the native walk request and reply, neutral
player appearance, and ordinary NPC shop replies. The
single-fixture qualification build enables only walk. The separate
pair build adds neutral peer appearances and shared walk updates,
with live qualification still pending. Shop adapters have isolated wire
tests; later sections record one bounded live purchase and a separate
browse-only catalog, not general shop transactions.

`build_vc6.bat world-wire-tests` builds `test_world_movement`,
`test_player_viewport`, and `test_npc_shop`. The wire cases test
complete output bytes or refusal without output. All three
executables failed with unimplemented adapters, then passed with
the new implementation under VC6/Wine. The existing Selection
and terrain tests passed after extracting the shared item writer.
These are local tests, not client or persistence results.

## Movement

The pinned server's `CGMoveRecv` (`0x00424470`) reads a normal
movement packet at the `A3` receive boundary in the repack.
Keep that header when delegating to stock. The client's packed
path stores a direction and step count at `+5`; the payload
has one byte for every two steps, rounded up. The stock
producer emits eight bytes with head `10`, actor, target cell,
and direction. The original MyDll changes only the head to
`D3` (`0x10007fa8`). The archived seven-byte differential
vectors are not accepted here as a stock movement result.
The distinct `18` action translator changes final byte `64`
to `78` (`0x10009a87`) and is not connected to the host.

`build_vc6.bat qualify-host-walk` writes its DLL under
`build\mydll-vc6\host-walk-qualification`. It requires the
designated qualification directory, a disposable tag, `Entry=1`
and `Walk=1` in `[Fixture]`. It delegates evidenced walk shapes
only after the same fixture completed the pinned native entry
burst in Lorencia. It sends a translated walk result only back
to that actor. This profile is not a second login owner or a
long-lived, general admission policy.

### First live walk in Lorencia

The separate DLL
`249a5c9ad5b0a6f373e2e20be21dfa2ec1a59efcf74370789856ddbb0aee553c`
loaded all 29 maps in the copied GameServer (PID 2384).
The ThinkPad's stock XP client logged in and entered with the
disposable character. Starting at `125,125`, one normal floor
click sent `C1/A3` (7 bytes). Stock accepted it and sent a walk
result that the qualifier forwarded as `C1/D3` (8 bytes) for
the same actor, slot 4800, with destination `127,124`.
The client showed the same cell with its socket still open.
After a normal logout, SQL read `level=300, map=0, x=127,
y=124`. The same client and DLL re-entered at `127,124` and
logged out normally a second time. No session row was reset;
SQL was sampled for position, not for the `ConnectStat`
acceptance already tested separately on the repaired copy.
This is a real single-player movement and position persistence
result, not evidence that a second player receives updates
or that combat works.

The lab restored the preceding Lorencia qualifier and the
ordinary Selection DLL byte-for-byte, and kept the tested walk
DLL separately. The restored ordinary host loaded 29 maps and
connected to both DataServers; the server list worked over the
tunnel.

Receipt: `/tmp/opencode/mydll-m2-m3-wire.vWcsiQUw/`
(`WALK-SHA256SUMS`, `xp-click.log`, `walk-stats-0.log`,
`walk-stats-1.log`, `xp-reenter.log`, `walk-final.log`,
and the GameServer observer TSV).

## Neutral player viewport

The stock `C2/12` producer emits 32-byte records
(`PMSG_VIEWPORTCREATE`); the client's `12` reader consumes
44-byte records. For a neutral, empty-equipment actor only,
the translator implements the installed hook's `0x10008dcf`
layout: preserve the actor key and new flag, expand the empty
equipment fields, take the two effect bytes from the supplied
actor snapshot, and relocate the stock effects, name and
movement tail. It rejects the entire packet before writing if
the snapshot count, identity or hand sentinels disagree.

The caller must attest each neutral, playing actor and the
inventory under the same live owner. Equipped appearance, monster
viewport and departure paths are not published.

### Two-fixture qualification profile

`build_vc6.bat qualify-host-pair` produces
`build\mydll-vc6\host-pair-qualification\MyDll.dll`. In the designated
qualification directory it requires `Entry=1`, `Walk=1`, and
`Pair=1` in `[Fixture]`. It uses the existing disposable high and
low account/character pairs for one tag and admits each once per
process. Each entry keeps its own GameServer row, greeting epoch,
occupant ticket, CustomDB connection generation, and entry progress.
Neither entry qualifies general slot reuse or shared CustomDB transport.

Once both entries complete, stock `C2/12` can introduce the other
fixture. The producer's actor slot and ten name bytes must match the
same Lorencia row. The appearance check uses the row's authority and
guild number, the first nine inventory items read through `+0xc24`,
and the view/attack range bytes at `+0x2d0` and `+0x2cc`. Mixed
viewports, NPCs, equipped players, and departures are outside this
profile. After both introductions have been formatted, eligible `A3`
requests go to stock. Its original unicast and viewport multicast
determine the recipients; the qualifier does not generate a second
send. It translates only updates naming either fixture with the
same `TX/TY` (`+0xea/+0xec`) as the live actor row.

The new VC6 test rejects stale names, mismatched actor indices, and
short frames, and compares the entire valid peer frame. Both the pair
and legacy qualifier targets compile; the wire, Selection gateway,
and terrain regressions pass. Candidate SHA-256:
`28cf61c63bec626ca9368bbc884f99be7a226e6f50194824931c76a5997faa7c`.
Build receipts: `/tmp/opencode/mydll-m2-pair.56Vfic01/`. The same
build later ran in the copied GameServer for the
[M0 selector trial](06-selection-native-integration.md#mg-and-dl-on-the-two-fixture-candidate),
with no request to enter the world. For the pair trial, the local XP
VM reached its desktop and reported VMware Tools running, but the
host keyring had no entry for the pinned client automation.

For live acceptance, require two real client processes and sockets,
reciprocal `PAIR_VIEW_TX` records and both characters visible by name.
Click once in range and compare the mover's HUD and the observer's
peer position to `PAIR_WALK_TX` for both recipients (same actor and
`x * 256 + y`). Then leave normally on both clients and compare the
mover's persisted cell in SQL. Formatting receipts alone are not
socket delivery, peer UI, or persistence evidence.

## Ordinary NPC shop

Stock `C2/31` grid 0 has a six-byte header and five-byte
slot/item records; the installed hook (`0x10008000`) expands
them to eight-byte client rows. The adapter preserves slot
order and the low seven bits of the item flag, and splits the
nine-bit item code into group and number. The same header can
also come from a warehouse; the caller must prove the NPC
shop context. No extended warehouse item lookup is performed.

Stock `C1/32` returns an eight-byte result from `0x0041bf90`;
the installed hook (`0x10009853`) emits 11 bytes. The adapter
expands a successful item without altering its selected slot.
On `FF` rejection it clears the unused item bytes instead of
copying producer scratch. See [ADR 0038](../../../../docs/adr/0038-zero-rejected-npc-purchase-item.md).
Ordinary Selection does not publish these routes. The separate
qualification target below delegates one stock transaction; it
does not implement a second price or mutate the inventory itself.

### Original DLL purchase control

`C:\MuRetM3Shop` is a separate copy of the lab GameServer and
data. Its `shop5.txt` offers only the original `12:16` Power
Slash row (durability `255`), sold by Potion Girl in Lorencia.
The EXE was `b2a4521b…`, and the original DLL was
`8b39364e6720632b308e48246043668d6a0db0d74f05260763ce8d40919d16e9`
(GameServer PID 3512). The stock ThinkPad XP client bought
once using a new disposable character.

| Check | Original result |
| --- | --- |
| UI | `Orb of Fire Slash`, tooltip quote `51,000`; one click added a single orb. Visible Zen went from `1,000,000` to `805,900`. |
| Connection | Both exits used the in-world Select Server menu. The game socket closed in both cases and reopened on relogin. No packet payload capture was used in this control. |
| SQL | Initial bag was null. After logout it contained one item, type `0x0190` in slot 12, and `805,900` Zen. Map 0 and `(124,133)` survived relogin. |
| Persistence | The same orb and balance were visible on re-entry. After the second logout the only bag difference was slot 12's durability byte `+2`, `FF → 00` (`ItemByteConvert10` at `0x00482630`). The bag is not byte-identical. |

The exact ThinkPad `Item.bmd` (`952a95b5…`) holds `51,000` at
`(12 * 512 + 16) * 0x54 + 0x40` in the decoded table. The
copied server's `item(Kor).txt` sets `194,124` for that same
ID (`1770bcc5…`). The client's nonzero fixed-price branch
(`0x0054d0f0`) explains the quote; GameServer's `CItem::Value`
(`0x0047fd80`) truncates the nonzero buy price to hundreds here,
explaining the observed debit `194,100`. Neither table was
changed. Compare quote and debit separately in the candidate;
matching the quote alone does not qualify purchase behavior.

The normal GameServer was restored, and the installed DLL,
installed `shop5.txt`, and original test DLL were read back
byte-for-byte. Receipts:
`/tmp/opencode/mydll-m3-shop.xaz4j2ya/` (`reference-price-and-bag.log`,
`shop-one-buy/`, `shop-reopen-bag/`, and the scoped SQL reports).
This control does not qualify the reimplementation, sale, equip,
or an extended purchase.

### Bounded candidate purchase

`build_vc6.bat qualify-host-shop` writes
`build\mydll-vc6\host-shop-qualification\MyDll.dll`. It requires the
copied `\MuRetM3Shop\F1QualifiedGameServer\` directory and `Entry=1`,
`Walk=1`, and `Shop=1` in `[Fixture]`. The fixture is the same
single-character qualifier with two successive entries. The shop
walk path uses the existing `A3` admission.

- A stock `C2/13` (12 bytes per row, `0x0047638e`) may introduce
  only Potion Girl: class 253, map 0, cell `(124,135)`, shop 5,
  with a matching native object row. The 16-byte client row
  follows `0x10007b6e`; other actors are outside this profile.
- At the `30` and `32` receive boundary, native C3 decryption
  supplied a normalized C1 frame. The useful span is the
  callback length plus one; the declared size is callback
  length plus two, as in Selection login. The close `31` is
  a separate three-byte plain request.
- The native interface must be the attested shop and the player
  must remain in range. The only offered row is `12:16` at
  shop slot 0. The profile allows one purchase attempt with
  `1,000,000` Zen and an empty first bag slot. The shop result
  `C1/32` must agree with the inserted `0x0190` item at slot
  12. The preceding `C3 22/FE` balance must agree with stock
  `Money`; the client gets the original nine-byte layout
  (`0x1000a149`).
- Recovering the item after relogin requires the exact ordinary
  item type and slot in the current inventory, and the same
  native wallet. The qualifier cannot manufacture a bag row
  from the previous receipt. No sale, equip, warehouse, gate,
  or Chaos Mix path is added.

#### Live purchase on the bounded candidate

Candidate SHA-256
`bfd1a21efa8ad78561d158bdf92aea1a4429ff15688bf97dd65c13b54ab925d0`
ran in GameServer PID 3396 on Server 2003. The ThinkPad XP client
used the same disposable shop row and started with `1,000,000`
Zen and no items. The earlier `785773fd…` build entered Lorencia
and displayed Potion Girl but did not open her shop; none of its
observations count as purchase acceptance.

| Check | Candidate result |
| --- | --- |
| Isolated | VC6 built the host profile and the eight-case NPC shop wire test passed under Wine. The wire test did not buy an item. |
| UI | Original tooltip name and `51,000` quote matched. One click added an Orb of Fire Slash and left `805,900` Zen. The same item and balance were visible after relogin. |
| Native and wire | One `30` request reached stock, followed by the 14-byte `C2/31` list. One `32` exchange (3/11 callback bytes) inserted `0x0190` at bag slot 12. The native balance became `805,900` and the observer recorded the nine-byte encrypted send before the purchase reply. The observer records headers, not ciphertext payloads. |
| Socket | The shop closed normally; both in-world Select Server exits disconnected. The fixture reentered on another slot and both entry tickets retired. No session reset. |
| SQL and persistence | Balance `1,000,000 → 805,900 → 805,900`. Both saved inventories had one item in slot 12 and matched the corresponding original records, including the durability change `FF → 00` on the second save. |

This qualifies one ordinary purchase and one-item re-entry on
this hash, not shop parity or general `F3/03`. Selection was
restored, and the installed DLL, EXE and `shop5.txt`, as well as
the original trial DLL and its copied `shop5.txt`, matched the
pretrial files. Receipts:
`/tmp/opencode/mydll-m3-candidate.jASYEOFc/`
(`verified-purchase.log`, `v2-ui-persistence.log`,
`v2-final-observer.tsv`, `v2-final-trace.log`, `restored-hashes.log`).

### Extended items in NPC purchases

Sunlight occupies `7:33` through `11:33`. The extended index
must not alias ordinary Dragon (`7:1` through `11:1`). For
example, both armors can have the same four stock item bytes;
inventory must preserve the extra `0x80` marker from the actual
item to distinguish internal `0x0301` from `0x0101`. The
`InventoryWireDistinguishesSunlightArmorFromDragonArmor` replay
asserts client indices `0x21` and `0x01` at equal options and
durability. Volcano and certain group-13 items also use the
extended index range.

The 18 `shop0.txt` through `shop17.txt` files read from the copied
lab data contain 402 item rows and no configured index above 31.
That is a configuration observation, not proof that no alternative
source can grant those items. The historical `0x10008000` uses
warehouse context for its extension lookup; ordinary grid bytes
alone do not identify an extended item. The original `0x10009853`
purchase reply expands only the compact code; its extension is
zero even on success. The current ordinary adapters do not yet
support extended purchases.

Try Dragon Armor and Sunlight Armor side by side in a disposable
merchant on the original first. Attest the loaded shop item and the
newly assigned inventory slot, compare the tooltips and the Zen
change, and require that the inventory and balance survive a normal
relogin. An original refusal or alias is a compatibility finding,
not a passing extended purchase or permission to silently change it.
A shop row, a successful receipt, or an inventory-only replay is
not a purchase pass. Do not edit the installed shop configuration
or substitute a database insert for a purchase.

Shop snapshot and checksums: `/tmp/opencode/mydll-m0-pair.6VbkiYFe/shop-snapshot/`.
Historical definitions and encoding:
`cleanroom_t9/evidence/original_season1_audit_20261125/ITEMS_DRAGON_SUNLIGHT.md`.

### Bulk extended shop control

The `C:\MuRetM3Catalog` copy has four Lorencia merchants at
`(120,131)`, `(123,131)`, `(126,131)`, and `(129,131)`, serving
shops 0, 3, 4 and 5 respectively. Every file contains all 15
definition-backed extended IDs in a rotated order, one `8:1`
Dragon control and 57 extra copies of `13:32`, the one-cell
filler under both the true-ID and the legacy-alias dimensions.
The input total is 73 rows per shop, not 73 distinct items.
The more restrictive layout fills all 120 cells. Only the
copied spawns and shop files were changed.

The original `8b39364e…` (PID 208) loaded all 292 rows. A
read-only snapshot of each native shop confirmed the slot,
actual item type, compact bytes and both native price fields.
All 288 extended input rows became legacy aliases with no
extension marker; the four ordinary controls kept their
identity. The observed mapping is the legacy `group * 32 +
index`, not the extended item-definition remap. For example:

| Configured row | Original native result |
| --- | --- |
| `7:33` Sunlight Helm | `8:1` (`0x0101`), Dragon Armor |
| `8:33` Sunlight Armor | `9:1` (`0x0121`), Dragon Pants |
| `11:32` Volcano Boots | `12:0` (`0x0180`), not boots |
| `13:32` extended filler | `14:0` (`0x01c0`), Apple |

On the ThinkPad, Wandering Merchant's slot 26 (shop 4) showed
Dragon Pants at `36,000`, matching the native price of the
`8:33` input row. The full grid also showed the repeated apples.
This is evidence of load and presentation, not a purchase or
sale. The recurring ConnectServer list timeout happened with
the original and via direct access. Restarting only ConnectServer
restored the list and allowed login; GameServer PID did not change.

`qualify-host-market` is the separate browse-only profile for
the same fixture data. It opens only the four attested native
shop interfaces and expands their ordinary lists as loaded.
It does not grant the configured extended identities or admit
buy, sell or equip. Its output size is checked against the
world-entry buffer before copying a translated grid.

Candidate SHA-256
`5205bba1361a914b54bb77790e4ce1d92d414ff8b560486e449489945efc3cf6`
ran as PID 3636, loaded 29 maps, and used the same shared
copied data files as the original. Its 292-row native TSV is
byte-identical to the original: same order, slots, actual item
types, extension markers, compact item bytes and both values.
The new isolated VC6 test checks preservation of all 73 slots
in a single 590-byte expanded list, including repeated items.
The ThinkPad then opened and closed shops 4, 3, 5 and 0 on that
same hash. Each emitted a 590-byte `C2/31` for 73 rows; shop 4
displayed the same Dragon Pants name and `36,000` quote as the
original. Both clients used normal Select Server exits in their
respective trials; the candidate retired its ticket and restored
the installed Selection copy afterward. This proves load and
browsing parity, not any buy debit, sale credit, or equip outcome.

Inputs, launch receipts, snapshots and verifier:
`/tmp/opencode/mydll-m3-bulk.WGH2jkCn/` (`market.json`,
`comparison.log`, `market-ui-compare.log`,
`candidate-final-observer.tsv` and `candidate-final-trace.log`).

### Disposable catalog shop plan

The copied lab definitions contain 390 items: 375 ordinary and 15
extended. The separate localized name file has five IDs with no
corresponding definition; those are not valid shop fixtures on the
strength of a name alone. The source hashes and generated plan are
under `/tmp/opencode/mydll-m3-shop.xaz4j2ya/` (`catalog-result.json`,
`plan-catalog.py`, and `catalog-plan/`).

The ordinary plan has 23 shops in three rotating batches, using the
nine ordinary shop indices represented in this Lorencia spawn file.
The grid check found no overlap or duplicate IDs. The 15 extended
IDs form the separate bulk control above; they were not silently
remapped or copied into the ordinary batches.
The generated batches have not been installed or exercised. On each
batch, log the original and candidate item, quote, actual debit,
sale credit, equip result, and inventory at relogin. A stock rejection
for a class-ineligible or non-equipable item is a result to compare,
not a reason to bypass the normal client and server rules.

Evidence from the independent historical world prototype:
`cleanroom_t9/contracts/INSTALLED_MYDLL_WORLD_STAGE2.md`
and its archived differential receipts. It ran on different
hashes and cannot qualify the new adapters. This change's
local receipts are under `/tmp/opencode/mydll-m2-m3-wire.vWcsiQUw/`.
