### Fixed — `--grep` compares case by a `--case=` mode, smart at the default (#1203)

`--grep` had no case mode, so an all-lowercase spelling of a camelCase name answered `hits="0"
complete="1" set="exact"`: `--grep=pageoffset` returned 0 while `pageOffset` occurs 273 times, and a
mixed-case phrase no file holds byte-exact answered 0 where its lowercase spelling matched hundreds of
lines. The new `--case=sensitive|insensitive|smart`
closes that, with **smart** as the default the way `rg` and `fff` both behave: an upper-case letter in the pattern
makes the scan case-sensitive, an all-lowercase pattern does not. `--grep=pageoffset` now answers 282 rows (273 of
them only through the fold, which `case_only=` names) and `--case=sensitive` restores the byte-exact 9.

The folded scan is ASCII-only (`strkern::ciFindLiteral`), and both trigram prefilters are skipped for it — a trigram
is byte-exact, so a file holding only `PageOffset` proves nothing about a folded `pageoffset`. The MCP `grep` twin
grew the same `case` argument and reads the same predicate, so the two surfaces cannot disagree.

Independently of the flag: a zero-hit answer that compared case-sensitively now carries `case_hits="N"` when the
folded reading is not empty, so "no such name" and "wrong letter case" stop reading alike. That count is the
folded re-run's own `hits=` — the probe runs the same pipeline (boolean terms, span tiers, one row per line) —
and the case mode rides the answer's `next=`/`held_next=`, so a continuation is a page of the same answer.

A leading `(?i)` on `--regex` is the folded read, the spelling an agent types first (the engine itself refuses
it); any other leading inline flag is refused by name, and `(?i)` beside `--case=sensitive` is a contradiction.
`--and=`/`--not=` read the run's case mode, so a folded pattern with a camelCase `--and=` no longer answers a
surprising empty. A folded answer says `case_only="N"` for the rows that match only through the fold.
Gate: `test/grepcasecheck.sh` arms A–N.
