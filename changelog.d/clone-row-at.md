### Changed — clone rows give every member's file:line

`--quality-delta` clone rows (`duplication`, `new-clone-of-reused-helper`, and a merged overlap row) now carry `at=`: one
`path:line` per member, where its definition starts, in the same order and with the same ` | ` separator as `members=` /
`sym=`. Two definitions that share a name, such as C++ overloads, each get their own line. A `new-clone-of-reused-helper`
row also carries `helper=`, the reused helper's name (`now=` is its fan-in). The `--json` and MCP rows carry the same two
fields. An agent can open every copy straight from the row, without a grep or a `--defs` call per member. The cost per
member is its path, a colon, its line number and the ` | ` separator, plus ` at=""` once per row and `helper="…"` on a reuse
row: the reuse row of a two-member group in one-word files reads 48 B longer (` at="math.cpp:2 | copy.cpp:2"
helper="calculate"`). `sym=`, `members=` and `p=` are unchanged, so acks and scripts that count kinds read the same.
Gate: test/clonededupcheck.sh (b3-at).
