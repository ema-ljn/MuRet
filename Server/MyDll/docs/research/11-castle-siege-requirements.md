# Castle Siege — requirements, schema fix and acceptance criteria

Consolidated after independent reviews (Opus 5.5, Sol 6.2, DeepSeek V4
Pro, Fable 5.2, Astra 6.2) of the claimed requirement set for Castle
Siege to work with high fidelity in the MyDll reimplementation. All
reviews are static; no target was executed.

## Verdict

Achievable with high fidelity, but the set was **over-asserted**. The
planner's 47/47 differential cases validate the planner, not the full
siege cycle. The work is integration plus live verification, not the
VM.

## 1. Known persistence blocker

`E9 SaveCitySet` updates 56 fields. Four columns are reported missing
in the lab schema: `EnterMLStat`, `EnterMlMoney`, `CWmoneyH`, `CWmoneyL`.
Both binaries require them. A backup byte search did not find their
names; it was not a restored catalog check.

This says nothing about whether the full schema is sufficient. Compare
the other queries and procedures (`E7`, `E8`, `F7`–`FB`, `FC`/`FD`, `FE`)
against the restored catalog.

Migration, in an isolated lab copy with a backup first:

- Verify types, nullability, defaults and whether exactly one target
  row exists before writing DDL or deciding on a seed. `H-E9.md`
  confirms `%d`, not `%u`; the query does not establish column DDL.
- Confirm `F0` reads the same columns in the expected order. It uses
  `SELECT *` and field ordinals, so add-only DDL can misalign the
  response even after `E9` succeeds.
- `CWmoneyH` is the **low** part of the 64-bit value, `CWmoneyL` the
  **high** part — do not reorder.

**Fable's caveat:** since the original also fails, there is no oracle
of what was persisted. Persisting is **correcting, not replicating**;
record the migration as a deliberate correction.

**Verification of the fix (Astra):** reproduce the error in a schema
copy, add only those four columns, save via `E9` and reread the four
values via `F0`, using **different values for `CWmoneyH` and
`CWmoneyL`**. Then round-trip `E9 → restart → F0` with boundary
values. `E9` has no accredited successful UPDATE yet.

## 2. Subsystems to integrate, in dependency order

1. **World entry first:** qualify both uses of the `f24` cell and the
   post-load chain before opening `F3/03`; integrate translations
   and helpers by flow.
2. **Guilds, unions, alliances:** the `B5` builder enumerates one defender
   side and up to three attacker sides total (sides 2–4), each with its
   alliance members. This is wire-side topology, not live evidence of
   how many guilds are admitted or assigned in a cycle.
3. **CustomDB siege messages:** signup `F8`/`FC`/`FD`, ranking `F9`,
   global `FE`, union lists `FA`/`FB`, city `F0`/`E9`, end `E8`, signs
   `E7`, city owner and calendar `F7`. `F6` (purge) is excluded.
4. **Scheduler D04 + planner D08[69]:** prove each transition fires
   **exactly once with the server clock**, and recovery after restart.
5. **Map and gates:** map 30, gate `96` via `f6c`, respawn `f38` by
   side, hunt zone `95`, expel `100`, owner portal `101`.
6. **Siege slots D08[39]–[69]:** spawns (gates/statues/mercenaries/
   LifeStone), crown, taxes, treasure, `siege_start`.

Astra's criterion: for each CustomDB message, specify **emitter,
fields, response and state change**; for each gate and D08 slot,
identify its **effect per phase** before declaring the whole range
mandatory.

## 3. Technical gaps the reviews surfaced

- **E9+F0 coalescing can lose F0:** the worker consumes `E9` and does
  not dispatch the second request.
- **`m_d8`/`m_dc` order inversion:** `F0` applies the first DWORD to
  `m_dc` and the second to `m_d8`, while `E9` emits `m_d8`/`m_dc` in
  the inverse order.
- Keep Chaos Castle/Fuerte scheduler phases **30–33** separate from
  Castle Siege planner transitions.
- **`E8` retry storm** risk.
- **`E7` response ignored.**
- Neutral facades **47/49/65**.
- Client-facing protocol (state, sides, crown, taxes) — the original
  set listed only CustomDB messages.
- Combat rules between sides: friendly fire, PK, death.
- Failure modes: CustomDB down, restart mid-siege, reconnect.

## 4. Acceptance criteria

A full cycle with **two rival guilds plus an allied guild** (side
assignment, access, respawn), covering:

- Signup, start, gates and crown capture.
- A **rejected attempt**.
- Separate runs for a **close without conquest (successful defense)**
  and a **successful conquest**.
- Owner, taxes and treasure **persisted after restart**.
- A **second cycle**.
- Differential comparison against the original with a compressed
  calendar, validating with the original as oracle first and then
  comparing rows.

Until that cycle is verified, Castle Siege stays "cataloged with strong
evidence", not functional.
