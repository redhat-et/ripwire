### Changed — a cut `--impact` page names rows 11-40 as one pointer row per file

On page 1 of a cut `--impact` window (more reaching functions than the 40-row page, XML, no `--limit` or `--offset`
given), rows 1-10 stay full `<s>` rows: the direct callers first, production before tests, as before. Rows 11-40 are now
one `<t p="FILE" sym="name:L,name:L"/>` row per file, files in the order of their first row. The root's `shown=` and
`next_offset=` stop at row 10, so a walk by `--offset` (and a routed `--for` page's `next=`) serves rows 11-40 as `<s>`
rows: every `--offset` page is unfolded, as before. Every function name,
line and file of the window stays on the page. What the pointer rows drop is each row's own `d=`, `tested=`, `test=`,
`via=` and `of_def=`. The root's new `rows_next=` is the one pasteable call that serves exactly those rows as full `<s>`
rows (`--impact=X --limit=30 --offset=10` on page 1); `all_next=` still lists the whole reach in columnar form. The
`<files>` rollup, `next=`, `all_next=` and `stop=` are unchanged. The MCP `impact` tool follows the same rule. An answer
that is not cut, a spelled `--limit` (MCP: `limit`), `--json` and `--format=columnar` are byte-identical to before.

Measured on 60 `--impact` pages (20 subjects each on simplejson, mancode and ripwire's own tree): -10.1 % of impact
bytes (median 10,364 B to 8,986 B; every function name, line and file kept, `stop=` unchanged on all 60). A plain row cut to 20 rows was rejected because it dropped
files that only rows 21-40 named on 20 of 70 measured pages. `RIPWIRE_IMPACT_PTR=0` serves every row full. Gate:
test/impactptrcheck.sh.
