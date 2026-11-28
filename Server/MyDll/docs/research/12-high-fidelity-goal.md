# Goal: a fully functional high-fidelity MyDll for GameServer 1.02i

Status: goal and ordered plan, consolidated after independent reviews
(Fable 5.2, Astra 6.2, DeepSeek V4 Pro, Opus 5.5, Sol 6.2). This is the
objective to work toward; nothing here is a claim of completion.

## Objective

One `MyDll.dll`, built with Visual C++ 6.0 x86, for the pinned
GameServer `b2a4521b…` on Windows Server 2003 R2, that reproduces the
gameplay of the repack with **high fidelity — not bit-identical, but
behavior parity for valid inputs** — including **Castle Siege**.

Keep what the GameServer stock already does right; reconstruct what
MyDll adds or changes. Original quirks that affect gameplay are
preserved or documented as deviations; memory-corrupting behavior is
not reproduced.

## Measurement (no self-deception)

Progress is measured **per flow, live-verified in the current
candidate**, excluding the exclusions. The ladder for each flow:

**compiled → isolated-tested → integrated → live-verified.** Only the
last rung counts as progress, and **evidence expires when the binary
changes**: historical results and runs in other candidates do not count
for the current one.

Per flow, record: phase, candidate hash, and parity evidence (packets,
server state, persistence). Bytes and phases are secondary checklists,
not progress.

## Exclusions (decided, not ported)

- Client opcodes `F5`–`F9`: latent-risk family, closed.
- `D0C[14]`: unpublished; its normal role remains unresolved.
- Four hidden chat commands and two erased literals: excluded /
  unrecoverable.
- D10 backend (dream coins / points): dormant, external-pending.
- License, protection, anti-debug, destructive routes: out of scope.
- CCrypt: no activation without evidence of use in the wire.

## Historical DLL-to-target map

These hashes identify earlier working-tree artifacts, not a live result
for the current source snapshot. Each receipt remains bounded to its
fixture and target.

| DLL SHA-256 prefix | Build target | Bounded receipt |
| --- | --- | --- |
| `28cf61c6…` | `qualify-host-pair` | M0 creation and level-one control; no pair-world claim |
| `5936bda9…` | `qualify-host-entry` | Two bounded Lorencia entries and logout/re-entry |
| `0df570be…` | `qualify-host-entry-relay` | Synchronous relay baseline |
| `59a5816f…` | `qualify-host-entry-async` | Async F1 comparison and EOF recovery |
| `3754ce67…` | `qualify-host-guild` | Guild member and unaffiliated control |
| `5587ae65…` | `qualify-host-save` | Window lifetime, two F4 saves and reload |
| `249a5c9a…` | `qualify-host-walk` | One-character walk |
| `bfd1a21e…` | `qualify-host-shop` | One ordinary purchase |
| `5205bba1…` | `qualify-host-market` | Browse-only four-merchant catalog |

## Milestones, in dependency order

### M0 — Baseline
**Accepted on `28cf61c6…`.** On the ThinkPad this exact DLL passed
[eligible-account creation and relogin](06-selection-native-integration.md#mg-and-dl-on-the-two-fixture-candidate)
and the [level-one control against the original](06-selection-native-integration.md#level-one-creation-control-original-versus-candidate).
The eligible roster went `1 → 2 → 3 → 3`, with MG class `48` and DL
class `64` both at level 1. In the low-level control, the original and
candidate both refused MG and added one level-1 DL (`1 → 1 → 2`).
Normal Select Server closed the socket; neither candidate trial
sent `F3/03`.
The `5936bda9…` DLL passed the positive creation flow, but its
low-level DL attempt reused a name and did not qualify that control.
Do not combine its receipts with `28cf61c6…` for a single-DLL claim.
Native pieces staged: `f24` (596 bytes identical across versions),
`f60` (56/56), 24 send translations and six receive helpers isolated.
The historical CustomDB reconstruction cataloged and implemented 20
commands in its own scope; the `E9` schema gap remains unqualified in SQL.

### M1 — World entry (accepted for the bounded fixture)
**Accepted on `5936bda9…`** for the scoped Lorencia fixture: two
entries with a nonempty inventory (Orb of Fire Slash in slot 12),
correct stats and skill `2C`, normal logout and re-entry, fresh
slot/epoch per connection, and clone SQL `0 → 1 → 0 → 1 → 0`.
The active `MuOnline` schema was not touched. See the
[same-hash live receipt](06-selection-native-integration.md#live-m0-and-m1-on-the-same-dll).

This qualifies the bounded fixture flow, not a general profile.
Shared asynchronous CustomDB, the full native window lifetime,
extended save and same-process slot reuse remain unqualified.
Ordinary Selection still rejects `F3/03`; the bounded qualifier
ran only in the dedicated `C:\MuRetM0M1` copy.

The [isolated delay/EOF run](06-selection-native-integration.md#blocking-round-trip-with-a-controlled-endpoint)
confirmed that F1 parks the calling thread but does not hold the
owner lock while receiving in the synchronous qualifier. The
[original guild relogin](06-selection-native-integration.md#original-guild-relogin-reply-attachment-and-xp-delivery)
correlated the native ExDB `35` reply and guild attachment with
XP delivery of `65/66`. The
[corrected candidate relogin](06-selection-native-integration.md#corrected-candidate-guild-relogin)
on `3754ce67…` reproduced the native reply, attachment and
byte-identical XP guild frames for the master. The unaffiliated
control entered without guild state or client guild frames, and
both logged out normally. Neither run captured the outbound ExDB
request, and this is not same-hash evidence for general M1.

The [current-VM immediate trials](06-selection-native-integration.md#preflight-the-two-vm-to-host-ports-before-switching-again)
confirmed a real F1 and a normal world-to-lobby exit on both
`8b39364e…` and `0df570be…`. In active `MuOnline`, both closed the
socket but left one stale fixture session (`0 → 1`). The full
candidate heartbeat trace did not meet the baseline cadence gate,
so it was not used as a baseline. The preregistered ±5 second
immediate control on `0df570be…` later passed on the repaired
JoinServer catalog, with normal client logout and no active-catalog
session change. This qualifies the candidate baseline, not the
delayed F1 comparison.

The [live asynchronous comparison](06-selection-native-integration.md#live-delayed-f1-comparison-on-the-asynchronous-pin)
on `59a5816f…` passed the immediate control. The original and
candidate both emitted a heartbeat inside each valid 1.2-second
hold. One candidate run exceeded the surrounding cadence band
after release. The single follow-up on the same pin preserved cadence
without changing the scorer. The qualifying A/B pairs report
`blocking_not_observed`; the comparison including the off-band run
remains `inconclusive`. The
[native candidate EOF runs](06-selection-native-integration.md#native-candidate-f1-eof-and-fresh-recovery)
applied nothing before-reply, applied the complete reply before
retirement in the other arm, and recovered on the same GameServer
process after each. The
[normal window lifetime and extended save](06-selection-native-integration.md#normal-native-window-lifetime-and-the-first-f4-close-finding)
qualified `WM_CLOSE` through `WM_QUIT`, two real 39-byte F4 saves,
SQL `NULL` → empty partner and a fresh reload on `5587ae65…`.
Original shared-socket EOF and same-process slot reuse remains separate.

**Acceptance:** a test character enters the map with correct stats,
skills and inventory; logout and re-entry preserve state and close the
SQL session cleanly. Report UI, socket and SQL outcomes separately.

### M2 — Shared world and combat
Integrate the 24 send translations and receive helpers by flow with the
real object backing. Movement, viewports (players, monsters, NPCs,
ground items), basic attack and damage, death and respawn.

The [single-character walk](13-world-wire.md#first-live-walk-in-lorencia)
passed with `249a5c9a…`. The [two-fixture candidate](13-world-wire.md#two-fixture-qualification-profile)
builds and passes isolated wire checks. Native ownership and
recipient delivery with both clients connected are still unverified.

**Acceptance:** two clients see the same world; the server position
matches both clients; leaving and re-entering an area is consistent.

### M3 — Maps, gates and economy
Gates and respawns, `/MOVE` with the 48-row lookup, same-instance
backing/gate/send proven live. Items: pick-up, drops, move, equip,
trade, vault, shops, Zen, Chaos Mix with the verified `Plus` rates and
+12/+13 recipes, and the `86` excellent translation.

The [ordinary NPC shop replies](13-world-wire.md#ordinary-npc-shop)
have isolated wire tests. A [bounded live purchase](13-world-wire.md#live-purchase-on-the-bounded-candidate)
on `bfd1a21e…` matched the original quote, actual debit, item,
and persistence across relogin. The quote and debit differ because
the pinned client and server data differ. The general shop, sale,
and equip paths remain open work.
The [four-merchant extended control](13-world-wire.md#bulk-extended-shop-control)
matched all 292 loaded rows on `5205bba1…`. The original loader
converted all extended inputs to legacy aliases; the candidate
preserved that behavior rather than silently granting the extended
items. This comparison does not qualify transactions for those rows.

**Acceptance:** UI, balance and inventory agree, including on rejected
actions and after relogin.

### M4 — Commands and social
`/ADD*`, `/POST`, `/VAULT`, `/ANSWER`, `/CHECKJF`, point queries with a
real backend where identified. Guilds, unions, alliances with
persistence. Marriage: proposal → acceptance → ceremony → both
characters' relationship persisted after relogin.

**Acceptance:** guards and outcomes match the original for valid
inputs; rejected commands fail the same way.

### M5 — Events
Quiz/Pasttime, the six Chaos Castle/Fuerte instances, and compatibility
with stock Blood Castle and Devil Square. Load exactly the 29 terrains
and respect stock limits; BC7, DS5/6 and Crywolf stay extensions behind
a flag, not claimed complete.

**Acceptance:** each event opens, admits/rejects, plays, rewards and
re-arms for the next cycle.

### M6 — Castle Siege
Qualify the [known `CitySet` gap](10-customdb-e9-schema-gap.md) in a lab
copy. Confirm schema, row and `F0` ordinals before proposing DDL; do not
assume defaults or that four columns suffice. Connect the CustomDB siege
messages, D04 scheduler, D08[69] planner, gates and slots. Verify
`E9 → restart → F0` with distinct `CWmoneyH`/`CWmoneyL` values.

**Acceptance:** a full cycle with **two rival guilds plus an ally** —
signup, start, gates, a rejected attempt, successful defense and
successful conquest in separate runs, then owner, taxes and treasure
persisted after restart and a second cycle. Compare with the original.

### M7 — Hardening and delivery
Multi-client and concurrency, unload/lifecycle, timeouts and error
paths. Reproducible VC6 build and a rollback path in the lab copy.

**Acceptance:** full regression across all flows with the exclusions
documented; a single DLL that boots the unchanged GameServer and plays.

## Immediate next action

**M1: keep ordinary Selection closed while qualifying the remaining
world-entry paths.** The candidate F1 EOF orders, native normal window
lifetime and extended F4 commit/reload now have live receipts. Prove
same-process A → empty → B reassignment without residue, then repeat
the M1 acceptance flows on one exact DLL in a separate recoverable lab.
