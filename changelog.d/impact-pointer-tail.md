### Changed — a cut `--impact` page names rows 11-40 as one pointer row per file

On a cut `--impact` window (more reaching functions than the 40-row page, XML, no `--limit` given), rows 1-10 stay full
`<s>` rows: the direct callers first, production before tests, as before. The other 30 rows of the window are now one
`<t p="FILE" sym="name:L,name:L"/>` row per file, files in the order of their first row. Every function name, line and
file of the window stays on the page. What the pointer rows drop is each row's own `d=`, `tested=`, `test=`, `via=` and
`of_def=`; `--limit=N` or the root's `all_next=` serves every row in full. The root, the `<files>` rollup, `next=`,
`all_next=` and `stop=` are unchanged. The MCP `impact` tool follows the same rule. An answer that is not cut, a spelled
`--limit` (MCP: `limit`), `--json` and `--format=columnar` are byte-identical to before.

Measured on 60 `--impact` pages (20 subjects each on simplejson, mancode and ripwire's own tree): see the lane RESULT for
the per-repo median and p90. A plain row cut to 20 rows was rejected because it dropped files that only rows 21-40 named
on 20 of 70 measured pages. `RIPWIRE_IMPACT_PTR=0` serves every row full. Gate: test/impactptrcheck.sh.
