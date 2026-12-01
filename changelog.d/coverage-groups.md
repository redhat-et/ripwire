### Added — `--pack-task` says which requirement groups its bundle covers, and why a missing one is missing

A task bundle used to stop when the token budget ran out, and nothing in it said whether what you got was
enough. Every `--pack-task` root now carries `coverage=` and `complete=`: four requirement groups — `site`
(the ranked subject), `callers` (its 1-hop callers), `tests` (a test that reaches it) and `reads` (the
non-local data its body reads) — and `complete="1"` only when a row rides for all four, never because the
budget was spent. A group that is not in `coverage=` is named by exactly one of three present-only siblings,
and they are three different claims: `coverage_none=` (ripwire looked and nothing qualified),
`coverage_unindexed=` (ripwire cannot compute that group here, so no zero was measured) or `coverage_cut=`
(rows exist and the share seated none — raise `--token-budget`). The four lists partition the four groups,
each named once, which `test/coveragegroupscheck.sh` arm 5 checks on every answer it produces.

The `reads` group is new output: a `<reads>` section whose `<v t= n= p= dir=r|w|rw at=>` rows name the data
definition, where it is declared, what the key body's own sites do to it and one of those sites. Its
population is stated so a zero can be read — Python module-level bindings and C++/ObjC namespace-scope
constants are minted as definitions and appear; a plain mutable C++ file-scope variable, an object-like
`#define` and a JSON config key are not, so reads of them are in no row and `reads_unnamed=N` on the root
counts the read sites no definition could be named for. A body with such sites and no rows reads
`coverage_unindexed=`, never "none found". `--uses` on a Go `const` already answered `count="0"` beside
`unindexed_roles="read,write,type"`; this is the same ceiling, said on the bundle: read/write use sites are
captured for C++, ObjC and Python only, so `--pack-task` joins the rich-ingest family (`needsValueUses`) and
a Go, Rust or TypeScript subject reports `coverage_unindexed="reads"` rather than a measured zero.

Measured byte cost, both ways: `coverage=` plus `complete=` are 48 B on a complete bundle and the whole
attribute block is 48-82 B depending on which reason list rides; a `<reads>` row is ~97 B; the legend costs
~130 B of compact table rows (the default posture) or 373-1,240 B of prose under `--legend=full`, and the
bundle charges itself for whichever its dialect delivers, so the ceiling pays nothing. A `--json` bundle
carries the same verdict as `coverage`/`complete`/`coverage_none`/`coverage_unindexed`/`coverage_cut` keys
plus `reads`/`reads_total`/`reads_kept`.

What this does NOT do: the budget still fills by section quota, not by group coverage. Seating a group's
first row ahead of the weaker tiers was built twice and withdrawn both times — unconditional it takes the
answer past its ceiling (5,486 B against packtaskcheck's 5,428 B on `src/` at `--token-budget=2000`), and
gated on available slack it goes non-monotone (callers `shown=` 1, 2, 1, 2 as the budget rises). Both failures
trace to one prerequisite named in `src/packtask.h`: `kPackTaskHeaderReserve` is 1,600 B while the delivered
compact legend of that same bundle is 2,018 B, so the section pool over-states itself and there is no honest
slack to spend. Until that is re-measured the verdict is what ships — and it is what makes the gap visible:
a bundle that cannot seat a group now says `coverage_cut=` and names it.
