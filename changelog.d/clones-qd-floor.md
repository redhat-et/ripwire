### Fixed — `--clones` lists the exact duplicates `--quality-delta` gates on

`--quality-delta`'s duplication kind gated an exact (Type-1/2) copy from 18 normalized tokens, while `--clones` listed exact
groups only from 40, so a 23-24 token copy of a small helper that qd called a duplicate printed `groups="0"` in `--clones`.
Both verbs now read one floor (`src/clones.h` `kCloneExactMinTokens = 18`). `--clones`' gapped (Type-3) near-miss listing
keeps its 40-token floor, so qd can still name an 18-39 token near-miss pair that `--clones` does not list; exact pairs always
agree. The `clone="1"` lens on `--for` / `--pack-task` / `--partition` rows is unchanged (40). Measured on ripwire's own tree
(0.7.2 vs this change, same tree): the default `--clones` page serves the same 83 rows (only `gid=` renumbers); the whole
answer (`--page-bytes=0`) grows 377,955 -> 494,054 B (+30.7 %), from 409 new exact groups under 40 tokens, 313 of them marked
`exempt=` (fixture / shell-runner paths). When the fix was first written (2026-12-04) the whole answer grew +7 % / +8 % on
code-review-graph (Py) / aislop (TS). `--quality-delta`, `--for` and `--callers` are byte-identical.
