# Native integration on the selection baseline

The integration branch starts at `feat/mydll-boot-stub` commit
`3b4ec49e`. It retains the existing backing owner, map loader, and
selection gateway. The sibling working copy includes a later
Select Server correction: the five-byte native `C3 F1/02` close
reply is delegated unchanged. This correction is carried forward
without opening other encrypted sends.

The older `9dd9dd10` DLL is documented in the sibling working copy
as having reached login and the roster, created MG and DL on a
disposable fixture, and shown both after reconnecting. A later
`7bea2c7f` run closed the game socket and returned to the server list,
but left a session mark in SQL. These are separate historical receipts,
not a claim that this build passed a live session or completed logout.

## Native bodies

- `f60` now has its own translation unit with the native loop from
  the fidelity port. The selection gateway still publishes the
  body directly. `verify_selection_native.py` compares all 56
  linked bytes against both 1.02i references.
- For character setup, the complete 596 bytes match across 1.02i
  historical `910966f7…` and installed `8b39364e…` at `0x1002bdb1`,
  and MuYes 1.01e `656dc171…` at `0x1001d551`. Both sites use
  `ret 8` and delegate to `0x0045c370`. This is a function-level
  match, not evidence that the versions share the rest of the ABI.
- [CharacterSetup.cpp](../../src/CharacterSetup.cpp) implements the
  `f24` body with the class nibble at `+0x1d` and the 20 skill triplets
  at `+0x338`. It keeps the first copy of each skill, removes `0x3c`,
  fills missing class skills in source order, and propagates the
  continuation result. It writes only skill ID bytes. The
  [ADR](../../../../docs/adr/0037-stage-native-character-setup.md)
  records the bounds decisions.

## MuYes cross-check for world entry

The MuYes 1.01e send dispatcher at `0x1000aa2b` selects these two
handlers through its short and long packet tables. The comparison is
static; the selection build does not call either handler.

| Reply | MuYes 1.01e | Pinned 1.02i | What carries over |
| --- | --- | --- | --- |
| `F3/03` | `0x10009ae3`, 539 bytes | `0x1000afa5`, 539 bytes | Both copy the prefix, save the old tail DWORD, and replace the final two bytes with the WORD from `gObj+0xcdc`. The instruction sequence has the same shape, but 56 bytes differ. The per-player cell grows from `0x54` to `0x58`, the cache field moves from `+0x04` to `+0x24`, and the partner notification call uses `+0x88` instead of `+0x80`. |
| `F3/10` | `0x1000657d`, 963 bytes | `0x1000778b`, 995 bytes | Both expand 5-byte records to 8 using inventory at `gObj+0xc24`. The 1.02i body adds eight instructions before reading the item's high-nibble extension: a type of `0xffff` skips that branch. The separate low-nibble check still applies. |

REA instruction evidence, MuYes: dispatcher
`ev_3d082deb94754a0f58a1bf1268035bb110682e99fb63955c829ee2bb391030f7`,
`F3/03` `ev_6a4697bfbf3cda3675de09d81915de69c068a5d2d73044a765a5f1d9425e5517`,
`F3/10` `ev_11e5d33c1aadf131cdfe38bdd5ae500a681fd351e62298a1ec3ce42a4a9c5ad2`.
The receive dispatcher at `0x1000b18f` has no dedicated `F5`–`F9`
branch in either its short or long packet selector. Its instruction
receipt `ev_9a2d926e1389639034f01ad8c589ae6fd0ad7b288c5c61b25d53306e01da5878`
does not establish what any downstream stock consumer does.

In the archived 1.02i host `.text`, the wrapper at `0x0045c330` calls
`f24` unconditionally. A zero return stops the path; otherwise the
wrapper calls `f14` if published and returns one. The normal window
registration selects stock `WndProc`, not the separate relay that also
reads `f24`. That establishes the archived normal registration path,
not that the relay is unreachable for the candidate's lifetime. The
paired MuYes GameServer (`799d4dfa…`) matches the wrapper's 47 bytes
and the 41-byte post-setup send sequence at `0x00410ef0` in the mapped
1.02i archive (`.text` SHA-256 `507d47af…`). The stock setup body at
`0x0045c370` does not match byte-for-byte, even after excluding known
object relocations. Delegate to the 1.02i host, not the older body.

The post-setup `f14` clears the per-player cell before requesting the
extended character record from CustomDB. The load request body is
354/374 byte-identical between MuYes D0C[5] (`0x10017ff8`) and 1.02i
D0C[6] (`0x10025806`); the differing bytes belong to address operands.
The two 1.02i pins match all 374 bytes. This corroborates the load
request, not all of `f14`, the response path, or persistence.

The older D08[69] and D0C[14] point to the same unimplemented entry
(`0x10021ef7`). MuYes therefore supplies no implementation of either
corresponding slot. The gameplay contract for the CityWar scheduler
must come from 1.02i; the separate D0C[14] role remains unverified.

The [historical client capture](../../../../Client/docs/research/04-protocolo.md#una-sesión-real-de-juego-2026-10-30)
shows initial skill, life, mana, and client-check replies before
encrypted `F3/03` and `F3/10`, then another skill reply. The archived
host calls the map-join send, inventory send, skill send, and guild
request in that order after setup. Keep the captured prelude separate
from this post-setup sequence; neither is a live result for this DLL.

The private `INSTALLED_MYDLL_WORLD_STAGE2.md` receipt documents a
different VC6 candidate on the pinned 1.02i host. It reached Lorencia,
moved, opened NPCs, bought an item, and reconnected with the purchase
still present without the full original `Init` or general scheduler.
It used its own CustomDB and an adapted DataServer. This is evidence
that a bounded world profile is feasible, not a live acceptance
result for Selection or a persistence result for unmodified SQL.

## World-entry reply bytes

The archived GS producer sets `C3 34 F3 03` at `0x00410d67` and calls
the send selector via `0x00402112` at `0x00410ef0`. The inventory
producer at `0x00411010` iterates 76 slots, appends five bytes per
item and supplies `C4 F3/10` with a six-byte prefix and big-endian
length at `0x00411126`–`0x00411183`. Both are cleartext buffers at the
send boundary, not ciphertext from the socket.

[`WorldEntry.cpp`](../../src/Protocol/WorldEntry.cpp) translates only
those stock shapes. It returns the previous `F3/03` tail separately
for the future cell owner and writes the leadership WORD in its place.
`F3/10` expands the rows using an inventory snapshot from its caller.
The two extension flags are independent; an empty item suppresses the
extended number but not the special extension `5`. The pure translator
does not own or clear the host's full scratch row, notify a partner,
or send anything. The ordinary Selection gateway does not send either
frame. The former `WORLD_STAGE2` differentials are corroboration, not
results for these compiled functions.

REA instruction receipts for the original MyDll:
`F3/03` `ev_c65178fecc5d5bb44e241a12e78c4bd24d27a1815fb0831f13c1b7ca52d5bbb1`;
`F3/10` `ev_021b54657c08392aee8cf7401fe46507e53493f8f598f641e0769d43d5232fb4`.

### Character record and live gate

The archived stock loader reads 50 bytes starting at `+0x387`
(`0x0045cfd4`–`0x0045cfe9`). The staged pre-hook now requires at
least `0x3b9` readable/writable bytes before normalizing skills,
not merely the end of the skill list (`0x374`). This is a minimum
for the continuation; the real DataServer frame extent and
correlation still need qualification at the host boundary.
The VC6 gateway fixture demonstrates refusal of a record one byte
short without mutation or a stock call.

The two archived publication checks (`check_pre_init_f24_publication.py`
and `check_pre_init_wndproc_relay.py`) passed three negative controls
each. They corroborate DS call order and normal `WndProc` selection,
not alternate relay lifetime in a process. Before opening `F3/03`,
qualify the actual host record and occupant, `f14`'s cell reset and
CustomDB `F1` request/application, the stock send boundary and
post-load replies, and the window callback in the same process.
The scoped world flow also needs the stock selector/connection
transition and SQL logout verified separately.

### Isolated post-setup and CustomDB F1

The existing VC6 selection gateway fixture now exercises the
legitimate effects of `f14`: nonzero stock result, clear the
`0x58`-byte cell, submit the 16-byte CustomDB `F1`, then request
gate 22 for maps 18–23 without waiting for the load. The gate
request is independent of whether the submission is accepted.
The cell, backend queue and gate belong to fixture doubles.

An `F1` reply is matched by pending request, locally supplied
transport generation and current occupant token, then by echoed
index and bounded name. The successful 40-byte form updates the
six evidenced ranges of the cell; a correlated 17-byte error
(`1` or `3`) only clears the load flag. Invalid, duplicate and
old-occupant responses neither apply nor cancel a valid pending
request. A retired tracker cannot be reused for the same slot and
generation, even after a failed submission. See
[ADR 0037](../../../../docs/adr/0037-stage-native-character-setup.md).

Source evidence: archived `f14` at `0x1002b5cb` (`0x1002b662` cell
clear, `0x1002b69c` load call, `0x1002b739` map bound and `0x1002b753`
gate call), `D0C[6]` at `0x10025806`, `customdb/data/fidelity/units/H-F1.md`
and `ORIGINAL_LOGIN_LOGOUT_CAPTURE.md` (§3). Two Anthropic Opus 5.5
reviews (design and code) informed the identity, name, framing and
fixture checks. The strict guards are reconstruction policy, not
additional checks discovered in the original.

`F1` carries no nonce. This fixture does not prove the origin of
bytes queued before arming or guarantee liveness after a lost
reply. The real owner must serialize transitions and require a
non-reentrant queue, provide valid name/index/backing at admission
(otherwise the staged post is skipped, including the gate), and
retire old queues and issuances before a legitimate re-entry.
The `FB` request after a successful F1 and the historical
failure notice are not bound. This is not live `f14` publication.

### Window callback checkpoints

The archived `InitInstance` stores the `HWND` returned by
`CreateWindowExA` in `0x07300b60` at `0x0048fd48`. Sample that
specific handle rather than selecting a window by its title or
class resource (raw `RT_STRING` 109 is empty in the packed PE).
The read is confined to a committed, non-guarded page in the
running pinned executable and to a window owned by its process.

With the Selection observer opted in, record the class and the
instance `WndProc` at the first terrain, login, roster, blocked
`F3/03` and close checkpoints reached. An instance can be
subclassed even when its class still points to the stock
procedure. Compare `HWND` and both values for the same PID and
process start time. The archived stock target is the thunk
`0x0040218a` or body `0x0048fd80`; the alternate relay is
`0x0048fa40`. A zero, Unicode/thunk or unrecognized value is
inconclusive. Samples can miss transient replacement and do not
cover the callbacks during `CreateWindowExA` before the store.

`window-select` is a probe of a rejected `F3/03` in the Selection
gateway. It is not expected for a fixture request admitted by the
entry qualifier. The qualifier instead checks the ANSI stock class
and instance procedures and the window thread at matching DataServer
load, `f14` admission, and entry sends. An `f18` receipt proves
retirement of the qualification ticket, not stock deletion or that
the close itself ran on the window thread. Keep those claims separate.

The VC6/Wine fixture distinguishes the callbacks of two windows
sharing a class after one is subclassed, and rejects absent and
destroyed handles. Opus 5.5 reviewed the read-only observer;
its last review found no blocker for staging. A live sample
from the pinned GameServer is still required. Use
[`stage_m1_window_observation.cmd`](../../tools/stage_m1_window_observation.cmd)
only inside the isolated clone. It creates `C:\MuRetM1WndProc`
without starting processes or touching SQL. Verify both copied
binary hashes before launching the isolated stack.

Staging is complete in the disconnected clone. Both guest
readback hashes matched, the marker said `STAGED_NEW_COPY_NO_START`,
and the new INI enables `WindowProcedure=1`. The process inventory
still showed only local SQL among the relevant services. No game
process was started. The readback is under
`/tmp/opencode/mydll-m1-window-stage.wNG2phM8`.

An earlier login-only run in this clone reached the ConnectServer
and JoinServer listeners but not DataServer port 55960
(`mx-login-only-20261126/run.pca2s5`, `BLOCKED_BACKEND_PORTS`).
The approved read-only preflight in `mydll-cleanroom-lab` reached
local SQL as `lab administrator` through `sqlcmd -S lpc:. -E` and
reported `MuOnline` online. The system ODBC data-source list key
was not found. The historical DataServer setup used a `MuOnline`
user DSN, which that first probe did not query.
Readback: `/tmp/opencode/mydll-m1-local-sql.fYlRHGEA/sql-local-preflight.log`.
Do not fall back to the active installation or bypass backend dependencies.

The separate [`probe_m1_user_dsn.cmd`](../../tools/probe_m1_user_dsn.cmd)
reads only the `MuOnline` user registration and its `Driver`, `Server`,
`Database`, and `Trusted_Connection` values, not credentials or other DSNs. It
requires the staging marker and refuses to overwrite an existing
`odbc-user-preflight.log`. Six cases passed in a disposable Wine
profile: no stage, wrong marker, missing values, missing registration,
registered DSN, and existing log. An unrequested fixture value did
not appear in the output, and the existing log was unchanged.
Receipt: `/tmp/opencode/mydll-m1-user-dsn-fixture.PgfvUDkO/status.log`.

The approved run in `mydll-cleanroom-lab` as `lab administrator` returned
`USER_DSN_PROBE_EXIT=14`. The registry reported key or value not found
for the `MuOnline` registration and all four properties in that
process's `HKCU`. This does not establish that the interactive
profile lacks the DSN or explain the earlier missing listener. Only
`sqlservr.exe` (PID 1148) was running among the stack processes; the
clone had no Ethernet device. The probe changed neither the registry
nor SQL, and no game process was started.
Readback: `/tmp/opencode/mydll-m1-user-dsn-guest.VQHfuboZ/odbc-user-preflight.log`.

The legacy `sqlsrv32.dll` and `odbcconf.exe` files were present.
The approved [`configure_m1_user_dsn.cmd`](../../tools/configure_m1_user_dsn.cmd)
stopped with exit `13` before driver configuration or any registry
write: `whoami` identified `lab administrator`, but `HKEY_USERS` did
not have that account's hive loaded. VMware guest execution did not
qualify the interactive profile. Readback:
`/tmp/opencode/mydll-m1-user-dsn-configure.SyrA2rrB/odbc-user-configure.log`.

Open an interactive `lab administrator` session in the clone and verify
the profile before retrying. Set `M1_LAB_ACCOUNT` to that disposable
lab account before running the configurator. Recheck for an existing
DSN and do not overwrite one. The configurator checks the installed driver
registration, creates only a user `MuOnline` DSN, and verifies the
registered values in the intended hive before attempting a read-only
connection through that DSN. The connection test is still pending.
Verify that DataServer's own PID listens on TCP 55960 before launching
the staged GameServer. Keep `F3/03` closed.

### VM2003 reference after the restart

The user restarted the stack in the separate VM2003 lab. A fresh
process inventory showed GameServer, ConnectServer, JoinServer,
CustomDB, SQL Server, and two DataServer processes (PID 2476 launched
with port 55960 and PID 2628 with 55962). A host-side TCP handshake
to 55960 succeeded without sending application bytes.
Receipt: `/tmp/opencode/mydll-vm2003-reference.t8gMlUol/`.

The guest socket inventory then matched both listeners to the
DataServer PIDs and both established connections to GameServer
PID 1372. Both ends of both connections use `127.0.0.1`.
The host's VMware interface therefore cannot observe the current
DS traffic. No character response was captured. Do not retry the
archived debugger capture that stalled DataServer during login.
Readback: `/tmp/opencode/mydll-m1-ds-endpoints.2EZ1RxFf/endpoints.log`.
A temporary capture route would require a separately staged
GameServer launch; keep that observation separate from an
unmodified-topology run and from candidate acceptance.

### Temporary DataServer capture route

The approved VM2003 run staged `C:\MuRetM1DsCapture` and read back
the stock EXE `b2a4521b…` and the installed original DLL `8b39364e…`.
The [relay](../../tools/capture_m1_ds_relay.py) passed a two-way
loopback TCP fixture: all bytes reached both endpoints unchanged,
and only the complete successful `C2/06` was retained across
split and coalesced reads. Fixture receipt:
`/tmp/opencode/mydll-m1-ds-relay-fixture.CgcVJ0jz/status.log`.

The [temporary launch](../../tools/run_m1_ds_capture.cmd) changed
only the GameServer process and its DataServer endpoint arguments.
Set `M1_RELAY_IPV4` to the private lab relay before its `capture` action.
PID 1036 did not listen on TCP 55901 or reach the host relay on
45960/45962; no client selection was attempted and no original
frame was captured. An independent TCP-only test from VM2003 to
those host listeners failed for both ports (guest exit `3`).
This confirms the guest-to-host route is not usable as tested,
not which component blocked it or the only startup failure.

The temporary GS exited after the initial graceful-close wait.
The recovery launch reused the unchanged original installation
and confirmed PID 2492 listening on 55901, a host handshake, and
both original DS loopback connections to PIDs 2476 and 2628. This
qualifies recovery for this route change at the process/socket
level, not gameplay or SQL persistence. Neither DataServer nor SQL
was restarted by the capture procedure. The host relay was stopped.
Receipt: `/tmp/opencode/mydll-m1-ds-capture-live.pHQPCmwc/`
(`SHA256SUMS`, `capture-endpoints.log`, `relay-route.log`,
`restored-endpoints.log`, `restored-client-listener.log`).
Do not repeat the host route without a passing guest TCP preflight.

### Direct candidate boot in VM2003

At the user's direction, VM2003's GameServer was restarted in place
with only `MyDll.dll` changed. Readback matched the pinned EXE
`b2a4521b…`, the installed Selection candidate `bdf7ae72…`, and the
saved original `8b39364e…` at
`C:\MuServer\GameServer\MyDll.m1-stock-8b39364e.dll`.
PID 3820 reported `MYDLL_BOOT_ACTIVE` (`RELOC=2814 SLOTS=8`) and
`MYDLL_MAPS_LOADED COUNT=29`. The same PID listened on 55901 and
connected to both original DataServer ports over loopback. The
host handshake succeeded. DataServer, JoinServer, and SQL Server
kept their PIDs; the swap changed no SQL or other configuration.

The candidate was left running for the real-client check. The user
confirmed login and that the character list appeared. The guest socket
inventory showed one established client connection on 55901 owned by
the same PID 3820. This qualifies the reported login and list UI,
with transport corroboration, not independent packet validation.
`F3/03` remains closed. The original was retained for rollback;
rollback of this direct DLL swap was not exercised.
Receipts: `/tmp/opencode/mydll-m1-direct-swap.lhC5aUM4/` and
`/tmp/opencode/mydll-m1-direct-client.yzpxZPAB/endpoints.log`.

### ThinkPad client smoke on the direct candidate

The real XP client reached the roster over the ThinkPad tunnel
against the same `bdf7ae72…` / GameServer PID 3820. Two disposable
accounts were prepared in SQL; no existing characters were edited.
On the eligible account, ordinary client creation added a level-1
Magic Gladiator and Dark Lord. The client showed both and the
independent SQL query found both in the roster with class codes 48
and 64. A fresh client login without a SQL reset showed both again.
This qualifies roster persistence, not world entry or character
save from the world. The low-level creation control was not run.

Logout observations differed by case and layer:

| Case | Client | Game socket | Disposable account SQL |
| --- | --- | --- | --- |
| Select Server, pre-existing QA account | Returned to the server list | Closed | Not sampled |
| Select Server, eligible disposable account | Showed disconnect notice; OK closed the client normally | Closed | One active fixture session at readback; a subsequent normal login still reached the roster |
| Salir from the same roster after re-login | Menu closed; roster remained visible over more than 15 seconds of observation | Open | One active fixture session |

The test did not terminate a connected client process or clear SQL
session state. No completed countdown exit was observed from this
selector, and no in-world logout was attempted. Character selection
and Lorencia remain closed. Evidence:
`/tmp/opencode/mydll-m1-thinkpad-live.5QYhV8ft/` (`qa-login-direct/`,
`dl-input-submit/`, `high-logout/`, `high-relogin/`,
`high-normal-exit/`, and the corresponding SQL readbacks in
`fixtures/`). SQL receipts describe fixture rows only.

### MG and DL on the two-fixture candidate

The copied GameServer (PID 412, start `01dd7e9938af8196`) ran
`28cf61c63bec626ca9368bbc884f99be7a226e6f50194824931c76a5997faa7c`,
the same DLL built for the M2 pair qualification. It reported the
pair marker and 29 loaded maps. The ThinkPad XP client (PID 3516)
used a fresh eligible disposable account, initially with one
character and no MG or DL.

| Check | Result |
| --- | --- |
| UI | Created MG and DL separately; both names and level-1 classes reappeared on a fresh login. |
| Wire | Each `F3/01` had one 15-byte request and one 44-byte reply. The new login received a 109-byte, three-character `F3/00` roster. |
| Socket | Both normal Select Server actions returned to the lobby with zero game sockets. The intervening login used a new connection. |
| SQL | The roster went `1 → 2 → 3 → 3`; MG was class `48`, DL was `64`, both at level 1. The active catalog still reported one fixture session at the final readback despite the closed socket. No session row was reset. |

No `F3/03` was sent and there was no world entry or second client.
Header receipts establish framing, not another `f60` byte-for-byte
differential.

The ordinary server and previous qualifier were restored, and
the tunnel returned the server list.
See `/tmp/opencode/mydll-m0-pair.6VbkiYFe/verified.log` and its
observer, SQL and UI receipts.

### Level-one creation control: original versus candidate

The ThinkPad repeated the control with two independent disposable
accounts, each starting with one level-1 Dark Knight. Candidate
PID 4004 used the same `28cf61c6…` DLL as the positive trial above.
Original PID 2212 used the preserved `8b39364e…` DLL. The installed,
original-trial and candidate `mx_config.ini` copies matched exactly
(`75986d3aa9a932aa65c53bc81dc3cae1d6d51c88415fc4d5d8dc7f54152fd1f9`).

| Check | Original `8b39364e…` | Candidate `28cf61c6…` |
| --- | --- | --- |
| UI | Both classes selectable. MG received a refusal; DL appeared as level 1. | Same outcomes. |
| SQL roster | `1 → 1` after MG; `1 → 2` after DL. The added row was class `64`, level `1`. | Same counts, class and level. |
| Wire evidence | No packet capture for this control. | One 15-byte request and one 44-byte reply for each `F3/01`; no `F3/03`. |
| Socket | Normal Select Server returned to the lobby and closed the game socket. | Same outcome. |

`[Common] Lv01=1` and `Lv02=1` advertise both classes in the
roster. They do not override creation: the pinned GameServer
checks `Magumsa` only for selector `0x30` (MG), not `0x40` (DL).
This is inherited behavior, not a candidate regression. See
[List bridge](04-character-selection.md#list-bridge).

This is an ordinary, low-risk creation test on a disposable
fixture. `ReviewRequired` means the automation did not verify
the current screen, class or target field. It is an input guard,
not a safety classification of character creation. Recheck the
screen before sending a single click; do not treat a stopped
check as a server response.

Receipts: `/tmp/opencode/mydll-m0-pair.6VbkiYFe/`
(`under-level-verified.log`, observer windows) and
`/tmp/opencode/mydll-m3-bulk.WGH2jkCn/`
(`under-level-comparison.log`, `low-original-mg-after.log`,
`low-original-dl-after.log`). No session was reset. After rollback,
the installed Selection DLL matched byte for byte, and
ConnectServer returned one entry through the tunnel.

### Header observation of selector logout

VM2003 restarted only GameServer with the same `bdf7ae72…` DLL and
the bounded observer enabled (RX/TX headers, 1,024 rows, no payloads).
PID 2604 reproduced both actions on the disposable ThinkPad
fixture. DataServer, JoinServer, and SQL Server kept their PIDs.

- **Salir:** the selector stayed open, the game socket stayed
  open, and SQL still showed one active fixture session. The
  observation window contains only three delegated `C1/0E`
  receives; no `F1/02` reached the observer in that window.
- **Seleccionar Servidor:** row 28 records delegated `C1 F1/02`
  on RX (the observer site's local length is 4). Row 35 records
  one delegated, opaque five-byte `C3` TX. The only `C3` allowed
  through this send profile is the five-byte `F1/02` close reply;
  the observer itself does not decode the opaque row.
  The client returned to the lobby and closed the socket. SQL
  still showed one active fixture session both immediately and
  on a separate later read.

This rules out the selector's close-reply filter as the blocker
in the second observation. It does not show the close reason,
the backend disconnect message, or where account cleanup stopped.
The stock reconstruction points to `gObjDel` (`0x00460640`) and
`GJPUserClose` (`0x00413160`, JoinServer `C1/05`) as the next
boundary to verify. No client was killed, no SQL state was cleared,
and no world-entry route was opened. Receipt:
`/tmp/opencode/mydll-m1-logout-observe.M2sRV1y9/`
(`salir-window.tsv`, `switch-window.tsv`, `switch-sql-follow-up.log`).

### JoinServer SQL boundary of selector logout

The same GameServer (PID 2604, `bdf7ae72…`) and JoinServer (PID 3880)
ran one new ThinkPad login and **Seleccionar Servidor**. The client
observer recorded one new delegated `F1/02`, the client returned to
the server list, and the game socket closed. No process was killed.

A temporary SQL trace filtered to the JoinServer PID and the
disposable fixture's connect/disconnect procedures recorded
`WZ_DISCONNECT_MEMB` at 16:00:05.507 guest time (SPID 76).
SQL batch-start and batch-complete events exist; completion reported
`Error=1` (failure classification, not a SQL error number), and
fixture readback still showed one active session. The matching connect
batch also reported `Error=1` despite the client reaching the roster.
This confirms the server-side disconnect reached JoinServer's SQL
path, not the exact bytes of the internal GameServer-to-JoinServer
message or the cause of the SQL error.

Catalog readback found `WZ_DISCONNECT_MEMB`, an enabled `MEMB_STAT_U`,
and no `MEMB_DAILY_STAT`. Verify the failing statement and dependency
before choosing a repair. No fixture session or schema was changed
by the diagnostic. The temporary trace was stopped and removed
(`diagnostic_traces_left=0`); the bounded GameServer observer stays
enabled. Receipt: `/tmp/opencode/mydll-m1-joinserver-close.918KwNhJ/`
(`r2-start.log`, `r2-stop.log`, `r2-{before,after}-close.tsv`,
`r2-close-socket.log`, `r2-close-sql.log`).

### SQL error behind the stale session

The catalog confirmed that `WZ_DISCONNECT_MEMB` updates the existing
`MEMB_STAT` row and that its enabled `MEMB_STAT_U` trigger references
the absent `MEMB_DAILY_STAT`. A guarded replay called the exact
procedure on the disconnected disposable fixture in an outer
transaction. The procedure and trigger definitions were checked
against their readback hashes first.

The first replay returned native SQL error **242** at trigger line
8. The trigger formats the current date with style 101
(`11/27/2026` in this run) and converts that text back to `datetime`
without specifying a style. All ten JoinServer connections used
Spanish and `dmy`. A second replay with `SET DATEFORMAT mdy` on the
diagnostic connection only got past that conversion and returned
**208** at line 9: `MEMB_DAILY_STAT` does not exist. Fixing the
conversion alone would not complete the update.

Both replays ended with zero open transactions, the same active
fixture state, and the same disconnect timestamp. Neither schema
nor JoinServer settings changed. These are SQL-only replays paired
with the earlier live JoinServer batch-failure evidence, not new
client logout results: the XP client did not get a server list
during this diagnostic. Receipt:
`/tmp/opencode/mydll-m1-disconnect-sql-error.DWN96mA6/`
(`catalog.log`, `modules.log`, `replay.log`, `replay-mdy.log`).

The original lab database archive from 2026-10-16 contains the
same full `WZ_DISCONNECT_MEMB` and `MEMB_STAT_U` definitions,
matching the current readback after whitespace normalization.
Its live SQL probe already reported error 242 at trigger line 8,
and the historical evidence pack records a stale `ConnectStat=1`.
This is an inherited SQL defect, not a Selection DLL regression.
It does not establish that the original client's **Salir**
action has the same UI or transport outcome. Comparison receipt:
`/tmp/opencode/mydll-m1-original-logout-crosscheck.lWU0Tgwt/compare.log`.

### Logout repair on a restored SQL copy

SQL Server on VM2003 made a checksummed `COPY_ONLY` backup of
`MuOnline`, verified it, and restored it as `MuOnlineM1LogoutLab`
to independent data and log files. The pre-repair `.bak` remains
in the guest. No application was routed to the copy for this
qualification.

On the unmodified copy, `WZ_DISCONNECT_MEMB` failed with `242`
under Spanish/`dmy` and `208` under `mdy`. Both rollbacks left the
fixture session at `1`. The clone-only repair added the missing
daily peak table and changed `MEMB_STAT_U` to use a typed midnight
calculation instead of converting locale-dependent text. It did not
change either membership procedure, disable the trigger, or update
the session directly.

The unchanged logout procedure then closed the stale row from
`1` to `0`. Two further connect/logout cycles passed in `dmy`
and `mdy`, each updating the disconnect timestamp and committing
with no transaction left open. The fixture's connect incremented
the daily peak from 40 to 41; neither logout lowered it. A
cross-database readback checked the active trigger against its
original hash and confirmed the active database still had no daily
table. This proves the SQL boundary in a recoverable copy, not a
live client logout or concurrent daily-peak accounting.

Run via [`run_m1_logout_clone.cmd`](../../tools/run_m1_logout_clone.cmd)
in `C:\MuRetM1DsCapture\M1LogoutSql`, in order: `stage`, `baseline`,
`repair`, `readback`. The last three take the existing disposable
fixture tag and refuse the active database. Receipts:
`/tmp/opencode/mydll-m1-logout-clone.Cl1K8b5N/`
(`stage.log`, `baseline-sql.log`, `repair-sql.log`, `readback-sql.log`).

The live routing preflight found the `MuOnlineJoinDB` DSN under
the guest user's hive, not the system hive. Its catalog remained
`MuOnline`; JoinServer PID 3880 held ten connections there in
Spanish/`dmy`. No connection to the repaired copy was observed.
Any later live trial must attest the JoinServer PID and SQL
catalog before logging in, rather than infer routing from a DSN
edit. Receipt: `route-preflight-v2.log` in the same directory.

### ConnectServer list recovery

When the XP client could not get a server list, ConnectServer PID
3932 still accepted TCP 44405 and sent the normal greeting. A
bounded, ordinary `F4/02` request timed out both directly and via
the ThinkPad tunnel. JoinServer and GameServer still accepted TCP.

The normal exit request did not stop ConnectServer. Only that
process was terminated and restarted, with its existing executable
and configuration. The new PID 2892 returned one entry both directly
and through the tunnel. A fresh XP client displayed the server
group and reached the room list. GameServer PID 2604, JoinServer
PID 3880, both DataServers and SQL Server kept their PIDs. No login
or SQL repair was attempted during recovery. The cause of the
ConnectServer stall was not established.
Receipt: `/tmp/opencode/mydll-m1-stack-recovery.s2IEPRzw/`
(`restart.log`, `restart-forced.log`, `processes-after-forced.log`,
`server-list-direct-after.log`, `server-list-via-tunnel-after.log`,
`xp-server-list.log`).

### Original logout control and live window checkpoints

The ThinkPad repeated both selector actions using the original
`8b39364e…` DLL in VM2003, on the same disposable account and
unchanged SQL. **Salir** left the selector and game socket open
after the wait; **Seleccionar Servidor** returned to the lobby and
closed the game socket. SQL still reported one active fixture
session in both cases. This matches the corresponding measured
Selection outcomes and confirms the stale session under the
original game stack. Other Selection runs showed a disconnect
dialog on return; this single control does not cover every UI path.

The reversible swap returned the exact `bdf7ae72…` candidate to
the original installation path, retained the original backup, and
verified GameServer PID 3440 listening on `55901` after loading 29
maps. ConnectServer, JoinServer, DataServers, and SQL kept their
PIDs. No account row was repaired by hand and no client was killed.

The restore enabled the read-only window observation. In the same
candidate process, terrain, login, roster, and character-selection
checkpoints all reported the same owned ANSI `HWND`: both the class
and window procedures were the normal host thunk `0x0040218a`.
This rules out the alternate relay at those four observation
points, not before handle publication or at unsampled points.
One legitimate selection from the ThinkPad logged
`RX BLOCKED_BY_PROFILE C1 F3 03 length=14`. The client showed
its loading screen, but the captured post-action window had no
TX rows and no transition into the world. The closed gate and
unpublished `f14` were not changed.

Receipt: `/tmp/opencode/mydll-m1-logout-ab.tvLvPMeS/`
(`original-exit-ui.log`, `original-switch-ui.log`, SQL receipts,
`candidate-restored.dll`, `mydll-window-*-3440-*.log`,
`select-window.tsv`).

### Real `f14` binding still required

The post call at `0x0045c357` sees the index after successful stock
setup. `0x0045c560` addresses the object name at `+0x6a`,
`0x0045c5cf` writes the map byte at `+0xd9`, and `0x0045d1c3`
sets connected state `3`. Read those values from the same
relocated object owner and revoke the ticket on stock close.
Neither those fields nor the existing selector's create lock
supply a slot lifetime token for the stock load/close path.
The queue owner must bind a reply to its originating connection
generation at receipt, not look up the current generation at
dequeue. Until both owners and publication are qualified, the
live CustomDB queue remains disconnected from the staged `f14`.

`CharacterLoadBinding` now composes this boundary with the existing
post-setup component in the VC6 gateway fixture. It reads the
pinned row shape, requires a complete matching playing row with a
valid socket and bounded name, and keeps a slot/serial ticket and
the same extension cell. The outbound submission receives the
stream generation; the inbound envelope owns a copy of the frame
and keeps the origin generation through dispatch. State remains
unchanged for a changed socket, stale close, recycled slot with
the same name and socket, or response queued on the previous
stream. Rotation does not rerun `f14` for the same ticket, whether
its reply was still pending or already applied.

Four fixture cases passed; the binding is linked in
`selection-tests` **only**. The test owner supplies stock admission,
close and stream events. The real GameServer transitions and
CustomDB receipt path have not been bound; there was no live socket
or `F3/03` change. The staged lab DLL hash below is unchanged.

### Native character lifetime boundaries

Static evidence for the pinned `gameserver.exe` `b2a4521b…`:
the packed EXE and the clone readback match by hash. The VAs below
come from the archived live `.text` (`507d47af…`, VA base
`0x00401000` for the section), not from decoding the packed file
in place. The selected live exports were checked against that
byte capture and the entry thunks against the archived OEP image.

| Host transition | Verified boundary and meaning |
| --- | --- |
| Connection allocation | Accept calls `gObjAddSearch` via `0x0043e852`, then `gObjAdd` via `0x0043e8ee`. The first looks for `Connected == 0`; the second initializes the row, writes the socket at `0x0045f279`, and sets `Connected = 1` at `0x0045f2bb`. This is a connection lifetime, not a character admission. |
| Character admission | The DataServer handler calls `0x0045c330` via `0x00410cc8 → 0x004026cb`. Start exclusion before invoking stock `0x0045c370`: it resets the row at `0x0045c4a7`, copies the name via `0x0045c564`, and can still return zero from `0x0045c592` after that copy. `Connected = 3` at `0x0045d1c3` precedes the success return (`0x0045d5db`); neither the name copy nor the state store is the commit point. Issue the ticket only after success and for the same connection, before any post-setup work. The `f14` call at `0x0045c357` is optional and only follows successful `f24`. |
| Return to selector | `gObjCloseSet` records a deferred close at `0x0045ac76` / `0x0045ac80`; that write schedules work, not retirement. The type-1 timer branch calls through `0x00473a95 → 0x0040193d`. The relay calls `f18` at `0x004602b6` if present and always invokes stock `0x004602e0` at `0x004602bd`. Stock checks playing state and user type, performs save/cleanup, clears the name at `0x00460523`, and sets `Connected = 2` at `0x0046052e` without closing the socket. The relay's pre-call does not certify that stock accepted the close. Type 2 in the same timer branch only sends a notice, not this state transition. |
| Socket close without deletion | The timer's type-0 branch and other callers reach `CloseClient(index)` at `0x00440e90`. It can invalidate the socket at `0x00440f19` without calling `gObjDel` or changing `Connected`. Revoke character admission with the matching connection at the start of the accepted close; do not mark the row reusable here. |
| Full disconnect | `CloseClient(context)` (`0x00440de0`) and the timeout path (`0x00440f80`) can invalidate the socket before reaching `gObjDel` at `0x00440e5e` and `0x00441025`. `gObjDel` (`0x00460640`) calls the character close relay for user rows at `0x004606ca` and only later writes `Connected = 0` at `0x00460761`. A socket error can return early in the context path; neither `f18` returning nor the socket invalidation alone proves deletion. |

The bounded scan of direct calls to the character-close thunk
found two sites: the selector timer and `gObjDel`. Of eight direct
calls to the delete thunk, the six besides context close and
timeout are in monster reset, regeneration, or cleanup paths.
`gObjMemFree` and `gObjDestroy` can also write an empty row
without that thunk; the scan found one monster caller of the
former and no direct call to the latter's thunk. This does not
exclude indirect calls or all other writers. Eight selected
relocation operands route setup, allocation, and the close paths
to the same object backing or its `Connected`/socket fields;
that is a static map check, not a live ownership receipt.

For the future owner, keep the connection epoch separate from
the character ticket and from CustomDB's stream generation.
Capture the identity when scheduling a close or submitting I/O,
not by looking up the current row when a delayed completion arrives.
Work submitted before character admission carries only the connection
epoch; a character-scoped deferred close needs the character ticket.
Revoke the matching character ticket before approved close effects,
preserve the extension cell for save, and keep exclusion through
stock completion. A new successful selection needs a new ticket
even when it is the same name and socket. The `f18` pre-hook cannot
provide the full interval. The historical slot/IOCP fixtures model
these transitions; no live ticket source or synchronization with the
pinned host has been qualified. No callbacks or binaries changed.

Receipt: `/tmp/opencode/mydll-m1-occupant-static.aapDYrd6/verification.log`
(23 live assembly exports, bounded call census, and backing checks).

### Character lifetime in the Selection fixture

`CharacterSlotLifecycle` composes the bounded stock setup with the
existing `CharacterLoadBinding` ticket. The fixture supplies the
connection epoch separately from the character serial and CustomDB
generation. Admission requires stock success and a playing row on
the same connection. A failed setup that already copied the name
does not consume a serial.

The selector close revokes the supplied ticket before the stock
continuation, preserving the extension cell. The fixture offers
an already pending `F1` during this interval, before the row changes;
it is ignored. After reselection on the same socket with the same
name, the old ticket does not call stock, and the successor can
still begin a load on a new CustomDB generation.

Socket-only close revokes admission but leaves the connection
reserved. The fixture requires a separate delete confirmation
with the matching connection epoch, `Connected = 0`, and an invalid
socket before admitting another connection. A later connection gets
a new epoch; old disconnect and delete events cannot affect it.

All three Selection executables passed under VC6/Wine
(`/tmp/opencode/mydll-m1-lifetime.cyrIOMlJ`). Two controls failed on
the intended assertions (exit `3`): treating socket invalidation as
deletion (`/tmp/opencode/mydll-m1-lifetime-socket-only-red.JnZrQpDc`)
and replacing the old close ticket with the current ticket
(`/tmp/opencode/mydll-m1-lifetime-stale-close-red.6RpbNnQg`).
The stock continuations and connection events are doubles; the
caller still supplies serialization and the authoritative events.
The new adapter is linked only into `selection-tests`. No real
callback was published, `F3/03` is closed, and `bdf7ae72…` is unchanged.

### DataServer frame to occupant in isolation

The archived `00410ba0.md` and `gs_load_reply32_test.cpp` support a
`C2 03 BC 06` frame with a big-endian `0x3bc` length. The stock handler
uses the result byte at `+0x04`, the little-endian index at `+0x06`,
the account at `+0x08`, and bit 0 of `CtlCode` at `+0x384`. It forwards
the start of the frame, not the payload after the header, as the
record for `f24`. The skill triplets end at `+0x374`; the stock quest
read reaches `+0x3b9` exclusive. The extra three bytes in the complete
frame are not a reason to relax the wire length to the record minimum.

Selection validates the synthetic frame against a fixture-supplied
expected index, account, and name, then gives the bounded setup a
private copy. The exact account/name comparison is a fixture guard,
not evidence of a pending-request check in the stock handler. The
stock double compares all `0x3bc` bytes after `f24`, including the
quest tail and padding, and applies the name and map from that copy
before returning success. Only then does the existing lifecycle issue
the occupant ticket. The original input stays byte-identical. Eight
refusals leave the stock-call count unchanged: short actual extent,
wrong declared length, head, failed result, index, account, name, and
the blocked `CtlCode` bit. Removing the `CtlCode` check failed the
stock-call assertion (exit `3`,
`/tmp/opencode/mydll-m1-ds-control-red.5rlAMonm`). All three Selection
executables passed under VC6/Wine
(`/tmp/opencode/mydll-m1-ds-frame.GE2X8Vk4`).

The earlier bounded scan of 5,890 local capture/log files across 46
roots found no full response. It searched for a contiguous signature
and textual hex, without reassembling TCP streams. The archived test
vector is constructed in source, not a wire capture. The synthetic
fixture does not establish real stock execution or a client join.

### Original DataServer reply captured during entry to Lorencia

The [VC6 relay](../../tools/capture_m1_ds_loopback.cpp) passed a
two-channel Wine fixture for byte-exact forwarding, split/coalesced
reads, fixture identity filtering, and orderly shutdown. A native
VM2003 preflight bound only `127.0.0.1:45960` and `:45962` and
stopped without touching either DataServer or the live GameServer.

A normal window-close request released the ThinkPad client left
loading by the closed selection control. With zero game connections,
the capture then temporarily ran the pinned original GameServer
and original `8b39364e…` DLL from the staged copy. The control
GameServer (PID 908) had both loopback connections through the relay
(PID 3048); the upstream sockets belonged to DataServer PIDs 2476
and 2628. The forwarder sent the bytes unchanged and retained only
one complete reply for the selected disposable account and name.

The ThinkPad selected that character once and reached **Lorencia**.
The relay recorded `LOAD_REPLY upstream=55960 bytes=956 index=4801`.
The exact frame has SHA-256
`028fca74dffbcf36518abfe56eca147003979f8beefe16cc264a11ee3d119236`,
header `C2 03 BC 06`, success `1`, map `0`, and control byte `0`.
In a separate VC6/Wine check, `MatchesCharacterReply` accepted the
capture and rejected a one-byte truncation. `SetUpCharacter`
changed only the first skill ID (`FF` to `2C` at `0x338`) in a private
copy before calling the stock **test double** once. This checks the
candidate's input layout and normalization on observed bytes, not its
native stock continuation, occupant binding, or `f14` output.

In the original world, **Seleccionar Servidor** returned to the lobby
and closed the game socket. SQL still reported one active fixture
session afterward. No client was forcibly terminated, no session row
was cleared, and ConnectServer, JoinServer, both DataServers, and SQL
kept their PIDs. The relay stopped and the unchanged `bdf7ae72…`
candidate resumed as PID 2872, loaded 29 maps, and reconnected
directly to both DataServers. `F3/03` remains closed on that
candidate; this is a reference run, not M1 acceptance.

Receipt: `/tmp/opencode/mydll-m1-ds-loopback.fKrQTJZb/`
(`live-endpoints-ready.log`, `live-relay-after-select.log`,
`live-fixture.log`, `live-normal-exit.log`, `live-post-sql.log`,
and `live-endpoints-restored.log`). The packet itself remains
private and is not checked in.

### Captured reply through the archived x86 entry path

An offline Unicorn 2.1.4 replay supplied the unchanged captured
`C2/06` to the archived GameServer DataServer handler at `0x00410ba0`.
The replay pinned the host `.text` (`507d47af…`), original DLL
(`8b39364e…`), deployed candidate (`bdf7ae72…`), and frame
(`028fca74…`). It executed the native account check, wrapper,
stock setup, skill insertion, and four post-setup packet producers.
The original run also executed the shipped `f24`, `f14`, and
CustomDB `D0C[6]` bodies. The comparison used the candidate's
linked `SetUpCharacter` and `ContinueAfterStock` machine code
with test-only ABI adapters in emulator memory. No `Init`, live
process, or socket was used.

| Replay case | Result in both variants |
| --- | --- |
| Selector row, post present | Stock returned `1` and set `Connected=3`; the skill list contained `2C`. `f14` cleared exactly `0x58` bytes without changing its neighboring canaries. The sinks received `F1` (16 bytes), map join `F3/03` (52 bytes, Lorencia at `125,125`), empty inventory `F3/10` (6 bytes), skills `F3/11` (8 bytes), and the ExDB guild request `35` (15 bytes), in that order. |
| Matching account, pre-selector row | Stock returned `0`; no `f14`, F1, or entry packets reached the sinks. The DataServer handler called the fixture close sink. |
| Selector row, post absent | Stock still returned `1` and reached the four entry sinks in order, without clearing the cell or requesting F1. Absence of the optional post is not successful `f14` qualification. |

The stock row and complete buffers at the compared send boundaries
matched byte for byte in this model. Character reset dependencies,
class/terrain tables, the empty DB inventory decode, and transport
sinks were modeled; the packet producers and skill insertion
instructions executed. These are pre-wire client buffers and
backend send arguments, not packet delivery, inventory parity for
occupied slots, SQL effects, or runtime occupant ownership.

The deployed `bdf7ae72…` body at `0x200035c4` calls `submitLoad` with
two arguments. The current source calls it with three, including
the originating transport generation. This replay exercises the
old binary ABI; its F1 equality does not qualify the updated
source or a real receiver. The next build must link the
generation-aware owner and establish native publication and
delivery before opening `F3/03`. No live DLL or configuration
changed in this step.

Receipt: `/tmp/opencode/mydll-m1-native-replay/` (`replay.py`,
`verification.log`). Raw frame and original binary inputs remain private.

### Post-setup entry order in the closed fixture

The archived GameServer `.text` (`507d47af…`) confirms the local
index comparison at `0x00410d25` after the `f24`/`f14` wrapper.
On success, the call sites are `0x00410ef0` (map join),
`0x00410efc` (inventory), `0x00410f08` (skills), and `0x00410f14`
(guild request), in that order. Static receipt:
`/tmp/opencode/mydll-m1-entry-native-order.HkTRNy93`.

The Selection fixture carries its synthetic DS frame through
stock setup and the occupant ticket into the existing `f14`
component. The load sink sees a zeroed cell and the 16-byte
CustomDB `F1` request with the slot and name from that admission.
In an event map the gate-22 request follows. The fixture records
`FGJISQ` (`F1`, gate, join, inventory, skills, guild request)
whether the mock queue accepts or refuses `F1`; staging does not
wait for the reply. The same ticket and row are checked again
after the post. A stock failure produces no post or stages; a
changed row index during the post leaves only `FG`.

The join and inventory stages use the existing translators on
fixture buffers, and both results still classify as closed.
Skills and guild request are call intents only. The staged path
does not invoke the native send delegate, replay the initial stock
prelude, or claim packet delivery. Three Selection executables
passed under VC6/Wine (`/tmp/opencode/mydll-m1-entry.HoIKeA1K`).
Inventory-first and omitted post-index-check controls both
failed as expected with exit `3`
(`/tmp/opencode/mydll-m1-entry-order-red.DXL9l01O`,
`/tmp/opencode/mydll-m1-entry-index-red.dLYIlyYx`).
The continuation is fixture-linked only; the DLL hash and
`f14`/`F3/03` publication boundary did not change.

### CustomDB receive path in isolation

`CustomDbLoadReceiver` is instantiated once for an originating
connection, with an immutable generation. The reader reconstructs
`F1` from a three-byte prefix and accepts only the evidenced
17-byte error and 40-byte success forms, with a playable index.
It queues an owned copy with the source generation, not the
generation current when that copy is dispatched to `CharacterLoadBinding`.
The sink must copy before returning and must not re-enter the reader.
Invalid framing, truncated EOF or queue refusal seals the reader;
it does not resynchronize or replay a rejected frame. An F1 for
an out-of-range slot also seals this deliberately restricted stream.

The existing VC6/Wine gateway fixture covers five cases, including
both reply orders with two actual TCP connections on `127.0.0.1`
and ephemeral ports in each order.
It reads the first fragment on the old connection, advances the
owner and admits the same name, slot and player socket, then reads
the rest from the old connection. That queue entry retains the
old generation and leaves the new cell unchanged, including when
the entry from the new connection has already applied. The other
cases verify split and coalesced frames, invalid/partial input,
and queue backpressure. Opus 5.5 reviewed the receiver and prompted
the inverse-order case. Receipt: `/tmp/opencode/mydll-m1-f1-receiver.TNPB3yQs`.

The TCP endpoints and queue are fixture-owned; no CustomDB
service, GameServer or SQL ran. This reader accepts `F1` only and
is not a drop-in reader for the historical multiplexed connection.

### CustomDB transport cutoff in isolation

`CloseTransport` invalidates only the matching open generation.
Already queued success and error replies from that generation are
discarded at dispatch, even before reconnect. The cutoff does not
retire the character ticket or write its extension cell. A closed
generation cannot reopen, and a delayed close from it cannot cancel
a request on a newer generation.

Three VC6/Wine gateway cases passed. On clean TCP EOF and on EOF
with an incomplete trailing frame, the fixture closes the generation
before dispatching the two complete replies already in its queue.
Both are ignored, the queue drains, and all `0x58` bytes of the
current occupant's cell remain unchanged. In the third case, a
delayed close leaves the newer connection's queued reply applicable
and the old one ignored. Receipt:
`/tmp/opencode/mydll-m1-f1-cutoff.hQZwa8AR`.

The fixture supplies the serialized close notification. The live
owner must bind the actual socket, allocate unique generations and
apply the cutoff to every affected slot before dispatching remaining
replies from that connection. Sealing the reader alone does not
prove that the worker has stopped or its queue has drained. A
pending load canceled by close is not replayed on reconnect.
No callback was published, `F3/03` remains closed, and the fixture
run did not rebuild or replace the staged DLL.

### Native CustomDB close boundary

The installed MyDll reference `8b39364e…` detects the close in its
own CustomDB receive worker (`0x10026838`), not in the GameServer
window procedure. Static x86 addresses:

| Observation | Evidence in the installed reference |
| --- | --- |
| Worker ownership | The connection setup starts `0x10026838` at `0x100265f8` and releases the thread handle at `0x10026619`. |
| Close detection | The `recv` at `0x10026936` takes the non-positive branch at `0x10026952`. EOF clears the connected flag at `0x10027bd6`; a receive error does so at `0x10027c04` unless it is `WSAEWOULDBLOCK`, which retries without cutting off the connection. |
| Reconnect | Both terminal branches enter the loop that calls `0x10026741` at `0x10027c1d`. That routine closes the old socket at `0x10026760` and then replaces it. There is no owner notification or queue dispatch on this terminal edge. |
| Ordering | A positive read dispatches in the same worker. The `F1` table entry targets `0x100269f0`; the success path sets the loaded flag at `0x10026bd0`, before the next read can observe EOF. The original does not defer these replies for a serialized owner. |

Four relevant byte windows match the historical `910966f7…` DLL.
REA/Ghidra 12.1.4 instruction evidence (installed image):
worker `ev_bbd68d44f653b53d5a724972a9e00644cd5f11004ac6cc039cd0b11bbc3796d1`,
reconnect `ev_76df2568be17e8f75ccdb24301e78c4aa3f439e86ab4bc7ab129abed61900022`,
worker startup `ev_0da156c9fdb5c5e267338a1bf2fffc13a4102fe2f4050448f3b2b02d2767e610`.

#### Pinned F1 wire and execution comparison

Direct x86 disassembly of `8b39364e…` and `0df570be…` gives
two different kinds of equivalence:

| Boundary | Original `8b39364e…` | Relay candidate `0df570be…` |
| --- | --- | --- |
| Request body | `0x10025806` builds `10 00 F1`, a little-endian slot, ten bytes copied verbatim at `0x100258d9`, then a zero byte. | `BuildLoadRequest`, `0x20003a28`, zeroes 16 bytes and copies only up to the first NUL. Both lay out the same canonical name; nonzero bytes after a short name are not preserved. |
| Submit and wait | `f14` clears `0x58` bytes (`0x1002b677`) and calls the sender (`0x1002b69c`). The sender uses the existing socket at `0x10025949` and returns without waiting for the reply. | `f14` calls `QualifyM1F1` at `0x200063f1`. That routine opens a socket, sends, and directly calls `ReadReply` (`0x20006ba3`). Its receive loop enforces `0x5dc` ms and calls `recv` at `0x2000696e`. The guarded caller is the stock window thread. |
| Apply and continue | `CreateThread` starts the receive worker at `0x100265f8`; the worker calls `recv` (`0x10026936`), sets `cell+0x34` (`0x10026bd0`), and requests union membership (`0x10026bf2`). | The caller dispatches the full reply after reading it (`0x20006c4a`), with ownership checks. There is no corresponding union request in the qualifier. |

Unicorn 2.1.4 ran just the two pinned request builders, with the
original send and lock calls stubbed and no DLL initialization or
network. Three canonical test inputs (short zero-padded, nine
characters and ten characters) matched **16/16 bytes**. A short
name with a nonzero unused tail differed at bytes 11–14 (zero-based).
This demonstrates request bytes for the sampled inputs, not
equivalence of every native name source, the 40-byte reply path,
side effects, timing or EOF. Receipt:
`~/.local/state/mu-qa/vmxp/mydll-m1-timing/f1-builder-asm-check.log`.
Byte and pin receipt: `/tmp/opencode/mydll-m1-customdb-close-static.XMUi609Z/verification.log`.

The archived `EXDB_RUNTIME_RECEIVER_LINK.md` fixture demonstrates a
candidate-owned terminal notice: its worker reports termination
separately from the data inbox, then the owner handles the terminal
notice before it dispatches the pending `F1` replies. The full-inbox
case discards all eight replies without invoking a handler. The
test explicitly orders those operations; it does not prove priority
when both notices are ready in an actual host.

For Selection, the verified receive terminal is a source for an
owner notification, not an existing host callback to reuse. The
owner must serialize a generation-tagged terminal state with `F1`
admission: once terminal is recorded, apply the cutoff before
admitting another reply from that generation, even with a full
data inbox. Do not retroactively cancel an already admitted reply
or treat cutoff as worker exit. The current map and clone readback
confirm that `bdf7ae72…` still has `RejectSetCharacter` and neither
the binding nor the isolated reader. No live owner, close ordering,
or real-client M1 flow is qualified by this static check.

### Dispatch priority with both inputs ready

`CustomDbLoadDispatch` keeps a generation's terminal notice separate
from its bounded reply inbox. In one serialized dispatch step, a
pending close takes precedence over the oldest reply and cuts off
the binding. Subsequent steps drain the retained replies without
applying them. Without a pending close, a valid reply still applies.

The VC6/Wine gateway fixture fills a two-entry inbox with a success
and an error over TCP loopback, reads EOF, and records the
generation's close before invoking the dispatcher. Both inputs
are ready at the first dispatch step. The fixture observes
close, two discards, then idle; all `0x58` cell bytes stay intact.
The reply-only control applies its success. A reply-first version
compiled and failed on the expected first-dispatch assertion
(exit `3`, `/tmp/opencode/mydll-m1-f1-dispatch-red.NRkFVPy6`).
All three Selection executables then passed with close-first
dispatch (`/tmp/opencode/mydll-m1-f1-dispatch.gAXaNlkW`).

That first priority case supplied serialized calls. The
cross-thread case below tests the arbitration directly.

### Dispatch arbitration across threads

Enqueue, generation-tagged close recording, and dispatch take the
same Win32 critical section. The producer owns the TCP reader;
only the dispatch thread touches the character binding after
setup. A close recorded before the dispatch step wins over the
inbox, even when no reply slot is free. A reply admitted first
can apply; the subsequent close does not undo it.

The VC6/Wine fixture fills both inbox slots over TCP loopback,
observes EOF, and starts the close and dispatch contenders while
the controller holds the same section. Neither step completes
until release. Both orders were observed: close first drops both
replies and preserves all `0x58` cell bytes; reply first applies
one reply, then close drops the remaining reply without further
writes. Both workers exit before the inbox and lock are destroyed.
The three Selection executables passed
(`/tmp/opencode/mydll-m1-f1-threads.3W7UU2WG`); ten gateway reruns
observed both orders each time
(`/tmp/opencode/mydll-m1-f1-threads-repeat.dFtd0jPE`).
Removing either guard independently failed the contention assertion
with exit `3` (`/tmp/opencode/mydll-m1-f1-threads-unguarded-close.4CBGJk8X`
and `/tmp/opencode/mydll-m1-f1-threads-unguarded-dispatch.vc8HcimA`).

This dispatcher fixture is linked into `selection-tests`. It
does not establish live GameServer scheduling, ownership
across all slots, or CustomDB shutdown. The Selection map still
shows `RejectSetCharacter` and the DLL matches the archived clone
readback `bdf7ae72…`. `f14` remains unpublished and `F3/03` closed.

### Blocking round trip with a controlled endpoint

A standalone VC6 x86 executable (`b3480f1b…`) linked the unchanged
`M1CustomDbRoundTrip.cpp` and exercised real TCP loopback under Wine.
The endpoint was synthetic and the stock slot modeled. No GameServer,
CustomDB service, client, or SQL database was used.

| Case | Observation |
| --- | --- |
| Delayed success | The calling thread waited 401 ms. A separate thread acquired `s_owner`'s modeled critical section after the endpoint received F1 and before it released the 40-byte reply. The caller applied the reply. |
| EOF before a reply | Returned `NoReply` in 1 ms, with no bytes applied and `valid=0`. A new generation and ticket applied normally on the modeled slot. |
| Held connection, no reply | Returned `NoReply` in 1,501 ms, with no bytes applied and `valid=0`. A new generation and ticket applied normally on the modeled slot. |

Build, source, hashes, and log:
`/tmp/opencode/mydll-m1-owner-delay.1TUBpcPz/`. The synchronous call
parks its caller, not every holder of the shared lock. The original
dispatches replies on its own receive worker. The repack's
`GameServer.cpp` routes DataServer messages through the stock WndProc,
which also runs `WM_TIMER` work. `NormalWindowOwner()` in the
candidate requires the calling thread to own that same ANSI window
before admitting `f14`. To measure the effect in the host, record
the native entry thread and compare unrelated stock timer progress on
the original and candidate while one valid F1 reply is held below the
candidate's timeout. Run the healthy control and the EOF/reconnect
case separately. Two successful sequential entries do not establish
progress while a request is outstanding.

### Live F1 comparison plan

Two independent CLI consultations each from Fable 5.2 (`xhigh`) and
Astra 6.2 (`max`) agreed that the acceptance question is unrelated
server progress, not whether the replacement shares a socket. The
consultation prompts and outputs are in
`/tmp/opencode/muret-m0-m1-review.20261128/`; they are proposals, not
runtime evidence.

For a one-client A/B, first confirm a passive marker on each DLL
with immediate F1. The repack provides a concrete candidate:
`WM_FIRST_MSG_PROCESS`, every 1,000 ms, invokes
`GameServerInfoSend()` (`GameServer.cpp:376–385`), which publishes
UDP server info to ConnectServer when enabled (`GameMain.cpp:1317,
1356–1384`). Timestamp outbound UDP and the relay's hold/release
events with one clock. Measure the interval between periodic
emissions spanning the hold, not merely the number of timer
messages delivered. A 1,200 ms hold covers one expected update if
the baseline shows the expected cadence; keep the successful reply
within the 1,500 ms receive budget. If a passive 100 ms tick marker
is available and stable, use a 400 ms hold instead.

Run no-delay and delay for both hashes, alternate order, and use
normally closed disposable sessions on equivalent cloned data.
Do not reset membership rows between runs. If the original keeps
the baseline cadence but the candidate repeatedly postpones a
tick until reply release, the synchronous caller blocks M1
general. If both maintain the cadence, that specific progress
failure is not observed. If neither has a stable baseline or
the original also pauses, the comparison does not isolate the
candidate's blocking call.

On separate runs, compare EOF before any reply (zero applications)
against a complete F1 followed by EOF (record whether an application
occurred before terminal handling). Then require a fresh successful
load and correlate identity independently. The original's worker
ordering and the candidate's queued-close policy are distinct;
do not treat a callback or a recorded close as proof of either
application or stale-state rejection.

#### Heartbeat recording and comparison

[`measure_m1_heartbeat.py`](../../tools/measure_m1_heartbeat.py) runs
on the lab host. It receives only the pinned clone's 16-byte
`C1/01` UDP server-info messages for one server code and forwards
them unchanged to the clone's ConnectServer. It retains no payloads.
Use one GameServer at a time on a private route. Set `IP` and
`PORT` under `[ConnectServerInfo]` in the **staged GameServer's**
effective `Data\lang\<locale>\commonloc.cfg` to the host observer,
leaving the clone's actual ConnectServer at its original UDP
destination. Confirm that the
forwarded updates still register that server with ConnectServer.
Do not change the installed GameServer or its tunnel route.

Run once per arm with no F1 delay:

```sh
TOOL=Server/MyDll/tools/measure_m1_heartbeat.py
python3 "$TOOL" record \
  --bind "$HOST_PRIVATE_IP" --guest "$CLONE_IP" \
  --listen "$OBSERVER_UDP_PORT" --forward "$CLONE_CS_UDP_PORT" \
  --server-code "$SERVER_CODE" --arm "$ARM" --run-id "$RUN_ID" \
  --dll-readback "$DLL_FROM_RUNNING_COPY" --output "$TRACE" --seconds 25
python3 "$TOOL" check-baseline "$TRACE"
```

Set `ARM` to `original` or `candidate`. Start the collector and wait
for its stderr `ready` event. In that window, perform one ordinary
entry with the disposable client fixture and the real healthy
CustomDB. A baseline is usable only if the independent entry receipt
passes and the collector sees at least six ticks with every interval
between 900 and 1,100 ms. Pin the GameServer PID and start time and
copy back its on-disk DLL before each run; hashing that copy is not
itself runtime attestation.

#### One-reply F1 delay relay

Run [`relay_m1_f1.py`](../../tools/relay_m1_f1.py) on the **same host
and boot** as the UDP observer. The relay accepts only the configured
private peer. It uses one TCP connection to the backend per incoming
connection and looks for the next backend bytes to be the successful
40-byte F1 reply to the disposable name and slot on that connection.
It does not scan a reply payload for an embedded F1. Requests, startup
traffic and unmatched bytes are forwarded byte-for-byte. An overlapping
request or a nonmatching reply makes that connection ineligible; a
tentative partial success prefix is released unchanged after 100 ms
or at EOF. When the complete reply matches, the relay claims the hold
once for the entire run and forwards the reply unchanged after
1,200 ms. Any bytes already following it wait behind it in stream
order. This does not guarantee identical TCP segmentation to a direct
connection, particularly for the legacy receiver.

The qualifier still connects to `127.0.0.1:55079`, which is also the
legacy backend's default bind. The clone needs a private loopback
entry point leading to this relay and a separate backend endpoint.
The original can use that same path. Keep the backend and the
loopback entry point off the installed stack. The clone route has
not been staged.

On the current VM, the `qualify-host-entry-relay` build avoids
replacing the installed CustomDB listener. In the dedicated
`\MuRetM1Timing\F1QualifiedGameServer` directory only, `[Fixture]
CustomDbRelayIPv4` selects the lab host's private IPv4 at port
55079. Missing, malformed, public, and loopback addresses are
refused. The original uses the same host and port via `[DataBase]
MxMuDBAddress`. The Linux relay connects back to the existing
CustomDB in the guest. `stage_m1_timing.cmd` stages both DLLs with
shared copied data and switches back to the installed executable
without changing its files. Each switch requires a matching process
path and no established or close-wait game socket; no forced kill
is used. JoinServer, DSNs, and CustomDB do not change.

The VC6 build produced `0df570be…` with sole export `Init @1`.
An isolated endpoint test accepted four private addresses and
refused nine invalid settings plus the missing value. No receipt
from the live `5936bda9…` or `28cf61c6…` artifacts qualifies this
build; its live entry, route, and timing must be recorded separately.

In the first current-VM attempt, both staged DLLs and both copied
EXEs matched their pins. The original PID 2220 replaced the
installed GameServer without restarting JoinServer, CustomDB, or
ConnectServer. The first 50-second observer window contained no
heartbeat and no complete F1, and the game port initially refused
connections. The guarded soft rollback sent the close signal but
timed out (`38`). At the next rollback preflight, PID 2220 was still
the only GameServer and its port had begun accepting TCP. The force
guard aborted without terminating it. ConnectServer greeted normally
but reset the `F4/02` server-list request. The VM console was locked.
This was not a usable baseline or evidence that the relay caused
the startup delay. After the operator closed PID 2220 from the
console, the guarded recovery started the installed GameServer
as PID 2136. The installed `bdf7ae72…` DLL matched the initial
readback byte for byte. TCP 55901 accepted connections, and a
direct `F4/02` request returned one ConnectServer entry. JoinServer
and CustomDB retained PIDs 2688 and 3776. ConnectServer was now
PID 3744; the recovery command did not restart it. No fixture
logged in and no candidate run or delayed F1 was attempted.
Receipts: `/tmp/opencode/mydll-m1-timing-native.eq9ZPM26/`.

#### Preflight the two VM-to-host ports before switching again

`build_vc6.bat probe-f1-route` builds a standalone route probe.
With [`answer_m1_relay_route.py`](../../tools/answer_m1_relay_route.py)
as the host peer, it checks a one-use token over TCP and UDP without
connecting to GameServer, ConnectServer, CustomDB, or SQL. The
loopback control echoed both transports. The same executable in
Win2003 timed out on both, and the host echo accepted neither.
The kernel logged `UFW BLOCK` on the isolated VM interface from the
lab VM to the lab host for TCP 55079 and UDP 55567. It also logged
16-byte UDP payloads to the collector port during the earlier
original run. Those packet drops explain why the user-space
observer could not see those datagrams; rate-limited firewall
logs do not establish the heartbeat cadence.

The installed GameServer stayed PID 2136 during the route probe;
JoinServer and CustomDB kept their PIDs. Before another switch,
permit only those two VM-to-host flows and rerun the echo. Do
not disable the firewall or change the installed server route.
Receipts: `/tmp/opencode/mydll-m1-route.HY187Q3n/`
(`route-wine.log`, `route-windows.log`, `host-echo.json`,
`ufw-vmnet8.log`).

After the operator allowed those flows, the same Win2003 probe
passed on both: TCP 15 ms and UDP below the clock's 1 ms
resolution (`route-windows-after-allow.log`, `host-echo-after-allow.json`).
No GameServer restart was needed. A guarded `SELECT` of the
old entry fixture then read `SESSION_CLONE|0` and
`SESSION_ACTIVE|1` with the previous timestamps
(`fixture-availability.log`). Do not reset that membership row or
use it as a clean active-catalog starting condition.

The fresh-fixture preparer first refused before copying its payload
or writing SQL because the ThinkPad XP still had an active client.
A later census through the tunnel found zero client processes, and
the guarded run created two disposable accounts with one character
each, no active fixture sessions and no foreign rows. It did not
touch the previous fixture. Read-only Win2003 preflight showed
`MuOnlineJoinDB` and `USELOG` both pointing to `MuOnline`.

The next original boot (`8b39364e…`, PID 3516) reached TCP 55901
and returned one ConnectServer entry through the forwarded UDP path.
The observer accepted and forwarded 13 matching server-info ticks
with gaps from 992.19 to 1007.92 ms. This proves the original's
idle cadence on that route; it is not an immediate F1 baseline.
The ThinkPad input guard refused before the first click because
`/tmp` had less than 64 MiB free. The rollback returned the
installed `bdf7ae72…` DLL as PID 3508 with both endpoints ready
and matching executable and DLL readbacks. Receipt:
`/tmp/opencode/mydll-m1-route.HY187Q3n/original-immediate-01/`.

With receipts on the home filesystem, a second original boot
(PID 2180) recorded 16 matching ticks with gaps of 948.15–1049.49 ms.
The ThinkPad input helper returned `4` on the first lobby action,
before credentials or `F3/03`; no F1 was recorded. The installed
game returned as PID 3604 with both endpoints and artifact pins
verified. The disconnected QA client then closed normally after
an acknowledged lobby dialog using the GUI-subsystem helper.
Receipts: `~/.local/state/mu-qa/vmxp/mydll-m1-timing/original-immediate-02/`.

A third original boot (PID 180) forwarded 50 matching ticks
with gaps of 984.41–1015.45 ms. The newly launched ThinkPad client
selected the server and opened the login dialog over the game
socket. The visual guard rejected OCR of the disposable account
name before password entry and login submission. No F1 was
recorded. A separate display-only control captured the exact
fixture identifier and an empty password field after the installed
server was restored (PID 1632; matching binary pins and ready
endpoints). Neither trial authenticates a client.
Receipts: `original-immediate-03/` and `fixture-display/` in the same
evidence directory.

The fourth run supplied the original's first immediate live
control on this route: `8b39364e…`, PID 576, matching GameServer
EXE readback, and the ThinkPad's disposable level-300 Dark Knight
in Lorencia. The socket was open in-world and closed after normal
**Select Server**. The relay matched a complete successful F1 for
the fixture and forwarded it immediately (0.001 ms between its
recorded marks). The 95 matching UDP ticks passed the cadence
check (982.05–1034.02 ms).

The SQL receipt is separate: active fixture sessions were `0`
before login and `1` after the game socket closed. Neither JoinServer
DSN changed, and no membership row was reset. The installed process
returned as PID 3576, with both endpoints ready and both binary pins
verified. Receipt: `original-immediate-04/` in the same evidence
directory. This is the immediate control on active SQL, not a delayed
F1 result or a repaired-clone baseline.

The paired logout check retained active `MuOnline` for both DSNs.
The exact relay candidate `0df570be…` (PID 2780) used a second clean
disposable level-300 Dark Knight, provisioned with the same class,
map and coordinates. The first fixture's stale session was not
reset. The ThinkPad entered the world and **Select Server** closed
the game socket normally. Slot 4801 and epoch 2 ran `f14`, applied
the matched 40-byte F1 (`valid=1`, level 300), sent 52/6/8 bytes and
recorded `f18` retirement. The four window checkpoints shared the
same owned ANSI `HWND`, with class and instance procedure both
`0x0040218a`. This does not establish stock deletion/reuse or the
alternate relay's lifetime.

Both hashes reproduced the disconnect split on the active SQL
catalog: the client returned to the lobby and the socket closed,
but the isolated fixture count read `0 → 1`. No membership or
active schema was repaired. The 102 candidate ticks did **not**
qualify as a timing baseline: four gaps were outside 900–1100 ms,
all more than 32 seconds before the immediate F1. The gap that
contained F1 was 1001.30 ms. Do not select a passing subset after
the fact or count the SQL comparison as a delayed F1 result.

The installed `bdf7ae72…` server returned as PID 2400 with both
endpoints ready. CustomDB remained PID 3776, JoinServer remained
PID 2688, and both DSNs still targeted `MuOnline`. The ThinkPad
QA client exited normally. Receipt: `candidate-immediate-01/`
under `~/.local/state/mu-qa/vmxp/mydll-m1-timing/`, including the
pre/post SQL samples, client journal, F1 mark, heartbeat trace,
native logs and `restored-inspect.log`.

```sh
python3 Server/MyDll/tools/relay_m1_f1.py \
  --bind "$HOST_PRIVATE_IP" --listen "$RELAY_TCP_PORT" --peer "$CLONE_IP" \
  --backend "$LAB_BACKEND_IP" --backend-port "$LAB_BACKEND_PORT" \
  --character "$DISPOSABLE_CHARACTER" --run-id "$RUN_ID" \
  --delay-ms "$DELAY_MS" --output "$HOLD_TRACE" --seconds 120
```

Gate delayed runs on a healthy control through this identical TCP
route with `DELAY_MS=0` for each arm. Use those controls as the
comparison baselines, then set `DELAY_MS=1200` with a fresh run ID
and fresh output files. Use that same run ID in `record`. The relay
emits only `run_id`, `start_ns` (complete F1 ready) and `release_ns`
(about to forward) on the shared monotonic clock, and only after
forwarding succeeds. No receipt means no qualified hold. Entry, load
attribution, logout, and persistence still require separate live receipts.

Ten relay tests passed, including two real TCP loopback cases. A
separate CLI smoke ran the relay and UDP observer together with
synthetic peers: all 40 bytes of a fragmented F1 reply matched,
the recorded hold was 1,200.6 ms, and the next F1 took 0.52 ms
without creating a second receipt. The observer recorded seven UDP
ticks, one inside the hold, with a 1,000.0 ms maximum gap across it.
Both tools' matching receipts are in
`/tmp/opencode/mydll-m1-relay-cli.0eZW9e8s/`. All 32 tool tests
passed. No live clone, original DLL, or candidate DLL participated.

#### Timing verdict

```sh
python3 "$TOOL" compare \
  --original-base "$ORIGINAL_BASE" --candidate-base "$CANDIDATE_BASE" \
  --original-delay "$ORIGINAL_TRACE_1" "$ORIGINAL_HOLD_1" \
  --candidate-delay "$CANDIDATE_TRACE_1" "$CANDIDATE_HOLD_1" \
  --original-delay "$ORIGINAL_TRACE_2" "$ORIGINAL_HOLD_2" \
  --candidate-delay "$CANDIDATE_TRACE_2" "$CANDIDATE_HOLD_2"
```

The timing verdict requires at least two runs per arm on the same
hash as its accepted baseline and a matching run ID for each F1 hold.
Nominal hold is 1,200 ms; analysis accepts 1,150–1,400 ms and requires
normal cadence on both sides of the hold. Exit 0 reports a decisive
timing result, 2 rejects an invalid receipt or baseline, and 3 is
inconclusive. None of these outcomes is a substitute for live entry
and SQL evidence.

For the next live comparison, preregister the interval from 5 seconds
before the matched F1's ready mark to 5 seconds after its release.
Use `focus FULL_CAPTURE F1_MARK WINDOW_CAPTURE` before the unchanged
cadence checks. This retains both bracketing ticks, so a gap crossing
either edge counts; a trace without both edges is invalid. Keep the
full trace alongside the window and do not regrade prior rejected
runs with this new policy.

`candidate-focus-02` passed this registered immediate control on
Win2003: `0df570be…`, 107 matching ticks in the full trace and 12
bracketing the F1 window, with 987.95–1010.64 ms gaps. The actual
entry applied the 40-byte reply (`f14`, slot 4801, epoch 2,
`valid=1`, level 300). The client returned to the lobby and closed
its socket normally, and `f18` retired the ticket. Both JoinServer
DSNs were attested on `MuOnlineM1LogoutLab` (ten SQL sessions);
the disposable membership row was absent before entry and present
with `ConnectStat=0` after logout. The active membership row,
including both timestamps, did not change. No membership row was
reset and the GameServer DLLs were not rebuilt.

The first attempt refused before stopping a service because
Win2003 CMD could not resolve a batch subroutine in the LF copy.
The runnable copies now use CRLF. After the successful entry,
both DSNs returned to `MuOnline` (JoinServer PID 3308). A guarded
launch recovered the installed `bdf7ae72…` GameServer (PID 3376);
then a separate, idle-guarded ConnectServer recovery restored its
`F4/02` list. The new timing grade was computed from the original
capture, using the declared rule and matching F1 mark; no entry
was repeated for that grade. Evidence: `candidate-focus-02/` under
`~/.local/state/mu-qa/vmxp/mydll-m1-timing/`.

The tools unit suite passed 22 tests (10 for heartbeat measurement).
A Linux loopback CLI smoke forwarded six byte-identical synthetic
server-info datagrams per arm, accepted both baselines, and classified
the scripted 1,200 ms candidate-only pause. Receipt:
`/tmp/opencode/mydll-m1-heartbeat-cli.2wiCqPv9/`. No live GameServer
heartbeat, delayed F1, or Windows ConnectServer forwarding is
qualified by that receipt.

### M1 parity audit against the pinned 1.02i artifacts

Original MyDll: `8b39364e…`; native GameServer: `b2a4521b…`.
The live synchronous relay candidate is `0df570be…`. The separately
built asynchronous qualification is `59a5816f…`; its live evidence
is recorded separately below. Do not carry receipts from one
candidate hash to another.

| Boundary | What is established | What is not equivalent or not yet observed |
| --- | --- | --- |
| `F3/03` request, DataServer `C2/06`, `f24` | The real host processed the fixture's 14-byte select and 956-byte DataServer reply. `0x1002bdb1` normalizes skills then calls stock `0x0045c370`; the candidate also delegates to this stock address. Direct x86 emulation compared 956/956 bytes at the delegate and the stock return in 15 cases (five classes, empty/duplicate/full skill lists). | This is equality of the input to stock for those cases, not equal x86 bodies. The candidate admission restricts fixture, identity, window, and map; ordinary `F3/03` remains closed. |
| `f14`, CustomDB F1 | The 16-byte request matches the canonical cases; the backend source `customdb/src/reconstructed/legacy-vc6/MxExCore.cpp:1073–1121` confirms distinct 17- and 40-byte replies and echoed identity. The current candidate applied a valid 40-byte reply in Win2003. | The synchronous hash parks the window thread; the reference receives on its worker (`0x10026936`). The reference also issues a follow-up union lookup (`0x10026bf2`) and has a failure notice. The real event-map exit through gate 22 (`0x1002b753`, maps 18–23) is not covered by the Lorencia-only candidate. |
| Map join, inventory, skills | The scope covers native `F3/03`, `F3/10` and `F3/11` for the recorded Lorencia builds; the nonempty bag was qualified on `5936bda9…`. | The current map translator does not publish the original saved tail to the extension cell or notify a partner. Bounded live inventory and skill examples are not a universal packet-byte proof. |
| ExDB and guild entry | Stock `35` calls `0x0042c530`; the reference MyDll consumes stock `5A/5B` and emits `65` then `66`. The original member relogin proved the reply, attachment and XP delivery. The separate candidate qualifier links the formatter and passed its isolated cases. | The candidate and the unaffiliated control still need live receipts. |
| Window | The real candidate used ANSI class and instance thunk `0x0040218a` during the recorded normal route. It verified the owner thread at setup/application checkpoints. | This is not a whole-lifetime trace. Do not force the alternate relay or infer its reachability from the normal samples. |
| `f18`, persistence, reuse | The matching ticket retires before stock continues and the real client socket closes. Normal membership logout works with the repaired clone and leaves the active row untouched. | The reference `0x1002b8c3` calls the extended F4 save path when applicable; the qualifier does not. Stock deletion at `0x00460761` and reassignment to a different occupant on that same index were not observed. A fresh slot or `f18` alone does not prove reuse. |

Read-only/isolated audit receipts: `f24-asm-differential.log` and
`f1-builder-asm-check.log` under
`~/.local/state/mu-qa/vmxp/mydll-m1-timing/`.

#### Live delayed F1 comparison on the synchronous pin

Both immediate controls passed in the repaired JoinServer catalog.
The same disposable fixture entered and exited normally in three
held runs. The active row and both timestamps remained unchanged.

| Run | Hold | Ticks inside hold | Largest gap around the hold | Classifier |
| --- | ---: | ---: | ---: | --- |
| Original 1 | 1201.55 ms | 1 | 1002.39 ms | cadence preserved |
| Candidate 1 | 1201.43 ms | 0 | 2140.13 ms | inconclusive: a surrounding 862.33 ms gap; first tick 28.37 ms after release |
| Original 2 | 1201.45 ms | 1 | 1000.79 ms | inconclusive: a surrounding 1152.27 ms gap |
| Candidate 2 | no F1 | — | — | ThinkPad guest launcher stopped before login |

The observed gap supports the ASM explanation but does not satisfy
the registered two-run verdict. Do not rerun or reinterpret these
traces with a relaxed window. The usual GameServer (PID 2900) and
JoinServer (PID 1904, ten SQL sessions in `MuOnline`) were restored.
Receipts: `f1-compare-01/` under the same evidence directory.

#### Live delayed F1 comparison on the asynchronous pin

`qualify-host-entry-async` moves the dedicated qualification socket
exchange to a worker; the normal window checks the result without
waiting and applies a complete reply only to the matching occupant.
Cell/generation and save ownership are not given to the network
thread. The separate `59a5816f…` artifact has one export, `Init @1`.
The VC6/Wine loopback test proved owner progress with the reply
outstanding, complete reply then EOF, and EOF before any reply.

Win2003 read back the exact `59a5816f…` DLL and `b2a4521b…` EXE.
The immediate candidate control passed: 99 captured ticks, 12 in
the registered window, with gaps of 988.04–1012.03 ms. All three
candidate entries queued F1 and sent the entry frames before
applying the 40-byte reply to slot 4801 (`valid=1`, level 300).
Each returned to the lobby normally, closed the game socket and
recorded `f18`. Each run's four window samples kept the same owned
ANSI window and thunk `0x0040218a`; these are checkpoints, not a
complete lifetime or same-process reuse trace.

| Run | Hold | Ticks inside hold | Largest gap crossing the hold | Classifier |
| --- | ---: | ---: | ---: | --- |
| Original 1 (retained control) | 1201.55 ms | 1 | 1002.39 ms | cadence preserved |
| Original 3 | 1200.88 ms | 1 | 1001.62 ms | cadence preserved |
| Async candidate 1 | 1201.52 ms | 1 | 1001.51 ms | cadence preserved |
| Async candidate 2 | 1200.58 ms | 1 | 1000.71 ms | inconclusive |

Candidate 2's only off-cadence gap was 1111.37 ms, ending
4697.69 ms after release. It is inside the registered ±5 second
window and outside the 900–1100 ms cadence band. Both held
candidate runs showed native progress during F1, but the formal
verdict remains `inconclusive`; one more valid candidate hold is
needed. Keep the existing controls and the unchanged scorer.

The fixture's active row and timestamps were unchanged; clone
membership was `0` before and after each normal logout. Both
DSNs were restored to `MuOnline`; JoinServer PID 3200 had ten
sessions, installed GameServer PID 3664 read back `bdf7ae72…`,
and the server-list probe returned `F4/02`. Full captures and
`verdict.json` are under `m1-async-win2003-01/` in the same evidence
directory.

One additional hold on the same `59a5816f…` artifact ran as
`candidate-async-hold-03` on GameServer PID 2872. The 1201.51 ms
hold enclosed two heartbeats; its largest hold-crossing gap was
1002.07 ms. The unchanged scorer preserved cadence in the full
registered window. When paired with the retained qualifying controls,
the verdict is `blocking_not_observed`; with the earlier off-band
candidate run included, it is still `inconclusive`. Both reports and
the untrimmed capture are in `m1-async-followup-02/`. The active
fixture session row was unchanged, the clone returned to `0` after
normal logout, and both DSNs returned to `MuOnline`. This measures
progress during a held reply, not original shared-channel equivalence
or general Selection entry.

#### Native candidate F1 EOF and fresh recovery

The disposable relay claimed exactly one matching 40-byte CustomDB
success in each run. It queued a TCP half-close after forwarding
either no reply bytes or the entire unchanged reply. Each arm
relogged the same fixture on a fresh connection without restarting
its GameServer process:

| Arm on `59a5816f…` | GameServer PID | First F1 on 4801, epoch 2, generation 1 | Recovery on 4802, epoch 3, generation 2 |
| --- | ---: | --- | --- |
| EOF before reply | 1764 | `NoReply`, 0 bytes, no cell application | Applied 40 bytes, `valid=1`, level 300 |
| Complete reply then EOF | 3540 | Applied 40 bytes, `valid=1`, level 300 | Applied 40 bytes, `valid=1`, level 300 |

All four entries returned from world to lobby normally and retired
their tickets. The active fixture session row was unchanged and
every clone readback was idle. The first arm's last SQL read was
collected after handback because the live read label exceeded the
guest helper's 30-character limit. The receipts are under
`m1-async-eof-01/cand-eof-before-01/` and
`m1-async-eof-02/cand-eof-after-02/`. Both DSNs were restored to
`MuOnline`, installed DLL `bdf7ae72…` remained unchanged, and the
server list responded after recovery. Neither arm reused a slot.

The relay's FIN is a wire input, not evidence the one-shot candidate
read another `recv` after a complete reply. The shipped DLL's static
receive path stores the loaded flag at `0x10026bd0` before its
next read, but native EOF A/B on its shared socket is still unmeasured.

#### Normal native window lifetime and the first F4 close finding

The `32e05bbc…` read-only lifetime profile armed three thread-local
Win32 hooks before the window existed, on thread 3460. It captured
`WM_NCCREATE` and `WM_CREATE` before and after the normal ANSI thunk
`0x0040218a`, a main-window timer, `WM_DESTROY`, `WM_NCDESTROY` and
`WM_QUIT`, all on the same thread and HWND. The existing login, roster,
terrain and close checkpoints matched that HWND and thunk. The first
profile did not capture the initiating `WM_CLOSE`, so it did not
complete the requested close-lifetime proof.

The revised profile `8fe5f6f5…` additionally observed queued
`WM_CLOSE`, then `WM_DESTROY`, `WM_NCDESTROY` and dequeued `WM_QUIT`.
All live window procedure reads stayed `0x0040218a` until destruction.
It did not replace or subclass the window procedure or invoke the
alternate relay. Both runs entered the fixture normally and retired
its F1 ticket; GameServer PID 2672 retained the same thread and HWND
through the real world-to-lobby logout. Evidence is under
`m1-window-life-01/native-window-01/` and `m1-f4-native-01/native-save-01/`.
The previous async DLL and INI were restored and verified after both
runs.

The same save-profile run attempted a disposable extended-F4 commit.
Its F1 loaded the zero extension fields and `level=300`, but `f18`
logged `F4_SKIPPED` on slot 4801. The relay saw F1 only, and the
independent `Couple` row stayed SQL `NULL`. This is not a save pass.
The native `gObjDel` ordering permits the socket to be invalidated
before `f18`; the qualifier initially required the original socket
still open even while saving. The updated binding permits that exact
`MAXDWORD` close for the same loaded name, row and ticket, but still
refuses a live replacement socket, a missing F1 or a retired ticket.
The `F4` wire is 39 bytes, with `mr_value`, `pt_score`, the 10-byte
partner field and `Leaderpoint`, not `cLevel`. It returns the native
single-byte `01` receipt; a receipt alone does not prove SQL commit.

The corrected save profile `5587ae65…` then completed two native
entry/logout cycles on GameServer PID 1540. Each cycle queued F4
before `f18` retirement and received its raw `01` afterward. The
private relay captured exactly `F1,F4,F1,F4`: 16-byte loads followed
by identical 39-byte saves for slots 4801 and 4802. The disposable
row's `Couple` changed from SQL `NULL` to `HEX:` (empty string),
while `mr_value=0`, `pt_score=0` and `Leaderpoint=0` remained fixed.
An independent SQL read after the second cycle showed the same
committed row, and F1 again returned `level=300`. The clone session
was `0` after both normal logouts; the active `ConnectStat=1` row was
unchanged. The same process also recorded queued `WM_CLOSE`, window
creation/timer/destroy and `WM_QUIT` on one thread and HWND, with the
normal `0x0040218a` thunk throughout. Evidence:
`m1-f4-native-02/native-save-02/`. The installed `bdf7ae72…` and the
staged async files were restored with readback.

### Independent clone availability

The separate `mydll-cleanroom-lab` VM booted with no attached NIC
(`Ethernet IsPresent ethernet0: 0`), its own VMDK chain and three
existing snapshots. VMware Tools reported running and the process
inventory identified a local SQL Server 2008 R2 instance. The
GameServer readback from that guest matches the pin
`b2a4521bd7969c61296531551df31e8741cea8235cf5865702f83c51d52a7d5e`.
Neither SQL catalog access nor the game stack in the clone has been
verified yet. The staged DLL is in a new directory only; the
original guest DLL and the active stack were not used.

### Generation-aware F1 against the deployed CustomDB

The VC6 `qualify-f1` target builds a separate console executable
(`3e47f6ed…`), not an installable DLL. It links the current
generation-aware submission, receiver, dispatcher, and slot
lifecycle. It checks the disposable account, name, index and map
against the previously captured `C2/06`, then models the stock
row transitions in its own address space. It does not publish a
hook or write a GameServer row.

Windows Server 2003 ran the exact read-back executable against
the deployed CustomDB **reimplementation** `0cd34818…`, listener
PID 3020 on port 55079. A first attempt had been refused before
sending when CustomDB changed from PID 1816; no restart was
requested by the qualifier. In the successful run:

1. On TCP generation 1, the real service accepted a 16-byte F1 and
   returned a complete 40-byte success with matching index and
   character name. The receiver queued it with generation 1.
2. The fixture retired that ticket and admitted a new ticket for
   the same name, slot and game socket. The callback submitted
   F1 on a second loopback connection, generation 2. Dispatching
   the queued generation-1 reply left all `0x58` cell bytes and
   both canaries unchanged.
3. The real generation-2 reply also matched the identity. It was
   applied once to the new ticket, with the expected cell bytes,
   intact canaries, and `valid=1`. Marriage `0`, points `0`,
   blank partner, and level `300` agreed with an independent
   `SELECT` of the disposable row before and after.

The active `MX_GetCharacter` matched the archived read-only
definition. No SQL write or F4 was requested. This F1 can update
the service's UI counter; the counter was not measured. Process
censuses matched across the successful run, and VM2003 still
had the byte-identical `bdf7ae72…` Selection DLL.

This is live backend and SQL-backed reply evidence with a modeled
GameServer owner. It does not qualify runtime slot ownership,
the shared multiplexed transport, or delivery of an entry
packet to the client. `F3/03` remains closed. Receipt:
`/tmp/opencode/mydll-m1-f1-qualification.d4USMXwY/`
(`run-v2.log`, `listeners-v2.log`, `sql-before.log`,
`sql-after-v2.log`, `SHA256SUMS`). All three isolated Selection
executables also passed under VC6/Wine.

### F1 on a real GameServer row with world entry closed

`qualify-host-f1` builds a separate VC6 Selection DLL. It refuses
boot outside the designated `F1QualifiedGameServer` directory or
without its disposable fixture tag and native call-site checks.
The ordinary Selection target still publishes `RejectSetCharacter`.
The qualifier neither admits incoming `F3/03` nor delivers its
client-side join replies.

After the ThinkPad logged in normally, the qualifier matched the
DataServer roster entry to the account and selecting socket in
GameServer's own object backing. It scheduled one local call to the
stock join-request function on the verified main-window thread.
The first build (`3d2ed9b6…`, PID 1784) requested the load but the
client disconnected before the setup call. That build encoded
the name before passing it to stock, which encoded it again.
Removing the extra encoding passed in the next run.

The successful DLL was `a765dbbb9c35d83922ecce498371e0b207e31ad63a6cc3b517cb6a3e906545c8`
in the pinned GameServer copy, PID 3716, start `01dd7e8dc32b2106`.
The process loaded 29 maps. Native DataServer returned a matching
complete 956-byte `C2/06` for slot **4800**. The native wrapper
entered the qualifier at `f24`; `SetUpCharacter` ran stock setup and
then admitted ticket `1` against the same live playing row,
account, name, and socket. The qualification post-setup callback
applied the real 40-byte CustomDB `F1` on its dedicated loopback
connection. Readback from the bound extension cell showed `valid=1`
and level `300`; a separate SQL read of the disposable character
showed level `300`, map `0`, marriage and points `0`.

The original stock continuation produced a 52-byte encrypted send,
6-byte wide encrypted send and the `F3/11` skill list; the observer
recorded all three blocked. The ThinkPad stayed at the selector
and **Seleccionar Servidor** then returned to the lobby and closed
the socket. This is not a client world-entry or in-world logout
pass. The unmodified `bdf7ae72…` DLL was restored and verified
listening in VM2003 (PID 1036). No fixture session was cleared or
schema changed. CustomDB had changed PID before the successful
trial; it was not restarted by the test.

This one-shot qualification owns a synchronous F1 connection and
retires the test ticket before returning from `f24`. It uses the
stock-success point but does not publish the separate native `f14`
slot. The qualifier distinguishes the pinned `f24` call site from
the alternate window relay and preserves the relay's stock window
fallback; the live samples exercised only the normal thunk. The
run does not establish lifetime authority against every close edge,
shared asynchronous CustomDB delivery, or delivery of the entry
packets. Do not open normal `F3/03` on this evidence alone.

Receipt: `/tmp/opencode/mydll-m1-host-f1.OxeIhEQG/`
(`mydll-m1-f1-3716-01dd7e8dc32b2106.log`, observer TSV,
`xp-v2-return.log`, `fixture-stats.log`, `SHA256SUMS-v2`,
and restored boot readbacks). The three isolated Selection
executables passed again on this source.

### Native f14 with entry packets held

The follow-up qualification DLL
`aa019509ab9c4f619e40d150ba68afe3e153eaa6e586be20f59245560478af8c`
published the pinned `f14` and `f18` callbacks only in the
qualification copy. `Init` reported ten slots and 29 maps. The
ordinary Selection build linked neither callback. All three
isolated Selection executables passed under VC6/Wine.

The SSH host identified itself as a ThinkPad T16 Gen 4, and its
Windows XP VM ran the pinned MU Baires client. The test used the
disposable account, not the user's account or character.
ConnectServer stalled again on `F4/02`. Its normal shutdown
request did not stop it. Restarting only ConnectServer (new PID
1224) restored one server-list entry both directly and through the
tunnel. The subsequent fixture login reached the selector with
JoinServer still on PID 3880. This distinguishes the list failure
from JoinServer authentication; the cause of the list stall remains
unknown.

With `Entry=0`, the legitimate roster armed native server-side
selection without a client `F3/03`. GameServer PID 2996 received
the 956-byte DataServer reply and stock setup returned `1`. The
host's native `f14` call admitted ticket `1` on slot `4801`
(connection epoch `2`), and the 40-byte CustomDB reply populated
the same extension cell (`valid=1`, level `300`). The qualifier
recognized the entry burst in order, including the map join
(52 bytes), empty inventory (6 bytes) and skills (8 bytes), and
held all three at the send hook. The client remained at the
selector. Selecting Server returned it to the lobby, closed the
socket, and invoked `f18`, which retired the matching ticket.
SQL `ConnectStat` stayed at `1`, as it was before the test. This
proves the normal-window path to the send boundary, not client
delivery, the alternate relay at runtime, or the guild reply. The
loopback F1 stream belongs to this qualification and is not the
production CustomDB transport.

Receipt: `/tmp/opencode/mydll-m1-native-f14.QPsWGRT4/`
(`SHA256SUMS-v3`, `xp-closed-pass.log`, observer TSV and CS probes).

### Fixture entry and re-entry into Lorencia

The same `aa019509…` qualification DLL ran with `Entry=1` in the
copied GameServer (PID 968, start `01dd7e909e0d42f2`). The entry
exception required the configured character in a verified roster
and the matching selecting connection. There was no server-side
timer request in this run. The ordinary Selection DLL did not
receive the exception.

| Boundary | Live result on the same client and GameServer processes |
| --- | --- |
| UI | The ThinkPad's Windows XP test client displayed Lorencia at `125,125`. In-world **Seleccionar Servidor** returned it to the lobby. A fresh login and selection rendered Lorencia again at the same coordinates. |
| TCP | The game socket was open on both entries and closed on both returns to the lobby. No process restart or fixture session cleanup occurred between entries. |
| GameServer | The 14-byte `F3/03` led to a native 956-byte DataServer reply, stock setup, and a live `F1` through `f14` on both attempts. Slot 4800/epoch 1 retired at `f18`; slot 4801/epoch 2 bound a fresh cell and transport and was also retired at `f18`. Each entry delegated the 52-, 6-, and 8-byte burst to stock send. |
| SQL | Readbacks showed level 300, map 0, and position `125,125` before the run and after leaving the world. `ConnectStat` was still `1` after the socket closed. There was no direct fixture write or schema repair. |

This qualifies world entry, socket logout and re-entry for one
disposable character with empty inventory, not full M1. It does
not qualify the alternate relay at runtime, shared CustomDB
transport, guild replies, a nonempty inventory, or all close
and reuse paths. The inherited SQL logout error remains separate.
No shared-world actions, gates, or economy were enabled or tested.

The ordinary `bdf7ae72…` DLL was restored byte-for-byte. Its
GameServer (PID 3844) loaded 29 maps, listened on `55901`, and
connected directly to both DataServers. ConnectServer still
returned the server list through the tunnel.

Receipt: `/tmp/opencode/mydll-m1-native-f14.QPsWGRT4/`
(`entry-final.log`, observer TSV, `xp-world-enter-1.log`,
`xp-world-leave-1.log`, `xp-world-enter-2.log`, `xp-world-leave-2.log`,
`stats-2.log`, `stats-3.log`, `endpoints-restored.log`).

### JoinServer routing for the repaired-copy trial

The live follow-up first changed only the per-user ODBC catalog
for `MuOnlineJoinDB`. SQL reported **nine** JoinServer sessions in
`MuOnlineM1LogoutLab` and **one** in `MuOnline`. The trial refused
to start GameServer on that split. The pinned JoinServer
`e8fe9e10…` has a separate `USELOG` connection (`0x004026a3`);
the logout records usage through that connection before running
the membership procedure through a separate object
(`0x0040c904`, `0x00402f2d`). Routing both DSNs moved all ten
sessions to the repaired copy. SQL Server reported ten sessions
there in `dmy` for PID 3456 before the client trial started.

This routing applies only to JoinServer. DataServer and
CustomDB retained their catalogs; the session ledger and
character readback therefore come from different databases.
Only the disposable fixture may run the qualification flow.

### Live Lorencia logout with repaired SQL

The ThinkPad's XP client (PID 2292) entered Lorencia twice using
the same qualification DLL
`aa019509ab9c4f619e40d150ba68afe3e153eaa6e586be20f59245560478af8c`
in GameServer PID 2584 (`01dd7e93dffa068e`). Both in-world
**Seleccionar Servidor** actions returned to the lobby and closed
the game socket. Both native requests went through DataServer,
`f24`, stock setup and `f14`; a real CustomDB `F1` applied to
the corresponding cell, and `f18` retired each ticket.

| Sample | UI and socket | `ConnectStat` in the repaired copy |
| --- | --- | ---: |
| Before login | Disconnected | 0 |
| First Lorencia entry | World; open | 1 |
| First normal logout | Lobby; closed | 0 |
| Second Lorencia entry | World; open | 1 |
| Second normal logout | Lobby; closed | 0 |

Both disconnect times changed from their prior readbacks. There
was no direct session update or restart between entries. The
fixture session record in active `MuOnline` did not change, and
character readbacks there still showed level 300, map 0 and
`125,125`. This qualifies the bounded live logout and re-entry
with JoinServer on the repaired copy. It does not qualify the
normal Selection profile, a shared CustomDB transport, nonempty
inventory, guild delivery, or the alternate window relay.

Both DSNs were restored to `MuOnline`. The replacement JoinServer
(PID 1340) had ten SQL sessions there. GameServer PID 2604
(`01dd7e94b39ea5d0`) loaded the byte-identical ordinary
`bdf7ae72…` DLL, loaded 29 maps, listened on `55901` and connected
to both DataServers. ConnectServer returned the list through the
tunnel. The repair was not installed on active `MuOnline`.

Receipt: `/tmp/opencode/mydll-m1-logout-live.9wi4tYuQ/`
(`live-route-3456.log`, `live-stats-0.log` through
`live-stats-4.log`, observer TSV, `verify_trial.py`,
`route-restored.log`, and `endpoints-restored.log`).

### M0/M1 entry inventory candidate

The separate `qualify-host-entry` target combines the existing
selector and the bounded Lorencia qualification with the stock
inventory snapshot. In the normal window send path, it reads the
76 `CItem` rows (`gObj+0xc24`, stride `0x84`, type at `+6`,
translation byte at `+0x79`) and rechecks the playing connection.
The `C4 F3/10` list must describe the same occupied slots, without
duplicate, missing or out-of-range rows, before the seven-byte
item translation reads flags from that snapshot.

The comparison follows stock `CItem::IsItem` (`0x0047e260`)
and `ItemByteConvert` (`0x00482ae0`): a negative type is empty and
compact bit `0x80` in the fourth item byte means type above 255,
not the type's bit eight. The compact bytes do not uniquely
identify an extended item. The guarded send uses the stock row
from the same fixture to supply the translation flags.

The initial VC6 x86 DLL
`5936bda9f06026950b871e04073e7b786c3036a310e6272a1c5c2aa6fb7fc45d`
passed the Selection, gateway, terrain, movement, viewport and
shop-wire executables under Wine. The snapshot test failed first
against the rejecting stub. The unchanged linked-byte verifier
matched `f60` at 56/56 against both reference DLLs; it reported the
expected `f48` prologue difference. Shared asynchronous CustomDB,
guild reply delivery, alternate relay lifetime and native
post-close reuse are still open. The ordinary `F3/03` gate did
not change. Build and test receipts:
`/tmp/opencode/mydll-m0-m1.23Kien7b/`.

#### Live M0 and M1 on the same DLL

GameServer PID 3224 (start `01dd7ee492869781`) ran the exact
`5936bda9…` DLL in `C:\MuRetM0M1\F1QualifiedGameServer`, loaded
29 maps and connected to the real DataServers. JoinServer PID 2692
had ten idle SQL connections in `MuOnlineM1LogoutLab` under `dmy`.
The active `MuOnline` schema was not modified.

| Flow | Result on this exact DLL |
| --- | --- |
| M0 positive | Fresh disposable accounts: roster `1 → 2 → 3`; MG class `48` and DL class `64` at level 1; both persisted after relogin. Two `F3/01` 15/44-byte exchanges and a 109-byte roster reply. Normal Select Server closed the socket. |
| M0 level-one control | Both classes showed a refusal; final readback was `low_total=1`, `rejected=0`, with no new row. The DL attempt reused the name already created on the eligible account, so it cannot establish a level-rule difference. The separate original/candidate control with a fresh DL name passed on `28cf61c6…`, not on this hash. |
| M1 first entry | ThinkPad client entered Lorencia at `127,124`; UI showed the Orb of Fire Slash in bag slot 12. Wire: 14-byte `F3/03`, C3 join 52 bytes, C4 inventory 14 bytes, skills 8 bytes. Native: slot 4800, epoch 1, stock setup, 40-byte F1, `f18` retirement. |
| M1 second entry | Same client relogged and re-entered; slot 4801, epoch 2; same packet shapes and a fresh F1. Both normal in-world exits closed the socket. |
| SQL persistence | Clone `ConnectStat` readback `0 → 1 → 0 → 1 → 0`; active membership row unchanged. Level 300, class 16, map 0, position `127,124`, skill `2C` and slot-12 item persisted. Durability showed the inherited `FF → 00` quirk on second save. |

The verifier accepted all native, SQL, wire and UI assertions for
the two-entry run (`/tmp/opencode/mydll-m0-m1.23Kien7b/verified-entry.log`)
and the M0 creation/persistence run (`m0-verified.log`). After the
trial, `restore` stopped the qualifier and JoinServer, and `normal`
restored the stock Selection DLL (`bdf7ae72…`) and both DSNs.
ConnectServer returned one server entry through the tunnel.

This is acceptance for the bounded fixture flow on `5936bda9…`,
not a general opening of `F3/03`. Shared asynchronous CustomDB,
guild reply delivery, alternate relay lifetime and arbitrary
slot reuse remain unqualified. The installed ordinary build still
rejects world entry.

ConnectServer needed its own restart after the trial (new PID 2584);
the restored GameServer PID 3452 and JoinServer PID 2688 kept running.
A follow-up probe returned one server entry through the tunnel.

### Guild delivery after stock entry

Repack `DSProtocol.cpp:749–752` issues the ExDB `35` request after
map join, inventory, and skills. `EDSProtocol.cpp:483–527` matches
the playing member by name, attaches a guild found in the stock
guild cache, and sends `C2/5A` (guild data) and `C2/5B` (member
assignment). A successful `35` reply alone therefore cannot prove
attachment; the guild must also exist in the cache.

The original MyDll send dispatcher (`0x1000bedb`, branches
`0x1000c3e3` and `0x1000c3fb`) absorbs both stock packets. Only
`5B` calls `0x1000b7f0`; with an attached guild and one record it
sends a 17-byte `C2/65` and then a 60-byte `C1/66`. The bounded
candidate absorbs both frames but does not implement that send
pair. Do not forward the stock frames unchanged. The live control
needs a disposable guild member, the received `35`, a stock
attachment with matching guild number, and both client deliveries
in that order, first on the original.

`guild-entry-tests` compiled with VC6 `/W4 /WX`. The stub failed
the exact packet-pair assertion (exit 3). The formatter passed all
four isolated cases under Wine and a separate native C++98 build.
The cases cover the full byte layouts for an unallied master,
the regular-member status, wrong attachment identity, and
incomplete or unattached input. Build and test receipts:
`/tmp/opencode/mydll-m1-owner-delay.1TUBpcPz/guild-*.log`.
These isolated formatter tests do not qualify alliance names,
multi-member viewports, stock attachment or client delivery.

The current Win2003 `commonserver.cfg` readbacks agree on
`GuildCreate=1` and `GuildCreateLevel=50`; the historical copy with
level 400 is not the current configuration. Stock `0x00463e70`
checks the level, `0x00488120` rejects characters already in a guild,
and the staged `MonsterSetBase.txt` places NPC 241 at
Devias `(215,45)`. Provisioning created a fresh level-300 Dark Knight
next to that NPC and a level-one unaffiliated control with no
active fixture sessions. No guild was inserted to simulate a pass.
`verify_m1_guild_smoke.py` requires the same disposable identity in
an actual ExDB request and reply, a stock attachment sample and both
ordered client frames. It compares the two DLLs after normalizing
only their native slot and guild number. Its tests use synthetic
receipts; no live guild delivery is claimed.

#### Guild creation through the original client

On Win2003, fixture `qshb76dd9` entered Devias at `(215,46)` on
the original `8b39364e…` DLL and pinned GameServer `b2a4521b…`.
The ThinkPad client talked to the Guild Master, submitted `qgb76dd9`
with a one-pixel cyan crest, then talked to the NPC again. The
NPC now rejected creation because the character was already in
a guild. No membership was inserted or modified by a test script.
The client returned normally to the lobby and closed its game
socket. The installed GameServer returned as PID 3060 with
`bdf7ae72…`; no DSN change was needed.

The entry, confirmation and NPC response are `review-02.png`,
`review-09.png` and `review-11.png` under
`guild-devias-original-01/resume/client/` in the timing evidence
directory. This establishes the in-game creation path, not a
persistence readback or the relogin `35 → attachment → 65/66` smoke.

`read_m1_guild_persistence.vbs` is a read-only SQL check scoped to
the two marked fixture accounts. It records the member, master,
crest and active login count without repairing a session row.
The post-logout `guild-devias-original-01/guild-persistence.tsv`
readback found `qshb76dd9` as the master of `qgb76dd9`, with the
32-byte mark and its one nonzero cyan nibble. `qslb76dd9` had no
membership. The member's active-catalog session was still marked
connected (`1`), while the control was not (`0`). Do not reset it:
`prepare_m1_guild_join_clone.vbs` can copy only account and billing
rows into the JoinServer clone, with no session, character or
guild copied or changed. DataServer and ExDB still use the real
character and guild during this relogin. The `guild-join-clone.tsv`
receipt found both accounts newly prepared, zero clone session rows,
and the active flags unchanged (`1` member, `0` control).

`read_m1_guild_attachment.cpp` builds with VC6 and rejects a
non-fixture name or mismatched process. It opens the staged original
for reads only, resolves the object backing from the live
`DGGuildMemberInfoRequest` operand at `0x0042c499`, and checks the
playing fixture's guild number, node, name and crest. It can retain
a matching `C1/35` reply from the stock `wsExDbCli` receive buffer
when still present. It does not log unrelated memory, manufacture an
ExDB request or imply client wire delivery.

The wire verifier accepts an original-only receipt before a
candidate exists, but still requires the ExDB frames, stock
attachment and matching client frames. An explicitly marked
`xor-aa` server stream is decoded before framing. Neither check
substitutes for the other.

The relogin runner requires a fresh capture on the ThinkPad `vmnet8`,
on the XP side of the host forwarder. Its filter admits server
traffic on TCP `55901` and client ACKs with no application payload.
`extract_m1_guild_client_pcap.py` reassembles a single connection from
its SYN-ACK, checks contiguous bytes and the XP ACK, then decodes
the server stream. The ThinkPad's own `tcpdump` removed the client
payload from a synthetic mixed-direction capture and yielded both
guild frames. The live run used a privileged packet socket on the
ThinkPad and piped the capture to a file owned by the operator.

#### Original guild relogin: reply, attachment and XP delivery

On `8b39364e…` with `b2a4521b…` and JoinServer on the clone,
`qshb76dd9` relogged with the guild created in Devias. The single
entry on GameServer PID 1680 yielded three matching observations:

| Boundary | Receipt |
| --- | --- |
| ExDB reply | The stock receive buffer contained a 26-byte `C1/35` naming `qgb76dd9` and `qshb76dd9`. |
| GameServer attachment | Slot 4801 was playing (`Connected=3`), with a matching stock guild node, guild number 7 and the persisted 32-byte crest. |
| Client delivery | XP acknowledged all 574 server bytes on TCP client port 2895. The decoded stream contained `C2/65` (17 bytes) then `C1/66` (60 bytes), with the same slot, guild number, master status and crest. No stock `5A/5B` reached the client. |

The capture SHA-256 is
`4115c9765e759fd5867f62332fdbd0c769c2d0b8fe9e526d6d21dd8d19022659`.
The private `guild-relogin-original-01/` evidence contains
`gs-attachment-sample.json`, `client.pcap`, `client-wire.json` and
`guild-relogin-correlation.json`. The outbound ExDB request was
not collected; this is the original member positive control, not
the full paired verifier or a result for the candidate.

The client logged out normally and closed its socket. The first
handback restored both DSNs but used a receipt tag one character
over the guest maintenance limit. The idle-guarded recovery then
attested JoinServer PID 3048 in `MuOnline`, restored installed
GameServer PID 2660 (`bdf7ae72…`) and brought back `F4/02`.

#### Candidate guild qualification build

`qualify-host-guild` builds the separate VC6 artifact `ac09398c…`.
It enables `Guild=1` only in the existing qualification directory.
It admits the marked guild master in Devias and the marked
unaffiliated control in Lorencia, without enabling ordinary
`F3/03`, guild operations or movement. The profile consumes stock
`5A` and translates one matching single-member `5B` only after
stock attached the expected master's guild node to the same
playing slot. It sends `65` and `66` separately in that order.
The lab fixture's lack of an alliance is a precondition, not a
general alliance test.

VC6/Wine passed eight isolated cases, including the exact pair
recorded in the original relogin, and the SHA-256 and linker map
are archived under `guild-final-build.Ud3LkLbt/`. The new native
observer supports both the staged member and the unaffiliated
control. The two-socket capture grader keeps their TCP streams
separate. No candidate deployment or live receipt occurred before
the Win2003 reboot; the readback afterward still showed the
installed Selection DLL `bdf7ae72…`.

After stock recovery, `ac09398c…` relogged the master on
GameServer PID 2948. The native sample confirmed the ExDB
`C1/35`, playing slot 4801, guild number 7 and the correct crest.
Host observation rows 35–36 saw stock `5A` (47 bytes) and `5B`
(9 bytes), both blocked. XP acknowledged all 440 server bytes,
but received no `65/66`; the runner did not open the control.
Evidence: `guild-relogin-candidate-01/member/`. Both DSNs
returned to `MuOnline` and installed GameServer PID 3908 retained
`bdf7ae72…`. The prior async qualification files were restored.

The failed build used the 35-member layout from the historical
source. The live ASM scans 100 entries and reads the used flag
at `0x0045130b` (`node+0x543`), stores the member slot at
`0x0045133e` (`node+0x47b`), and reads war state at `0x0042c9a7`
(`node+0x660`). The corrected `3754ce67…` qualifier pins those
instructions before enabling the route and passed nine isolated
cases, including rejection of the historical layout.

#### Corrected candidate guild relogin

On `3754ce67…`, GameServer PID 3284 attached the master to
playing slot 4801 with guild number 7 and the same crest as the
original. The 26-byte native ExDB reply and both decoded XP frames
were byte-identical to the original captures: `C2/65` (17 bytes)
then `C1/66` (60 bytes). XP acknowledged all 517 server bytes and
received no stock `5A/5B`. The member logged out normally.
The private `guild-relogin-candidate-02/member/` receipt pairs the
stock sample with the decoded TCP flow. The outbound ExDB request
was not captured, so this does not satisfy the full request/reply
verifier.

The unaffiliated control on the same DLL entered on GameServer PID
2700, with `Connected=3`, guild number 0 and no attached guild node.
XP acknowledged all 440 server bytes, with no guild frames or stock
`5A/5B`, and the control logged out normally. Slot 4801 recurred
across two different GameServer processes, not as same-process reuse.
`guild-relogin-candidate-02/both.pcap` keeps the two TCP flows separate
in one capture (SHA-256
`68c14681c886762152cac99da48a218ca387918984f71d17202e3f6e24b7fd35`).

Both DSNs were restored to `MuOnline` and JoinServer PID 2568
attested that catalog. Installed GameServer PID 2848 still used
`bdf7ae72…` and the `F4/02` server list responded. The staged async
DLL and fixture INI matched their respective backups on readback.
This qualifies guild entry for these two fixtures, not general M1.

### Native slot reuse is not a second entry

Repack `user.cpp:2045–2055` searches for an empty slot from
`gObjCount`; `gObjAdd` advances that cursor and wraps at `OBJMAX`
(`user.cpp:2082–2084`). The archive defines 800 user slots
(`4800` through `5599`). A clean logout therefore does not imply
that the next accepted connection uses the vacated slot. In the
current pair qualifier, `ArmM1Qualification` also rejects assigning a
slot already associated with the other fixture. Repeating the
existing two admissions cannot establish general ownership transfer.

The live acceptance needs one run with the original and one with the
qualified candidate: observe the old ticket retire, stock mark the
same slot empty, stock assign it to the new connection, and the new
occupant receive only its own state. Preserve the independent
transport generation, connection epoch, and character ticket in
the receipt. Do not set the allocation cursor from the test or
count a process restart as reuse.

### Historical Selection candidate receipt (`bdf7ae72…`)

The historical `MyDll.dll` SHA-256 was
`bdf7ae72b3a59e9ab5d79037ea047a21924d9b104487692a826747a35c928de8`.
Built with VC6 and tested under Wine; sole export `Init @1`.
This supersedes the earlier isolated `0a795e08…` and `4a9b386c…`
receipts, not the historical live candidates.

| Flow | Phase | Evidence and limits |
| --- | --- | --- |
| Boot and callback gate | Live and isolated | VM2003 loaded 29 maps and opened the GameServer listener. The isolated host and terrain tests also passed; world entry is still blocked. |
| Login and selector | Live and isolated | ThinkPad login, list, MG/DL creation and persistence passed on this hash. `f60` matched 56/56 linked bytes. |
| Character admission | Emulated native code | The real `C2/06` drove archived stock instructions, compared with the candidate bodies through emulated ABI adapters. No live candidate admission. |
| Legitimate post-setup and `F1` | Live qualification DLL | The sidecar qualified stale-generation rejection; the separate host variant then applied F1 against a real stock-admitted row. Neither publishes the binding in the ordinary Selection DLL. |
| Window callback | Live samples and isolated fixture | Four samples showed the normal thunk; unsampled callback paths remain open. |
| Map join and inventory | Emulated native and isolated translations | Stock produced join and empty inventory buffers in the replay. The candidate translators remain disconnected from host send. No candidate socket delivery. |
| Logout and re-entry | Selector only | Selector return closed the game socket, but SQL could remain active with either DLL. In-world logout and re-entry are not qualified on the candidate. |

## MuYes cross-check for ordinary chat commands

The native MuYes receive dispatcher at `0x1000b18f` includes an
ordinary slash-command chain. Its MOVE branch at `0x1000b586`
corroborates the 1.02i static model's map and cell guards, parsed
destination argument, and preserve-or-consume decision. It calls
D08[8], not 1.02i D08[9]. The lookup loop covers 23 rows in MuYes
and 48 in 1.02i; use the latter table, parsers, and bindings.

MuYes also has native POST, ANSWER, VAULT, and CHECKJF branches.
They corroborate ordinary control flow without establishing every
1.02i alias, call site, or backend effect. In particular, the archived
1.02i vault and lookup-miss observations are not end-to-end evidence
for POST or a successful MOVE in this candidate.

MuYes has a native marriage proposal and acceptance path, not just
related strings. Its recognizers for `/marry` (`0x1000cc54`) and
`/amarry` (`0x1000cf7a`) call D08[13] and D08[22], respectively.
The acceptance body can enqueue a couple and post wedding phase
`0x10`; the MuYes D04 tick also has the guarded fall-through between
the early wedding phases. This does not qualify the 1.02i aliases.

The proposal's level/reset gate is already present in MuYes at
`0x100106df` and remains in 1.02i at `0x1001345a`. The comparison
uses both shortfalls together, unlike the 1.02i notice. Separately,
MuYes terminates its local proposal literals; the 1.02i recognizer at
`0x1000eafe` omits the first terminator and can still match via the
`/MA` fallback. This is a recognizer defect, not evidence that an
entire wedding failed. The two-player ceremony and persistent
relationship still need end-to-end evidence.

## What the build does not change

The current selection DLL still blocks `F3/03`, and `HostBoot`
still installs the closed `f24` callback. The character setup body
is linked but not published; the gateway test invokes it with a
fixture continuation. Before changing that callback, qualify stock
character setup and the conditional `f14` continuation in the
1.02i host, resolve the alternate relay's reachability, and account
for the join replies. Do not infer world entry from the login or
character-creation results.

Verification reuses `selection-tests` and the existing linked-byte
verifier. No additional host simulator is required.

## Scope exclusions

The client opcodes `F5`–`F9` stay closed and are not ported. Private
risk assessments and their reproduction materials are not included in
this public record. `D0C[14]` also stays unpublished until its normal
role is evidenced. Maximum fidelity covers gameplay, not these
mechanisms.

The D10 backend (dream coins / points, `:44444`) is classified as
dormant / external-pending, not implemented: the receiver only issues
notices and does not alter state, the request format and triggers are
unresolved, and no peer is identified. The candidate does not open the
connection or any modal dialog. Note for future consumers: the
original reports `m_bConnected = 1` even on a failed connect, so any
resolved consumer of that flag must see that same value, not a
"backend absent" branch. Reopening requires a real request/response
trace or an identified peer.

## Remaining fidelity work

- **Erased command literals:** unrecoverable from the artifact; not a
  feature to reconstruct.
- **Four hidden chat commands:** unverified; excluded by decision.
- **`D0C[14]`:** unresolved and excluded.
- **D10:** dormant / external-pending (above).
- **CCrypt:** primitives verified (1504 cases); use in the original
  wire traffic unproven. Do not activate unnecessary crypto and do not
  declare it dead.
- **BC7 / DS5-6 / Crywolf:** terrain only, not complete events. Load
  exactly the 29 terrains and respect stock limits; extensions behind
  a flag.
- **Wedding, siege cycle, multi-client, SQL session close:** the real
  gameplay fidelity debt — native bodies and differentials exist, but
  live end-to-end verification is still missing. This is the priority,
  not dead code or the VM.
