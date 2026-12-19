### Added — `--pack-task=TASK --given=SYM`: the one-call bundle once a site of the change is confirmed (MCP `explore`: `given`)

`--given` now also takes `--pack-task`. The bundle's ranking is the `--for --given` ranking: the site leads, its co-edit rows
follow, and the head keeps that order. The bundle serves one full body. With a site, that body goes to the best other row, since
the agent has already read the site. The site is counted on `<bodies given_sites="N">` and is never a body or a `<bn>` pointer.
The `given:` notes (which sites lead, or a selector that resolved to nothing) ride the ledger comment, which the compact legend
keeps. `--pack-task --given` reads the index with body words, as `--for --given` does. Refused with `--partition=N`: N+1 slices
have no one ranking to put the site in front of (MCP: `given` with `partition`, -32602).

Measured in the binary, one query per confirmed gold site (the `--for --given` protocol): 742 multi-function LocBench tune issues
(2,504 queries) and, held out, 691 dev-B issues (2,043 queries, read once, nothing tuned). The full issue text is the task, at the
default budget. Each query asks: of the gold functions other than the site, which get their full body in the bundle? CIs are
repo-clustered (118 and 102 repos).

| per query | tune: `--pack-task` | tune: `--given` | change | dev-B: `--pack-task` | dev-B: `--given` | change |
| --- | --- | --- | --- | --- | --- | --- |
| a remaining gold function's full body is served | 28.3% | 41.7% | +13.4 [+10.6, +16.3] | 24.4% | 34.8% | +10.4 [+7.8, +12.8] |
| share of the remaining gold served in full | 11.2% | 17.7% | +6.4 [+5.2, +7.8] | 9.1% | 14.9% | +5.9 [+4.6, +7.3] |
| share named as a body or a `<bn next=>` pointer | 43.8% | 56.1% | +12.4 [+10.7, +14.1] | 40.6% | 51.9% | +11.3 [+8.8, +13.6] |
| the served body is the site itself | 11.8% | 1.4% | −10.4 | 9.8% | 2.6% | −7.2 |

Bodies are matched by path and name, so a same-named method of another class in the site's file counts as the site: the
remaining 1.4% / 2.6% is that. The bundle's size is unchanged (median estimated tokens 4,430 vs 4,527 on tune).

Without `--given` every bundle is byte-identical: 70 CLI answers were compared against the previous build. MCP `explore` and
`for` answers differ only in the legend dictionary's version (`dictv=`), which moves with the new `given_sites=` reading.
