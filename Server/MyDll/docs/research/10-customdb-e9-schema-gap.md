# CustomDB E9 SaveCitySet: schema gap (recorded for future reference)

Status: read-only catalog confirmed in the disconnected clone.
No separately restored catalog check, migration, or successful
`E9` update is recorded here.

## The gap

`E9` (`SaveCitySet`) persists 56 Castle Siege / Castle War fields. Its
`UPDATE [CitySet]` names four columns reported missing from the lab
schema:

- `EnterMLStat` — hunting-zone open state for the castle.
- `EnterMlMoney` — entry fee; 300000 is a reported application initial
  value, not a verified SQL default.
- `CWmoneyH` and `CWmoneyL` — two DWORDs used to persist the 64-bit
  treasure.

The update cannot succeed against a schema missing those names.
These are the known `E9` omissions, not a census of the whole siege schema.

## Not virtualization, not a fidelity gap

The original and the reconstruction issue the same SQL
(`H-E9.md`), so they share that prerequisite. The four names were
not found in the inspected backup bytes; the backup was not restored
and the result does not establish its SQL catalog.

## Order quirk to preserve

`CWmoneyH` holds the **low** part of the 64-bit value and `CWmoneyL`
the **high** part. Do not reorder by the intuitive H/L meaning.
`E9` serializes each word as signed decimal (`%d`). `F0` uses
`SELECT *` and reads the first 56 fields by **ordinal**, not name;
an empty result or failed field conversion can still produce zeros.
Adding fields at the end does not on its own put them at the expected
ordinals. Check the actual row and projection in the lab before
choosing an order-preserving schema change or an explicit projection
in the reconstruction.

## Planned fix

In an isolated lab copy, with a backup first:

1. Restore to a separate, recoverable SQL instance. Inspect `CitySet`
   ordinals, types, nullability, defaults and row count, and compare the
   other siege queries and procedures. `E9` has no `WHERE`: establish
   that the target is a singleton before testing. Do not assume
   `NOT NULL DEFAULT 0` or seed a speculative row.
2. Capture the failure on the unchanged copy. Apply the smallest
   verified repair and document it as a deliberate correction.
3. Check affected rows and SQL values, then `E9 → restart → F0` with
   distinct halves including high-bit values. Compare SQL, response
   ordinals and the caller's `m_d8`/`m_dc` assignment separately.
   Test coalesced `E9` + `F0` as a separate transport case. `E9`
   itself emits no success reply.

Do not run the migration on the active installation.

## Clone catalog receipt

The first `sqlcmd` attempt in the clone exited 1 without a log; its
cause remains unknown. The later approved
[`probe_m1_local_sql.cmd`](../../tools/probe_m1_local_sql.cmd)
completed and its log was read back. Local integrated-auth SQL
reported `MuOnline` online. `dbo.CitySet` had one row and 53 columns,
all `int NOT NULL`. Forty-three defaults were `(0)` and ten were
`(1)`. A comparison against the 56 `E9` assignments confirmed that
the four listed names are absent and that the clone retains an
extra `CWmoney` in ordinal 1. These are observations of the current
clone database, not of a separately restored backup or of types
and defaults for the missing fields.

An offline ordinal comparison rules out an append-only repair
with unchanged `F0`. Adding only those four columns would leave
57 columns and still put legacy `CWmoney` first. If appended in
`E9` order, `CWmoneyL` would be ordinal 57, beyond `F0`'s first 56
reads. The existing `WatchEffigy_4_Repair` comes before
`WatchEffigy_4_Defend` in the catalog, unlike the `E9` assignment
order. Verify the receiver's `m_d8`/`m_dc` mapping independently
before selecting a projection; do not silently normalize them.

Receipt: `/tmp/opencode/mydll-m1-local-sql.fYlRHGEA/` (`status.log`,
`sql-local-preflight.log`, `catalog-compare.log`). The probe changed
no SQL and neither restored the backup nor started a game process.
This does not qualify other siege queries, the `E9` write, restart,
or `F0` round trip.

## References

- `customdb/HANDOFF_CUSTOMDB.md` §5 (the four missing columns and the
  backup inspection).
- `customdb/data/fidelity/units/H-E9.md` (original `E9` matches the
  reconstruction).
- `customdb/data/fidelity/units/H-F0.md` and
  `customdb/src/reconstructed/legacy-vc6/MxExCore.cpp`
  (`OnCitySetUpdate`, `OnCitySetRead`).
- `customdb/docs/PROTOCOLO_codex.md:149` (field offsets).
