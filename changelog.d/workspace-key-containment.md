### Security — a `paths` workspace no longer lets its first member decide for the rest (#1025, thanks @pt-act)

An MCP edit verb given `paths` does not receive a directory in `path`. It receives a synthetic workspace
key — the members' real paths joined by a unit separator (`mcpWorkspaceKey`) — and the stdio workspace
pin compared that key with a path-prefix test. So the whole request was admitted or refused by whichever
member sorted first, and one member decided for all of them: with `paths: ["<root>/a", "<escape>/z"]` the
key begins with the in-root member, the prefix matched, and the edit **rewrote a file outside the pinned
workspace with no refusal and nothing in the answer saying so**. The member that decides is the one whose
label sorts first, and labels are derived from the real paths, so argument order could not move it — the
determinism rule that keeps argv order out of the output was quietly making a security decision.

Containment is now decided per member, and a violation is refused `-32602` **naming the member that is
outside**: a request is admitted only when every root it names is inside the workspace. All-inside
workspaces are untouched, which is the case the gate asserts in both directions, and a multi-root server
still edits its own workspace — when the server was started on several roots its pinned root is itself a
key, and comparing members against that as a path would have refused everything and turned a working
start into an outage. A server started on several roots serves that workspace and no other, so a subset of
its roots (`paths: [A, B]` on a server started on A, B and C) is refused too, with the shipped
`path outside workspace` sentence and the file untouched: no member is outside, so none is named. Admitting
subsets would be a new contract, and the gate pins the refusal so that change is made on purpose.

Over the HTTP transport the refusal stays, and the sentence is what changed. A `paths` key can never
canonicalize, so such a request was always refused; it was told to "run a second server for the other
tree" even when every member sat under the one it was talking to. A listener serves one workspace fixed
at startup, so the key now gets that sentence instead. A single path's refusal is unchanged, byte for
byte.

`test/workspacerootcheck.sh` holds it: the escape is refused and the victim file is byte-identical, the
same verdict and the same named member under both argument orders, the out-of-root member that sorts
first is still refused but now by containment, an all-inside workspace still edits, a plain outside path
keeps its shipped sentence exactly, a multi-root-started server still edits its own workspace, and the
HTTP key refusal states the one-workspace condition, and a subset of the startup roots is refused with
the file untouched. Seven of its twenty rows fail on the previous build (and pass on this one): the escape
rows, the argv-swap rows, the reason-fix naming row, the HTTP sentence row and the row that names the
outside member of a subset. The remaining thirteen are the controls that must not move: they are green on
both builds by design, which is why they are asserted.
