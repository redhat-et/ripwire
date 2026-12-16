### Fixed — the bare-stdio edit tier now says when an edit leaves its workspace (#1025, thanks @pt-act)

A bare `ripwire --mcp` with no startup root serves the launch directory as an assumed workspace. On that tier an edit
verb that named a tree outside it was applied with nothing in the answer saying so: no refusal, and a receipt that
echoed the outside target as `root`, so a write into a neighbouring checkout read as routine. The two other stdio
shapes already refuse that edit — `ripwire <root> --mcp` answers `-32602 path outside workspace; start the server on
that root or pass an absolute in-root path`, and the listener refuses with its own pinned-workspace sentence. The
bare launch, which is the shape a host runs by default, did neither.

It now answers with `_out_of_workspace` beside `_index` and `_fresh`: the target, the workspace the server assumed at
launch, and the remedy. The target is named by the directory that was written, not by the spelling of the request, so
`../B`, `sub/../../B` and a symlink all read as the same tree. The edit still applies. The tier is deliberately not pinned into the refusal: it is the soft
tier by design, and a `paths` multi-root workspace is a documented capability: a workspace with a member outside the
launch directory is refused on the startup-root tier (per member, naming it), so a refusal here would have removed the
cross-tree form from the one tier that still allows it. Read verbs keep naming any path, on every tier.

The disclosure is emitted on the three edit verbs and only when the write landed — a refused edit (not found,
ambiguous, stale index, symlink, concurrent write) never carries it, because its sentence says the write was applied.
An in-root edit carries nothing, and that absence is asserted at the same strength as the presence, so the disclosure
cannot decay into a constant.

`test/assumedrooteditdisclosurecheck.sh` holds it: the outside edit is applied and disclosed and names the assumed
root; the inside edit is applied and silent; all three edit verbs disclose; a multi-root workspace names the member
root that is outside rather than the synthetic key; the startup-root tier still refuses with its shipped sentence and
leaves the victim byte-identical; and an off-root read still answers. Six of its fifteen rows fail on the previous
build and pass on this one — the presence rows of the three disclosing arms (A1, A3, A4). The absence row for an
in-root edit (A2) and the two do-not-disturb controls (the pinned refusal, A5; the read path, A6) are already green
there: a build that never emits the note cannot over-emit it, and those rows exist to catch the opposite error, a fix
that leaks into edits it should leave alone.
