# 0037. Stage native character setup before enabling world entry

**Status** · Proposed for the MyDll selection profile.

The selection profile admits login and character creation but blocks
world entry. The native `f24` behavior is known, but its stock
continuation and the host's optional post-call still need to be
qualified together. Linking a helper does not qualify that callback.

Port the character skill normalization and continuation contract with
an explicit buffer extent and supplied stock function. Represent the
seventh class rule directly rather than reading beyond the original
six adjacent pairs. Reject an invalid extent or missing continuation
before mutating the record. Require the extent consumed by the stock
continuation, not just the bytes touched by the pre-hook: the 50-byte
quest copy at `0x0045cfd4` reaches the exclusive end `0x3b9`.
This is not a substitute for validating the DataServer frame and
occupant at the host boundary.

Keep `f24` on the existing closed-profile callback and keep `F3/03`
blocked until the native continuation, post-call disposition, and
outgoing join packets are accounted for. See the
[integration evidence](../../Server/MyDll/docs/research/06-selection-native-integration.md).

For the legitimate post-setup path, clear the cell, submit the
CustomDB `F1` load, then request event gate 22 when applicable.
Unlike the historical receiver, which compares index and name and
can clear the slot's flag on a mismatch, apply a reply only against
an outstanding request, its transport generation, and the current
occupant's token and name. The guard does not write on a mismatch.
Compare the name through the first NUL and zero-pad the outgoing
field. Restrict response lengths and status codes to the evidenced
CustomDB contract.

The transport and occupant identifiers are local: `F1` carries no
nonce. Retire the tracker on completion, cancel or failed submission
and do not re-arm the same slot in the same transport generation.
Before publishing a post-setup callback, the host owner must provide
serialized transitions, trustworthy queue provenance and a generation
rollover policy that permits legitimate re-entry.

The staged owner pins the absolute-indexed object view and its
extension cell. Each successful stock admission gets a new slot
ticket; only that exact ticket can start or close the load. Freeze
the connection generation on the outbound submission and on the
incoming frame before it is queued. Rotation invalidates an old
request but does not replay `f14` on an admitted ticket, even after
a failed submission. Closing a transport invalidates its generation
without waiting for rotation or mutating the cell. Serialize that
cutoff with dispatch for every affected slot so queued replies from
the closed generation cannot apply. A delayed close cannot cancel a
newer generation. A newer occupant in the same slot still
cannot re-arm an already used generation. A long-lived CustomDB
connection therefore needs an explicit rollover or separate
request-disposition policy before activation; don't silently leave
a legitimate re-entry without its extended fields.
