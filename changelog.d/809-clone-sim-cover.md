### Added — `--quality-delta` clone rows say how much of a clone they are: `sim=` and `cover=`

Building on #809 by @THEjacob1000, which merges overlapping exact and near clone reports into one row (thanks for the
merge design, the ack-first ordering that keeps an acknowledged copy from hiding a later one, and its regression arms).

Every `duplication` and `new-clone-of-reused-helper` row now carries two integer percentages. `sim=` is how alike the
bodies are: 100 for an exact group, and for a near pair 2·LCS/(|a|+|b|) over the whole normalized bodies, the near
matcher's own ratio (so 80-99). `cover=` is how much of a member's own body the copy shares, LCS/|body|, the least over
the members, so a 200-token function sharing 40 tokens with its copy reads `cover="20"`. Both come from one exact LCS
(not the minhash estimate), with integer arithmetic, and are absent when a member's body could not be read. A merged row
carries the least of its components'. A `new-clone-of-reused-helper` row now also carries `tokens=` (the group's size;
its `now=` stays the helper's fan-in), and a merged row's `tokens=` is its largest component's, so the legend's account
of merged rows is true for both kinds. The CLI XML and JSON and the MCP `quality_delta` tool carry the same fields.
`--clones` is unchanged. Measured on the #809 fixture: +32 B on the merged row. Gate: `test/clonesimcheck.sh`.
